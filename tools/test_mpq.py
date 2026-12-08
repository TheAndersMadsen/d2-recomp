#!/usr/bin/env python3
"""
test_mpq.py — self-tests for tools/mpq.py (run: python3 tools/test_mpq.py)

Coverage:
  1. crypt table determinism + HashString properties
  2. encrypt/decrypt round trip (inverse property)
  3. explode(): literal-only and match-using hand-built PKWARE DCL streams
  4. decompress_masked(): zlib / bzip2 / stored / unsupported-mask errors
  5. full archive round trip: tiny MPQ v1 + v2 built with build_test_mpq()
     (stored file, zlib single-unit file, encrypted+key-adjusted single-unit
     file) — prefix junk before the header to exercise header search
     plus independently constructed stored/single/multi-sector encrypted
     odd-byte units, sector CRC offsets, and malformed layout rejection
  6. scan-pe finds the archive embedded in a fake PE
  7. build_mpq() writer round trip; explode(expected_size) zero-fill;
     BNUpdate patch wrapper + delta envelope; patch.lst grammar;
     chain-walk resolution (all synthetic)

NOTE on test vectors: no authoritative published table of
HashString("(listfile)", 3) style constants was found in the in-repo
references, so crypt/hash correctness is asserted by (a) internal
consistency (encrypt==decrypt^-1) and (b) empirically against real
Blizzard archives (the hash-table sanity check in MpqArchive rejects
wrong keys, so a successful `list` of an official MPQ is a strong
end-to-end vector). See docs/research/mpq-notes.md.
"""

from __future__ import annotations

import io
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mpq  # noqa: E402

from mpq import (  # noqa: E402
    FLAG_COMPRESS, FLAG_ENCRYPTED, FLAG_EXISTS, FLAG_IMPLODE,
    FLAG_KEY_ADJUSTED, FLAG_SECTOR_CRC, FLAG_SINGLE_UNIT, MpqArchive, MpqError,
    build_test_mpq, crypt_table, decrypt_words, decompress_masked,
    encrypt_words, explode, hash_string,
)

FAILURES = []


def check(name, cond, detail=""):
    status = "ok  " if cond else "FAIL"
    print(f"[{status}] {name}" + (f"  ({detail})" if detail and not cond else ""))
    if not cond:
        FAILURES.append(name)


# ---------------------------------------------------------------------------
# 1. crypt table + HashString
# ---------------------------------------------------------------------------
t1 = crypt_table()
check("crypt table size 0x500", len(t1) == 0x500)
check("crypt table deterministic", crypt_table() is t1)
check("crypt values fit 32 bits", all(0 <= v <= 0xFFFFFFFF for v in t1))

# same name hashes identically regardless of case (MPQ names are case-folded)
check("HashString case-insensitive",
      hash_string("(Listfile)", 3) == hash_string("(LISTFILE)", 3)
      == hash_string("(listfile)", 3))
# different hash types give different values
check("HashString types differ",
      len({hash_string("game.exe", t) for t in range(4)}) == 4)
# cross-check vs an independent inline re-implementation of the algorithm
def _ref_hash(s, typ):
    tb = crypt_table()
    s1, s2 = 0x7FED7FED, 0xEEEEEEEE
    for ch in s.upper().encode("latin-1"):
        s1 = (tb[(typ * 0x100) + ch] ^ (s1 + s2)) & 0xFFFFFFFF
        s2 = (ch + s1 + s2 + (s2 << 5) + 3) & 0xFFFFFFFF
    return s1
check("HashString matches inline reference impl",
      all(hash_string(s, t) == _ref_hash(s, t)
          for s in ["(listfile)", "Game.exe", "data\\global\\items.xls", ""]
          for t in range(4)))
# recorded values (self-consistency documentation, not external vectors)
print(f"       info: HashString(\"(hash table)\",3)=0x{hash_string('(hash table)', 3):08X} "
      f"(block table)=0x{hash_string('(block table)', 3):08X}")

# ---------------------------------------------------------------------------
# 2. encrypt/decrypt inverse property
# ---------------------------------------------------------------------------
words = [0x1A2B3C4D, 0x00000000, 0xFFFFFFFF, 0xDEADBEEF, 0x10500, 7]
for seed in [0, 1, 0xEEEEEEEE, hash_string("(block table)", 3)]:
    enc = encrypt_words(words, seed)
    check(f"encrypt/decrypt round trip seed=0x{seed:08X}",
          decrypt_words(enc, seed) == words)

# ---------------------------------------------------------------------------
# 3. explode(): hand-built PKWARE DCL streams (binary mode)
# ---------------------------------------------------------------------------
def _bit_writer():
    acc = {"buf": bytearray(), "cur": 0, "n": 0}

    def put(value, nbits):
        for i in range(nbits):
            bit = (value >> i) & 1
            acc["cur"] |= bit << acc["n"]
            acc["n"] += 1
            if acc["n"] == 8:
                acc["buf"].append(acc["cur"])
                acc["cur"], acc["n"] = 0, 0

    def done():
        if acc["n"]:
            acc["buf"].append(acc["cur"])
        return bytes(acc["buf"])

    return put, done


