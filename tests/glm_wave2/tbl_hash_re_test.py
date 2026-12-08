#!/usr/bin/env python3
"""True D2 string-TBL name hash, recovered from the 1.14d binary (wave 44
glm2-tbl-hash-re).

The sdbm hash in runtime/src/tbl.c is REFUTED on real files (docs/fleet/
TBL_REAL_VERIFY.md: 0/57,174 name lookups). This lane reverse-engineered
the actual loader out of priv/game/1.14d/Game.exe (read-only; facts in
docs/fleet/TBL_HASH_RE.md): the hash is HashPJW (a.k.a. the ELF hash
fold) over SIGNED bytes, and each node's stored u32 "HashValue" is the
record's HOME SLOT (hash % HashTableSize), never the full hash.

Three layers live here (stdlib only):

  1. The algorithm + authored vectors: fixed points, a genuine tiny
     collision pair, case sensitivity, the sign-extension behaviour on
     high bytes, and a full fold round-trip. No game bytes.
  2. A synthetic round-trip: a table built with the true hash resolves
     by name through a faithful probe (Active==1, strcmp, linear probe
     under HashMaxTries), including a node whose stored home field was
     deliberately corrupted -- proof the probe must not consult it.
  3. Real-evidence validation: parses the 29 extracted TBLs recorded by
     the glm2-tbl-real-verify lane (build/glm2-tbl-real-verify/
     run-001/tbl/, gitignored; reproduction recipe in
     docs/fleet/TBL_REAL_VERIFY.md). Skips cleanly when absent. When
     present it pins the recovered algorithm's headline: home-slot
     equality on every well-formed named record of all 27 open tables
     (100% of the 1.14b corpus) and name-lookup findability for every
     named key.

Run:  python3 tests/glm_wave2/tbl_hash_re_test.py [-v]
"""
import os
import struct
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TBL_DIR = REPO / "build/glm2-tbl-real-verify/run-001/tbl"

HEADER_SIZE, NODE_SIZE = 21, 17


# --------------------------------------------------------------------- #
# The recovered algorithm (Game.exe 1.14d @ 0x5249E0; see TBL_HASH_RE.md)
# --------------------------------------------------------------------- #

def d2_tbl_hash(key: bytes) -> int:
    """HashPJW over signed bytes; full 32-bit pre-modulo value."""
    h = 0
    for b in key:
        c = b - 256 if b >= 128 else b          # MOVSX: signed char
        h = ((h << 4) + c) & 0xFFFFFFFF
        g = h & 0xF0000000
        if g:
            h ^= g >> 24
            h &= 0x0FFFFFFF
    return h


def d2_tbl_home(key: bytes, hash_size: int) -> int:
    """The game's helper returns the home slot directly (DIV in-function)."""
    return d2_tbl_hash(key) % hash_size


class AlgorithmVectorsTest(unittest.TestCase):
    """Authored vectors; every value computed by the function under test."""

    def test_fixed_points_and_short_strings(self):
        self.assertEqual(d2_tbl_hash(b""), 0x00000000)
        self.assertEqual(d2_tbl_hash(b"a"), 0x00000061)
        self.assertEqual(d2_tbl_hash(b" "), 0x00000020)
        self.assertEqual(d2_tbl_hash(b" abc"), 0x00026783)

    def test_case_sensitive(self):
        self.assertEqual(d2_tbl_hash(b"zora"), 0x00081681)
        self.assertEqual(d2_tbl_hash(b"Zora"), 0x00061681)
        self.assertNotEqual(d2_tbl_hash(b"x"), d2_tbl_hash(b"X"))

    def test_genuine_collision_pair(self):
        # h("aq") = ((0x61 << 4) + 0x71) = 0x681 == ((0x62 << 4) + 0x61)
        self.assertEqual(d2_tbl_hash(b"aq"), 0x00000681)
        self.assertEqual(d2_tbl_hash(b"ba"), 0x00000681)
        self.assertNotEqual(b"aq", b"ba")

    def test_full_fold_round_trip(self):
        # forces the high-nibble fold twice; authored expectation
        self.assertEqual(d2_tbl_hash(b"0123456789"), 0x067BAEE9)

    def test_signed_byte_extension(self):
        # 0x9C sign-extends to -100: the game's MOVSX, not a plain byte
        self.assertEqual(d2_tbl_hash(b"\x9c"), 0x0FFFFF6C)
        # the unsigned-char variant would give 0x9C; must NOT match
        self.assertNotEqual(d2_tbl_hash(b"\x9c"), 0x0000009C)

    def test_home_is_hash_mod_size(self):
        self.assertEqual(d2_tbl_home(b"aq", 61), 0x681 % 61)
        self.assertEqual(d2_tbl_home(b"sfx chant", 5393),
                         d2_tbl_hash(b"sfx chant") % 5393)


# --------------------------------------------------------------------- #
# Synthetic round-trip (documented layout, no Blizzard bytes)           #
# --------------------------------------------------------------------- #

