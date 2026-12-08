#!/usr/bin/env python3
r"""cdkey.py — the Diablo II: Lord of Destruction 1.14d CD-key file codec and installer.

The retail Game.exe 1.14d keeps the player's keys inside two of its MPQ
archives and reads them back with its own loader (0x5234d0) and decoder
(0x5232b0 -> 0x522e10):

    classic key (16 or 26 chars)    d2sfx.mpq  -> data\global\sfx\cursor\wavindx.wav
    owner name  (optional)          d2sfx.mpq  -> data\global\sfx\cursor\curindx.wav
    expansion key (16 or 26 chars)  d2char.mpq -> data\global\chars\am\cof\amblxbow.cof

Both Classic and Lord of Destruction accept either 16-character retail keys
(24-character alphabet at 0x6df238, no 'Y') or 26-character digital keys
(25-character alphabet at 0x6e0100, includes 'Y').

This module reimplements the game's decoder and its inverse (the encoder
0x523060, which has no caller in Game.exe) in Python from the instruction
listings, and installs, shows, verifies and uninstalls the keys in the game's
archives via tools/mpq_write.py.

    docs/reversing/CDKEY_FILES.md      the format, archives, and addresses
    tools/bnet/verify_cdkey_x86.py     proof against the original x86 (Unicorn)
    tools/bnet/verify_cdkey_lifted.py  proof against the recompiled game

File (size = 64*k + 8 bytes, k >= 1):

    [k ciphertext blocks of 64 bytes][trailer: 8 bytes]
    trailer = LE32(hash_state_word_0) | 0x00 | last_block_payload_len | 0x00 0x00

The decoder walks the first size-8 bytes as the blocks and reads the last 8
bytes as its header, so the file is exactly the encoder's output buffer.

Per block n (0-based), H = the running hash state (context 0 of 0x524200),
the 20-byte snapshot of it taken before this block is hashed:

    decode                                    encode
    plain = IDEA-dec(block) if n % 8 == 0     hash the plaintext block if n % 16 == 0
            else block                        out[j] = plain[j] + h[(63-j) % 20]
    out[j] = plain[j] - h[(63-j) % 20]        IDEA-enc each 8-byte group if n % 8 == 0
    hash out if n % 16 == 0

The cipher on 8-byte groups is IDEA's round function under the key schedules
of 0x524360 / 0x5243e0 (transcribed literally, not from a textbook). The
hash is not SHA-1, although it has SHA-1's constants: 0x523af0 loads words
little-endian, uses the unrotated message schedule and "rotates" with an
arithmetic shift (hash_compress); hashlib cannot stand in for it.

Commands (a key never appears on a command line or in a log):

    install   --game-dir DIR [--classic-only] [--owner] [--replace]
                             [--loose-direct] [--force]
                                              keys from stdin: classic,
                                              expansion, optional owner name
    uninstall --game-dir DIR                  strip added key files from the
                                              archives and verify original SHA-256
    show      --game-dir DIR                  each installed string, masked
    verify    --game-dir DIR [--classic-only] compare with stdin; exit 0 or 1
    enable-direct --game-dir DIR              write D2.ini with DIRECT=1 if
                                              there is no D2.ini yet

No real key is stored in this repository; tests use synthetic strings.
"""

from __future__ import annotations

import argparse
import contextlib
import hashlib
import json
import os
import shutil
import struct
import sys
import tempfile
from dataclasses import dataclass

_TOOLS_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)

import mpq  # noqa: E402
import mpq_write  # noqa: E402

# ---- files the loader 0x5234d0 names -----------------------------------------

CLASSIC_FILE = ("font", "font.gid")                    # classic key -> 0x882744
OWNER_FILE = ("font", "font.clh")                      # slot 1 string -> 0x882750
EXPANSION_FILE = ("data", "global", "chars", "am", "cof", "amblxbow.cof")  # -> 0x88274c
# the retail archive names (tried when the loose/first names are absent)
CLASSIC_FALLBACK = "data\\global\\sfx\\cursor\\wavindx.wav"
OWNER_FALLBACK = "data\\global\\sfx\\cursor\\curindx.wav"
EXPANSION_ARCHIVE_PATH = "data\\global\\chars\\am\\cof\\amblxbow.cof"

SFX_ARCHIVE = "d2sfx.mpq"
CHAR_ARCHIVE = "d2char.mpq"
RECEIPT_NAME = "cdkey.receipt.json"

ARCHIVE_SLOTS = (
    ("classic", SFX_ARCHIVE, CLASSIC_FALLBACK),
    ("expansion", CHAR_ARCHIVE, EXPANSION_ARCHIVE_PATH),
    ("owner", SFX_ARCHIVE, OWNER_FALLBACK),
)

# ---- constants read from the code (1.14d Game.exe virtual addresses) --------

ADDR = {
    "load": 0x5234D0, "load_one": 0x523480, "validate": 0x5232B0,
    "build_table": 0x522BC0, "decode": 0x522E10, "init_state": 0x522C30,
    "size_for": 0x523020, "encode": 0x523060, "unload": 0x5239C0,
    "hash_reset": 0x5241A0, "hash_state": 0x5241C0, "hash_block": 0x524200,
    "hash_init": 0x524280, "hash_transform": 0x523AF0, "idea_reset": 0x524740,
    "idea_crypt8": 0x524760, "idea_setkey": 0x524780, "idea_enkeys": 0x524360,
    "idea_dekeys": 0x5243E0, "idea_crypt": 0x524540, "idea_mulinv": 0x5242F0,
    "getptd": 0x688E0D, "srand": 0x687454, "rand": 0x687461, "time32": 0x6850E6,
    "fatal_exit": 0x681E09,
}
HASH_CTX = 0x882760        # three 0x5C-byte contexts
IDEA_KEYS = 0x882878      # three 52-word schedules (0x68 bytes each)
SLOT_CLASSIC = 0x882744
SLOT_EXPANSION = 0x88274C
SLOT_OWNER = 0x882750

