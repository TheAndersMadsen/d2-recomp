#!/usr/bin/env python3
"""
mpq.py — clean-room MPQ v1/v2 archive reader + CLI (Python stdlib only).

Written from the public MPQ format specification (StormLib docs / StormDev
"MPQ formats" wiki). The reference/opendiablo2-go reader was used only to
CHECK understanding of the format; no code was transliterated.

Supported:
  * archive headers at 0x200 (or any offset, incl. embedded in PE files)
  * format v1 and v2 (64-bit table position hi-words)
  * encrypted hash/block tables ("(hash table)" / "(block table)" keys)
  * single-unit and multi-sector (sector-chained) files
  * file encryption:  HashString(basename, FILE_KEY); when the
    KEY_ADJUSTED (a.k.a. FIX_KEY, 0x00020000) flag is set the key is
    adjusted:  key = (key + block_offset) ^ file_size
    (sector offset table uses key-1, sector i uses key+i)
  * decompression: zlib (mask 0x02), PKWARE DCL implode (mask 0x08 and the
    IMPLODE file flag), bzip2 (mask 0x10), plus CHAINED methods in
    StormLib order — huffman (0x01), zlib, PKWARE, bzip2, ADPCM
    (0x40 mono / 0x80 stereo) — which unlocks the Blizzard WAV masks
    0x41/0x81 (every .wav in the 1.14d game MPQs). The chain decoder is
    the clean-room port machine-verified per-sector against the compiled
    public StormLib reference in tools/wav_roundtrip.py (see
    docs/fleet/MPQ_CHAIN_LIFT.md). Sparse (0x20) and lzma masks still
    raise NotImplementedError with a clear message
  * BNUpdate 1.14d patch wrapper (24-byte header, full + delta entries)
    and the delta program decoder (bsdelta_apply): literal / copy /
    running-add / zero-fill ops over the control stream plus the
    explicit-offset correction script in the diff stream — recovered
    from the patcher's own apply code and verified byte-exact against
    the 1.14d delta chains (docs/fleet/PROVENANCE_114D_G2.md)

CLI:
  mpq.py info <archive>
  mpq.py list <archive>
  mpq.py extract <archive> <name> <out>          (name may be "block N")
  mpq.py extract-subset <archive> --match REGEX --out DIR
                 [--max-bytes N] [--total-bytes N]
  mpq.py scan-pe <file>
  mpq.py verify <archive> [--file NAME]          per-file CRC32 vs (attributes)
                                                 + per-sector Adler-32 vs the
                                                 FLAG_SECTOR_CRC payload
"""

from __future__ import annotations

import argparse
import bz2
import hashlib
import os
import re
import struct
import sys
import zlib

MPQ_MAGIC = b"MPQ\x1a"
MPQ_USERDATA_MAGIC = b"MPQ\x1b"

U32 = 0xFFFFFFFF

# ---------------------------------------------------------------------------
# Block table flags
# ---------------------------------------------------------------------------
FLAG_EXISTS       = 0x80000000
FLAG_SINGLE_UNIT  = 0x01000000
FLAG_DELETE_MARKER= 0x02000000
FLAG_SECTOR_CRC   = 0x04000000  # extra offset delimits trailing sector CRC data
FLAG_PATCH_FILE   = 0x00100000
FLAG_ENCRYPTED    = 0x00010000
FLAG_KEY_ADJUSTED = 0x00020000  # historically "FIX_KEY"
FLAG_COMPRESS     = 0x00000200  # masked multi-method compression
FLAG_IMPLODE      = 0x00000100  # PKWARE DCL implode (no mask byte)

FLAG_NAMES = [
    (FLAG_EXISTS,        "EXISTS"),
    (FLAG_SINGLE_UNIT,   "SINGLE_UNIT"),
    (FLAG_DELETE_MARKER, "DELETE_MARKER"),
    (FLAG_SECTOR_CRC,    "SECTOR_CRC"),
    (FLAG_PATCH_FILE,    "PATCH_FILE"),
    (FLAG_ENCRYPTED,     "ENCRYPTED"),
    (FLAG_KEY_ADJUSTED,  "KEY_ADJUSTED"),
    (FLAG_COMPRESS,      "COMPRESS"),
    (FLAG_IMPLODE,       "IMPLODE"),
]


def flags_to_str(flags: int) -> str:
    parts = [name for bit, name in FLAG_NAMES if flags & bit]
    other = flags & ~sum(bit for bit, _ in FLAG_NAMES)
    if other:
        parts.append(f"0x{other:08X}")
    return "|".join(parts) if parts else "0"


class MpqError(Exception):
    """Raised for malformed archives / unsupported features."""


# ---------------------------------------------------------------------------
# MPQ crypt (public algorithm, PKWARE Data Compression Library derived)
# ---------------------------------------------------------------------------

_CRYPT_TABLE: list[int] | None = None


def crypt_table() -> list[int]:
    """Build (once) the 0x500-entry MPQ crypt table, seed 0x00100001."""
    global _CRYPT_TABLE
    if _CRYPT_TABLE is not None:
        return _CRYPT_TABLE
    table = [0] * 0x500
    seed = 0x00100001
    for index1 in range(0x100):
        index2 = index1
        for _ in range(5):
            seed = (seed * 125 + 3) % 0x2AAAAB
            temp1 = (seed & 0xFFFF) << 16
            seed = (seed * 125 + 3) % 0x2AAAAB
            temp2 = seed & 0xFFFF
            table[index2] = (temp1 | temp2) & U32
            index2 += 0x100
    _CRYPT_TABLE = table
    return table


def hash_string(s: str, hash_type: int) -> int:
    """HashString(name, type). Names are uppercased; type 0..3 (see below)."""
    seed1 = 0x7FED7FED
    seed2 = 0xEEEEEEEE
    table = crypt_table()
    for byte in s.upper().encode("latin-1"):
        ch = byte & 0xFF
        seed1 = (table[(hash_type << 8) + ch] ^ (seed1 + seed2)) & U32
        seed2 = (ch + seed1 + seed2 + (seed2 << 5) + 3) & U32
    return seed1


# Hash table lookup hash types
HASH_TABLE_OFFSET = 0  # index into hash table
HASH_NAME_A = 1        # name check 1
HASH_NAME_B = 2        # name check 2
HASH_FILE_KEY = 3      # file encryption key / table decryption key


def decrypt_words(data: bytes, seed: int) -> list[int]:
    """Decrypt a little-endian u32 stream with the MPQ crypt."""
    table = crypt_table()
    seed &= U32
    seed2 = 0xEEEEEEEE
    out = []
    for (word,) in struct.iter_unpack("<I", data):
        seed2 = (seed2 + table[0x400 + (seed & 0xFF)]) & U32
        value = word ^ ((seed + seed2) & U32)
        seed = (((((~seed) & U32) << 21) + 0x11111111) & U32) | (seed >> 11)
        seed2 = (value + seed2 + (seed2 << 5) + 3) & U32
        out.append(value)
    return out


def _decrypt_bytes(data: bytes, seed: int) -> bytes:
    """Decrypt complete dwords; MPQ leaves a final 1..3 bytes unchanged."""
    whole = len(data) & ~3
    words = decrypt_words(data[:whole], seed)
    return struct.pack("<%dI" % len(words), *words) + data[whole:]


def encrypt_words(values: list[int], seed: int) -> bytes:
    """Inverse of decrypt_words (used by writer helpers / tests)."""
    table = crypt_table()
    seed &= U32
    seed2 = 0xEEEEEEEE
    out = []
    for value in values:
        seed2 = (seed2 + table[0x400 + (seed & 0xFF)]) & U32
        cipher = value ^ ((seed + seed2) & U32)
        seed = (((((~seed) & U32) << 21) + 0x11111111) & U32) | (seed >> 11)
        seed2 = (value + seed2 + (seed2 << 5) + 3) & U32
        out.append(cipher)
    return struct.pack("<%dI" % len(out), *out)


# ---------------------------------------------------------------------------
# PKWARE DCL "explode" (implode decompression) — public algorithm
# ---------------------------------------------------------------------------

_EXPLODE_DIST_BITS = (
    0x02, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x06, 0x06,
    0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x07, 0x07,
    0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
    0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
    0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08,
    0x08, 0x08, 0x08, 0x08,
)
_EXPLODE_DIST_CODE = (
    0x03, 0x0D, 0x05, 0x19, 0x09, 0x11, 0x01, 0x3E, 0x1E, 0x2E, 0x0E, 0x36,
    0x16, 0x26, 0x06, 0x3A, 0x1A, 0x2A, 0x0A, 0x32, 0x12, 0x22, 0x42, 0x02,
    0x7C, 0x3C, 0x5C, 0x1C, 0x6C, 0x2C, 0x4C, 0x0C, 0x74, 0x34, 0x54, 0x14,
    0x64, 0x24, 0x44, 0x04, 0x78, 0x38, 0x58, 0x18, 0x68, 0x28, 0x48, 0x08,
    0xF0, 0x70, 0xB0, 0x30, 0xD0, 0x50, 0x90, 0x10, 0xE0, 0x60, 0xA0, 0x20,
    0xC0, 0x40, 0x80, 0x00,
)
_EXPLODE_EX_LEN_BITS = (
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
)
_EXPLODE_LEN_BASE = (
    0x0000, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0007,
    0x0008, 0x000A, 0x000E, 0x0016, 0x0026, 0x0046, 0x0086, 0x0106,
)
_EXPLODE_LEN_BITS = (
    0x03, 0x02, 0x03, 0x03, 0x04, 0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x06, 0x06, 0x06, 0x07, 0x07,
)
_EXPLODE_LEN_CODE = (
    0x05, 0x03, 0x01, 0x06, 0x0A, 0x02, 0x0C, 0x14, 0x04, 0x18, 0x08, 0x30, 0x10, 0x20, 0x40, 0x00,
)
_EXPLODE_CH_BITS = (
    0x0B, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x08, 0x07, 0x0C, 0x0C, 0x07, 0x0C, 0x0C,
    0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0D, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C,
    0x04, 0x0A, 0x08, 0x0C, 0x0A, 0x0C, 0x0A, 0x08, 0x07, 0x07, 0x08, 0x09, 0x07, 0x06, 0x07, 0x08,
    0x07, 0x06, 0x07, 0x07, 0x07, 0x07, 0x08, 0x07, 0x07, 0x08, 0x08, 0x0C, 0x0B, 0x07, 0x09, 0x0B,
    0x0C, 0x06, 0x07, 0x06, 0x06, 0x05, 0x07, 0x08, 0x08, 0x06, 0x0B, 0x09, 0x06, 0x07, 0x06, 0x06,
    0x07, 0x0B, 0x06, 0x06, 0x06, 0x07, 0x09, 0x08, 0x09, 0x09, 0x0B, 0x08, 0x0B, 0x09, 0x0C, 0x08,
    0x0C, 0x05, 0x06, 0x06, 0x06, 0x05, 0x06, 0x06, 0x06, 0x05, 0x0B, 0x07, 0x05, 0x06, 0x05, 0x05,
    0x06, 0x0A, 0x05, 0x05, 0x05, 0x05, 0x08, 0x07, 0x08, 0x08, 0x0A, 0x0B, 0x0B, 0x0C, 0x0C, 0x0C,
    0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D,
    0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D,
    0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D,
    0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C,
    0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C,
    0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C,
    0x0D, 0x0C, 0x0D, 0x0D, 0x0D, 0x0C, 0x0D, 0x0D, 0x0D, 0x0C, 0x0D, 0x0D, 0x0D, 0x0D, 0x0C, 0x0D,
    0x0D, 0x0D, 0x0C, 0x0C, 0x0C, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D,
)
_EXPLODE_CH_CODE = (
    0x0490, 0x0FE0, 0x07E0, 0x0BE0, 0x03E0, 0x0DE0, 0x05E0, 0x09E0,
    0x01E0, 0x00B8, 0x0062, 0x0EE0, 0x06E0, 0x0022, 0x0AE0, 0x02E0,
    0x0CE0, 0x04E0, 0x08E0, 0x00E0, 0x0F60, 0x0760, 0x0B60, 0x0360,
    0x0D60, 0x0560, 0x1240, 0x0960, 0x0160, 0x0E60, 0x0660, 0x0A60,
    0x000F, 0x0250, 0x0038, 0x0260, 0x0050, 0x0C60, 0x0390, 0x00D8,
    0x0042, 0x0002, 0x0058, 0x01B0, 0x007C, 0x0029, 0x003C, 0x0098,
    0x005C, 0x0009, 0x001C, 0x006C, 0x002C, 0x004C, 0x0018, 0x000C,
    0x0074, 0x00E8, 0x0068, 0x0460, 0x0090, 0x0034, 0x00B0, 0x0710,
    0x0860, 0x0031, 0x0054, 0x0011, 0x0021, 0x0017, 0x0014, 0x00A8,
    0x0028, 0x0001, 0x0310, 0x0130, 0x003E, 0x0064, 0x001E, 0x002E,
    0x0024, 0x0510, 0x000E, 0x0036, 0x0016, 0x0044, 0x0030, 0x00C8,
    0x01D0, 0x00D0, 0x0110, 0x0048, 0x0610, 0x0150, 0x0060, 0x0088,
    0x0FA0, 0x0007, 0x0026, 0x0006, 0x003A, 0x001B, 0x001A, 0x002A,
    0x000A, 0x000B, 0x0210, 0x0004, 0x0013, 0x0032, 0x0003, 0x001D,
    0x0012, 0x0190, 0x000D, 0x0015, 0x0005, 0x0019, 0x0008, 0x0078,
    0x00F0, 0x0070, 0x0290, 0x0410, 0x0010, 0x07A0, 0x0BA0, 0x03A0,
    0x0240, 0x1C40, 0x0C40, 0x1440, 0x0440, 0x1840, 0x0840, 0x1040,
    0x0040, 0x1F80, 0x0F80, 0x1780, 0x0780, 0x1B80, 0x0B80, 0x1380,
    0x0380, 0x1D80, 0x0D80, 0x1580, 0x0580, 0x1980, 0x0980, 0x1180,
    0x0180, 0x1E80, 0x0E80, 0x1680, 0x0680, 0x1A80, 0x0A80, 0x1280,
    0x0280, 0x1C80, 0x0C80, 0x1480, 0x0480, 0x1880, 0x0880, 0x1080,
    0x0080, 0x1F00, 0x0F00, 0x1700, 0x0700, 0x1B00, 0x0B00, 0x1300,
    0x0DA0, 0x05A0, 0x09A0, 0x01A0, 0x0EA0, 0x06A0, 0x0AA0, 0x02A0,
    0x0CA0, 0x04A0, 0x08A0, 0x00A0, 0x0F20, 0x0720, 0x0B20, 0x0320,
    0x0D20, 0x0520, 0x0920, 0x0120, 0x0E20, 0x0620, 0x0A20, 0x0220,
    0x0C20, 0x0420, 0x0820, 0x0020, 0x0FC0, 0x07C0, 0x0BC0, 0x03C0,
    0x0DC0, 0x05C0, 0x09C0, 0x01C0, 0x0EC0, 0x06C0, 0x0AC0, 0x02C0,
    0x0CC0, 0x04C0, 0x08C0, 0x00C0, 0x0F40, 0x0740, 0x0B40, 0x0340,
    0x0300, 0x0D40, 0x1D00, 0x0D00, 0x1500, 0x0540, 0x0500, 0x1900,
    0x0900, 0x0940, 0x1100, 0x0100, 0x1E00, 0x0E00, 0x0140, 0x1600,
    0x0600, 0x1A00, 0x0E40, 0x0640, 0x0A40, 0x0A00, 0x1200, 0x0200,
    0x1C00, 0x0C00, 0x1400, 0x0400, 0x1800, 0x0800, 0x1000, 0x0000,
)