def build_tbl(records, hash_size=None):
    """records: list of (key, value). Built with the TRUE hash + probe."""
    hash_size = hash_size or max(len(records) + 2, 3)
    slots = [None] * hash_size
    homes = {}
    for n, (key, _v) in enumerate(records):
        home = d2_tbl_home(key.encode("latin-1"), hash_size)
        homes[n] = home
        while slots[home] is not None:
            home = (home + 1) % hash_size
        slots[home] = n
    blob_off = HEADER_SIZE + 2 * len(records) + NODE_SIZE * hash_size
    blob = bytearray()
    nodes = bytearray(NODE_SIZE * hash_size)
    for n, (key, val) in enumerate(records):
        kb, vb = key.encode("latin-1") + b"\0", val.encode("latin-1") + b"\0"
        key_off, blob = blob_off + len(blob), blob + kb
        val_off, blob = blob_off + len(blob), blob + vb
        base = slots.index(n) * NODE_SIZE
        nodes[base] = 1
        struct.pack_into("<HIIIH", nodes, base + 1, n, homes[n],
                         key_off, val_off, len(vb))
    head = struct.pack("<HHIBIII", 0, len(records), hash_size, 1,
                       blob_off, hash_size, 0)
    out = bytearray(head
                    + struct.pack(f"<{len(records)}H",
                                  *(slots.index(n) for n in range(len(records))))
                    + nodes + blob)
    struct.pack_into("<I", out, 17, len(out))
    return bytes(out)


def probe_lookup(data: bytes, key: str):
    """The game's name path: hash%size, probe, Active==1, strcmp."""
    count, = struct.unpack_from("<H", data, 2)
    hash_size, = struct.unpack_from("<I", data, 4)
    max_tries, = struct.unpack_from("<I", data, 13)
    h = d2_tbl_home(key.encode("latin-1"), hash_size)
    for t in range(min(max_tries, hash_size)):
        slot = (h + t) % hash_size
        base = HEADER_SIZE + 2 * count + NODE_SIZE * slot
        if data[base] != 1:
            continue
        key_off, = struct.unpack_from("<I", data, base + 7)
        end = data.index(b"\0", key_off)
        if data[key_off:end].decode("latin-1") == key:
            idx, = struct.unpack_from("<H", data, base + 1)
            return idx
    return None


class SyntheticRoundTripTest(unittest.TestCase):
    RECORDS = [("Zora", "grass"), ("zora", "water"), ("aq", "collide-a"),
               ("ba", "collide-b"), ("x", "unnamed"), ("\x9c", "accent")]

    def setUp(self):
        self.data = build_tbl(self.RECORDS)

    def test_every_named_key_resolves_by_name(self):
        for n, (key, _v) in enumerate(self.RECORDS):
            self.assertEqual(probe_lookup(self.data, key), n, key)

    def test_stored_home_field_is_never_consulted(self):
        # Corrupt one node's home field (slot+7): lookups must not care.
        data = bytearray(self.data)
        count, = struct.unpack_from("<H", data, 2)
        hash_size, = struct.unpack_from("<I", data, 4)
        base = HEADER_SIZE + 2 * count + NODE_SIZE * hash_size + 7
        struct.pack_into("<I", data, base, 0xDEAD)
        for n, (key, _v) in enumerate(self.RECORDS):
            self.assertEqual(probe_lookup(bytes(data), key), n, key)

    def test_home_slots_are_hash_mod_size(self):
        count, = struct.unpack_from("<H", self.data, 2)
        hash_size, = struct.unpack_from("<I", self.data, 4)
        for n in range(count):
            slot, = struct.unpack_from("<H", self.data, HEADER_SIZE + 2 * n)
            home, = struct.unpack_from("<I", self.data,
                                       HEADER_SIZE + 2 * count
                                       + NODE_SIZE * slot + 3)
            key = self.RECORDS[n][0]
            self.assertEqual(home, d2_tbl_home(key.encode("latin-1"),
                                               hash_size))


# --------------------------------------------------------------------- #
# Real-evidence validation (the lane's proof)                           #
# --------------------------------------------------------------------- #

def parse_real_tbl(path: Path):
    """Strict open-contract parse; returns (header, {slot: (key, idx, home)})
    or raises ValueError on damaged payload (tbl.c behaviour)."""
    d = path.read_bytes()
    if len(d) < HEADER_SIZE:
        raise ValueError("truncated")
    _crc, count, hash_size = struct.unpack_from("<HHI", d, 0)
    max_tries, = struct.unpack_from("<I", d, 13)
    nodes_off = HEADER_SIZE + 2 * count
    table = {}
    for slot in range(hash_size):
        base = nodes_off + NODE_SIZE * slot
        if d[base] == 0:
            continue
        key_off, = struct.unpack_from("<I", d, base + 7)
        val_off, val_len = struct.unpack_from("<I", d, base + 11)[0], \
            struct.unpack_from("<H", d, base + 15)[0]
        end = d.find(b"\0", key_off)
        if (end < 0 or key_off >= len(d) or val_len < 1
                or val_off + val_len > len(d)):
            raise ValueError("damaged payload")
        idx, = struct.unpack_from("<H", d, base + 1)
        home, = struct.unpack_from("<I", d, base + 3)
        table[slot] = (d[key_off:end].decode("latin-1"), idx, home)
    return {"count": count, "hash_size": hash_size,
            "max_tries": max_tries}, table