TABLE_SEED = 0x150B       # 0x522bc0: srand(0x150b), (byte)rand(), zeros skipped
KEYMAT_SEED = 0x4FA7      # 0x522c30: srand(0x4fa7), 0x70 bytes of (byte)rand()
BLOCK = 64
TRAILER = 8
TABLE_LEN = 0x14
KEYMAT_LEN = 0x70
MAX_STRING = 0x80         # 0x5232b0 scans at most this many bytes for a NUL

# ---- the CRT generator 0x687461 ---------------------------------------------


class MsvcRand:
    """seed = seed * 214013 + 2531011; return (seed >> 16) & 0x7fff."""

    def __init__(self, seed: int) -> None:
        self.seed = seed & 0xFFFFFFFF

    def rand(self) -> int:
        self.seed = (self.seed * 0x343FD + 0x269EC3) & 0xFFFFFFFF
        return (self.seed >> 16) & 0x7FFF


def build_table() -> bytes:
    """0x522bc0(table, 0x14): srand(0x150b); low bytes of rand() with zeros
    skipped until 19 are collected; then a NUL. The srand(time(0)) that
    follows only reseeds the CRT and is not an input."""
    r = MsvcRand(TABLE_SEED)
    out = bytearray()
    while len(out) < TABLE_LEN - 1:
        b = r.rand() & 0xFF
        if b != 0:
            out.append(b)
    out.append(0)
    return bytes(out)


# ---- the game's hash (0x524280 init, 0x524200 one block, 0x523af0 transform)
#
# 0x523af0 has SHA-1's shape: the same five initial words, the same four
# round constants and boolean functions, the same register rotation. It is
# not SHA-1, and hashlib cannot stand in for it. Three deviations, each read
# from the listing and confirmed by execution against the binary:
#   1. the 64-byte block is loaded as native little-endian dwords
#      (MOV EAX,[EDI+0x1c] ... no byte swap);
#   2. the message schedule is W[i] = W[i-3] ^ W[i-8] ^ W[i-14] ^ W[i-16]
#      with no rotate (the schedule of the original SHA);
#   3. both "rotations" are (x << n) | (x SAR 32-n) with an arithmetic
#      shift, so a word with its sign bit set is not rotated at all: the
#      bits shifted in are copies of the sign bit (SHL EBX,5 / SAR EDI,0x1b
#      / OR, and SHL EBX,0x1e / SAR EAX,0x2 / OR).

HASH_IV = (0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0)


def _sar(x: int, n: int) -> int:
    """Arithmetic shift right of a 32-bit word, as SAR does it."""
    if x & 0x80000000:
        x -= 1 << 32
    return (x >> n) & 0xFFFFFFFF


def hash_rot(x: int, n: int) -> int:
    """The transform's "rotate": SHL n, SAR (32-n), OR."""
    return ((x << n) & 0xFFFFFFFF) | _sar(x, 32 - n)


def hash_compress(state: tuple[int, ...], block: bytes) -> tuple[int, ...]:
    """One call of 0x523af0: the 80 rounds and the feed-forward."""
    w = list(struct.unpack("<16I", block))
    for i in range(16, 80):
        w.append(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16])
    a, b, c, d, e = state
    for i in range(80):
        if i < 20:
            f, k = (b & c) | (~b & d), 0x5A827999
        elif i < 40:
            f, k = b ^ c ^ d, 0x6ED9EBA1
        elif i < 60:
            f, k = (b & c) | (b & d) | (c & d), 0x8F1BBCDC
        else:
            f, k = b ^ c ^ d, 0xCA62C1D6
        t = (hash_rot(a, 5) + (f & 0xFFFFFFFF) + e + k + w[i]) & 0xFFFFFFFF
        e, d, c, b, a = d, c, hash_rot(b, 30), a, t
    return tuple((s + v) & 0xFFFFFFFF for s, v in zip(state, (a, b, c, d, e)))


def hash_words_of(message: bytes) -> tuple[int, ...]:
    """The five state words after whole 64-byte blocks of `message`
    (len(message) a multiple of 64): what the running context holds."""
    if len(message) % BLOCK:
        raise ValueError("whole blocks only")
    st = HASH_IV
    for i in range(0, len(message), BLOCK):
        st = hash_compress(st, message[i:i + BLOCK])
    return st


# ---- IDEA (0x524540 cipher, 0x524360 / 0x5243e0 schedules, 0x5242f0 inverse) --


def idea_mul(a: int, b: int) -> int:
    """Multiplication modulo 2**16 + 1 with 0 standing for 2**16, in the
    branch order of 0x524540."""
    a &= 0xFFFF
    b &= 0xFFFF
    if a == 0:
        return (1 - b) & 0xFFFF
    if b == 0:
        return (1 - a) & 0xFFFF
    p = a * b
    lo = p & 0xFFFF
    hi = p >> 16
    return (lo - hi + (1 if lo < hi else 0)) & 0xFFFF


def idea_mulinv(x: int) -> int:
    """0x5242f0: the inverse under idea_mul (0 maps to 0)."""
    if x == 0:
        return 0
    return pow(x, 0xFFFF, 0x10001) & 0xFFFF