def implode_stream(items, dsize_bits=4):
    """Build a CMP_BINARY implode stream: ('lit', byte) or ('match', len, dist).

    Match framing per the public algorithm: 1 flag bit, then LenBits[code]
    pattern bits (value = LenCode[code] low bits) which the decoder looks
    up in an 8-bit table, then ExLenBits extra length bits, then
    DistBits[pos] pattern bits, then 2|dsize_bits low distance bits.
    """
    put, done = _bit_writer()
    put(0, 8)   # ctype = CMP_BINARY
    put(dsize_bits, 8)
    for item in items:
        if item[0] == "lit":
            put(0, 1)               # literal flag
            put(item[1], 8)
            continue
        _, length, dist = item
        # len = LenBase[code] + extra + 2  =>  code = len - 2 (for len 3..10)
        length_code = length - 2
        extra_bits = mpq._EXPLODE_EX_LEN_BITS[length_code]
        base_extra = (length - 2) - mpq._EXPLODE_LEN_BASE[length_code]
        put(1, 1)                                   # match flag
        put(mpq._EXPLODE_LEN_CODE[length_code]
            & ((1 << mpq._EXPLODE_LEN_BITS[length_code]) - 1),
            mpq._EXPLODE_LEN_BITS[length_code])
        if extra_bits:
            put(base_extra, extra_bits)
        low_bits = 2 if length == 2 else dsize_bits
        pos = (dist - 1) >> low_bits
        put(mpq._EXPLODE_DIST_CODE[pos]
            & ((1 << mpq._EXPLODE_DIST_BITS[pos]) - 1),
            mpq._EXPLODE_DIST_BITS[pos])
        put((dist - 1) & ((1 << low_bits) - 1), low_bits)
    put(1, 1)   # end-of-stream: length code 15 (pattern 0x00, 7 bits) + 0xFF
    put(mpq._EXPLODE_LEN_CODE[15]
        & ((1 << mpq._EXPLODE_LEN_BITS[15]) - 1),
        mpq._EXPLODE_LEN_BITS[15])
    put(0xFF, mpq._EXPLODE_EX_LEN_BITS[15])
    return done()


out = explode(implode_stream([("lit", 0x41), ("lit", 0x42), ("lit", 0x00)]))
check("explode literal-only stream", out == b"AB\x00", repr(out))

out = explode(implode_stream([("lit", 0x41), ("match", 3, 1)]))
check("explode match stream (A + len3,dist1 -> AAAA)", out == b"AAAA", repr(out))

out = explode(implode_stream(
    [("lit", 0x68), ("lit", 0x69), ("match", 4, 2)]))
check("explode overlapping match", out == b"hihihi", repr(out))

try:
    explode(b"\x00\x02")  # too short
    check("explode rejects short stream", False)
except MpqError:
    check("explode rejects short stream", True)

# ---------------------------------------------------------------------------
# 4. decompress_masked()
# ---------------------------------------------------------------------------
raw = b"hello hello hello, masked decompression world!" * 4
z = b"\x02" + zlib.compress(raw)
check("mask 0x02 zlib", decompress_masked(z, len(raw)) == raw)
check("mask 0x00 stored", decompress_masked(b"\x00" + raw, len(raw)) == raw)
try:
    decompress_masked(b"\x00" + raw[:-1], len(raw))
    check("stored size mismatch raises", False)
except MpqError:
    check("stored size mismatch raises", True)
try:
    decompress_masked(b"\x01junk", 10)
    check("huffman mask raises NotImplementedError", False)
except NotImplementedError:
    check("huffman mask raises NotImplementedError", True)
try:
    decompress_masked(b"\x40junk", 10)
    check("adpcm mask raises NotImplementedError", False)
except NotImplementedError:
    check("adpcm mask raises NotImplementedError", True)

# bzip2 path (only if a bzip2 stream is at hand — compress via bz2 stdlib)
import bz2 as _bz2
check("mask 0x10 bzip2",
      decompress_masked(b"\x10" + _bz2.compress(raw), len(raw)) == raw)

# explode via mask 0x08
check("mask 0x08 pkware",
      decompress_masked(b"\x08" + implode_stream([("lit", 0x41)]), 1) == b"A")

# ---------------------------------------------------------------------------
# 5. archive round trips (v1 + v2, junk prefix, encrypted tables)
# ---------------------------------------------------------------------------
def round_trip(version):
    stored = b"STORED FILE CONTENTS 1234567890" * 3
    zdata = b"zlib compressed single unit " * 100
    # Large single unit: build_test_mpq always sets SINGLE_UNIT.
    import random
    rng = random.Random(114)
    sec = bytearray(rng.getrandbits(8) for _ in range(3 * 8192 + 11))
    multi = bytes(sec)

    files = [
        ("stored.txt", stored, FLAG_EXISTS, None),
        ("zlib.txt", zdata, FLAG_EXISTS, "zlib"),
        ("data\\enc.bin", multi, FLAG_EXISTS | FLAG_ENCRYPTED | FLAG_KEY_ADJUSTED, None),
    ]
    blob = build_test_mpq(files, version=version, header_at=0x200,
                          prefix=b"MZ" + b"\x90" * 0x1E)
    a = MpqArchive(io.BytesIO(blob), f"<test v{version}>")
    names = sorted(n for n, _ in a.files())
    check(f"v{version}: listfile-less listing falls back to block N",
          names == ["block 0", "block 1", "block 2"], str(names))
    check(f"v{version}: stored round trip", a.read("stored.txt") == stored)
    check(f"v{version}: zlib single-unit round trip",
          a.read("zlib.txt") == zdata)
    check(f"v{version}: encrypted+key-adjusted single-unit round trip",
          a.read("data\\enc.bin") == multi)
    try:
        a.read("missing.txt")
        check(f"v{version}: missing file raises", False)
    except MpqError:
        check(f"v{version}: missing file raises", True)


for v in (1, 2):
    round_trip(v)

# v2 header detection when hi-words are zero
blob = build_test_mpq([("x", b"hi", FLAG_EXISTS, None)], version=2)
a = MpqArchive(io.BytesIO(blob))
check("v2 archive format_version == 1", a.format_version == 1)
check("v2 hash/block pos64 combine", a.hash_pos64 == a.hash_table_pos)