def _gen_decode_tab(start_indexes, length_bits) -> list[int]:
    """Map a raw LSB-aligned bit pattern (8 bits) to a code index."""
    tab = [0] * 0x100
    for i, (start, nbits) in enumerate(zip(start_indexes, length_bits)):
        step = 1 << nbits
        for index in range(start, 0x100, step):
            tab[index] = i
    return tab


_LEN_DECODE_TAB = _gen_decode_tab(_EXPLODE_LEN_CODE, _EXPLODE_LEN_BITS)
_DIST_DECODE_TAB = _gen_decode_tab(_EXPLODE_DIST_CODE, _EXPLODE_DIST_BITS)


def _gen_ascii_tab() -> dict:
    tab = {}
    for lit in range(0x100):
        nbits = _EXPLODE_CH_BITS[lit]
        code = _EXPLODE_CH_CODE[lit] & ((1 << nbits) - 1)
        tab[(nbits, code)] = lit
    return tab


_ASCII_DECODE_TAB = _gen_ascii_tab()


class _BitReader:
    """LSB-first bit reader (the PKWARE DCL bit order).

    peek() returns the next n bits without consuming them; beyond the
    end of input it zero-pads (matching explode.c's 16-bit bit_buff,
    whose high bits read as zero once input is exhausted).
    """

    __slots__ = ("data", "pos", "buf", "cnt")

    def __init__(self, data: bytes, bit_offset: int = 0):
        self.data = data
        self.pos = bit_offset >> 3
        self.buf = 0
        self.cnt = 0

    def _fill(self, n: int) -> None:
        while self.cnt < n:
            if self.pos >= len(self.data):
                return  # zero-pad past EOF
            self.buf |= self.data[self.pos] << self.cnt
            self.pos += 1
            self.cnt += 8

    def peek(self, n: int) -> int:
        self._fill(n)
        return self.buf & ((1 << n) - 1)

    def take(self, n: int) -> int:
        self._fill(n)
        if self.cnt < n:
            raise EOFError("explode: unexpected end of input")
        value = self.buf & ((1 << n) - 1)
        self.buf >>= n
        self.cnt -= n
        return value


def explode(data: bytes, expected_size: int | None = None) -> bytes:
    """Decompress a PKWARE DCL implode stream. Returns the literal bytes.

    expected_size: the PKWARE explode() contract is output-size bounded;
    Blizzard encoders sometimes omit the end-of-stream code and rely on the
    zero-filled bit buffer decoding as literal 0x00 until the expected size
    is reached (seen in BNUpdate payloads). When given, an exhausted stream
    zero-fills the output instead of returning short.

    Layout notes (per the public pkware pklib algorithm):
      header: ctype byte (0=binary, 1=ascii), dsize_bits byte (4..6)
      literal: <flag=0> <8-bit literal>            (binary mode)
      match:   <flag=1> <LenBits[code] pattern bits selecting the length
               code via an 8-bit lookup> <ExLenBits extra> <DistBits[pos]
               pattern bits> <2|dsize_bits low distance bits>
      end:     length code 15 with extra 0xFF (symbol 0x305)
    """
    if len(data) < 4:
        raise MpqError("explode: stream too short")
    ctype = data[0]            # 0 = CMP_BINARY, 1 = CMP_ASCII
    dsize_bits = data[1]       # dictionary size: 4=0x400, 5=0x800, 6=0x1000
    if ctype not in (0, 1):
        raise MpqError(f"explode: invalid compression type {ctype}")
    if not 4 <= dsize_bits <= 6:
        raise MpqError(f"explode: invalid dictionary size bits {dsize_bits}")
    bits = _BitReader(data, 16)  # bit stream starts after the 2 header bytes
    out = bytearray()

    # NOTE: like explode.c, an unexpected EOF ends the stream (CMP_ABORT):
    # the data decoded so far is kept and the *caller* validates the length
    # against the expected sector/file size.
    try:
        while True:
            if bits.peek(1):
                bits.take(1)             # consume the match flag
                # match: the 8-bit values below are table lookups on a PEEK;
                # only LenBits/DistBits pattern bits are consumed
                length_code = _LEN_DECODE_TAB[bits.peek(8)]
                bits.take(_EXPLODE_LEN_BITS[length_code])
                length = _EXPLODE_LEN_BASE[length_code]
                extra_bits = _EXPLODE_EX_LEN_BITS[length_code]
                if extra_bits:
                    extra = bits.peek(extra_bits)
                    bits.take(extra_bits)
                    length += extra
                symbol = length + 0x100
                if symbol == 0x305:      # end-of-stream marker
                    break
                rep_length = symbol - 0xFE
                # distance: <DistBits[pos] pattern bits> + 2|dsize_bits low bits
                dist_pos = _DIST_DECODE_TAB[bits.peek(8)]
                bits.take(_EXPLODE_DIST_BITS[dist_pos])
                low_bits = 2 if rep_length == 2 else dsize_bits
                distance = ((dist_pos << low_bits) | bits.take(low_bits)) + 1
                start = len(out) - distance
                # explode.c decodes from a zeroed 0x2000 work buffer, so a
                # match reaching past the start of this stream reads zeros
                # (Blizzard encoders do emit such matches occasionally).
                for i in range(rep_length):
                    src = start + i
                    out.append(out[src] if src >= 0 else 0)
            else:
                bits.take(1)
                if ctype == 0:           # CMP_BINARY: raw 8-bit literal
                    out.append(bits.take(8))
                else:                    # CMP_ASCII: static prefix code
                    acc = 0
                    lit = None
                    for nbits in range(1, 14):
                        acc |= bits.take(1) << (nbits - 1)
                        lit = _ASCII_DECODE_TAB.get((nbits, acc))
                        if lit is not None:
                            break
                    if lit is None:
                        raise MpqError("explode: bad ascii literal code")
                    out.append(lit)
    except EOFError:
        if expected_size is not None and len(out) < expected_size:
            # exhausted bit buffer decodes as zero bits: literal 0x00 forever
            out += b"\x00" * (expected_size - len(out))
    return bytes(out)


# ---------------------------------------------------------------------------
# Masked (multi-method) decompression
# ---------------------------------------------------------------------------

MASK_HUFFMAN = 0x01
MASK_ZLIB = 0x02
MASK_PKWARE = 0x08
MASK_BZIP2 = 0x10
MASK_SPARSE = 0x20
MASK_ADPCM_MONO = 0x40
MASK_ADPCM_STEREO = 0x80


def decompress_masked(data: bytes, expected_size: int) -> bytes:
    """Decompress a COMPRESS-flag payload: [mask byte][body].

    Mask bits (StormLib convention): 0x02 zlib, 0x08 PKWARE DCL,
    0x10 bzip2; 0x01 huffman / 0x20 sparse / 0x40|0x80 adpcm are not
    implemented. mask==0 means stored.
    """
    if not data:
        raise MpqError("empty compressed sector")
    mask = data[0]
    body = data[1:]
    if mask == 0:
        if len(body) != expected_size:
            raise MpqError(
                f"stored sector size mismatch: got {len(body)}, want {expected_size}")
        return body
    supported = {MASK_ZLIB, MASK_PKWARE, MASK_BZIP2}
    unsupported = mask & ~sum(supported)
    if unsupported:
        raise NotImplementedError(
            f"MPQ compression mask 0x{mask:02X} uses unsupported method(s) "
            f"0x{unsupported:02X} (huffman/sparse/adpcm/lzma are rare; "
            "not implemented)")
    bits = [b for b in supported if mask & b]
    if len(bits) > 1:
        raise NotImplementedError(
            f"MPQ compression mask 0x{mask:02X} combines multiple supported "
            "methods; chained order not implemented")
    (method,) = bits
    if method == MASK_ZLIB:
        # StormLib/games store a standard zlib-wrapped stream (0x78 0x9C...);
        # fall back to raw deflate for writers that strip the wrapper.
        if len(body) >= 2 and (body[0] & 0x0F) == 8 and \
                (((body[0] << 8) | body[1]) % 31) == 0:
            d = zlib.decompressobj(zlib.MAX_WBITS)
        else:
            d = zlib.decompressobj(-zlib.MAX_WBITS)
        out = d.decompress(body) + d.flush()
    elif method == MASK_BZIP2:
        d = bz2.BZ2Decompressor()
        out = d.decompress(body)
    else:  # MASK_PKWARE
        out = explode(body, expected_size)
    if len(out) < expected_size:
        raise MpqError(
            f"decompressed size mismatch: got {len(out)}, want {expected_size} "
            f"(mask 0x{mask:02X})")
    return out[:expected_size]


# ---------------------------------------------------------------------------
# MPQ "huffman" (mask 0x01) + "ADPCM" (masks 0x40/0x80) chained decompression.
#
# Lifted additively from tools/wav_roundtrip.py (wave 44 bench #20, lane
# glm2-mpq-chain-lift), where the chain was verified PER SECTOR against
# the compiled public StormLib reference (huff.cpp / adpcm.cpp):
# 4,858/4,858 huffman and 4,858/4,858 ADPCM sectors byte-identical over
# the 1.14d WAV stratum. Every .wav in the game MPQs is stored with mask
# 0x41 (huffman + ADPCM mono) or 0x81 (stereo).
#
# Clean-room from the public MPQ/StormLib format descriptions (FGK adaptive
# huffman with the nine fixed initial-weight tables; ADPCM per StormLib
# adpcm.cpp semantics: header byte 0x00 + bitshift byte, per-channel s16
# initial samples, then per-byte codes 0x80 = step-down/repeat, 0x81 =
# step-up, else a signed 6-bit magnitude sample). The 515-item tree pool
# and all clamps mirror the reference exactly; the QuickLinks array is a
# pure speed optimization and is omitted (identical decode, slower).
#
# decompress_masked() above is intentionally UNCHANGED (existing corpus
# byte-identical, incl. its NotImplementedError contract); block decoding
# routes through decompress_masked_chained() below, which delegates the
# single plain masks to it.
# ---------------------------------------------------------------------------