def idea_encrypt_keys(key16: bytes) -> list[int]:
    """0x524360, transcribed literally: the first 8 words are the key; then,
    with j = i mod 8,
        j = 6:  t[i] = (t[i-7] << 9)  | t[i-14] >> 7
        j = 7:  t[i] = (t[i-15] << 9) | t[i-14] >> 7
        else:   t[i] = (t[i-7] << 9)  | t[i-6] >> 7
    (shifts masked to 16 bits)."""
    t = list(struct.unpack("<8H", key16)) + [0] * 44
    for i in range(8, 52):
        j = i & 7
        if j == 6:
            t[i] = ((t[i - 7] << 9) & 0xFFFF) | (t[i - 14] >> 7)
        elif j == 7:
            t[i] = ((t[i - 15] << 9) & 0xFFFF) | (t[i - 14] >> 7)
        else:
            t[i] = ((t[i - 7] << 9) & 0xFFFF) | (t[i - 6] >> 7)
    return t


def idea_decrypt_keys(key16: bytes) -> list[int]:
    """0x5243e0, transcribed literally from the schedule above, walking it
    backwards: inverse groups (inv, -, -, inv) at d[6m..6m+3] for m = 0..8
    and the two raw words between them at d[6m+4], d[6m+5] for m = 0..7.
    In the seven inner groups the two negated words are swapped."""
    z = idea_encrypt_keys(key16)
    d = [0] * 52
    for m in range(9):
        b = 6 * m
        d[b] = idea_mulinv(z[48 - 6 * m])
        d[b + 3] = idea_mulinv(z[51 - 6 * m])
        if 1 <= m <= 7:
            d[b + 1] = (-z[50 - 6 * m]) & 0xFFFF
            d[b + 2] = (-z[49 - 6 * m]) & 0xFFFF
        else:
            d[b + 1] = (-z[49 - 6 * m]) & 0xFFFF
            d[b + 2] = (-z[50 - 6 * m]) & 0xFFFF
        if m < 8:
            d[b + 4] = z[46 - 6 * m]
            d[b + 5] = z[47 - 6 * m]
    return d


def idea_crypt(block8: bytes, ks: list[int]) -> bytes:
    """0x524540: one 8-byte group, 8 rounds and the output transform."""
    x1, x2, x3, x4 = struct.unpack("<4H", block8)
    for r in range(8):
        k = r * 6
        x1 = idea_mul(x1, ks[k])
        x2 = (x2 + ks[k + 1]) & 0xFFFF
        x3 = (x3 + ks[k + 2]) & 0xFFFF
        x4 = idea_mul(x4, ks[k + 3])
        s13 = idea_mul(x1 ^ x3, ks[k + 4])
        s24 = idea_mul(((x2 ^ x4) + s13) & 0xFFFF, ks[k + 5])
        s13 = (s13 + s24) & 0xFFFF
        # x1 ^= s24, x4 ^= s13, x2 ^= s13, x3 ^= s24, then x2 and x3 swap
        x1, x2, x3, x4 = x1 ^ s24, x3 ^ s24, x2 ^ s13, x4 ^ s13
    y1 = idea_mul(x1, ks[48])
    y2 = (x3 + ks[49]) & 0xFFFF
    y3 = (x2 + ks[50]) & 0xFFFF
    y4 = idea_mul(x4, ks[51])
    return struct.pack("<4H", y1, y2, y3, y4)


def idea_mode(data: bytes, ks: list[int]) -> bytes:
    return b"".join(idea_crypt(data[i:i + 8], ks) for i in range(0, len(data), 8))


# ---- the state 0x522c30(table, mode) sets up --------------------------------


@dataclass
class KeyState:
    mode: int                 # 0 decode / 1 encode
    idea_keys: list[int]      # schedule 0, the only one used
    hash_state: tuple[int, ...]  # context 0 after the key material


def table_stream(table: bytes, n: int) -> bytes:
    """The 0x40-byte expansion: walk the table; a NUL resets the cursor to
    0, so with a NUL in the last slot the other bytes repeat."""
    out = bytearray()
    cur = 0
    while len(out) < n:
        if table[cur] == 0:
            cur = 0
        out.append(table[cur])
        cur += 1
    return bytes(out)


def key_material(table: bytes) -> bytes:
    """The 0x70 bytes R after the XOR: 0x70 bytes of (byte)rand() under
    srand(0x4fa7), XORed with the game hash of the table expansion,[i % 20]."""
    r = MsvcRand(KEYMAT_SEED)
    mat = bytearray(r.rand() & 0xFF for _ in range(KEYMAT_LEN))
    # the 20 bytes 0x5241c0 copies out: the five state words as stored
    digest = b"".join(struct.pack("<I", w) for w in hash_words_of(table_stream(table, 0x40)))
    for i in range(KEYMAT_LEN):
        mat[i] ^= digest[i % TABLE_LEN]
    return bytes(mat)


def init_state(table: bytes, mode: int) -> KeyState:
    """0x522c30. Three IDEA schedules come from R[0..16), R[16..32),
    R[32..48); the three hash contexts all hash R[48..112)."""
    mat = key_material(table)
    ks = (idea_decrypt_keys if mode == 0 else idea_encrypt_keys)(mat[0:16])
    return KeyState(mode, ks, hash_words_of(mat[0x30:0x70]))


def size_for(length: int) -> int:
    """0x523020: the payload rounded up to 64 bytes, plus the trailer."""
    if length <= 0:
        raise ValueError("payload length must be positive")
    if length & 0x3F:
        length += BLOCK - (length & 0x3F)
    return length + TRAILER


def _mix(data: bytes, state: tuple[int, ...], sign: int) -> bytes:
    h = b"".join(struct.pack("<I", w) for w in state)
    return bytes((data[j] + sign * h[(0x3F - j) % TABLE_LEN]) & 0xFF
                 for j in range(len(data)))