# These archive fixtures do not use build_test_mpq, encrypt_words, or the
# production crypt table. The independent encoder follows the public MPQ
# dword algorithm and leaves incomplete words plain. Thus a reader/writer
# pair sharing the former padded-tail bug cannot make these tests pass.
def _fixture_crypt_table():
    values = [0] * 1280
    state = 0x100001
    for byte in range(256):
        for band in range(5):
            state = (125 * state + 3) % 0x2AAAAB
            high = (state & 0xFFFF) * 65536
            state = (125 * state + 3) % 0x2AAAAB
            values[256 * band + byte] = high | (state & 0xFFFF)
    return values


_FIXTURE_CRYPT = _fixture_crypt_table()


def _fixture_hash(name, kind):
    first, second = 0x7FED7FED, 0xEEEEEEEE
    for byte in name.upper().encode("latin-1"):
        first = (_FIXTURE_CRYPT[256 * kind + byte] ^ (first + second)) & 0xFFFFFFFF
        second = (byte + first + 33 * second + 3) & 0xFFFFFFFF
    return first


def _fixture_encrypt(data, key):
    encoded = bytearray(data)
    second = 0xEEEEEEEE
    for pos in range(0, len(data) - 3, 4):
        value = int.from_bytes(data[pos:pos + 4], "little")
        second = (second + _FIXTURE_CRYPT[1024 + (key & 255)]) & 0xFFFFFFFF
        cipher = value ^ ((key + second) & 0xFFFFFFFF)
        encoded[pos:pos + 4] = cipher.to_bytes(4, "little")
        key = (((~key << 21) + 0x11111111) | (key >> 11)) & 0xFFFFFFFF
        second = (value + 33 * second + 3) & 0xFFFFFFFF
    return bytes(encoded)


_FIXTURE_NAME = "synthetic\\tail.bin"


def _fixture_key(fsize, flags):
    key = _fixture_hash("tail.bin", 3)
    return ((key + 32) ^ fsize) & 0xFFFFFFFF if flags & FLAG_KEY_ADJUSTED else key


def _fixture_archive(payload, fsize, flags):
    """One-file MPQ v1, 512-byte sectors, no listfile or external data."""
    flags |= FLAG_EXISTS
    block_pos = 32 + len(payload)
    hash_pos = block_pos + 16
    block = struct.pack("<IIII", 32, len(payload), fsize, flags)
    entry = struct.pack("<IIII", _fixture_hash(_FIXTURE_NAME, 1),
                        _fixture_hash(_FIXTURE_NAME, 2), 0, 0)
    header = b"MPQ\x1a" + struct.pack("<IIHHIIII", 32, hash_pos + 16,
                                   0, 0, hash_pos, block_pos, 1, 1)
    return (header + payload
            + _fixture_encrypt(block, _fixture_hash("(block table)", 3))
            + _fixture_encrypt(entry, _fixture_hash("(hash table)", 3)))


def _fixture_read(payload, fsize, flags):
    return MpqArchive(_fixture_archive(payload, fsize, flags)).read(_FIXTURE_NAME)


def _fixture_sectors(units, fsize, flags, crc=b""):
    count = len(units) + 1 + bool(flags & FLAG_SECTOR_CRC)
    offsets = [4 * count]
    for unit in units:
        offsets.append(offsets[-1] + len(unit))
    if flags & FLAG_SECTOR_CRC:
        offsets.append(offsets[-1] + len(crc))
    table = struct.pack("<%dI" % count, *offsets)
    if flags & FLAG_ENCRYPTED:
        key = _fixture_key(fsize, flags)
        table = _fixture_encrypt(table, (key - 1) & 0xFFFFFFFF)
        units = [_fixture_encrypt(unit, (key + i) & 0xFFFFFFFF)
                 for i, unit in enumerate(units)]
    return table + b"".join(units) + crc


encflags = FLAG_ENCRYPTED | FLAG_KEY_ADJUSTED
for tail in (1, 2, 3):
    data = bytes(range(12 + tail))
    flags = encflags | FLAG_SINGLE_UNIT
    encrypted = _fixture_encrypt(data, _fixture_key(len(data), flags))
    check(f"independent encrypted stored single unit: {tail} tail bytes",
          encrypted[-tail:] == data[-tail:]
          and _fixture_read(encrypted, len(data), flags) == data)

    data = bytes(range(256)) * 2 + b"XYZ"[:tail]
    key = _fixture_key(len(data), encflags)
    encrypted = (_fixture_encrypt(data[:512], key)
                 + _fixture_encrypt(data[512:], (key + 1) & 0xFFFFFFFF))
    check(f"independent encrypted stored sectors: {tail} tail bytes",
          _fixture_read(encrypted, len(data), encflags) == data)

    # The test helper must also preserve a real stored unit's tail/size.
    data = bytes(range(12 + tail))
    archive = MpqArchive(build_test_mpq([(_FIXTURE_NAME, data, encflags, None)]))
    block = archive.blocks[0]
    pos = archive.header_offset + block.offset
    check(f"build_test_mpq leaves {tail} tail bytes plain without padding",
          block.csize == len(data)
          and archive.data[pos + len(data) - tail:pos + len(data)] == data[-tail:])

for size in (1, 2, 3):
    data = b"XYZ"[:size]
    check(f"independent encrypted tiny stored unit: {size} bytes",
          _fixture_read(data, size, encflags | FLAG_SINGLE_UNIT) == data)

# Find three compressible synthetic units with 1, 2 and 3 leftover bytes.
# stdlib zlib supplies compression independently of the production writer.
single_units = {}
sector_units = {}
for extra in range(128):
    data = b"independent compressed unit " * 40 + bytes(range(extra))
    unit = b"\x02" + zlib.compress(data)
    if len(unit) % 4:
        single_units.setdefault(len(unit) % 4, (data, unit))
    data = b"A" * (512 - extra) + bytes(range(extra))
    unit = b"\x02" + zlib.compress(data)
    if len(unit) % 4:
        sector_units.setdefault(len(unit) % 4, (data, unit))