# ADPCM step table (shared with the WAV-side IMA decoder in
# tools/wav_roundtrip.py; index clamped to 0..88).
IMA_STEP = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37,
    41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
    190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
    724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289,
    16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
]


def _huff_dist(rows) -> tuple:
    """rows: list of (start_offset, values) patches over a zero table."""
    t = [0] * 256
    for start, vals in rows:
        t[start:start + len(vals)] = list(vals)
    return tuple(t)


# Initial weight tables, indexed by the data type byte that opens every
# huffman stream (DataType & 0x0F); 256 entries each, most are zeros.
_HUFF_SPARSE = _huff_dist([(0x00, (0x0A,)), (0xFF, (0x02,))])
_HUFF_ADPCM4 = _huff_dist([(0x00, (
    0xFF, 0xFB, 0x98, 0x9A, 0x84, 0x85, 0x63, 0x64,
    0x3E, 0x3E, 0x22, 0x22, 0x13, 0x13, 0x18, 0x17))])
_HUFF_ADPCM6 = _huff_dist([(0x00, (
    0xFF, 0xF1, 0x9D, 0x9E, 0x9A, 0x9B, 0x9A, 0x97,
    0x93, 0x93, 0x8C, 0x8E, 0x86, 0x88, 0x80, 0x82,
    0x7C, 0x7C, 0x72, 0x73, 0x69, 0x6B, 0x5F, 0x60,
    0x55, 0x56, 0x4A, 0x4B, 0x40, 0x41, 0x37, 0x37,
    0x2F, 0x2F, 0x27, 0x27, 0x21, 0x21, 0x1B, 0x1C,
    0x17, 0x17, 0x13, 0x13, 0x10, 0x10, 0x0D, 0x0D,
    0x0B, 0x0B, 0x09, 0x09, 0x08, 0x08, 0x07, 0x07,
    0x06, 0x05, 0x05, 0x04, 0x04, 0x04, 0x19, 0x18))])
_HUFF_STEREO3 = _huff_dist([
    (0x00, (0xC3, 0xCB, 0xF5, 0x41, 0xFF, 0x7B, 0xF7, 0x21)),
    (0x40, (0xBF, 0xCC, 0xF2, 0x40, 0xFD, 0x7C, 0xF7, 0x22)),
    (0x80, (0x7A, 0x46))])
_HUFF_STEREO4 = _huff_dist([
    (0x00, (0xC3, 0xD9, 0xEF, 0x3D, 0xF9, 0x7C, 0xE9, 0x1E,
            0xFD, 0xAB, 0xF1, 0x2C, 0xFC, 0x5B, 0xFE, 0x17)),
    (0x40, (0xBD, 0xD9, 0xEC, 0x3D, 0xF5, 0x7D, 0xE8, 0x1D,
            0xFB, 0xAE, 0xF0, 0x2C, 0xFB, 0x5C, 0xFF, 0x18)),
    (0x80, (0x70, 0x6C))])
_HUFF_STEREO5 = _huff_dist([
    (0x00, (0xBA, 0xC5, 0xDA, 0x33, 0xE3, 0x6D, 0xD8, 0x18,
            0xE5, 0x94, 0xDA, 0x23, 0xDF, 0x4A, 0xD1, 0x10,
            0xEE, 0xAF, 0xE4, 0x2C, 0xEA, 0x5A, 0xDE, 0x15,
            0xF4, 0x87, 0xE9, 0x21, 0xF6, 0x43, 0xFC, 0x12)),
    (0x40, (0xB0, 0xC7, 0xD8, 0x33, 0xE3, 0x6B, 0xD6, 0x18,
            0xE7, 0x95, 0xD8, 0x23, 0xDB, 0x49, 0xD0, 0x11,
            0xE9, 0xB2, 0xE2, 0x2B, 0xE8, 0x5C, 0xDD, 0x15,
            0xF1, 0x87, 0xE7, 0x20, 0xF7, 0x44, 0xFF, 0x13)),
    (0x80, (0x5F, 0x9E))])
_HUFF_TEXT = _huff_dist([
    (0x00, (0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x03, 0x27, 0x00, 0x00, 0x23, 0x00, 0x00)),
    (0x20, (0xFF, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x02, 0x02, 0x01, 0x01, 0x06, 0x0E, 0x10, 0x04)),
    (0x30, (0x06, 0x08, 0x05, 0x04, 0x04, 0x03, 0x03, 0x02,
            0x02, 0x03, 0x03, 0x01, 0x01, 0x02, 0x01, 0x01)),
    (0x40, (0x01, 0x04, 0x02, 0x04, 0x02, 0x02, 0x02, 0x01,
            0x01, 0x04, 0x01, 0x01, 0x02, 0x03, 0x03, 0x02)),
    (0x50, (0x03, 0x01, 0x03, 0x06, 0x04, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x01, 0x01)),
    (0x60, (0x01, 0x29, 0x07, 0x16, 0x12, 0x40, 0x0A, 0x0A,
            0x11, 0x25, 0x01, 0x03, 0x17, 0x10, 0x26, 0x2A)),
    (0x70, (0x10, 0x01, 0x23, 0x23, 0x2F, 0x10, 0x06, 0x07,
            0x02, 0x09, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00))])