def encode(payload: bytes, table: bytes | None = None) -> bytes:
    """0x523060: the file bytes for a non-empty payload (a key and its NUL)."""
    if not payload or len(payload) > 0x7FFFFFFF:
        raise ValueError("payload must be non-empty")
    st = init_state(table or build_table(), 1)
    state = st.hash_state
    fed = b""
    out = bytearray()
    n_blocks = (len(payload) + BLOCK - 1) // BLOCK
    for n in range(n_blocks):
        plain = payload[n * BLOCK:(n + 1) * BLOCK].ljust(BLOCK, b"\0")
        h = state                       # the snapshot 0x5241c0 takes first
        if (n & 0xF) == 0:
            fed += plain
            state = hash_compress(state, plain)
        mixed = _mix(plain, h, +1)
        if (n & 7) == 0:
            mixed = idea_mode(mixed, st.idea_keys)
        out += mixed
    last = len(payload) - (n_blocks - 1) * BLOCK
    out += struct.pack("<IBBH", state[0], 0, last, 0)
    return bytes(out)


def decode(data: bytes, table: bytes | None = None) -> bytes:
    """What 0x5232b0 accepts: 0x522e10's payload (the string, its NUL and
    any padding), or ValueError with the reason the game returns 0."""
    size = len(data)
    if size <= TRAILER or (size - TRAILER) % BLOCK:
        raise ValueError("size is not 8 + 64*k")
    st = init_state(table or build_table(), 0)
    state = st.hash_state
    fed = b""
    out = bytearray()
    for n in range((size - TRAILER) // BLOCK):
        block = data[n * BLOCK:(n + 1) * BLOCK]
        plain = idea_mode(block, st.idea_keys) if (n & 7) == 0 else block
        dec = _mix(plain, state, -1)
        if (n & 0xF) == 0:
            fed += dec
            state = hash_compress(state, dec)
        out += dec
    trailer = data[-TRAILER:]
    if trailer[4] != 0:
        raise ValueError("trailer byte 4 is not zero")
    if struct.unpack("<I", trailer[:4])[0] != state[0]:
        raise ValueError("checksum mismatch")
    length = size - TRAILER - BLOCK + trailer[5]
    if length == 0:
        raise ValueError("payload length is zero")
    if length >= size:
        raise ValueError("payload length reaches the file size")
    payload = bytes(out[:length])
    # 0x5232b0 then writes payload[len] = 0 and looks for a NUL within
    # min(len + 1, 128) bytes: always found below 128 bytes, else the
    # payload itself must hold a NUL in its first 128 bytes.
    nul = payload.find(b"\0")
    if length >= MAX_STRING and not (0 <= nul < MAX_STRING):
        raise ValueError("no NUL in the first 128 bytes (0x5232b0 refuses it)")
    return payload


# ---- what a key looks like ---------------------------------------------------

# The 16-char key decoder (0x51dd50) maps characters through a 24-entry table
# at 0x6df238 (no 'Y'); the 26-char decoder (0x522650) maps characters through a
# 25-entry table at 0x6e0100 (includes 'Y'). Both classic and expansion keys in
# 1.14d may be either 16 or 26 characters (0x51dfc0 branches only on strlen).
KEY_ALPHABET_16 = "246789BCDEFGHJKMNPRTVWXZ"
KEY_ALPHABET_26 = "246789BCDEFGHJKMNPRTVWXYZ"
KEY_ALPHABET = KEY_ALPHABET_16
CLASSIC_LEN = 16
EXPANSION_LEN = 26
VALID_KEY_LENS = (CLASSIC_LEN, EXPANSION_LEN)
OWNER_MAX = MAX_STRING - 1     # 0x5232b0 needs a NUL within 128 bytes


class KeyShapeError(ValueError):
    pass


def normalise_key(text: str, length: int | None = None,
                  *, check_digit: bool = False) -> str:
    """Strip layout blanks and dashes, upper-case, check length and alphabet."""
    k = "".join(ch for ch in text.upper() if ch not in "- \t\r\n")
    if length is None:
        if len(k) not in VALID_KEY_LENS:
            raise KeyShapeError(f"expected 16 or 26 characters, got {len(k)}")
    elif len(k) != length:
        raise KeyShapeError(f"expected {length} characters, got {len(k)}")
    alphabet = KEY_ALPHABET_16 if len(k) == CLASSIC_LEN else KEY_ALPHABET_26
    bad = sorted(set(k) - set(alphabet))
    if bad:
        raise KeyShapeError("character(s) outside the key alphabet: "
                            + " ".join(repr(c) for c in bad))
    if check_digit and len(k) == CLASSIC_LEN and not classic_check_ok(k):
        raise KeyShapeError("16-character key failed check digit (possible typo)")
    return k


def normalise_owner(text: str) -> str:
    """The slot-1 string: printable ASCII without a line break, 1..127
    characters, stored exactly as given."""
    name = text.rstrip("\r\n")
    if not 1 <= len(name) <= OWNER_MAX:
        raise KeyShapeError(f"the owner name must have 1 to {OWNER_MAX} characters")
    if any(not (0x20 <= ord(ch) < 0x7F) for ch in name):
        raise KeyShapeError("the owner name may only use printable ASCII characters")
    return name


def payload_for(key: str) -> bytes:
    return key.encode("ascii") + b"\0"


# The 16-character key's own check (0x51ddd0 with 0x51dd50): each pair of
# base-24 digits becomes a byte, a carry out of the byte setting a bit of an
# 8-bit mask, and the low byte of a rolling value over the 16 hex digits
# must equal that mask. The installer does not test this (the server
# decides); it is used to make the synthetic test keys structurally valid,
# which the game's decoder confirms in verify_cdkey_x86.py.
def classic_check_ok(key: str) -> bool:
    tab = {c: i for i, c in enumerate(KEY_ALPHABET)}
    mask = 0
    digits = []
    for p in range(8):
        v = tab[key[2 * p]] * 24 + tab[key[2 * p + 1]]
        if v > 0xFF:
            v -= 0x100
            mask |= 1 << p
        digits += [(v >> 4) & 15, v & 15]
    h = 3
    for d in digits:
        c = "0123456789abcdef"[d]
        v = ord(c) - (0x57 if c >= "a" else 0x30)
        h = (h + ((h * 2) ^ v)) & 0xFFFFFFFF
    return (h & 0xFF) == mask


def synthetic_key(length: int, rng) -> str:
    """A random string of the right length in the matching alphabet; for 16
    characters one that also passes the game's own check."""
    if length != CLASSIC_LEN:
        alpha = KEY_ALPHABET_26 if length == EXPANSION_LEN else KEY_ALPHABET_16
        return "".join(rng.choice(alpha) for _ in range(length))
    while True:
        head = "".join(rng.choice(KEY_ALPHABET_16) for _ in range(length - 1))
        for last in KEY_ALPHABET_16:
            if classic_check_ok(head + last):
                return head + last


# ---- the game folder ---------------------------------------------------------

INI_NAME = "D2.ini"
INI_DIRECT = "[FILEIO]\nDIRECT=1\n"

SLOT_FILES = (("classic", CLASSIC_FILE), ("expansion", EXPANSION_FILE),
              ("owner", OWNER_FILE))


def key_path(game_dir: str, parts: tuple[str, ...]) -> str:
    return os.path.join(game_dir, *parts)


def label(parts: tuple[str, ...]) -> str:
    return "/".join(parts)


def looks_like_game_dir(game_dir: str) -> bool:
    """Game.exe / Diablo II.exe or at least one MPQ at the top level."""
    try:
        names = [n.lower() for n in os.listdir(game_dir)]
    except OSError:
        return False
    return any(n in ("game.exe", "diablo ii.exe") or n.endswith(".mpq")
               for n in names)


def direct_state(game_dir: str) -> str:
    """'on' when D2.ini has [FILEIO] DIRECT=1, 'off' when the file is there
    without it, '' when there is no D2.ini."""
    path = os.path.join(game_dir, INI_NAME)
    if not os.path.isfile(path):
        return ""
    section, value = "", None
    with open(path, "r", encoding="latin-1") as fh:
        for raw in fh:
            line = raw.strip()
            if line.startswith("[") and line.endswith("]"):
                section = line[1:-1].strip().lower()
            elif "=" in line and section == "fileio":
                k, _, v = line.partition("=")
                if k.strip().lower() == "direct":
                    value = v.strip()
    if value is None:
        return "off"
    return "on" if value in ("1", "yes", "true") else "off"


def enable_direct(game_dir: str) -> tuple[int, str]:
    """Write D2.ini with [FILEIO] DIRECT=1 when the folder has no D2.ini.
    An existing D2.ini is never rewritten."""
    state = direct_state(game_dir)
    if state == "on":
        return 0, f"{INI_NAME} already has [{INI_DIRECT.splitlines()[0].strip('[]')}] DIRECT=1"
    path = os.path.join(game_dir, INI_NAME)
    if os.path.exists(path):
        return 2, (f"{path} exists without [FILEIO] DIRECT=1; add these two lines to it "
                   "by hand:\n" + INI_DIRECT)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o644)
    with os.fdopen(fd, "w") as fh:
        fh.write(INI_DIRECT)
    return 0, f"wrote {path}"