check("independent zlib fixtures cover all three partial dwords",
      set(single_units) == set(sector_units) == {1, 2, 3})
for tail, (data, unit) in sorted(single_units.items()):
    flags = encflags | FLAG_SINGLE_UNIT | FLAG_COMPRESS
    encrypted = _fixture_encrypt(unit, _fixture_key(len(data), flags))
    check(f"independent encrypted compressed single unit: {tail} tail bytes",
          _fixture_read(encrypted, len(data), flags) == data)

data = b"".join(sector_units[tail][0] for tail in (1, 2, 3)) + b"END"
units = [sector_units[tail][1] for tail in (1, 2, 3)] + [b"END"]
flags = encflags | FLAG_COMPRESS
payload = _fixture_sectors(units, len(data), flags)
check("independent encrypted compressed sectors: all partial dwords + stored tail",
      _fixture_read(payload, len(data), flags) == data)

# The CRC payload holds Adler-32 values of stored sectors before encryption
# (StormLib SFileAddFile.cpp). The reader consumes data sectors only.
crc = struct.pack("<%dI" % len(units),
                  *(zlib.adler32(unit, 0) & 0xFFFFFFFF for unit in units))
for encrypted in (False, True):
    flags = FLAG_COMPRESS | FLAG_SECTOR_CRC | (encflags if encrypted else 0)
    payload = _fixture_sectors(units, len(data), flags, crc)
    check(f"independent sector CRC offsets ({'encrypted' if encrypted else 'plain'})",
          _fixture_read(payload, len(data), flags) == data)

flags = FLAG_COMPRESS | FLAG_SECTOR_CRC
payload = _fixture_sectors(units, len(data), flags)
check("sector CRC extra offset allows empty checksum payload",
      _fixture_read(payload, len(data), flags) == data)

flags = encflags | FLAG_COMPRESS | FLAG_SECTOR_CRC
crc = struct.pack("<I", zlib.adler32(sector_units[1][1], 0) & 0xFFFFFFFF)
payload = _fixture_sectors([sector_units[1][1]], 512, flags, crc)
check("independent single-sector CRC offset table",
      _fixture_read(payload, 512, flags) == sector_units[1][0])

bad_layouts = [
    (b"\x00", 1024, FLAG_COMPRESS, "truncated offset table"),
    (b"short", 512, 0, "truncated stored data"),
    (struct.pack("<III", 12, 600, 599) + b"A" * 1024,
     1024, FLAG_COMPRESS, "decreasing sector offsets"),
    (struct.pack("<III", 12, 524, 2000) + b"A" * 1024,
     1024, FLAG_COMPRESS, "sector offset beyond block"),
    (struct.pack("<III", 12, 600, 1050) + b"A" * 1024,
     1024, FLAG_COMPRESS, "offset into adjacent archive table"),
    (struct.pack("<III", 8, 12, 12) + b"ABCD",
     512, FLAG_COMPRESS | FLAG_SECTOR_CRC, "missing CRC offset word"),
    (struct.pack("<IIII", 16, 528, 1040, 1041) + b"A" * 1024,
     1024, FLAG_COMPRESS | FLAG_SECTOR_CRC, "CRC offset beyond block"),
    (struct.pack("<IIII", 16, 528, 1040, 1039) + b"A" * 1024,
     1024, FLAG_COMPRESS | FLAG_SECTOR_CRC, "decreasing CRC offset"),
]
for payload, size, flags, label in bad_layouts:
    try:
        _fixture_read(payload, size, flags)
        check(f"malformed archive rejects {label}", False)
    except MpqError:
        check(f"malformed archive rejects {label}", True)

# ---------------------------------------------------------------------------
# 6. scan-pe finds an embedded archive
# ---------------------------------------------------------------------------
blob = build_test_mpq([("y", b"inner", FLAG_EXISTS, None)], version=1,
                      header_at=0x200, prefix=b"MZ" + b"\x00" * 0x1FE)
fake_pe = b"\x00" * 0x1000 + b"MZ" + b"\x00" * 0x1000 + blob + b"\x00" * 0x40
hits = MpqArchive.find_header_offsets(fake_pe)
check("scan-pe finds embedded header", len(hits) == 1 and fake_pe[hits[0]:hits[0]+4] == b"MPQ\x1a",
      str([hex(h) for h in hits]))
if hits:
    a = MpqArchive(fake_pe, "<embedded>")
    check("embedded archive readable", a.read("y") == b"inner")
    check("embedded block offsets are header-relative", a.header_offset == hits[0])

# ---------------------------------------------------------------------------
# 7. build_mpq() writer: round trip through the reader
# ---------------------------------------------------------------------------
files = [("data\\global\\excel\\armor.txt", b"col\tsome armor rows\r\n" * 40),
         ("B.bin", bytes(range(256)) * 3),
         ("Plain.txt", b"hello world"),
         ("w\xfcrt.txt".encode("latin-1").decode("latin-1"), b"latin1 name")]
blob = mpq.build_mpq(files)
a = MpqArchive(io.BytesIO(blob), "<build_mpq>")
for name, data in files:
    check(f"build_mpq round trip: {name!r}", a.read(name) == data)
lf = a.read("(listfile)").decode("latin-1")
check("build_mpq wrote a (listfile) with every name",
      all(name in lf for name, _ in files))