_HUFF_GENERAL = _huff_dist([
    (0x00, (0xFF, 0x0B, 0x07, 0x05, 0x0B, 0x02, 0x02, 0x02,
            0x06, 0x02, 0x02, 0x01, 0x04, 0x02, 0x01, 0x03)),
    (0x10, (0x09, 0x01, 0x01, 0x01, 0x03, 0x04, 0x01, 0x01,
            0x02, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0x20, (0x05, 0x01, 0x01, 0x01, 0x0D, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0x30, (0x02, 0x01, 0x01, 0x03, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01, 0x01)),
    (0x40, (0x0A, 0x04, 0x02, 0x01, 0x06, 0x03, 0x02, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x03, 0x01, 0x01, 0x01)),
    (0x50, (0x05, 0x02, 0x03, 0x04, 0x03, 0x03, 0x03, 0x02,
            0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x03, 0x03)),
    (0x60, (0x01, 0x03, 0x01, 0x01, 0x02, 0x05, 0x01, 0x01,
            0x04, 0x03, 0x05, 0x01, 0x03, 0x01, 0x03, 0x03)),
    (0x70, (0x02, 0x01, 0x04, 0x03, 0x0A, 0x06, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0x80, (0x02, 0x02, 0x01, 0x0A, 0x02, 0x05, 0x01, 0x01,
            0x02, 0x07, 0x02, 0x17, 0x01, 0x05, 0x01, 0x01)),
    (0x90, (0x0E,) + (0x01,) * 15),
    (0xA0, (0x01,) * 16),
    (0xB0, (0x01,) * 16),
    (0xC0, (0x06, 0x02, 0x01, 0x04, 0x05, 0x01, 0x01, 0x02,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0xD0, (0x01,) * 16),
    (0xE0, (0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x07, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01, 0x01)),
    (0xF0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x11))])
_HUFF_BINARY = _huff_dist([
    (0x00, (0x54, 0x16, 0x16, 0x0D, 0x0C, 0x08, 0x06, 0x05,
            0x06, 0x05, 0x06, 0x03, 0x04, 0x04, 0x03, 0x05)),
    (0x10, (0x0E, 0x0B, 0x14, 0x13, 0x13, 0x09, 0x0B, 0x06,
            0x05, 0x04, 0x03, 0x02, 0x03, 0x02, 0x02, 0x02)),
    (0x20, (0x0D, 0x07, 0x09, 0x06, 0x06, 0x04, 0x03, 0x02,
            0x04, 0x03, 0x03, 0x03, 0x03, 0x03, 0x02, 0x02)),
    (0x30, (0x09, 0x06, 0x04, 0x04, 0x04, 0x04, 0x03, 0x02,
            0x03, 0x02, 0x02, 0x02, 0x02, 0x03, 0x02, 0x04)),
    (0x40, (0x08, 0x03, 0x04, 0x07, 0x09, 0x05, 0x03, 0x03,
            0x03, 0x03, 0x02, 0x02, 0x02, 0x03, 0x02, 0x02)),
    (0x50, (0x03, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
            0x02, 0x01, 0x01, 0x01, 0x02, 0x01, 0x02, 0x02)),
    (0x60, (0x06, 0x0A, 0x08, 0x08, 0x06, 0x07, 0x04, 0x03,
            0x04, 0x04, 0x02, 0x02, 0x04, 0x02, 0x03, 0x03)),
    (0x70, (0x04, 0x03, 0x07, 0x07, 0x09, 0x06, 0x04, 0x03,
            0x03, 0x02, 0x01, 0x02, 0x02, 0x02, 0x02, 0x02)),
    (0x80, (0x0A, 0x02, 0x02, 0x03, 0x02, 0x02, 0x01, 0x01,
            0x02, 0x02, 0x02, 0x06, 0x03, 0x05, 0x02, 0x03)),
    (0x90, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x02, 0x03, 0x01, 0x01, 0x01)),
    (0xA0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02,
            0x04, 0x04, 0x04, 0x07, 0x09, 0x08, 0x0C, 0x02)),
    (0xB0, (0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x03)),
    (0xC0, (0x04, 0x01, 0x02, 0x04, 0x05, 0x01, 0x01, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x01, 0x01)),
    (0xD0, (0x04, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x01,
            0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0xE0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
            0x03, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01)),
    (0xF0, (0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02,
            0x02, 0x01, 0x01, 0x02, 0x02, 0x02, 0x06, 0x4B))])

HUFF_DATA_DISTRIBUTIONS = (
    _HUFF_SPARSE, _HUFF_BINARY, _HUFF_TEXT, _HUFF_GENERAL, _HUFF_ADPCM4,
    _HUFF_ADPCM6, _HUFF_STEREO3, _HUFF_STEREO4, _HUFF_STEREO5)

HUFF_ITEM_COUNT = 515
HUFF_ERR = 0x1FF


class HuffmanDecoder:
    """FGK adaptive huffman decoder (MPQ mask 0x01), clean-room port.

    Item 0 is the list-head sentinel: nxt points toward the front
    (highest weight / root), prv toward the tail (lowest weight).
    """

    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0
        self.bitbuf = 0
        self.bitcnt = 0
        n = HUFF_ITEM_COUNT + 1
        self.value = [0] * n
        self.weight = [0] * n
        self.parent = [-1] * n
        self.child_lo = [-1] * n
        self.nxt = [0] * n
        self.prv = [0] * n
        self.items_by_byte = [-1] * 0x102
        self.used = 0

    # -- bit stream (reference semantics exactly) --

    def get1bit(self):
        if self.bitcnt == 0:
            if self.pos >= len(self.data):
                return None
            self.bitbuf = self.data[self.pos]
            self.pos += 1
            self.bitcnt = 8
        bit = self.bitbuf & 1
        self.bitbuf >>= 1
        self.bitcnt -= 1
        return bit

    def get8bits(self):
        if self.bitcnt < 8:
            if self.pos >= len(self.data):
                return None
            self.bitbuf |= self.data[self.pos] << self.bitcnt
            self.pos += 1
            self.bitcnt += 8
        v = self.bitbuf & 0xFF
        self.bitbuf >>= 8
        self.bitcnt -= 8
        return v

    # -- weight-sorted list ops --

    def _link(self, a: int, b: int) -> None:
        self.nxt[b] = self.nxt[a]
        self.prv[b] = self.prv[self.nxt[a]]
        self.prv[self.nxt[a]] = b
        self.nxt[a] = b

    def _remove(self, x: int) -> None:
        if self.nxt[x] != 0:
            self.prv[self.nxt[x]] = self.prv[x]
            self.nxt[self.prv[x]] = self.nxt[x]
            self.nxt[x] = 0
            self.prv[x] = 0

    def _create(self, value: int, weight: int, tail: bool):
        if self.used >= HUFF_ITEM_COUNT:
            return None
        self.used += 1
        i = self.used
        self.value[i] = value
        self.weight[i] = weight
        self.parent[i] = -1
        self.child_lo[i] = -1
        if tail:
            self._link(self.prv[0], i)
        else:
            self._link(0, i)
        return i

    def _find_ge(self, start: int, weight: int) -> int:
        i = start
        while i != 0:
            if self.weight[i] >= weight:
                return i
            i = self.prv[i]
        return 0

    def _fixup(self, x: int, maxw: int) -> int:
        if self.weight[x] < maxw:
            hi = self._find_ge(self.prv[0], self.weight[x])
            self._remove(x)
            self._link(hi, x)
        else:
            maxw = self.weight[x]
        return maxw

    def build_tree(self, datatype: int) -> bool:
        dt = datatype & 0x0F
        if dt >= len(HUFF_DATA_DISTRIBUTIONS):
            return False
        table = HUFF_DATA_DISTRIBUTIONS[dt]
        self.nxt[0] = self.prv[0] = 0
        self.items_by_byte = [-1] * 0x102
        self.used = 0
        maxw = 0
        for i in range(0x100):
            w = table[i]
            if w != 0:
                item = self._create(i, w, tail=False)
                self.items_by_byte[i] = item
                maxw = self._fixup(item, maxw)
        self.items_by_byte[0x100] = self._create(0x100, 1, tail=True)
        self.items_by_byte[0x101] = self._create(0x101, 1, tail=True)
        lo = self.prv[0]
        while lo != 0:
            hi = self.prv[lo]
            if hi == 0:
                break
            p = self._create(0, self.weight[hi] + self.weight[lo], tail=False)
            if p is None:
                return False
            self.parent[lo] = p
            self.parent[hi] = p
            self.child_lo[p] = lo
            maxw = self._fixup(p, maxw)
            lo = self.prv[hi]
        return True

    def _inc_weights(self, p: int) -> None:
        while p != -1:
            self.weight[p] += 1
            higher = self._find_ge(self.prv[p], self.weight[p])
            child_hi = self.nxt[higher]
            if child_hi != p:
                self._remove(child_hi)
                self._link(p, child_hi)
                self._remove(p)
                self._link(higher, p)
                clo = self.child_lo[self.parent[child_hi]]
                par = self.parent[p]
                if self.child_lo[par] == p:
                    self.child_lo[par] = child_hi
                if clo == child_hi:
                    self.child_lo[self.parent[child_hi]] = p
                par = self.parent[p]
                self.parent[p] = self.parent[child_hi]
                self.parent[child_hi] = par
            p = self.parent[p]

    def _insert_branch(self, v1: int, v2: int) -> bool:
        last = self.prv[0]
        hi = self._create(self.value[last], self.weight[last], tail=True)
        if hi is None:
            return False
        self.parent[hi] = last
        self.items_by_byte[v1] = hi
        lo = self._create(v2, 0, tail=True)
        if lo is None:
            return False
        self.parent[lo] = last
        self.child_lo[last] = lo
        self.items_by_byte[v2] = lo
        self._inc_weights(lo)
        return True

    def _decode_one(self) -> int:
        if self.nxt[0] == 0:
            return HUFF_ERR
        p = self.nxt[0]
        while self.child_lo[p] != -1:
            bit = self.get1bit()
            if bit is None:
                return HUFF_ERR
            p = self.prv[self.child_lo[p]] if bit else self.child_lo[p]
        return self.value[p]

    def decompress(self, out_len: int):
        """Returns bytes (<= out_len) or None on a corrupt stream."""
        if out_len == 0:
            return b""
        datatype = self.get8bits()
        if datatype is None:
            return None
        sparse = datatype == 0x00     # full-byte compare (reference:
        if not self.build_tree(datatype):  # bIsSparseData = DataType == 0)
            return None
        out = bytearray()
        while True:
            sym = self._decode_one()
            if sym == 0x100:
                break
            if sym == HUFF_ERR:
                return None
            if sym == 0x101:                       # NYT escape
                lit = self.get8bits()
                if lit is None:
                    return None
                if not self._insert_branch(
                        self.value[self.prv[0]], lit):
                    return None
                sym = lit                          # C reuses DecompressedValue
                if not sparse:
                    self._inc_weights(self.items_by_byte[sym])
            if len(out) >= out_len:
                break
            out.append(sym & 0xFF)
            if sparse:
                self._inc_weights(self.items_by_byte[sym])
        return bytes(out)


# MPQ ADPCM (masks 0x40 mono / 0x80 stereo) — reference adpcm.cpp semantics.
ADPCM_NEXT_STEP = (
    -1, 0, -1, 4, -1, 2, -1, 6, -1, 1, -1, 5, -1, 3, -1, 7,
    -1, 1, -1, 5, -1, 3, -1, 7, -1, 2, -1, 4, -1, 6, -1, 8)
ADPCM_INITIAL_STEP_INDEX = 0x2C


def adpcm_decompress(data: bytes, channels: int, out_len: int) -> bytes:
    """StormLib-semantics ADPCM decode (see the section comment above)."""
    out = bytearray()
    if len(data) < 2:
        return b""
    bitshift = data[1]
    pos = 2
    pred = [0] * channels
    step = [ADPCM_INITIAL_STEP_INDEX] * channels
    for c in range(channels):
        if pos + 2 > len(data):
            return bytes(out)
        s = data[pos] | (data[pos + 1] << 8)
        pos += 2
        if s >= 0x8000:
            s -= 0x10000
        pred[c] = s
        if len(out) + 2 > out_len:
            return bytes(out)
        out += s.to_bytes(2, "little", signed=True)
    ch = channels - 1
    while pos < len(data):
        enc = data[pos]
        pos += 1
        ch = (ch + 1) % channels
        if enc == 0x80:                    # step down; repeat predictor
            if step[ch] != 0:
                step[ch] -= 1
            s = pred[ch]
        elif enc == 0x81:                  # step up; channel unchanged
            step[ch] += 8
            if step[ch] > 0x58:
                step[ch] = 0x58
            ch = (ch + 1) % channels
            continue
        else:
            stepsize = IMA_STEP[step[ch]]
            diff = stepsize >> bitshift
            if enc & 0x01:
                diff += stepsize >> 0
            if enc & 0x02:
                diff += stepsize >> 1
            if enc & 0x04:
                diff += stepsize >> 2
            if enc & 0x08:
                diff += stepsize >> 3
            if enc & 0x10:
                diff += stepsize >> 4
            if enc & 0x20:
                diff += stepsize >> 5
            if enc & 0x40:
                s = pred[ch] - diff
                if s <= -32768:
                    s = -32768
            else:
                s = pred[ch] + diff
                if s >= 32767:
                    s = 32767
            pred[ch] = s
            ni = step[ch] + ADPCM_NEXT_STEP[enc & 0x1F]
            step[ch] = 0 if ni < 0 else (88 if ni > 88 else ni)
        if len(out) + 2 > out_len:
            break
        out += s.to_bytes(2, "little", signed=True)
    return bytes(out)


# Every mask bit decompress_masked_chained() understands. 0x20 (sparse)
# and the lzma bit stay unsupported — NotImplementedError, as before the
# chain lift (see the sparse table's use as a pure huffman datatype).
_CHAIN_KNOWN_MASKS = 0x01 | 0x02 | 0x08 | 0x10 | 0x40 | 0x80


def decompress_masked_chained(data: bytes, expected_size: int) -> bytes:
    """Masked decompression including huffman/ADPCM CHAINS.

    StormLib applies mask bits in a fixed order — huffman -> zlib ->
    pkware -> bzip2 -> adpcm — and Blizzard WAV sectors use it (masks
    0x41/0x81). Mask 0x00 (stored) and the single plain masks
    (0x02/0x08/0x10) delegate to decompress_masked(), so behavior for
    the previously-supported corpus is byte-identical by construction;
    each stage is capped at expected_size.
    """
    if not data:
        raise MpqError("empty compressed sector")
    mask = data[0]
    if mask == 0 or mask in (0x02, 0x08, 0x10):
        return decompress_masked(data, expected_size)
    unknown = mask & ~_CHAIN_KNOWN_MASKS
    if unknown:
        raise NotImplementedError(
            f"MPQ compression mask 0x{mask:02X} uses unsupported "
            f"method(s) 0x{unknown:02X} (sparse/lzma are rare; "
            "not implemented)")
    buf = data[1:]
    if mask & 0x01:
        out = HuffmanDecoder(buf).decompress(expected_size)
        if out is None:
            raise MpqError(
                f"huffman stream corrupt (mask 0x{mask:02X})")
        buf = out
    if mask & 0x02:
        d = zlib.decompressobj(zlib.MAX_WBITS)
        buf = d.decompress(buf, expected_size) + d.flush()
    if mask & 0x08:
        buf = explode(buf, expected_size)
    if mask & 0x10:
        d = bz2.BZ2Decompressor()
        buf = d.decompress(buf, expected_size)
    if mask & 0x40:
        buf = adpcm_decompress(buf, 1, expected_size)
    elif mask & 0x80:
        buf = adpcm_decompress(buf, 2, expected_size)
    if len(buf) < expected_size:
        raise MpqError(
            f"decompressed size mismatch: got {len(buf)}, want "
            f"{expected_size} (mask 0x{mask:02X})")
    return buf[:expected_size]


# ---------------------------------------------------------------------------
# Archive structures
# ---------------------------------------------------------------------------

class Block:
    __slots__ = ("index", "offset", "csize", "fsize", "flags")

    def __init__(self, index, offset, csize, fsize, flags):
        self.index = index
        self.offset = offset        # relative to archive header
        self.csize = csize          # stored (compressed) size
        self.fsize = fsize          # final (uncompressed) size
        self.flags = flags

    def __repr__(self):
        return (f"Block(#{self.index} off=0x{self.offset:X} csize={self.csize} "
                f"fsize={self.fsize} flags={flags_to_str(self.flags)})")


class HashEntry:
    __slots__ = ("name1", "name2", "locale", "platform", "block_index")

    def __init__(self, name1, name2, locale, platform, block_index):
        self.name1 = name1
        self.name2 = name2
        self.locale = locale
        self.platform = platform
        self.block_index = block_index  # 0xFFFFFFFF empty, 0xFFFFFFFE deleted


class MpqArchive:
    """Reader for MPQ v1/v2 archives (in memory or file-backed)."""

    def __init__(self, source, name: str = "<memory>"):
        if hasattr(source, "read"):
            self.data = source.read()
        else:
            self.data = source
        self.name = name
        self.header_offset = self._locate_header()
        self._parse_header()
        self._read_tables()
        self.names: dict[int, str] = {}
        self._load_listfile()

    # -- header -----------------------------------------------------------

    @staticmethod
    def find_header_offsets(data: bytes) -> list[int]:
        """All offsets of a *plausible* MPQ header in a buffer."""
        offsets = []
        pos = data.find(MPQ_MAGIC)
        while pos != -1:
            if MpqArchive._plausible_header(data, pos):
                offsets.append(pos)
            pos = data.find(MPQ_MAGIC, pos + 1)
        return offsets

    @staticmethod
    def _plausible_header(data: bytes, off: int) -> bool:
        if off + 0x21 > len(data):
            return False
        header_size = struct.unpack_from("<I", data, off + 0x04)[0]
        version = struct.unpack_from("<H", data, off + 0x0C)[0]
        hash_size = struct.unpack_from("<I", data, off + 0x18)[0]
        block_count = struct.unpack_from("<I", data, off + 0x1C)[0]
        if header_size not in (0x20, 0x2C, 0x44, 0xB0):
            return False
        if version > 3:
            return False
        if hash_size == 0 or hash_size > 0x10000000:
            return False
        if block_count > 0x10000000:
            return False
        return True

    def _locate_header(self) -> int:
        data = self.data
        # user data header (v3+) points at the real header
        if data[:4] == MPQ_USERDATA_MAGIC and len(data) >= 0x10:
            off = struct.unpack_from("<I", data, 0x08)[0]
            if data[off:off + 4] == MPQ_MAGIC:
                return off
        candidates = []
        if len(data) >= 0x204 and data[0x200:0x204] == MPQ_MAGIC:
            candidates.append(0x200)
        if data[:4] == MPQ_MAGIC:
            candidates.append(0)
        candidates.extend(self.find_header_offsets(data))
        for off in candidates:
            if self._plausible_header(data, off):
                return off
        raise MpqError(f"{self.name}: no MPQ header found")

    def _parse_header(self):
        d = self.data
        o = self.header_offset
        (self.header_size, self.archive_size, self.format_version,
         self.block_size_shift) = struct.unpack_from("<IHHI", d, o + 0x04)[0], \
            struct.unpack_from("<I", d, o + 0x08)[0], \
            struct.unpack_from("<H", d, o + 0x0C)[0], \
            struct.unpack_from("<H", d, o + 0x0E)[0]
        (self.hash_table_pos, self.block_table_pos, self.hash_table_size,
         self.block_table_size) = struct.unpack_from("<IIII", d, o + 0x10)
        self.hash_pos_hi = self.block_pos_hi = 0
        self.hi_block_table_pos = 0
        if self.format_version >= 1:  # v2+
            self.hash_pos_hi, self.block_pos_hi = struct.unpack_from("<HH", d, o + 0x20)
            self.hi_block_table_pos = struct.unpack_from("<Q", d, o + 0x24)[0]
            self.hash_size_hi = self.block_size_hi = 0
            if self.header_size >= 0x44:  # v3+
                self.hash_size_hi, self.block_size_hi = struct.unpack_from("<HH", d, o + 0x2C)
        else:
            self.hash_size_hi = self.block_size_hi = 0
        self.sector_size = 512 << self.block_size_shift
        self.hash_pos64 = (self.hash_pos_hi << 32) | self.hash_table_pos
        self.block_pos64 = (self.block_pos_hi << 32) | self.block_table_pos
        self.hash_entries_count = (self.hash_size_hi << 32) | self.hash_table_size
        self.block_entries_count = (self.block_size_hi << 32) | self.block_table_size

    # -- tables -----------------------------------------------------------

    def _read_tables(self):
        def table_words(pos64: int, count: int, key_name: str) -> list[int]:
            start = self.header_offset + pos64
            end = start + count * 4
            raw = bytes(self.data[start:end])
            if len(raw) != count * 4:
                raise MpqError(f"{self.name}: {key_name} out of range")
            return decrypt_words(raw, hash_string(key_name, HASH_FILE_KEY))

        words = table_words(self.hash_pos64, self.hash_entries_count * 4,
                            "(hash table)")
        self.hash_table = []
        for i in range(self.hash_entries_count):
            n1, n2, locplat, bidx = words[i * 4:i * 4 + 4]
            self.hash_table.append(HashEntry(
                n1, n2, locplat & 0xFFFF, locplat >> 16, bidx))

        words = table_words(self.block_pos64, self.block_entries_count * 4,
                            "(block table)")
        self.blocks = [Block(i, words[i * 4], words[i * 4 + 1],
                             words[i * 4 + 2], words[i * 4 + 3])
                       for i in range(self.block_entries_count)]

        sane = sum(1 for e in self.hash_table
                   if e.block_index == 0xFFFFFFFF or e.block_index == 0xFFFFFFFE
                   or e.block_index < len(self.blocks))
        if self.hash_entries_count and sane * 10 < self.hash_entries_count * 9:
            raise MpqError(
                f"{self.name}: hash table failed sanity check "
                f"({sane}/{self.hash_entries_count} plausible entries)")

    # -- name lookup ------------------------------------------------------

    def find_hash(self, name: str) -> HashEntry | None:
        if not self.hash_table:
            return None
        n1 = hash_string(name, HASH_NAME_A)
        n2 = hash_string(name, HASH_NAME_B)
        idx = hash_string(name, HASH_TABLE_OFFSET) & (len(self.hash_table) - 1)
        for _ in range(len(self.hash_table)):
            entry = self.hash_table[idx]
            if entry.block_index == 0xFFFFFFFF:  # empty -> stop
                return None
            if entry.name1 == n1 and entry.name2 == n2:
                return entry
            idx = (idx + 1) % len(self.hash_table)
        return None

    def _load_listfile(self):
        try:
            raw = self.read("(listfile)")
        except (MpqError, NotImplementedError):
            return
        # listfiles are ASCII; latin-1 round-trips any byte so find_hash
        # can re-encode lines that contain stray high bytes
        for line in raw.decode("latin-1").split("\r\n"):
            line = line.strip("\x00\n\r")
            if not line:
                continue
            entry = self.find_hash(line)
            if entry is not None and 0 <= entry.block_index < len(self.blocks):
                self.names.setdefault(entry.block_index, line)

    # -- data access ------------------------------------------------------

    def file_key(self, block: Block, name: str | None) -> int:
        base = name.rsplit("\\", 1)[-1] if name else ""
        key = hash_string(base, HASH_FILE_KEY)
        if block.flags & FLAG_KEY_ADJUSTED:
            key = ((key + block.offset) ^ block.fsize) & U32
        return key

    def read_block(self, block: Block, name: str | None = None) -> bytes:
        if block.flags & FLAG_PATCH_FILE:
            raise NotImplementedError(
                f"patch files (flags 0x{block.flags:08X}) not supported")
        if not (block.flags & FLAG_EXISTS) or (block.flags & FLAG_DELETE_MARKER):
            raise MpqError(f"block #{block.index} does not contain data")

        def at(rel: int) -> int:
            return self.header_offset + rel

        start = at(block.offset)
        raw = bytes(self.data[start:start + block.csize])
        if len(raw) != block.csize:
            raise MpqError(f"block #{block.index}: truncated data")
        if block.fsize == 0:
            return b""
        if block.csize == 0:
            raise MpqError(f"block #{block.index}: missing data")

        key = self.file_key(block, name)

        if block.flags & FLAG_SINGLE_UNIT:
            if (block.flags & FLAG_ENCRYPTED) and block.fsize > 3:
                raw = _decrypt_bytes(raw, key)
            return self._decode_unit(raw, block)

        # multi-sector file
        num_sectors = (block.fsize + self.sector_size - 1) // self.sector_size

        if not (block.flags & (FLAG_COMPRESS | FLAG_IMPLODE |
                               FLAG_SECTOR_CRC)):
            # stored (uncompressed) file: per MPQ format, no sector offset
            # table is present — every sector is exactly SectorSize bytes
            if block.csize < block.fsize:
                raise MpqError(f"block #{block.index}: truncated stored data")
            out = bytearray()
            for i in range(num_sectors):
                want = min(self.sector_size, block.fsize - i * self.sector_size)
                start = i * self.sector_size
                chunk = raw[start:start + want]
                if (block.flags & FLAG_ENCRYPTED) and block.fsize > 3:
                    chunk = _decrypt_bytes(chunk, (key + i) & U32)
                out += chunk
            return bytes(out)

        encrypted = bool(block.flags & FLAG_ENCRYPTED) and block.fsize > 3
        parsed = self._sector_offsets(raw, block, key)
        if parsed is None:
            if num_sectors == 1 and not (block.flags & FLAG_SECTOR_CRC):
                # tiny special files ((signature), (attributes)) may not use
                # sector chaining at all — decode as a single unit instead
                if encrypted:
                    raw = _decrypt_bytes(raw, key)
                return self._decode_unit(raw, block)
            raise MpqError(
                f"block #{block.index}: bad sector offset table "
                f"(want 0x{(num_sectors + 1 + bool(block.flags & FLAG_SECTOR_CRC)) * 4:X})"
                f" - wrong key or corrupt archive")
        offsets, data_encrypted = parsed
        # SECTOR_CRC adds offsets[num_sectors + 1], delimiting the checksum
        # payload after the final data sector (verified by
        # read_stored_sectors()/cmd_verify, not here).
        out = bytearray()
        for i in range(num_sectors):
            want = min(self.sector_size, block.fsize - i * self.sector_size)
            start, end = offsets[i], offsets[i + 1]
            chunk = raw[start:end]
            if data_encrypted:
                chunk = _decrypt_bytes(chunk, (key + i) & U32)
            if len(chunk) >= want:
                out += chunk[:want]
            else:
                out += self._decode_unit(chunk, block, want)
        return bytes(out)

    def _sector_offsets(self, raw: bytes, block: Block, key: int):
        """Parse + validate a multi-sector block's sector offset table.

        Returns (offsets, data_encrypted), or None when no candidate key
        yields a plausible table (caller decides: tiny-file single-unit
        fallback vs error). Raises MpqError for a truncated table or
        offsets outside the stored block.
        """
        num_sectors = (block.fsize + self.sector_size - 1) // self.sector_size
        table_entries = num_sectors + 1 + bool(block.flags & FLAG_SECTOR_CRC)
        expected_table = table_entries * 4
        if block.csize < expected_table:
            raise MpqError(f"block #{block.index}: truncated sector offset table")
        table_raw = raw[:expected_table]
        encrypted = bool(block.flags & FLAG_ENCRYPTED) and block.fsize > 3
        # try the name-derived key first, then a raw (unencrypted) table —
        # compressed-but-unencrypted files and special files like
        # "(signature)" store the offset table in the clear
        key_candidates = [((key - 1) & U32)] if encrypted else [None]
        if encrypted:
            key_candidates.append(None)
        for kc in key_candidates:
            cand = decrypt_words(table_raw, kc) if kc is not None \
                else list(struct.unpack("<%dI" % table_entries, table_raw))
            if cand[0] == expected_table:
                if any(offset > block.csize for offset in cand) or any(
                        end < start for start, end in zip(cand, cand[1:])):
                    raise MpqError(
                        f"block #{block.index}: sector offsets out of range")
                return cand, encrypted
        return None

    def read_stored_sectors(self, block: Block, name: str | None = None):
        """Post-decrypt stored sector slices of a sector-chained block.

        Returns (chunks, checksum_payload): one raw slice per data sector
        (decompressed by nobody — these are the STORED bytes), plus the
        trailing FLAG_SECTOR_CRC payload (b"" when the flag is unset; it
        may also legitimately be empty when set). Sector checksums cover
        the stored sector bytes pre-encryption (StormLib writer; see
        docs/research/mpq-notes.md). Raises MpqError for non-sector
        blocks and bad offset tables.
        """
        if (block.flags & FLAG_SINGLE_UNIT) or not (
                block.flags & (FLAG_COMPRESS | FLAG_IMPLODE |
                               FLAG_SECTOR_CRC)):
            raise MpqError(f"block #{block.index}: not a sector-chained block")
        start = self.header_offset + block.offset
        raw = bytes(self.data[start:start + block.csize])
        if len(raw) != block.csize:
            raise MpqError(f"block #{block.index}: truncated data")
        key = self.file_key(block, name)
        parsed = self._sector_offsets(raw, block, key)
        if parsed is None:
            raise MpqError(f"block #{block.index}: bad sector offset table")
        offsets, data_encrypted = parsed
        num_sectors = (block.fsize + self.sector_size - 1) // self.sector_size
        chunks = []
        for i in range(num_sectors):
            chunk = raw[offsets[i]:offsets[i + 1]]
            if data_encrypted:
                chunk = _decrypt_bytes(chunk, (key + i) & U32)
            chunks.append(chunk)
        payload = b""
        if block.flags & FLAG_SECTOR_CRC:
            payload = raw[offsets[num_sectors]:offsets[num_sectors + 1]]
        return chunks, payload

    def _decode_unit(self, raw: bytes, block: Block, want: int | None = None) -> bytes:
        want = block.fsize if want is None else want
        if len(raw) == want:
            return raw
        if block.flags & FLAG_IMPLODE:
            out = explode(raw, want)
        elif block.flags & FLAG_COMPRESS:
            # chained decompressor (huffman/ADPCM masks unlock the WAV
            # stratum); single plain masks delegate to decompress_masked,
            # so already-supported payloads decode byte-identically
            out = decompress_masked_chained(raw, want)
        elif len(raw) > want:
            return raw[:want]  # stored with crypt padding
        else:
            raise MpqError(
                f"block #{block.index}: size mismatch without compression flags")
        if len(out) < want:
            raise MpqError(
                f"block #{block.index}: decompressed {len(out)} bytes, want {want}")
        return out[:want]  # explode may overshoot at EOF; truncate to size

    def read(self, name: str) -> bytes:
        entry = self.find_hash(name)
        if entry is None or entry.block_index >= len(self.blocks):
            raise MpqError(f"{self.name}: file not found: {name}")
        return self.read_block(self.blocks[entry.block_index], name)

    def attributes(self) -> MpqAttributes | None:
        """Parsed (attributes) extended table, or None when the archive
        has none — or it exists but cannot be read/parsed (see
        attributes_error())."""
        if not hasattr(self, "_attributes"):
            he = self.find_hash(ATTRIB_FILENAME)
            self._attributes_error = None
            self._attributes = None
            if he is not None and he.block_index < len(self.blocks):
                try:
                    raw = self.read_block(self.blocks[he.block_index],
                                          ATTRIB_FILENAME)
                    self._attributes = parse_attributes(raw,
                                                        len(self.blocks))
                except (MpqError, NotImplementedError) as exc:
                    self._attributes_error = str(exc)
        return self._attributes

    def attributes_error(self) -> str | None:
        """Why attributes() returned None despite an (attributes) file
        being present (None when simply absent, or on success)."""
        self.attributes()
        return self._attributes_error

    # -- listing ----------------------------------------------------------

    def files(self):
        """Yield (display_name, block) for every existing file entry."""
        for block in self.blocks:
            if not (block.flags & FLAG_EXISTS):
                continue
            if block.flags & FLAG_DELETE_MARKER:
                continue
            yield (self.names.get(block.index, f"block {block.index}"), block)


# ---------------------------------------------------------------------------
# Small writer helpers (used by tools/test_mpq.py to build test archives)
# ---------------------------------------------------------------------------

def build_test_mpq(files, version: int = 1, header_at: int = 0x200,
                   prefix: bytes = b"") -> bytes:
    """Build a tiny MPQ archive in memory.

    files: list of tuples (name, data, flags, transform)
      transform: None | "zlib"  — "zlib" compresses as single unit (mask 0x02)
    Only single-unit files are supported (enough to exercise the reader).
    """
    if version not in (1, 2):
        raise ValueError("version must be 1 or 2")
    hdr_len = 0x20 if version == 1 else 0x2C
    body = bytearray()
    blocks = []
    for name, data, flags, transform in files:
        fflags = FLAG_EXISTS | FLAG_SINGLE_UNIT | flags
        payload = data
        if transform == "zlib":
            payload = b"\x02" + zlib.compress(data)
            fflags |= FLAG_COMPRESS
        offset = hdr_len + len(body)  # offsets are relative to archive start
        if fflags & FLAG_ENCRYPTED:
            key = hash_string(name.rsplit("\\", 1)[-1], HASH_FILE_KEY)
            if fflags & FLAG_KEY_ADJUSTED:
                key = ((key + offset) ^ len(data)) & 0xFFFFFFFF
            whole = len(payload) & ~3
            payload = encrypt_words(
                list(struct.unpack("<%dI" % (whole // 4), payload[:whole])),
                key) + payload[whole:]
        body += payload
        blocks.append((name, offset, len(payload), len(data), fflags))

    nblocks = len(blocks)
    hash_size = 1
    while hash_size < max(nblocks, 1):
        hash_size <<= 1
    slots: list[list[int]] = [[0xFFFFFFFF] * 4 for _ in range(hash_size)]
    for i, (name, _o, _c, _f, _fl) in enumerate(blocks):
        idx = hash_string(name, HASH_TABLE_OFFSET) & (hash_size - 1)
        while slots[idx][3] != 0xFFFFFFFF:
            idx = (idx + 1) % hash_size
        slots[idx] = [hash_string(name, HASH_NAME_A),
                      hash_string(name, HASH_NAME_B), 0, i]

    # tables (always encrypted), block table first, hash table second
    block_pos = hdr_len + len(body)
    body += encrypt_words(
        [v for (_n, o, c, f, fl) in blocks for v in (o, c, f, fl)],
        hash_string("(block table)", HASH_FILE_KEY))
    hash_pos = hdr_len + len(body)
    body += encrypt_words([v for slot in slots for v in slot],
                          hash_string("(hash table)", HASH_FILE_KEY))

    header = bytearray()
    header += MPQ_MAGIC
    if version == 1:
        header += struct.pack("<IIHHIIII", 0x20, len(body) + 0x20, 0,
                              3, hash_pos, block_pos, hash_size, nblocks)
    else:
        header += struct.pack("<IIHHIIII", 0x2C, len(body) + 0x2C, 1,
                              3, hash_pos, block_pos, hash_size, nblocks)
        header += struct.pack("<HHQ", 0, 0, 0)  # v2 hi fields, all zero
    if version == 1:
        header += b"\x00" * (0x20 - len(header))
    out = bytearray(prefix)
    out += b"\x00" * (header_at - len(out))
    out += header
    assert len(out) == header_at + len(header)
    out += body
    return bytes(out)


# ---------------------------------------------------------------------------
# Minimal writer: build a complete stored (uncompressed) archive
# ---------------------------------------------------------------------------

def build_mpq(files, version: int = 1, header_at: int = 0x200) -> bytes:
    """Build a complete MPQ archive from (name, data) pairs.

    Every file is stored as a single unit without compression or encryption
    (valid per the MPQ format; the reader's single-unit path handles it).
    A (listfile) entry with all names is added automatically.
    """
    if version not in (1, 2):
        raise ValueError("version must be 1 or 2")
    hdr_len = 0x20 if version == 1 else 0x2C
    named = [(name, data) for name, data in files
             if name.lower() != "(listfile)"]
    listfile = "\r\n".join(name for name, _ in named) + "\r\n"
    all_files = named + [("(listfile)", listfile.encode("latin-1"))]

    body = bytearray()
    blocks = []
    for name, data in all_files:
        flags = FLAG_EXISTS | FLAG_SINGLE_UNIT
        offset = hdr_len + len(body)
        body += data
        blocks.append((name, offset, len(data), len(data), flags))

    nblocks = len(blocks)
    hash_size = 1
    while hash_size < nblocks:
        hash_size <<= 1
    slots = [[0xFFFFFFFF] * 4 for _ in range(hash_size)]
    for i, (name, _o, _c, _f, _fl) in enumerate(blocks):
        idx = hash_string(name, HASH_TABLE_OFFSET) & (hash_size - 1)
        while slots[idx][3] != 0xFFFFFFFF:
            idx = (idx + 1) % hash_size
        slots[idx] = [hash_string(name, HASH_NAME_A),
                      hash_string(name, HASH_NAME_B), 0, i]

    block_pos = hdr_len + len(body)
    body += encrypt_words(
        [v for (_n, o, c, f, fl) in blocks for v in (o, c, f, fl)],
        hash_string("(block table)", HASH_FILE_KEY))
    hash_pos = hdr_len + len(body)
    body += encrypt_words([v for slot in slots for v in slot],
                          hash_string("(hash table)", HASH_FILE_KEY))

    header = bytearray()
    header += MPQ_MAGIC
    header += struct.pack("<IIHHIIII", 0x20 if version == 1 else 0x2C,
                          len(body) + (0x20 if version == 1 else 0x2C),
                          0 if version == 1 else 1, 3, hash_pos, block_pos,
                          hash_size, nblocks)
    if version == 2:
        header += struct.pack("<HHQ", 0, 0, 0)
    header += b"\x00" * ((0x20 if version == 1 else 0x2C) - len(header))
    out = bytearray(b"\x00" * header_at)
    out += header
    out += body
    return bytes(out)


# ---------------------------------------------------------------------------
# BNUpdate patch-file wrapper (files inside D2 1.14d patch MPQs)
# ---------------------------------------------------------------------------

PATCH_WRAPPER_SIZE = 24


class PatchHeader:
    """The 24-byte wrapper BNUpdate puts around every patched file.

    Layout (little-endian, verified against both 1.14d patchers):

        +0x00  u16  0x0018          wrapper size (24) — also the magic
        +0x02  u16  version:flags   low byte = format version (0x04);
                                        high byte bit0: 1 = full file,
                                        0 = delta against a source file
        +0x04  u32  src_crc32       CRC32 of the source file the delta
                                    applies to (0 for full files)
        +0x08  u32  src_size        size of that source file (0 for full)
        +0x0C  u32  result_size     size of the OUTPUT file; equals
                                    len(payload) for full files
        +0x10  u64  filetime        Windows FILETIME of the source file
        +0x18  ...  payload         file bytes (full) or delta program
    """

    __slots__ = ("version_flags", "is_full", "src_crc32", "src_size",
                 "result_size", "filetime", "payload")

    def __init__(self, version_flags, is_full, src_crc32, src_size,
                 result_size, filetime, payload):
        self.version_flags = version_flags
        self.is_full = is_full
        self.src_crc32 = src_crc32
        self.src_size = src_size
        self.result_size = result_size
        self.filetime = filetime
        self.payload = payload

    def __repr__(self):
        kind = "full" if self.is_full else "delta"
        return (f"PatchHeader({kind} ver={self.version_flags:#06x} "
                f"src_crc={self.src_crc32:08x} src={self.src_size} "
                f"result={self.result_size} payload={len(self.payload)})")


def parse_patch_header(raw: bytes) -> PatchHeader:
    """Parse the 24-byte BNUpdate wrapper. Raises MpqError if absent."""
    if len(raw) < PATCH_WRAPPER_SIZE or raw[0:2] != b"\x18\x00":
        raise MpqError("no BNUpdate patch wrapper (expected 18 00 prefix)")
    version_flags, src_crc32, src_size, result_size = \
        struct.unpack_from("<HIII", raw, 2)
    (filetime,) = struct.unpack_from("<Q", raw, 16)
    is_full = bool(version_flags & 0x0100)
    payload = raw[PATCH_WRAPPER_SIZE:]
    if is_full and len(payload) != result_size:
        raise MpqError(f"full patch payload is {len(payload)} bytes, "
                       f"header says {result_size}")
    return PatchHeader(version_flags, is_full, src_crc32, src_size,
                       result_size, filetime, payload)


def split_bsdelta(payload: bytes):
    """Split a delta payload into its two program streams.

    Envelope (both 1.14d patchers, every delta entry):
        +0x00  u32 len_ctrl      then the control stream, len_ctrl bytes
        +0x04  u32 len_diff      then the diff stream, len_diff bytes
        the payload ends exactly at 8 + len_ctrl + len_diff (no extra
        stream in any observed entry).

    Stream semantics (fully decoded, verified against BNUpdate.exe 2.72
    apply code and byte-exact on all 181 CRC-identified 1.14d delta
    steps — see docs/fleet/PROVENANCE_114D_G2.md): the control stream is
    interpreter-1's program (literal / copy / running-add / zero-fill
    ops); the diff stream is interpreter-2's correction script
    (explicit-offset 16-bit adds). Feed both to bsdelta_apply().
    """
    if len(payload) < 8:
        raise MpqError("delta payload shorter than the 8-byte envelope")
    len_ctrl, len_diff = struct.unpack_from("<II", payload, 0)
    end = 8 + len_ctrl + len_diff
    if end > len(payload):
        raise MpqError(f"delta envelope wants {end} bytes, payload has "
                       f"{len(payload)}")
    return payload[8:8 + len_ctrl], payload[8 + len_ctrl:end], payload[end:]


# ---------------------------------------------------------------------------
# BNUpdate delta program decode (the BSDIFF-style operand streams)
# ---------------------------------------------------------------------------
# Semantics recovered from BNUpdate.exe 2.72 (sha256 4c720560d0481b0e...,
# the 1.14d patcher's own extractor): apply routine at 0x4072d0,
# interpreter 1 at 0x407570, interpreter 2 at 0x407730, operand readers
# at 0x4075b9 (signed, interpreter 1) and 0x4079f0 (unsigned, inter-
# preter 2). Pipeline: verify crc32(source) against the wrapper, then
# differentiate a copy of the source (T16[i] -= T16[i-2], 16-bit words,
# backward), run interpreter 1 over the control stream, run interpreter 2
# over the diff stream, emit result_size bytes.


def _bsdelta_svarint(buf, cur, end):
    """Signed operand for interpreter 1 (BNUpdate.exe 0x4075b9).

    The top bits of the first byte select the width; the value is
    little-endian bit-packed and sign-extended from its top bit:
        b0 < 0x80 : 1 byte,  7-bit value,  sign at bit  6
        b0 < 0xC0 : 2 bytes, 14-bit value, sign at bit 13
        b0 < 0xE0 : 3 bytes, 21-bit value, sign at bit 20
        otherwise : 4 bytes, 29-bit value, sign at bit 28
    """
    if cur >= end:
        raise MpqError("delta ctrl stream overrun (operand)")
    b0 = buf[cur]
    if not b0 & 0x80:
        v = b0 & 0x7F
        return (v - 128 if v & 0x40 else v), cur + 1
    if not b0 & 0x40:
        if cur + 2 > end:
            raise MpqError("delta ctrl stream overrun (2-byte operand)")
        v = (b0 & 0x3F) | (buf[cur + 1] << 6)
        return (v - 16384 if v & 0x2000 else v), cur + 2
    if cur + 3 > end:
        raise MpqError("delta ctrl stream overrun (3-byte operand)")
    v = (b0 & 0x1F) | (buf[cur + 1] << 5) | (buf[cur + 2] << 13)
    if b0 & 0x20:
        if cur + 4 > end:
            raise MpqError("delta ctrl stream overrun (4-byte operand)")
        v |= buf[cur + 3] << 21
        return (v - 536870912 if v & 0x10000000 else v), cur + 4
    return (v - 2097152 if v & 0x100000 else v), cur + 3


def _bsdelta_uvarint(buf, cur, end):
    """Unsigned operand for interpreter 2 (BNUpdate.exe 0x4079f0).

    Same width classes as _bsdelta_svarint but no sign extension: plain
    magnitudes (offsets into the output, addend deltas, strides).
    """
    if cur >= end:
        raise MpqError("delta diff stream overrun (operand)")
    b0 = buf[cur]
    if not b0 & 0x80:
        return b0 & 0x7F, cur + 1
    if not b0 & 0x40:
        if cur + 2 > end:
            raise MpqError("delta diff stream overrun (2-byte operand)")
        return (b0 & 0x3F) | (buf[cur + 1] << 6), cur + 2
    if cur + 3 > end:
        raise MpqError("delta diff stream overrun (3-byte operand)")
    v = (b0 & 0x1F) | (buf[cur + 1] << 5) | (buf[cur + 2] << 13)
    if b0 & 0x20:
        if cur + 4 > end:
            raise MpqError("delta diff stream overrun (4-byte operand)")
        return v | (buf[cur + 3] << 21), cur + 4
    return v, cur + 3


def bsdelta_apply(source: bytes, payload: bytes, result_size: int,
                  notes: list | None = None) -> bytes:
    """Apply a BNUpdate delta payload to `source` -> result_size bytes.

    `payload` is the delta program AFTER the 24-byte BNUpdate wrapper
    (split with split_bsdelta). `notes` is accepted for call-site
    compatibility and currently stays empty (every malformed stream
    raises).

    Interpreter 1 (control stream), one shared cursor `spos` into the
    source and the differentiated source T, u16-LE token = flags<<14 |
    size:
        0x0000 literal    out += ctrl[cur:cur+size]; spos += size
        0x4000 copy       seek; out += source[spos:spos+size]
        0x8000 add        seek; append `size` bytes as a chained 16-bit
                          running sum over T: acc = out16[-2] + T16[spos+k]
        0xC000 zero-fill  append `size` zero bytes
    copy/add/zero-fill advance spos by size; the signed seek applies
    before the op.

    Interpreter 2 (diff stream), appends 16-bit corrections at explicit
    output offsets (BNUpdate.exe 0x407730). The stream opens with a
    SIGNED initial addend (same width classes as interpreter 1's seeks,
    read at 0x407740); the addend accumulator starts from it (the decode
    lands in EBX via MOV EBX,EBP at 0x4077c9 and phase 2 keeps adding
    into that register). When the initial addend is non-zero, phase 1
    applies it at an ABSOLUTE output offset followed by a stride chain;
    phase 2 then repeats the shape with each group's first operand being
    a DELTA on the accumulator:
        A = svarint; acc = A
        if A != 0: off = uvarint; out16[off] += acc
                   while (s = uvarint) != 0: off += s; out16[off] += acc
        while (v = uvarint) != 0:
            acc += v; off = uvarint; out16[off] += acc
            while (s = uvarint) != 0: off += s; out16[off] += acc
    A correction whose offset reaches past the end of the output writes
    into the native patcher's allocation slack; only bytes below
    result_size exist, so the tail of such a correction is dropped
    (0x407730 stores unconditionally, the caller copies out exactly
    result_size bytes).
    """
    # T: a src_size-sized copy of the source, differentiated backward in
    # 16-bit words (BNUpdate.exe 0x407433 allocates src_size bytes and
    # 0x407459 runs i = src_size-2, step -2, while i >= 2). The word
    # parity of the loop start matters: an odd/even mismatch between
    # result_size and src_size shifts the whole differentiation by one
    # byte (Levels.txt's 1.14d delta is the retail example) and every
    # running-add then decodes to garbage.
    T = bytearray(source)
    n_T = len(T)
    i = n_T - 2
    while i >= 2:
        w = T[i - 2] | (T[i - 1] << 8)
        v = (T[i] | (T[i + 1] << 8)) - w
        T[i:i + 2] = (v & 0xFFFF).to_bytes(2, "little")
        i -= 2

    ctrl, diff, extra = split_bsdelta(payload)
    if extra:
        raise MpqError(f"delta payload has {len(extra)} trailing bytes "
                       f"beyond the two streams")
    out = bytearray()
    spos = cur = 0
    end = len(ctrl)
    while cur < end:
        if cur + 2 > end:
            raise MpqError(f"delta ctrl stream truncated at {cur}")
        token = ctrl[cur] | (ctrl[cur + 1] << 8)
        cur += 2
        flags, size = token & 0xC000, token & 0x3FFF
        if flags in (0x4000, 0x8000):
            val, cur = _bsdelta_svarint(ctrl, cur, end)
            spos += val
        if flags == 0x0000:                      # literal
            if cur + size > end:
                raise MpqError(f"delta literal overruns ctrl at {cur}")
            out += ctrl[cur:cur + size]
            cur += size
            spos += size
        elif flags == 0x4000:                    # copy from source
            if size and (spos < 0 or spos + size > len(source)):
                raise MpqError(f"delta copy [{spos}:{spos + size}] outside "
                               f"{len(source)}-byte source")
            out += source[spos:spos + size]
            spos += size
        elif flags == 0x8000:                    # running add over T
            if size == 0:
                continue
            if size & 1:
                raise MpqError("delta add size is odd")
            if spos < 0 or spos + size > n_T:
                raise MpqError(f"delta add [{spos}:{spos + size}] outside "
                               f"differentiated source ({n_T})")
            if len(out) < 2:
                raise MpqError("delta add with fewer than 2 output bytes")
            acc = out[-2] | (out[-1] << 8)
            for k in range(0, size, 2):
                acc = (acc + (T[spos + k] | (T[spos + k + 1] << 8))) & 0xFFFF
                out += acc.to_bytes(2, "little")
            spos += size
        else:                                    # 0xC000 zero fill
            out += bytes(size)
            spos += size
        if len(out) > result_size:
            raise MpqError(f"delta output overruns result_size at ctrl "
                           f"offset {cur}")

    if diff:                                     # interpreter 2 corrections
        cur = 0
        end = len(diff)
        acc, cur = _bsdelta_svarint(diff, cur, end)
        if cur > end:
            raise MpqError("delta diff stream overrun (initial addend)")

        def _correct(off):
            if off >= result_size:
                return                # entirely inside the allocation slack
            w = (out[off] | (out[off + 1] << 8)) + acc \
                if off + 1 < result_size else out[off] + acc
            out[off] = w & 0xFF
            if off + 1 < result_size:
                out[off + 1] = (w >> 8) & 0xFF

        if acc != 0:                         # phase 1: absolute offsets
            off, cur = _bsdelta_uvarint(diff, cur, end)
            _correct(off)
            while True:
                s, cur = _bsdelta_uvarint(diff, cur, end)
                if s == 0:
                    break
                off += s
                _correct(off)
        while True:                          # phase 2: addend deltas
            v, cur = _bsdelta_uvarint(diff, cur, end)
            if v == 0:
                break
            acc = (acc + v) & 0xFFFFFFFF
            off, cur = _bsdelta_uvarint(diff, cur, end)
            _correct(off)
            while True:
                s, cur = _bsdelta_uvarint(diff, cur, end)
                if s == 0:
                    break
                off += s
                _correct(off)
        if cur != end:
            raise MpqError(f"delta diff stream has {end - cur} trailing "
                           f"bytes")

    if len(out) != result_size:
        raise MpqError(f"delta program produced {len(out)} bytes, "
                       f"wrapper says {result_size}")
    return bytes(out)


# ---------------------------------------------------------------------------
# (attributes) extended table (per-file CRC32 / timestamps)
# ---------------------------------------------------------------------------

ATTRIB_FILENAME = "(attributes)"

# (attributes) header flags, version-100 layout (empirically pinned on all
# three Blizzard archives that ship one: both 1.14d patcher MPQs and the
# 1.14b installer tome): u32 version, u32 flags, then ONE FIXED-WIDTH ARRAY
# per set flag, in ATTRIB_ARRAYS order, one entry per BLOCK-TABLE slot.
# NOTE: 0x02 is named ATTR_TICKET ("MD5 data checksums") in StormLib's
# version 0/1/2 layout; in the version-100 layout it empirically carries
# u64 Windows FILETIMEs (2016-dated in all three archives, exact size fit).
ATTR_CHECKSUMS    = 0x00000001  # u32 per file: CRC32 of the file content
ATTR_TICKET       = 0x00000002  # u64 per file: FILETIME (v100; see NOTE)
ATTR_PATCH_FILE   = 0x00000004  # u64 per file: patch/fix FILETIME
ATTR_FIX_LOCALE   = 0x00000010  # u16 per file: locale ID
ATTR_FIX_PLATFORM = 0x00000020  # u16 per file: platform ID

ATTRIB_ARRAYS = (    # (flag, attribute name, entry bytes, struct fmt)
    (ATTR_CHECKSUMS,    "crcs",        4, "I"),
    (ATTR_TICKET,       "filetimes",   8, "Q"),
    (ATTR_PATCH_FILE,   "patch_times", 8, "Q"),
    (ATTR_FIX_LOCALE,   "locales",     2, "H"),
    (ATTR_FIX_PLATFORM, "platforms",   2, "H"),
)

# classic (version 0/1/2) arrays in header order: a byte-SIZE dword is
# present for every array whose flag is set (plus delete ticks, which
# have no flag and are always sized)
ATTRIB_CLASSIC_LAYOUT = (    # (attribute name, entry bytes, struct fmt, flag)
    ("crcs",      4,  "I",   ATTR_CHECKSUMS),
    ("filetimes", 8,  "Q",   None),          # StormLib "delete ticks"
    ("md5s",      16, "16s", ATTR_TICKET),   # StormLib "data checksums"
    ("locales",   2,  "H",   ATTR_FIX_LOCALE),
    ("platforms", 2,  "H",   ATTR_FIX_PLATFORM),
)


class MpqAttributes:
    """Parsed (attributes) table: one attribute array per set flag.

    Entries are indexed by BLOCK-TABLE slot: crcs[i] is the CRC32 of the
    file in block i (the v100 tables cover every slot, including
    (listfile)/(attributes)/(signature) themselves).
    """

    def __init__(self, version, flags, crcs=None, filetimes=None,
                 patch_times=None, locales=None, platforms=None, md5s=None):
        self.version = version
        self.flags = flags
        self.crcs = crcs
        self.filetimes = filetimes
        self.patch_times = patch_times
        self.locales = locales
        self.platforms = platforms
        self.md5s = md5s

    def crc_of(self, block_index: int) -> int | None:
        """CRC32 for block slot i, or None when absent/out of range."""
        if self.crcs is None or not 0 <= block_index < len(self.crcs):
            return None
        return self.crcs[block_index]

    def describe(self) -> str:
        parts = [f"{name}[{len(seq)}]"
                 for _f, name, _s, _fmt in ATTRIB_ARRAYS
                 if (seq := getattr(self, name)) is not None]
        if self.md5s is not None:
            parts.append(f"md5s[{len(self.md5s)}]")
        return (f"v{self.version} flags=0x{self.flags:X}"
                + (" " + " ".join(parts) if parts else ""))


def parse_attributes(data: bytes, nblocks: int) -> MpqAttributes:
    """Parse an (attributes) file payload into an MpqAttributes.

    version >= 100: fixed-width arrays directly after the 8-byte header
    (see ATTRIB_ARRAYS); the payload must hold nblocks entries per array.
    version 0/1/2: byte-size dwords after the header (one per array the
    flags announce, plus the always-present delete-tick size), arrays
    follow; each array's entry count comes from its byte size. Not
    observed in Diablo II archives — defensive support, fixture-tested.
    """
    if len(data) < 8:
        raise MpqError("(attributes): shorter than the 8-byte header")
    version, flags = struct.unpack_from("<II", data, 0)
    arrays: dict[str, list] = {}
    if version >= 100:
        pos = 8
        for flag, attr, size, fmt in ATTRIB_ARRAYS:
            if not flags & flag:
                continue
            need = nblocks * size
            if pos + need > len(data):
                raise MpqError(
                    f"(attributes): {attr} array wants {need} bytes at "
                    f"0x{pos:X}, payload is {len(data)}")
            arrays[attr] = list(
                struct.unpack_from("<%d%s" % (nblocks, fmt), data, pos))
            pos += need
        return MpqAttributes(version, flags, **arrays)
    # classic: size fields for exactly the arrays the flags announce
    # (delete ticks have no flag — their size field is always present)
    sizes: dict[str, int] = {}
    pos = 8
    for attr, _esize, _fmt, flag in ATTRIB_CLASSIC_LAYOUT:
        if flag is not None and not flags & flag:
            continue
        if pos + 4 > len(data):
            raise MpqError("(attributes): truncated classic size fields")
        (sizes[attr],) = struct.unpack_from("<I", data, pos)
        pos += 4
    for attr, esize, fmt, _flag in ATTRIB_CLASSIC_LAYOUT:
        nbytes = sizes.get(attr, 0)
        if nbytes == 0:
            continue
        if nbytes % esize:
            raise MpqError(
                f"(attributes): {attr} size {nbytes} not a multiple of {esize}")
        if pos + nbytes > len(data):
            raise MpqError(
                f"(attributes): {attr} array wants {nbytes} bytes at "
                f"0x{pos:X}, payload is {len(data)}")
        count = nbytes // esize
        arrays[attr] = list(
            struct.unpack_from("<" + fmt * count, data, pos))
        pos += nbytes
    return MpqAttributes(version, flags, **arrays)


def build_attributes(nblocks: int, crcs=None, filetimes=None,
                     patch_times=None, locales=None, platforms=None,
                     version: int = 100) -> bytes:
    """Serialize an (attributes) payload in the v100 layout.

    Fixture/writer helper (mirrors parse_attributes): arrays shorter than
    nblocks are zero-padded to one entry per block slot; a None array is
    omitted and its flag left unset.
    """
    given = {"crcs": crcs, "filetimes": filetimes, "patch_times": patch_times,
             "locales": locales, "platforms": platforms}
    out = bytearray(struct.pack("<II", version, 0))
    flags = 0
    for flag, attr, size, fmt in ATTRIB_ARRAYS:
        seq = given[attr]
        if seq is None:
            continue
        flags |= flag
        vals = list(seq)[:nblocks] + [0] * max(0, nblocks - len(seq))
        out += struct.pack("<%d%s" % (nblocks, fmt), *vals)
    struct.pack_into("<I", out, 4, flags)
    return bytes(out)


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def _sanitize(name: str) -> str:
    rel = name.replace("\\", "/").lstrip("/")
    parts = [p for p in rel.split("/") if p not in ("", ".")]
    if any(p == ".." for p in parts):
        raise MpqError(f"unsafe path in archive: {name!r}")
    return "/".join(parts)


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


# ---------------------------------------------------------------------------
# Verification: (attributes) CRC32 per file + FLAG_SECTOR_CRC Adler-32
# ---------------------------------------------------------------------------

SPECIAL_FILE_NAMES = (ATTRIB_FILENAME, "(listfile)", "(signature)")


def _verify_sector_crc(a: MpqArchive, block: Block, read_name: str | None,
                       summary: dict) -> dict:
    """Check a FLAG_SECTOR_CRC block's trailing per-sector Adler-32 payload
    against the stored (post-decrypt) sector bytes."""
    summary["sector_files"] += 1
    try:
        chunks, payload = a.read_stored_sectors(block, read_name)
    except (MpqError, NotImplementedError) as exc:
        summary["sector_unreadable"] += 1
        return {"status": "UNREADABLE", "count": 0, "bad": [], "error": str(exc)}
    count = len(chunks)
    if not payload:  # an empty CRC payload is accepted (StormLib-compatible)
        summary["sector_empty"] += 1
        return {"status": "EMPTY", "count": 0, "bad": [], "error": None}
    if len(payload) != 4 * count:
        summary["sector_bad"] += 1
        return {"status": "BAD", "count": count, "bad": [],
                "error": (f"payload {len(payload)} bytes, want {4 * count}")}
    stored = struct.unpack("<%dI" % count, payload)
    bad = [(i, stored[i], zlib.adler32(chunks[i]) & U32)
           for i in range(count)
           if stored[i] != (zlib.adler32(chunks[i]) & U32)]
    if bad:
        summary["sector_bad"] += 1
        return {"status": "BAD", "count": count, "bad": bad, "error": None}
    summary["sector_ok"] += 1
    return {"status": "OK", "count": count, "bad": [], "error": None}


def verify_archive(a: MpqArchive, only: str | None = None):
    """Verify every file's CRC32 against the (attributes) table (plus the
    FLAG_SECTOR_CRC per-sector Adler-32s where present).

    Returns (rows, summary). Row status is one of:
      OK         content CRC32 == (attributes) entry
      BAD        mismatch — content-vs-attributes corruption evidence
      ABSENT     no (attributes) table, or no entry for this block slot
      UNREADABLE the file itself cannot be decoded (unsupported codec, ...)
    Special files ((attributes)/(listfile)/(signature)) are resolved by
    hash so their encryption keys are derived from their literal names.
    """
    attrs = a.attributes()
    err = a.attributes_error()
    summary = {
        "table": attrs.describe() if attrs else (
            f"unreadable ({err})" if err else "absent"),
        "files": 0, "ok": 0, "bad": 0, "absent": 0, "unreadable": 0,
        "sector_files": 0, "sector_ok": 0, "sector_bad": 0,
        "sector_empty": 0, "sector_unreadable": 0,
    }
    target_idx = None
    if only is not None:
        m = re.fullmatch(r"block (\d+)", only)
        target_idx = int(m.group(1)) if m else None
    special = {}
    for sname in SPECIAL_FILE_NAMES:
        he = a.find_hash(sname)
        if he is not None and he.block_index < len(a.blocks):
            special[he.block_index] = sname
    rows = []
    for name, block in a.files():
        rname = special.get(block.index, name)
        if only is not None:
            if target_idx is not None:
                if block.index != target_idx:
                    continue
            elif rname != only:
                continue
        # "block N" display names are not archive names: pass None so the
        # encryption key falls back to the un-named convention
        read_name = rname if (block.index in special
                              or not name.startswith("block ")) else None
        row = {"name": rname, "block": block.index, "status": None,
               "stored_crc": None, "actual_crc": None, "error": None,
               "note": None, "sector": None}
        summary["files"] += 1
        if block.flags & FLAG_SECTOR_CRC:
            row["sector"] = _verify_sector_crc(a, block, read_name, summary)
        crc = attrs.crc_of(block.index) if attrs else None
        if crc is None or crc == 0:
            # a zero entry is Blizzard's "not set": the placeholder slot for
            # a non-EXIST block, or the (attributes) file itself (which
            # cannot contain its own CRC)
            row["status"] = "ABSENT"
            if crc == 0:
                row["note"] = "zero entry (placeholder slot / self-reference)"
            summary["absent"] += 1
        else:
            row["stored_crc"] = crc
            try:
                data = a.read_block(block, read_name)
            except (MpqError, NotImplementedError) as exc:
                row["status"] = "UNREADABLE"
                row["error"] = str(exc)
                summary["unreadable"] += 1
            else:
                row["actual_crc"] = zlib.crc32(data) & U32
                if row["actual_crc"] == crc:
                    row["status"] = "OK"
                    summary["ok"] += 1
                else:
                    row["status"] = "BAD"
                    summary["bad"] += 1
        rows.append(row)
    return rows, summary


def cmd_verify(path: str, only: str | None) -> int:
    a = MpqArchive(open(path, "rb"), path)
    rows, s = verify_archive(a, only)
    print(f"archive      : {path}")
    print(f"(attributes) : {s['table']}")
    if only is not None and not rows:
        print(f"error: not found: {only}", file=sys.stderr)
        return 1
    for r in rows:
        if r["status"] == "OK":
            print(f"  OK         {r['name']}  crc=0x{r['actual_crc']:08X}")
        elif r["status"] == "BAD":
            print(f"  BAD        {r['name']}  stored=0x{r['stored_crc']:08X} "
                  f"actual=0x{r['actual_crc']:08X}")
        elif r["status"] == "ABSENT":
            print(f"  ABSENT     {r['name']}"
                  + (f"  ({r['note']})" if r["note"] else "  (no CRC entry)"))
        else:
            print(f"  UNREADABLE {r['name']}  ({r['error']})")
        sec = r["sector"]
        if sec is not None and sec["status"] != "OK":
            detail = sec["error"] or "; ".join(
                f"sector {i}: stored=0x{sv:08X} actual=0x{av:08X}"
                for i, sv, av in sec["bad"][:4])
            print(f"  sector-{sec['status']:<10} {r['name']}  ({detail})")
    print(f"--- verify: {s['files']} file(s) | crc OK={s['ok']} BAD={s['bad']} "
          f"ABSENT={s['absent']} UNREADABLE={s['unreadable']} | sector-crc "
          f"files={s['sector_files']} OK={s['sector_ok']} BAD={s['sector_bad']} "
          f"EMPTY={s['sector_empty']} UNREADABLE={s['sector_unreadable']}")
    return 1 if s["bad"] else 0


def cmd_info(path: str) -> int:
    a = MpqArchive(open(path, "rb"), path)
    n_files = sum(1 for _ in a.files())
    print(f"archive      : {path}")
    print(f"size on disk : {os.path.getsize(path):,}")
    print(f"header at    : 0x{a.header_offset:X}")
    print(f"header size  : 0x{a.header_size:X}")
    print(f"format ver   : {a.format_version} "
          f"(v1/v2 archive, {'v2' if a.format_version >= 1 else 'v1'} fields)")
    print(f"archive size : {a.archive_size:,}")
    print(f"sector size  : 0x{a.sector_size:X} (512 << {a.block_size_shift})")
    print(f"hash table   : pos=0x{a.hash_pos64:X} entries={a.hash_entries_count:,}")
    print(f"block table  : pos=0x{a.block_pos64:X} entries={a.block_entries_count:,}")
    print(f"hi block tbl : 0x{a.hi_block_table_pos:X}")
    print(f"named files  : {len(a.names)} / {n_files} existing entries")
    return 0


def cmd_list(path: str) -> int:
    a = MpqArchive(open(path, "rb"), path)
    print(f"#    {'offset':>10}  {'csize':>12}  {'fsize':>12}  flags\tname")
    for name, block in a.files():
        print(f"{block.index:<4} 0x{block.offset:08X}  {block.csize:>12,}  "
              f"{block.fsize:>12,}  {flags_to_str(block.flags)}\t{name}")
    return 0


def cmd_extract(path: str, member: str, out: str) -> int:
    a = MpqArchive(open(path, "rb"), path)
    if re.fullmatch(r"block \d+", member):
        idx = int(member.split()[1])
        if not 0 <= idx < len(a.blocks):
            print(f"error: block index {idx} out of range", file=sys.stderr)
            return 1
        block = a.blocks[idx]
        data = a.read_block(block, a.names.get(idx))
    else:
        entry = a.find_hash(member)
        if entry is None or entry.block_index >= len(a.blocks):
            print(f"error: not found: {member}", file=sys.stderr)
            return 1
        block = a.blocks[entry.block_index]
        data = a.read_block(block, member)
    os.makedirs(os.path.dirname(os.path.abspath(out)) or ".", exist_ok=True)
    with open(out, "wb") as fh:
        fh.write(data)
    print(f"extracted {member} -> {out}  size={len(data):,}  "
          f"sha256={_sha256(data)}")
    return 0


def cmd_extract_subset(path: str, match: str, out_dir: str,
                       max_bytes: int | None, total_bytes: int | None) -> int:
    a = MpqArchive(open(path, "rb"), path)
    rx = re.compile(match, re.IGNORECASE)
    os.makedirs(out_dir, exist_ok=True)
    written = 0
    count = 0
    for name, block in a.files():
        if not rx.search(name):
            continue
        if max_bytes is not None and block.fsize > max_bytes:
            print(f"skip {name}: {block.fsize:,} > max-bytes {max_bytes:,}")
            continue
        if total_bytes is not None and written + block.fsize > total_bytes:
            print(f"stop: total byte budget {total_bytes:,} reached")
            break
        data = a.read_block(block, name if not name.startswith("block ") else None)
        rel = _sanitize(name) or f"block{block.index}"
        dest = os.path.join(out_dir, rel)
        os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
        with open(dest, "wb") as fh:
            fh.write(data)
        written += len(data)
        count += 1
        print(f"extracted {name} -> {rel}  size={len(data):,}  "
              f"sha256={_sha256(data)}")
    print(f"--- {count} file(s), {written:,} bytes total")
    return 0


def cmd_scan_pe(path: str) -> int:
    with open(path, "rb") as fh:
        data = fh.read()
    hits = MpqArchive.find_header_offsets(data)
    if not hits:
        print(f"{path}: no embedded MPQ headers found "
              f"({data.count(MPQ_MAGIC)} raw MPQ\\x1a magic occurrences)")
        return 1
    print(f"{path}: {len(hits)} plausible MPQ header(s)")
    for off in hits:
        ver = struct.unpack_from("<H", data, off + 0x0C)[0]
        hsize = struct.unpack_from("<I", data, off + 0x04)[0]
        asize = struct.unpack_from("<I", data, off + 0x08)[0]
        hpos, bpos, hcnt, bcnt = struct.unpack_from("<IIII", data, off + 0x10)
        print(f"  0x{off:X}: v{ver} header_size=0x{hsize:X} "
              f"archive_size={asize:,} hash=0x{hpos:X}/{hcnt} "
              f"block=0x{bpos:X}/{bcnt}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="mpq.py",
                                 description="Clean-room MPQ v1/v2 reader")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("info", help="print archive header info")
    p.add_argument("archive")
    p = sub.add_parser("list", help="list archive contents")
    p.add_argument("archive")
    p = sub.add_parser("extract", help="extract one file")
    p.add_argument("archive")
    p.add_argument("name")
    p.add_argument("out")
    p = sub.add_parser("extract-subset", help="extract files matching a regex")
    p.add_argument("archive")
    p.add_argument("--match", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--max-bytes", type=int, default=None,
                   help="skip files with uncompressed size > N")
    p.add_argument("--total-bytes", type=int, default=None,
                   help="stop once N total bytes have been written")
    p = sub.add_parser("verify",
                       help="verify file CRC32s vs (attributes) "
                            "(+ per-sector Adler-32s)")
    p.add_argument("archive")
    p.add_argument("--file", default=None,
                   help='verify a single file (name or "block N")')
    p = sub.add_parser("scan-pe", help="find embedded MPQ headers in a file")
    p.add_argument("file")

    args = ap.parse_args(argv)
    try:
        if args.cmd == "info":
            return cmd_info(args.archive)
        if args.cmd == "list":
            return cmd_list(args.archive)
        if args.cmd == "extract":
            return cmd_extract(args.archive, args.name, args.out)
        if args.cmd == "extract-subset":
            return cmd_extract_subset(args.archive, args.match, args.out,
                                      args.max_bytes, args.total_bytes)
        if args.cmd == "verify":
            return cmd_verify(args.archive, args.file)
        if args.cmd == "scan-pe":
            return cmd_scan_pe(args.file)
    except (MpqError, NotImplementedError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 2


if __name__ == "__main__":
    sys.exit(main())