def write_key_file(path: str, text: str) -> None:
    """Encode `text` with its NUL and write it with mode 0600 (also over an
    existing file), creating directories as needed. Nothing is logged."""
    data = encode(payload_for(text))
    directory = os.path.dirname(path)
    if directory:
        os.makedirs(directory, exist_ok=True)
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    try:
        os.fchmod(fd, 0o600)
        view = memoryview(data)
        while view:
            n = os.write(fd, view)
            view = view[n:]
    finally:
        os.close(fd)


class InstallError(Exception):
    """Refused: nothing was changed in the game folder."""


def receipt_path(game_dir: str) -> str:
    return os.path.join(game_dir, RECEIPT_NAME)


def find_archive(game_dir: str, name: str) -> str | None:
    """Locate `name` (e.g. 'd2sfx.mpq') in `game_dir`, case-insensitively."""
    direct = os.path.join(game_dir, name)
    if os.path.lexists(direct):
        return direct
    want = name.lower()
    try:
        for entry in os.listdir(game_dir):
            if entry.lower() == want:
                return os.path.join(game_dir, entry)
    except OSError:
        return None
    return None


def _sha256_path(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        while True:
            chunk = fh.read(1 << 20)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def _clone_to_temp(src: str, directory: str, prefix: str) -> str:
    """Copy `src` into a new writable temp file in `directory` using FICLONE
    when the filesystem supports it, else a plain copy. Never writes through
    symlinks."""
    fd, tmp_path = tempfile.mkstemp(prefix=f".{prefix}.", suffix=".tmp", dir=directory)
    try:
        sfd = os.open(src, os.O_RDONLY)
        try:
            cloned = False
            try:
                import fcntl
                ficlone = getattr(fcntl, "FICLONE", 0x40049409)
                fcntl.ioctl(fd, ficlone, sfd)
                cloned = True
            except (ImportError, OSError):
                cloned = False
            if not cloned:
                with os.fdopen(os.dup(sfd), "rb") as fin, os.fdopen(os.dup(fd), "wb") as fout:
                    shutil.copyfileobj(fin, fout, 1 << 20)
        finally:
            os.close(sfd)
        os.fchmod(fd, 0o644)
        os.fsync(fd)
        os.close(fd)
        return tmp_path
    except BaseException:
        with contextlib.suppress(OSError):
            os.close(fd)
        with contextlib.suppress(OSError):
            os.unlink(tmp_path)
        raise


def install_loose(game_dir: str, classic: str, expansion: str | None,
                  owner: str | None = None) -> None:
    """Non-retail fallback: write loose key files with mode 0600."""
    write_key_file(key_path(game_dir, CLASSIC_FILE), classic)
    if expansion is not None:
        write_key_file(key_path(game_dir, EXPANSION_FILE), expansion)
    if owner is not None:
        write_key_file(key_path(game_dir, OWNER_FILE), owner)


def install_archives(game_dir: str, classic: str, expansion: str | None,
                     owner: str | None = None, *, replace: bool = False) -> dict:
    """Retail install: write encoded key files into copies of d2sfx.mpq and
    d2char.mpq in `game_dir` (never writing through symlinks) and record a
    receipt beside them with no key material."""
    rec_path = receipt_path(game_dir)
    if os.path.lexists(rec_path):
        if replace:
            uninstall_archives(game_dir)
        else:
            raise InstallError(
                f"CD keys are already installed ({rec_path} exists); "
                "re-run with --replace or run 'uninstall' before installing again")
    sfx_path = find_archive(game_dir, SFX_ARCHIVE)
    if not sfx_path or not os.path.isfile(sfx_path):
        raise InstallError(f"{game_dir} has no {SFX_ARCHIVE}")
    char_path = None
    if expansion is not None:
        char_path = find_archive(game_dir, CHAR_ARCHIVE)
        if not char_path or not os.path.isfile(char_path):
            raise InstallError(f"{game_dir} has no {CHAR_ARCHIVE} (use --classic-only for Classic)")

    plan: list[tuple[str, str, list[tuple[str, bytes]]]] = []
    sfx_files = [(CLASSIC_FALLBACK, encode(payload_for(classic)))]
    if owner is not None:
        sfx_files.append((OWNER_FALLBACK, encode(payload_for(owner))))
    plan.append((os.path.basename(sfx_path), sfx_path, sfx_files))
    if expansion is not None and char_path is not None:
        plan.append((os.path.basename(char_path), char_path,
                     [(EXPANSION_ARCHIVE_PATH, encode(payload_for(expansion)))]))

    # Refuse before copying if any target name is already in the archive.
    for arc_name, arc_path, pairs in plan:
        try:
            with open(arc_path, "rb") as fh:
                hdr = mpq_write.read_header(fh)
                for inner_name, _ in pairs:
                    if mpq_write.find_file(fh, hdr, inner_name) is not None:
                        raise InstallError(
                            f"{inner_name!r} already exists in {arc_name}; "
                            "run 'uninstall' first or restore the pristine archive")
        except mpq_write.MpqWriteError as exc:
            raise InstallError(f"{arc_name}: {exc}") from None

    staged: list[tuple[str, str, str, mpq_write.Addition]] = []
    tmp_receipt: str | None = None
    try:
        for arc_name, arc_path, pairs in plan:
            tmp_arc = _clone_to_temp(arc_path, game_dir, arc_name)
            try:
                record = mpq_write.add_files(tmp_arc, pairs)
                mpq_write.check_with_reader(tmp_arc, record, dict(pairs))
            except (mpq_write.MpqWriteError, mpq.MpqError) as exc:
                with contextlib.suppress(OSError):
                    os.unlink(tmp_arc)
                raise InstallError(f"{arc_name}: {exc}") from None
            staged.append((arc_name, arc_path, tmp_arc, record))

        receipt = {
            "version": 1,
            "archives": {
                arc_name: record.to_dict()
                for arc_name, _arc_path, _tmp_arc, record in staged
            },
        }
        rfd, tmp_receipt = tempfile.mkstemp(prefix=f".{RECEIPT_NAME}.", suffix=".tmp",
                                            dir=game_dir)
        with os.fdopen(rfd, "w", encoding="utf-8") as fh:
            json.dump(receipt, fh, indent=1)
            fh.write("\n")
            fh.flush()
            os.fsync(fh.fileno())
        os.chmod(tmp_receipt, 0o644)

        # Commit: replace archives (replacing any symlink with the real copy), then receipt.
        for _arc_name, arc_path, tmp_arc, _record in staged:
            os.replace(tmp_arc, arc_path)
        os.replace(tmp_receipt, rec_path)
        tmp_receipt = None
        return receipt
    except BaseException:
        for _arc_name, _arc_path, tmp_arc, _record in staged:
            with contextlib.suppress(OSError):
                os.unlink(tmp_arc)
        if tmp_receipt is not None:
            with contextlib.suppress(OSError):
                os.unlink(tmp_receipt)
        raise


def uninstall_archives(game_dir: str) -> dict:
    """Strip added key files from the archives named in the receipt, checking
    that each stripped archive matches the original SHA-256 before replacing."""
    rec_path = receipt_path(game_dir)
    if not os.path.isfile(rec_path):
        raise InstallError(f"no receipt at {rec_path}; nothing to uninstall")
    try:
        with open(rec_path, "r", encoding="utf-8") as fh:
            receipt = json.load(fh)
    except (OSError, ValueError) as exc:
        raise InstallError(f"unreadable receipt {rec_path}: {exc}") from None

    archives = receipt.get("archives")
    if not isinstance(archives, dict) or not archives:
        raise InstallError(f"malformed receipt {rec_path}: missing 'archives'")

    # Parse and pre-check every archive before touching anything.
    plan: list[tuple[str, str, mpq_write.Addition]] = []
    for arc_name, rec_data in archives.items():
        if os.path.basename(arc_name) != arc_name:
            raise InstallError(f"malformed archive name in receipt: {arc_name!r}")
        arc_path = os.path.join(game_dir, arc_name)
        if os.path.islink(arc_path):
            raise InstallError(f"{arc_path} is a symbolic link; refusing to modify")
        if not os.path.isfile(arc_path):
            raise InstallError(f"{arc_path} is missing")
        try:
            record = mpq_write.Addition.from_dict(arc_path, rec_data)
            mpq_write.stripped_sha256(arc_path, record)
        except mpq_write.MpqWriteError as exc:
            raise InstallError(f"{arc_name}: {exc}") from None
        plan.append((arc_name, arc_path, record))

    # Strip each archive into a temp copy and verify its SHA-256 before replacing.
    staged: list[tuple[str, str, str, mpq_write.Addition]] = []
    try:
        for arc_name, arc_path, record in plan:
            tmp_arc = _clone_to_temp(arc_path, game_dir, arc_name)
            try:
                mpq_write.strip(tmp_arc, record)
                got_sha = _sha256_path(tmp_arc)
                if got_sha != record.original.sha256:
                    raise InstallError(
                        f"{arc_name}: stripped SHA-256 {got_sha} != original "
                        f"{record.original.sha256}; refusing to replace")
            except BaseException:
                with contextlib.suppress(OSError):
                    os.unlink(tmp_arc)
                raise
            staged.append((arc_name, arc_path, tmp_arc, record))

        for _arc_name, arc_path, tmp_arc, _record in staged:
            os.replace(tmp_arc, arc_path)
        os.unlink(rec_path)
        return receipt
    except BaseException:
        for _arc_name, _arc_path, tmp_arc, _record in staged:
            with contextlib.suppress(OSError):
                os.unlink(tmp_arc)
        raise


def install(game_dir: str, classic: str, expansion: str | None,
            owner: str | None = None, loose_direct: bool = False,
            replace: bool = False) -> dict | None:
    if loose_direct:
        install_loose(game_dir, classic, expansion, owner)
        return None
    return install_archives(game_dir, classic, expansion, owner, replace=replace)


def read_installed(game_dir: str) -> dict:
    """Decode every installed key from the game's archives and/or loose files.
    Values are payload bytes or None; 'sources' records where each came from;
    a present entry that fails to decode adds a message to 'errors'."""
    found: dict = {
        "classic": None, "expansion": None, "owner": None,
        "sources": {}, "errors": [],
    }
    # 1. Retail archive paths (d2sfx.mpq, d2char.mpq)
    opened: dict[str, mpq.MpqArchive | None] = {}
    for slot, arc_name, inner_path in ARCHIVE_SLOTS:
        if arc_name not in opened:
            arc_path = find_archive(game_dir, arc_name)
            if arc_path and os.path.isfile(arc_path):
                try:
                    with open(arc_path, "rb") as fh:
                        opened[arc_name] = mpq.MpqArchive(fh, arc_path)
                except (OSError, mpq.MpqError):
                    opened[arc_name] = None
            else:
                opened[arc_name] = None
        arc = opened[arc_name]
        if arc is None or arc.find_hash(inner_path) is None:
            continue
        try:
            raw = arc.read(inner_path)
            found[slot] = decode(raw)
            found["sources"][slot] = f"{os.path.basename(arc.name)}:{inner_path}"
        except (OSError, mpq.MpqError, ValueError) as exc:
            found["errors"].append(f"{arc_name}:{inner_path}: {exc}")

    # 2. Loose files (fallback when not found in archives)
    for name, parts in SLOT_FILES:
        if found[name] is not None:
            continue
        path = key_path(game_dir, parts)
        if not os.path.isfile(path):
            continue
        try:
            with open(path, "rb") as fh:
                found[name] = decode(fh.read())
            found["sources"][name] = f"loose:{label(parts)}"
        except (OSError, ValueError) as exc:
            found["errors"].append(f"{label(parts)}: {exc}")
    return found


def _string(payload: bytes | None) -> str:
    return payload.split(b"\0", 1)[0].decode("ascii", "replace") if payload else ""


def mask(text: str) -> str:
    """Everything but the last four characters as asterisks."""
    return "*" * max(0, len(text) - 4) + (text[-4:] if len(text) > 4 else text)


def direct_note(game_dir: str, found: dict | None = None) -> str:
    if found is not None:
        sources = found.get("sources", {})
        if not any(src.startswith("loose:") for src in sources.values()):
            return ""
    state = direct_state(game_dir)
    if state == "on":
        return ""
    what = "has no [FILEIO] DIRECT=1" if state == "off" else "is absent"
    return (f"note: {INI_NAME} {what}: while its MPQ archives are open the game reads "
            "no loose key file (0x418b50 / 0x417f10); 'enable-direct' writes the setting")


# ---- commands ----------------------------------------------------------------


def _noecho(prompt: str) -> str:
    import getpass
    return getpass.getpass(prompt)


def read_keys(stream, classic_only: bool, with_owner: bool = False,
              echo_off: bool = False, optional_owner: bool = True):
    """classic on the first line, expansion on the second, and an optional
    owner name on the third (required when with_owner=True). Both keys accept
    16- or 26-character keys (0x51dfc0). A terminal is read without echo.
    Returns normalised strings or raises KeyShapeError."""
    def one(prompt: str, check):
        line = _noecho(prompt) if echo_off else stream.readline()
        if not line:
            raise KeyShapeError(f"no {prompt.strip(': ')} on input")
        return check(line)
    classic_prompt = ("Classic Diablo II CD key (16 or 26 chars, dashes ok): "
                      if echo_off else "classic key: ")
    exp_prompt = ("Lord of Destruction CD key (16 or 26 chars, dashes ok): "
                  if echo_off else "expansion key: ")
    owner_prompt = ("Owner name (optional, Enter to skip): "
                    if echo_off else "owner name (optional, Enter to skip): ")
    owner_req_prompt = ("Owner name (printed in Battle.net handshake): "
                        if echo_off else "owner name: ")
    classic = one(classic_prompt, lambda s: normalise_key(s, None, check_digit=True))
    expansion = None if classic_only else one(
        exp_prompt, lambda s: normalise_key(s, None, check_digit=True))
    if with_owner:
        owner = one(owner_req_prompt, normalise_owner)
    elif optional_owner:
        line = _noecho(owner_prompt) if echo_off else stream.readline()
        stripped = line.rstrip("\r\n") if line else ""
        owner = normalise_owner(line) if stripped else None
    else:
        owner = None
    return classic, expansion, owner


def cmd_install(args) -> int:
    try:
        if not looks_like_game_dir(args.game_dir) and not (args.loose_direct and args.force):
            raise KeyShapeError(
                f"{args.game_dir} holds neither Game.exe nor an MPQ: not a game folder"
                + (" (use --loose-direct --force to write loose files anyway)"
                   if not args.loose_direct else " (use --force to write here anyway)"))
        classic, expansion, owner = read_keys(
            sys.stdin, args.classic_only, args.owner,
            echo_off=sys.stdin.isatty(), optional_owner=True)
        install(args.game_dir, classic, expansion, owner,
                loose_direct=args.loose_direct, replace=args.replace)
    except (KeyShapeError, InstallError, OSError) as exc:
        print(f"install: {exc}", file=sys.stderr)
        return 2
    if args.loose_direct:
        print(f"installed: classic key -> {label(CLASSIC_FILE)}")
        if expansion is not None:
            print(f"installed: expansion key -> {label(EXPANSION_FILE)}")
        if owner is not None:
            print(f"installed: owner name -> {label(OWNER_FILE)}")
        rc, msg = enable_direct(args.game_dir)
        if rc:
            print(f"install: {msg}", file=sys.stderr)
        else:
            print(f"direct: {msg}")
    else:
        print(f"installed: classic key -> {SFX_ARCHIVE}:{CLASSIC_FALLBACK}")
        if expansion is not None:
            print(f"installed: expansion key -> {CHAR_ARCHIVE}:{EXPANSION_ARCHIVE_PATH}")
        if owner is not None:
            print(f"installed: owner name -> {SFX_ARCHIVE}:{OWNER_FALLBACK}")
        print(f"receipt: {receipt_path(args.game_dir)}")
    return 0


def cmd_uninstall(args) -> int:
    try:
        receipt = uninstall_archives(args.game_dir)
    except (InstallError, OSError) as exc:
        print(f"uninstall: {exc}", file=sys.stderr)
        return 2
    for arc_name, rec in receipt["archives"].items():
        orig = rec["original"]
        print(f"restored: {arc_name} ({orig['size']:,} bytes, sha256 {orig['sha256'][:16]}...)")
    return 0


def cmd_show(args) -> int:
    found = read_installed(args.game_dir)
    for name, _parts in SLOT_FILES:
        text = _string(found[name])
        if found[name] is None:
            print(f"{name}: not installed")
        else:
            src = found["sources"].get(name, "")
            suffix = f" ({src})" if src else ""
            print(f"{name}: " + ("empty" if not text else mask(text)) + suffix)
    for msg in found["errors"]:
        print(f"error: {msg}")
    note = direct_note(args.game_dir, found)
    if note:
        print(note)
    return 1 if found["errors"] else 0


def cmd_verify(args) -> int:
    try:
        classic, expansion, _ = read_keys(
            sys.stdin, args.classic_only, with_owner=False,
            echo_off=sys.stdin.isatty(), optional_owner=False)
    except KeyShapeError as exc:
        print(f"verify: {exc}", file=sys.stderr)
        return 2
    found = read_installed(args.game_dir)
    ok = True
    checks = [("classic", classic)]
    if expansion is not None:
        checks.append(("expansion", expansion))
    for name, want in checks:
        have = _string(found[name])
        if found[name] is None:
            print(f"{name}: NOT INSTALLED")
            ok = False
        elif have == want:
            print(f"{name}: OK {mask(want)}")
        else:
            print(f"{name}: MISMATCH (installed {mask(have)})")
            ok = False
    for msg in found["errors"]:
        print(f"error: {msg}")
        ok = False
    note = direct_note(args.game_dir, found)
    if note:
        print(note)
    return 0 if ok else 1


def cmd_enable_direct(args) -> int:
    rc, msg = enable_direct(args.game_dir)
    print(("enable-direct: " if rc else "") + msg, file=sys.stderr if rc else sys.stdout)
    return rc


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Diablo II 1.14d CD-key installer")
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("install", "uninstall", "show", "verify", "enable-direct"):
        p = sub.add_parser(name)
        p.add_argument("--game-dir", required=True)
        if name == "install":
            p.add_argument("--classic-only", action="store_true",
                           help="install only the classic key (into d2sfx.mpq)")
            p.add_argument("--owner", action="store_true",
                           help="require the owner name (third input line)")
            p.add_argument("--replace", action="store_true",
                           help="uninstall any previously installed keys first, restoring original SHA-256")
            p.add_argument("--loose-direct", action="store_true",
                           help="non-retail fallback: write loose files and D2.ini DIRECT=1")
            p.add_argument("--force", action="store_true",
                           help="with --loose-direct, write even if the folder holds no Game.exe or MPQ")
        elif name == "verify":
            p.add_argument("--classic-only", action="store_true",
                           help="verify only the classic key")
    args = ap.parse_args(argv)
    return {"install": cmd_install, "uninstall": cmd_uninstall,
            "show": cmd_show, "verify": cmd_verify,
            "enable-direct": cmd_enable_direct}[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