many = [(f"file\\{i:03d}.bin", bytes([i % 256]) * (i + 1)) for i in range(300)]
a2 = MpqArchive(io.BytesIO(mpq.build_mpq(many)), "<build_mpq many>")
check("build_mpq: 300 files survive hash-table pressure",
      all(a2.read(n) == d for n, d in many))

# ---------------------------------------------------------------------------
# 8. explode(expected_size): exhausted stream zero-fills (Blizzard encoders
#    omit the end-of-stream code; the zeroed bit buffer decodes 0x00s)
# ---------------------------------------------------------------------------
good = implode_stream([("lit", 0x41), ("lit", 0x42)])
check("explode truncated stream + expected_size zero-fills",
      explode(good[:-2], 5) == b"AB\x00\x00\x00", repr(explode(good[:-2], 5)))
check("explode truncated stream without expected_size returns short",
      explode(good[:-2]) == b"AB")

# ---------------------------------------------------------------------------
# 9. BNUpdate 24-byte patch wrapper (synthetic)
# ---------------------------------------------------------------------------
payload = b"MZ" + b"\x90" * 62 + b"fake pe bytes"
ft = 131091949448074912
full_raw = (b"\x18\x00" + struct.pack("<HIII", 0x0104, 0, 0, len(payload))
            + struct.pack("<Q", ft) + payload)
h = mpq.parse_patch_header(full_raw)
check("patch header: full entry parsed",
      h.is_full and h.result_size == len(payload) and h.payload == payload
      and h.src_crc32 == 0 and h.src_size == 0 and h.filetime == ft)
delta_body = struct.pack("<II", 2, 1) + b"AB\x05"    # 2B ctrl, 1B diff
delta_raw = (b"\x18\x00" + struct.pack("<HIII", 0x0004, 0xDEADBEEF, 1234,
                                       4096) + struct.pack("<Q", 99)
             + delta_body)
h = mpq.parse_patch_header(delta_raw)
check("patch header: delta entry parsed",
      not h.is_full and h.src_crc32 == 0xDEADBEEF and h.src_size == 1234
      and h.result_size == 4096 and h.payload == delta_body)
for bad_raw, why in [(b"MZ" + full_raw[2:], "wrong magic"),
                     (full_raw[:20], "too short"),
                     (b"\x18\x00" + struct.pack(
                         "<HIII", 0x0104, 0, 0, len(payload) + 1)
                      + struct.pack("<Q", ft) + payload, "size mismatch")]:
    try:
        mpq.parse_patch_header(bad_raw)
        check(f"patch header rejects {why}", False)
    except MpqError:
        check(f"patch header rejects {why}", True)

# ---------------------------------------------------------------------------
# 10. split_bsdelta(): envelope ctrl_len/diff_len + streams
# ---------------------------------------------------------------------------
ctrl, diff, extra = mpq.split_bsdelta(delta_body)
check("split_bsdelta splits ctrl/diff", ctrl == b"AB" and diff == b"\x05"
      and extra == b"", repr((ctrl, diff, extra)))
ctrl, diff, extra = mpq.split_bsdelta(delta_body + b"XY")
check("split_bsdelta reports trailing extra stream", extra == b"XY")
for bad in [b"\x01\x02", b"\xff\xff\xff\xff" + b"x" * 8]:
    try:
        mpq.split_bsdelta(bad)
        check("split_bsdelta rejects bad envelope", False)
    except MpqError:
        check("split_bsdelta rejects bad envelope", True)

# ---------------------------------------------------------------------------
# 11. intake.parse_patch_lst(): grammar incl. corruption from the wild
# ---------------------------------------------------------------------------
import intake  # noqa: E402

sample = (b"data\\global\\excel\\armor.bin;armor.bin;0x0\r\n"
          b"Game.exe;Game.exe\r\n"
          b"data\\bad\\x.dcc;x.d..dcc;0x0\r\n"          # flat corrupt but parses
          b"data\\bad\\y.dcc;;0x0\r\n"                  # empty flat -> bad
          b"a\\b.dcc;flat;extra;0x0\r\n"                # merged line -> bad
          b"*\r\n"
          b"after\\star.txt;after.txt;0x0\r\n"          # must be ignored
          b"\x00\r\n")
lines, bad = intake.parse_patch_lst(sample, "t")
check("patch.lst: data/loose lines parsed in order",
      [(t, f) for _i, t, f in lines] ==
      [("data\\global\\excel\\armor.bin", "armor.bin"),
       ("Game.exe", "Game.exe"),
       ("data\\bad\\x.dcc", "x.d..dcc")], str(lines))
check("patch.lst: corrupt lines reported with reasons",
      len(bad) == 2 and all("expected" in r for _i, _l, r in bad), str(bad))
check("patch.lst: '*' terminates parsing", len(lines) == 3)

# ---------------------------------------------------------------------------
# 12. intake.walk_chains(): resolution rules on synthetic payloads
# ---------------------------------------------------------------------------
def hdr(full, payload, crc=0, size=0, result=None):
    return mpq.PatchHeader(0x0104 if full else 0x0004, full, crc, size,
                           len(payload) if result is None else result,
                           0, payload)

BASE = b"1.14b content of file"
payloads = {
    "fullA": hdr(True, b"AAAA-final"),
    "deltaA": hdr(False, b"dz", crc=zlib.crc32(b"old A") & 0xFFFFFFFF,
                  size=5, result=9),
    "fullGame": hdr(True, b"lod-game"),
    "fullGameCl": hdr(True, b"classic-game"),
    "deltaOnly": hdr(False, b"dz", crc=0x11111111, size=3, result=7),
}
patch_data = {"classic": ([], [], payloads, []),
              "LoD": ([], [], payloads, [])}