# The 14 provably stale 1.14d patch nodes: stored home matches neither
# hash%size nor (for 3 of them) even their own slot; 13/14 keys are
# garbage fragments absent from every sibling-language file. Same
# damaged-payload family as TBL_REAL_VERIFY's rejected ITA/JPN files.
STALE_114D = frozenset([
    ("deu__patchstring.tbl", "\x9c"),
    ("deu__patchstring.tbl", "strEskilllig\xd0ttoattack"),
    ("deu__patchstring.tbl", "skillxsd1xsd110"),
    ("deu__patchstring.tbl", "0"),
    ("eng__patchstring.tbl", "\x9c\x04"),
    ("eng__patchstring.tbl", "DiabloWalk\xdbEarth"),
    ("eng__patchstring.tbl", "9killxsd119"),
    ("eng__patchstring.tbl", "skillxname11ld109killxsd119"),
    ("fra__patchstring.tbl", "skillxan4"),
    ("fra__patchstring.tbl", "5"),
    ("fra__patchstring.tbl", "ld105"),
    ("fra__patchstring.tbl", "skillxname11illxld105"),
    ("kor__patchstring.tbl", "skillxan10ld99"),
    ("pol__patchstring.tbl", "hercX125"),
])


@unittest.skipUnless(TBL_DIR.is_dir(),
                     "real-TBL evidence absent: run the glm2-tbl-real-verify"
                     " extraction (docs/fleet/TBL_REAL_VERIFY.md)")
class RealEvidenceTest(unittest.TestCase):
    """The recovered hash vs 29 real TBLs (27 open under tbl.c contract)."""

    @classmethod
    def setUpClass(cls):
        cls.tables = {}
        cls.rejected = []
        for name in sorted(os.listdir(TBL_DIR)):
            if not name.endswith(".tbl"):
                continue
            try:
                hdr, table = parse_real_tbl(TBL_DIR / name)
            except ValueError:
                cls.rejected.append(name)
                continue
            cls.tables[name] = (hdr, table)
        # per-table stats over named (non "x"/"X"/"") active records
        cls.named = cls.home_ok = cls.home_small = cls.findable = 0
        cls.stale_seen = set()      # valid home, but != hash % size
        cls.corrupt_home = set()    # home >= hash_size (garbage)
        cls.named_114b = cls.home_ok_114b = 0
        for name, (hdr, table) in cls.tables.items():
            hs, tries = hdr["hash_size"], hdr["max_tries"]
            is_114b = not name.startswith("patch_d2")
            short = name.split("__lng__")[-1]
            for slot, (key, _idx, home) in table.items():
                if key in ("x", "X", ""):
                    continue
                cls.named += 1
                if is_114b:
                    cls.named_114b += 1
                if home >= hs:
                    cls.corrupt_home.add((short, key))
                else:
                    cls.home_small += 1
                    if d2_tbl_home(key.encode("latin-1"), hs) == home:
                        cls.home_ok += 1
                        if is_114b:
                            cls.home_ok_114b += 1
                    else:
                        cls.stale_seen.add((short, key))
                h = d2_tbl_home(key.encode("latin-1"), hs)
                for t in range(min(tries, hs)):
                    s = (h + t) % hs
                    if s in table and table[s][0] == key:
                        cls.findable += 1
                        break

    def test_sample_universe(self):
        self.assertEqual(len(self.tables) + len(self.rejected), 29)
        self.assertEqual(len(self.tables), 27)
        self.assertEqual(len(self.rejected), 2)

    def test_114b_corpus_home_slots_match_everywhere(self):
        # The 18 d2data/d2exp (1.14b) tables: 49,764/49,764 - PROVEN.
        self.assertEqual(self.named_114b, 49764)
        self.assertEqual(self.home_ok_114b, 49764)

    def test_home_slot_is_always_below_hash_size(self):
        # Except 2 records whose home field is garbage (1,966,795 and
        # 187,137 vs hash_size 1181): the same stale 1.14d patch family.
        self.assertEqual(self.home_small, self.named - 2)
        self.assertEqual(self.corrupt_home, {("eng__patchstring.tbl",
                                              "PoisLenplev"),
                                             ("esp__patchstring.tbl",
                                              "PoisLenplev")})

    def test_full_corpus_headline(self):
        # 57,173 named records: 57,157 match hash%size exactly, 14 more
        # are the pinned stale 1.14d patch nodes, 2 have corrupt home.
        self.assertEqual(self.named, 57173)
        self.assertEqual(self.home_ok, 57157)
        self.assertEqual(self.stale_seen, set(STALE_114D))

    def test_every_named_key_findable_by_name(self):
        # sdbm resolved 0/57,174 on these same files (TBL_REAL_VERIFY);
        # the recovered hash + probe resolves all 57,173 named keys.
        self.assertEqual(self.findable, 57173)


if __name__ == "__main__":
    unittest.main(verbosity=2)