ordered = {
    "data\\a.bin": [("classic:L1", "deltaA"), ("classic:L2", "fullA"),
                    ("LoD:L1", "fullA")],
    "Game.exe": [("classic:L10", "fullGameCl"), ("LoD:L10", "fullGame")],
    "data\\b.bin": [("classic:L20", "deltaOnly")],
    "data\\c.bin": [("classic:L30", "missingFlat")],
}
source_of = lambda p: BASE if p in ("data\\c.bin", "data\\b.bin") else (
    b"old A" if p == "data\\a.bin" else None)
source_copies = lambda p: [("patch_d2@1.14b", source_of(p))] \
    if source_of(p) is not None else []
mpq_f, loose_f, st, dlog = intake.walk_chains(
    ordered, patch_data, source_of, source_copies)
check("walk: full beats delta in the same chain",
      mpq_f["data\\a.bin"] == b"AAAA-final")
check("walk: LoD full wins over classic full (later line)",
      loose_f["Game.exe"] == b"lod-game")
check("walk: delta-only target falls back to 1.14b content",
      mpq_f["data\\b.bin"] == BASE and st["fallback_base"] == 2,
      f"{st}")
check("walk: matching delta source is detected (logged) even if skipped",
      any("IDENTIFIED" in l for l in dlog) and st["delta_identified"] == 1)
check("walk: missing flat is logged, target still resolved",
      mpq_f["data\\c.bin"] == BASE
      and any("missingFlat" in l for l in dlog))
check("walk: stats count full steps", st["full"] == 4, str(st))

unresolved = {"data\\x.bin": [("classic:L1", "deltaOnly")]}
mpq_x, loose_x, _st, dlog_x = intake.walk_chains(
    unresolved, patch_data, lambda p: None, lambda p: [])
check("walk: no payload + no source -> unresolved, omitted",
      "data\\x.bin" not in mpq_x
      and any("UNRESOLVED" in l for l in dlog_x))

# ---------------------------------------------------------------------------
# 13. BNUpdate delta program decoder (bsdelta_apply) — synthetic streams
#     with known operands, plus malformed-stream negatives. Semantics per
#     BNUpdate.exe 2.72 apply code; see tools/mpq.py bsdelta_apply.
# ---------------------------------------------------------------------------
def bsdelta_payload(ctrl, diff):
    """Envelope a (ctrl, diff) stream pair the way a delta payload does."""
    return struct.pack("<II", len(ctrl), len(diff)) + ctrl + diff


def op_copy(size, seek=b""):
    """Copy op (0x4000) with an optional pre-encoded seek operand."""
    return struct.pack("<H", 0x4000 | size) + seek


def op_add(size, seek=b""):
    """Running-add op (0x8000)."""
    return struct.pack("<H", 0x8000 | size) + seek


def op_zero(size):
    """Zero-fill op (0xC000)."""
    return struct.pack("<H", 0xC000 | size)


def op_lit(data):
    """Literal op (0x0000): u16 length + raw bytes."""
    return struct.pack("<H", len(data)) + data


def sv1(val):
    """1-byte signed seek: 6-bit magnitude, bit6 sign, bit7 clear."""
    assert -64 <= val < 64
    return bytes([(val & 0x3F) | (0x40 if val < 0 else 0)])


def sv2(val):
    """2-byte signed seek: 14-bit value, b0 in 0x80..0xBF."""
    assert -8192 <= val < 8192
    v = val & 0x3FFF
    return bytes([0x80 | (v & 0x3F), (v >> 6) & 0xFF])


def sv3(val):
    """3-byte signed seek: 21-bit value, b0 in 0xC0..0xDF."""
    assert -1048576 <= val < 1048576
    v = val & 0x1FFFFF
    return bytes([0xC0 | (v & 0x1F), (v >> 5) & 0xFF, (v >> 13) & 0xFF])


def sv4(val):
    """4-byte signed seek: 29-bit value, b0 in 0xE0..0xFF."""
    assert -268435456 <= val < 268435456
    v = val & 0x1FFFFFFF
    return bytes([0xE0 | (v & 0x1F), (v >> 5) & 0xFF, (v >> 13) & 0xFF,
                  (v >> 21) & 0xFF])


def uv(val):
    """Unsigned operand (interpreter 2), smallest width class."""
    assert 0 <= val < 16384
    if val < 128:
        return bytes([val])
    return bytes([0x80 | (val & 0x3F), (val >> 6) & 0xFF])


src = b"Alpha\tOne\r\nBeta\tTwo\r\nGamma\tThree\r\n"      # 34 bytes

out = mpq.bsdelta_apply(src, bsdelta_payload(op_copy(34, sv1(0))
                                             + op_lit(b"tail\r\n"), b""), 40)
check("bsdelta: copy-prefix + literal program",
      out == src + b"tail\r\n", repr(out))

ctrl = (op_copy(11, sv1(0))            # "Alpha\tOne\r\n"
        + op_lit(b"Uno")               # inserted edit
        + op_copy(3, sv1(2))           # "Uno" moved spos to 14; +2 -> "Two"
        + op_lit(b"\r\n"))
out = mpq.bsdelta_apply(src, bsdelta_payload(ctrl, b""), 19)
check("bsdelta: copy/lit/positive-seek program",
      out == b"Alpha\tOne\r\nUnoTwo\r\n", repr(out))

ctrl = (op_copy(11, sv1(0)) + op_lit(b"Uno") + op_copy(3, sv1(-14))
        + op_lit(b"\r\n"))
out = mpq.bsdelta_apply(src, bsdelta_payload(ctrl, b""), 19)
check("bsdelta: negative seek re-copies from the region start",
      out == b"Alpha\tOne\r\nUnoAlp\r\n", repr(out))

ctrl = op_copy(6, sv1(0)) + op_zero(3) + op_lit(b"!")
out = mpq.bsdelta_apply(src, bsdelta_payload(ctrl, b""), 10)
check("bsdelta: zero-fill op", out == b"Alpha\t\x00\x00\x00!", repr(out))

# running add over the differentiated source: T16[k] = src16[k] - src16[k-1]
# (word-adjacent differences, byte stride 2), and the op chains
# acc = out16[-2] + T16[spos+k], so an arithmetic-progression source with
# all differences 3 extends the progression exactly.
S_words = [10 + 3 * k for k in range(16)]
S = b"".join(w.to_bytes(2, "little") for w in S_words)      # 32 bytes
want = S[:24] + b"".join((S_words[11] + 3 * k).to_bytes(2, "little")
                         for k in (1, 2, 3, 4))
ctrl = op_copy(24, sv1(0)) + op_add(8, sv1(-22))    # T window: bytes 2..10
out = mpq.bsdelta_apply(S, bsdelta_payload(ctrl, b""), 32)
check("bsdelta: running-add chains the differentiated source",
      out == want, repr(out))

# an add op reaching past the differentiated source is malformed: T is
# allocated src_size-sized in BNUpdate.exe (0x407433 FUN_004089f0(local_10)),
# so a conforming patch never reads past it — the reader rejects the stream
try:
    mpq.bsdelta_apply(S[:24], bsdelta_payload(op_copy(24, sv1(0))
                                              + op_add(8, sv1(0)), b""), 32)
    check("bsdelta: add past the differentiated source raises", False)
except MpqError:
    check("bsdelta: add past the differentiated source raises", True)

# SHRINKING delta (retail shape: LoD levels.bin 94168->74532, monstats.bin
# 496804->311220): result_size < src_size, and an add whose source window
# lies past result_size but inside src_size. T is src_size-sized (0x407433),
# so the window is legal and the differentiation must have run over the
# full source. (A result_size-sized T rejects the stream or truncates it.)
shrink_src = S                                     # 32 bytes
ctrl = op_copy(16, sv1(0)) + op_add(8, sv1(8))     # add window T[24:32]
out = mpq.bsdelta_apply(shrink_src, bsdelta_payload(ctrl, b""), 24)
shrink_want = (b"".join(w.to_bytes(2, "little") for w in S_words[0:8])
               + b"".join(((S_words[7] + 3 * k) & 0xFFFF).to_bytes(2, "little")
                          for k in (1, 2, 3, 4)))
check("bsdelta: shrinking delta, add window past result_size "
      "(src_size-sized T)",
      out == shrink_want, repr(out))

# PARITY-FLIP delta (retail shape: classic Levels.txt 50498->66615, even
# source into odd result): the differentiation loop starts at
# i = src_size-2, so the word alignment follows the SOURCE size. A distinct
# (non-arithmetic) source makes every T16 window value depend on it.
W = [0x1122 + 0x0F0F * k + (k * k) for k in range(16)]
W_src = b"".join(w.to_bytes(2, "little") for w in W)          # 32 B, even
t16 = [0] * 16
for j in range(15, 0, -1):                    # byte i = src_size-2 down to 2:
    t16[j] = (W[j] - W[j - 1]) & 0xFFFF       # word-adjacent differences
ctrl = (op_copy(16, sv1(0)) + op_add(8, sv1(8)) + op_lit(b"Z"))
out = mpq.bsdelta_apply(W_src, bsdelta_payload(ctrl, b""), 25)
acc, parity_want = W[7], bytearray(W_src[:16])
for j in (12, 13, 14, 15):                        # T words 12..15
    acc = (acc + t16[j]) & 0xFFFF
    parity_want += acc.to_bytes(2, "little")
parity_want += b"Z"
check("bsdelta: parity-flip delta (even src, odd result) differentiates "
      "from src_size", out == bytes(parity_want), repr(out))

# interpreter 2: diff-stream corrections at explicit offsets + strides.
# diff = group(addend 1, start offset 0, strides 4 then 2): 16-bit +1 at
# output bytes 0, 4, 6.
base = b"AAAABBBB"
ctrl = op_lit(base)
diff = uv(1) + uv(0) + uv(4) + uv(2) + uv(0) + uv(0)
out = mpq.bsdelta_apply(b"", bsdelta_payload(ctrl, diff), 8)
want = bytearray(base)
for off in (0, 4, 6):                           # 16-bit adds at bytes 0,4,6
    w = (want[off] | (want[off + 1] << 8)) + 1
    want[off:off + 2] = (w & 0xFFFF).to_bytes(2, "little")
check("bsdelta: diff-script corrections at offsets and strides",
      bytes(out) == bytes(want), repr(out))

# addend chains: successive groups accumulate (acc += v per group)
diff = (uv(1) + uv(0) + uv(0)                   # group 1: acc=1 at word 0
        + uv(2) + uv(4) + uv(0)                 # group 2: acc=3 at word 4
        + uv(0))                                # script terminator
out = mpq.bsdelta_apply(b"", bsdelta_payload(op_lit(base), diff), 8)
want = bytearray(base)
want[0:2] = ((want[0] | (want[1] << 8)) + 1 & 0xFFFF).to_bytes(2, "little")
want[4:6] = ((want[4] | (want[5] << 8)) + 3 & 0xFFFF).to_bytes(2, "little")
check("bsdelta: diff-script addend chain", bytes(out) == bytes(want),
      repr(out))

# interpreter 2 opens with a SIGNED initial addend and an absolute offset
# (BNUpdate.exe 0x407740 signed decode, 0x4077c9 MOV EBX,EBP), and the
# accumulator carries from it into phase 2. Addend 0xF701 = -2303 is the
# decimal-carry shape the retail npc.txt/SoundEnviron.txt deltas use:
# +1 on the low byte, -9 on the high byte ("69" -> "70").
carry_pair = bytes([0x81, 0xDC])        # A = -2303 (2-byte signed form)
diff = (carry_pair + uv(0)              # phase 1: word 0 += 0xF701
        + uv(0)                         # end of phase-1 strides
        + uv(2304)                      # phase 2: acc = -2303 + 2304 = 1
        + uv(2) + uv(0)                 # word 2 += 1
        + uv(0))                        # script terminator
out = mpq.bsdelta_apply(b"69\x00\x00AB", bsdelta_payload(op_lit(b"69\x00\x00AB"), diff), 6)
check("bsdelta: signed initial addend carries into phase 2 "
      "(decimal-carry pair)",
      out == b"70\x01\x00AB", repr(out))

# a correction straddling the end of the output applies only the byte
# that exists (the native patcher stores 16 bits into allocation slack
# and copies out exactly result_size bytes)
diff = uv(1) + uv(3) + uv(0) + uv(0)    # word at byte 3: only low byte lives
out = mpq.bsdelta_apply(b"", bsdelta_payload(op_lit(b"abcd"), diff), 4)
check("bsdelta: end-straddling correction keeps its low byte",
      out == b"abce", repr(out))

# a correction entirely past the end is a no-op, not an error
diff = uv(1) + uv(4) + uv(0) + uv(0)
out = mpq.bsdelta_apply(b"", bsdelta_payload(op_lit(b"abcd"), diff), 4)
check("bsdelta: correction past the end is dropped", out == b"abcd",
      repr(out))

# every signed seek width class decodes. Zero-size copies are pure seeks
# (the native interpreter only fault-checks when bytes are actually moved).
for name, enc, val in (("1b", sv1, 40), ("1b-neg", sv1, -30),
                       ("2b", sv2, 200), ("2b-neg", sv2, -250),
                       ("3b", sv3, 70000), ("3b-neg", sv3, -60000),
                       ("4b", sv4, 100000000), ("4b-neg", sv4, -99999999)):
    out = mpq.bsdelta_apply(src, bsdelta_payload(op_copy(0, enc(val))
                                                 + op_zero(5), b""), 5)
    check(f"bsdelta: seek width {name} decodes", out == b"\x00" * 5)

# a full miniature delta: row moved to the end with one cell edited
src2 = b"h1\ta\tb\r\nr1\tx\ty\r\nh2\tc\td\r\n"           # 24 bytes
result2 = b"h1\ta\tb\r\nh2\tc\td\r\nr1\tx\tz\r\n"        # 24 bytes
ctrl2 = (op_copy(8, sv1(0))                     # "h1\ta\tb\r\n"
         + op_copy(8, sv1(8))                   # jump over row 1: "h2.."
         + op_copy(5, sv1(-16))                 # back to "r1\tx\t"
         + op_lit(b"z\r\n"))
out2 = mpq.bsdelta_apply(src2, bsdelta_payload(ctrl2, b""), 24)
check("bsdelta: miniature row-move delta", out2 == result2, repr(out2))

# --- negatives -------------------------------------------------------------
def rejects(name, source, payload, result_size):
    try:
        mpq.bsdelta_apply(source, payload, result_size)
    except mpq.MpqError:
        check(f"bsdelta rejects: {name}", True)
    else:
        check(f"bsdelta rejects: {name}", False)


rejects("truncated token", src, bsdelta_payload(b"\x0a", b""), 5)
rejects("literal overruns ctrl",
        src, bsdelta_payload(struct.pack("<H", 500) + b"ab", b""), 5)
rejects("copy past source end", src, bsdelta_payload(op_copy(400), b""), 400)
rejects("copy with negative seek before start",
        src, bsdelta_payload(op_copy(4, sv1(-10)), b""), 4)
rejects("odd add size",
        b"0123456789", bsdelta_payload(op_copy(4, sv1(0))
                                       + op_add(3, sv1(0)), b""), 9)
rejects("add with <2 output bytes",
        b"0123456789", bsdelta_payload(op_add(4, sv1(0)), b""), 8)
rejects("output overruns result_size",
        src, bsdelta_payload(op_copy(10, sv1(0)) + op_lit(b"XX"), b""), 10)
rejects("output short of result_size",
        src, bsdelta_payload(op_copy(10, sv1(0)), b""), 40)
rejects("add past differentiated source",
        b"0123456789", bsdelta_payload(op_copy(4, sv1(0))
                                       + op_add(400, sv1(0)), b""), 400)
rejects("trailing bytes beyond the two streams",
        src, bsdelta_payload(op_lit(b"ab"), b"") + b"ZZ", 2)
rejects("2-byte operand truncated",
        src, bsdelta_payload(op_copy(3, b"\x80"), b""), 3)
rejects("3-byte operand truncated",
        src, bsdelta_payload(op_copy(3, b"\xc0\x01"), b""), 3)
rejects("4-byte operand truncated",
        src, bsdelta_payload(op_copy(3, b"\xe0\x01\x02"), b""), 3)
rejects("diff correction outside result",
        b"", bsdelta_payload(op_lit(b"abcd"), uv(1) + uv(100) + uv(0)), 4)
rejects("diff script without terminator",
        b"", bsdelta_payload(op_lit(b"abcd"), uv(1) + uv(0)), 4)
rejects("diff trailing bytes after terminator",
        b"", bsdelta_payload(op_lit(b"abcd"),
                             uv(1) + uv(0) + uv(0) + b"\x99"), 4)
rejects("envelope shorter than 8 bytes", src, b"\x01\x02\x03", 3)

# ---------------------------------------------------------------------------
print()
if FAILURES:
    print(f"{len(FAILURES)} FAILURE(S): {FAILURES}")
    sys.exit(1)
print("all tests passed")
