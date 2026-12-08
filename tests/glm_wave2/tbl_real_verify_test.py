#!/usr/bin/env python3
"""Real-asset verification of runtime/src/tbl.c (wave 44 glm2-tbl-real-verify).

The string-TBL reader landed on AUTHORED fixtures (docs/fleet/
TEXT_STACK.md); this lane is its recorded gap: real `data\\local\\lng\\
*.tbl` files from the big MPQs. Three layers live here:

  1. Aggregation logic (pure stdlib), exercised on tiny synthetic TBLs
     built byte-by-byte in this file per the documented layout
     (runtime/include/d2r/tbl.h header comment; no Blizzard bytes): a
     reference lookup using recovered signed-byte ELF + linear probing
     classifies synthetic records into hash-path hits/misses, and
     aggregate() reduces classification rows into the lane headline.
     Synthetic tables with the builder's hash exercise the hit path;
     zero-budget tables exercise misses without any game bytes.
  2. The u16 header-CRC verdict classifier: CONFIRM requires ONE
     candidate algorithm to match the stored CRC on EVERY sampled file;
     anything else is REFUTED.
  3. Real-sweep regression: consumes evidence recorded by the explicit
     real-verify command (build/glm2-tbl-real-verify/run-001/
     {manifest.tsv,verify.tsv}; see docs/fleet/TBL_REAL_VERIFY.md for
     the reproduction recipe). Skips cleanly when the evidence is
     absent; when present, pins the documented run-001 headline so doc
     drift fails loudly.

The real sweep is NOT run by this suite: it is a documented explicit
command (MPQ staging + extraction live under gitignored build/ and
read-only priv/; no game bytes in tracked files).

Run:  python3 tests/glm_wave2/tbl_real_verify_test.py [-v]
"""
import csv
import struct
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
RUN_DIR = REPO / "build/glm2-tbl-real-verify/run-001"

HEADER_SIZE, NODE_SIZE = 21, 17


# ----------------------------------------------------------------- #
# Synthetic TBL construction (documented layout, no Blizzard bytes) #
# ----------------------------------------------------------------- #

def sdbm(b: bytes) -> int:
    h = 0
    for c in b:
        h = (c + h * 65599) & 0xFFFFFFFF
    return h


def tbl_hash(b: bytes) -> int:
    h = 0
    for c in b.split(b"\0", 1)[0]:
        h = (h * 16 + (c if c < 128 else c - 256)) & 0xFFFFFFFF
        h = (h ^ ((h & 0xF0000000) >> 24)) & 0x0FFFFFFF
    return h


def foreign_hash(b: bytes) -> int:
    """Deliberately different accumulator (h = h*33 ^ c)."""
    h = 0
    for c in b:
        h = ((h * 33) ^ c) & 0xFFFFFFFF
    return h


def build_tbl(records, home_fn, crc=0, version=1, max_tries=None):
    """records: list of (key, value) str pairs. Returns table bytes.

    Nodes are placed from home_fn(key) % hash_size with linear probing
    (first free slot), Indices[n] -> record n's slot, keys/values packed
    into one blob after the node array with absolute offsets and NUL
    (ValueLength includes it, per the documented contract).
    """
    hash_size = max(len(records) + 1, 3)
    if max_tries is None:
        max_tries = hash_size
    slots = [None] * hash_size
    for n, (key, _val) in enumerate(records):
        home = home_fn(key.encode("latin-1")) % hash_size
        while slots[home] is not None:
            home = (home + 1) % hash_size
        slots[home] = n
    blob_off = HEADER_SIZE + 2 * len(records) + NODE_SIZE * hash_size
    blob = bytearray()
    nodes = bytearray(NODE_SIZE * hash_size)
    for n, (key, val) in enumerate(records):
        kb, vb = key.encode("latin-1") + b"\0", val.encode("latin-1") + b"\0"
        key_off = blob_off + len(blob)
        blob += kb
        val_off = blob_off + len(blob)
        blob += vb
        base = slots.index(n) * NODE_SIZE
        nodes[base] = 1  # Active
        struct.pack_into("<HIIIH", nodes, base + 1,
                         n, home_fn(key.encode("latin-1")),
                         key_off, val_off, len(vb))
    head = struct.pack("<HHIbIII".replace("b", "B"), crc, len(records),
                       hash_size, version, blob_off, max_tries, 0)
    out = bytearray(head + struct.pack(f"<{len(records)}H",
                                       *(slots.index(n) for n in range(len(records))))
                    + nodes + blob)
    struct.pack_into("<I", out, 17, len(out))  # declared FileSize
    return bytes(out)


def reference_lookup(data: bytes, key: str, hash_fn=tbl_hash):
    """Replicates tbl.c's hash-path probe; returns record or None."""
    count, = struct.unpack_from("<H", data, 2)
    hash_size, = struct.unpack_from("<I", data, 4)
    max_tries, = struct.unpack_from("<I", data, 13)
    h = hash_fn(key.encode("latin-1"))
    for t in range(min(max_tries, hash_size)):
        slot = (h % hash_size + t) % hash_size
        base = HEADER_SIZE + 2 * count + NODE_SIZE * slot
        if data[base] != 1:
            continue
        key_off, = struct.unpack_from("<I", data, base + 7)
        end = data.index(b"\0", key_off)
        if data[key_off:end].decode("latin-1") == key:
            index, = struct.unpack_from("<H", data, base + 1)
            return index
    return None


def classify_records(data: bytes, reader_hash=tbl_hash):
    """Per-record hash-path classification -> (rows, idx_ok).

    Returns a verify.tsv-style row fragment (dict) for the table plus
    whether every record also resolves via its own index slot.
    """
    count, = struct.unpack_from("<H", data, 2)
    hash_size, = struct.unpack_from("<I", data, 4)
    named = hit = miss = shadow = idx_ok = 0
    for n in range(count):
        slot, = struct.unpack_from("<H", data, HEADER_SIZE + 2 * n)
        base = HEADER_SIZE + 2 * count + NODE_SIZE * slot
        index, = struct.unpack_from("<H", data, base + 1)
        key_off, = struct.unpack_from("<I", data, base + 7)
        end = data.index(b"\0", key_off)
        key = data[key_off:end].decode("latin-1")
        if index != n or slot >= hash_size or data[base] != 1:
            continue
        idx_ok += 1
        if key in ("x", "X") or not key:
            continue
        named += 1
        found = reference_lookup(data, key, reader_hash)
        if found is None:
            miss += 1
        elif found != n:
            shadow += 1
        else:
            hit += 1
    return {"at_ok": count, "at_inactive": 0, "at_err": 0, "named": named,
            "name_hit": hit, "name_shadow": shadow, "name_miss": miss,
            "idx_hit": idx_ok, "idx_miss": count - idx_ok}


# ----------------------------------------------------------------- #
# Aggregation + verdict logic (the lane's unit under test)           #
# ----------------------------------------------------------------- #

def parse_verify_tsv(path: Path):
    """verify.tsv rows -> (opened dicts, rejected (path, err) tuples)."""
    with open(path, newline="") as f:
        rows = list(csv.reader(f, delimiter="\t"))
    hdr = rows[0]
    opened = [dict(zip(hdr, r)) for r in rows[1:] if len(r) == len(hdr)]
    rejected = [(r[0], r[1]) for r in rows[1:] if len(r) == 2]
    return opened, rejected


def aggregate(opened, rejected):
    tot = {k: 0 for k in ("at_ok", "at_inactive", "at_err", "named",
                          "name_hit", "name_shadow", "name_miss",
                          "idx_hit", "idx_miss")}
    for r in opened:
        for k in tot:
            tot[k] += int(r[k])
    return {"files_listed": len(opened) + len(rejected),
            "files_opened": len(opened), "files_rejected": len(rejected),
            "rejections": rejected, **tot}


def crc_verdict(matched_by_algo, files):
    """CONFIRM only if exactly one candidate matches EVERY sampled file."""
    confirmed = [a for a, n in matched_by_algo.items() if n == files]
    if files > 0 and len(confirmed) == 1:
        return f"CONFIRMED: {confirmed[0]}"
    return "REFUTED (no candidate matches all sampled files)"


# ----------------------------------------------------------------- #
# Tests                                                              #
# ----------------------------------------------------------------- #

class AggregationTest(unittest.TestCase):
    RECORDS = [(f"Key{i}", f"value {i}") for i in range(9)] + [("x", "unnamed")]

    def test_reader_hash_matches_builder_hit_path(self):
        data = build_tbl(self.RECORDS, tbl_hash)
        row = classify_records(data, reader_hash=tbl_hash)
        self.assertEqual(row["name_miss"], 0)
        self.assertEqual(row["name_hit"], len(self.RECORDS) - 1)
        self.assertEqual(row["idx_hit"], len(self.RECORDS))
        self.assertEqual(aggregate([row], [])["name_hit"],
                         len(self.RECORDS) - 1)

    def test_zero_budget_misses_preserve_record_access(self):
        data = build_tbl(self.RECORDS, tbl_hash, max_tries=0)
        row = classify_records(data, reader_hash=tbl_hash)
        self.assertEqual(row["name_hit"], 0)
        self.assertEqual(row["name_miss"], row["named"])
        self.assertEqual(row["idx_hit"], len(self.RECORDS))
        self.assertEqual(row["idx_miss"], 0)

    def test_duplicate_key_first_wins_counts_shadow(self):
        data = build_tbl([("dup", "first"), ("dup", "second"), ("x", "u")],
                         tbl_hash)
        row = classify_records(data, reader_hash=tbl_hash)
        # the record-order re-lookup of the shadowed record finds the
        # first duplicate: a shadow, not a miss and not a clean hit
        self.assertEqual((row["name_hit"], row["name_shadow"],
                          row["name_miss"], row["named"]), (1, 1, 0, 2))

    def test_unnamed_records_skipped_for_name_lookup(self):
        data = build_tbl([("x", "a"), ("X", "b")], tbl_hash)
        row = classify_records(data, reader_hash=tbl_hash)
        self.assertEqual(row["named"], 0)
        self.assertEqual(row["idx_hit"], 2)

    def test_rejected_rows_count_as_files_rejected(self):
        opened, rejected = parse_verify_rows_stub()
        head = aggregate(opened, rejected)
        self.assertEqual(head["files_listed"], 3)
        self.assertEqual(head["files_opened"], 2)
        self.assertEqual(head["files_rejected"], 1)
        self.assertEqual(head["rejections"], [("f.tbl", "truncated tbl")])

    def test_crc_verdict_confirm_requires_all_files(self):
        self.assertEqual(crc_verdict({"algo": 5}, 5),
                         "CONFIRMED: algo")
        self.assertEqual(crc_verdict({"algo": 4}, 5),
                         "REFUTED (no candidate matches all sampled files)")
        self.assertEqual(crc_verdict({}, 0),
                         "REFUTED (no candidate matches all sampled files)")
        self.assertEqual(crc_verdict({"a": 5, "b": 5}, 5),
                         "REFUTED (no candidate matches all sampled files)")


def parse_verify_rows_stub():
    """Two opened rows + one rejected row, as verify.tsv stores them."""
    hdr = "file open version count hash_size active data_start max_tries " \
          "declared_size crc at_ok at_inactive at_err named name_hit " \
          "name_shadow name_miss idx_hit idx_miss".split()
    row = dict(zip(hdr, ["a.tbl", "ok"] + ["0"] * 17))
    row["at_ok"] = row["named"] = row["idx_hit"] = "4"
    row2 = dict(row, file="b.tbl")
    return [row, row2], [("f.tbl", "truncated tbl")]


@unittest.skipUnless(
    (RUN_DIR / "verify.tsv").exists() and (RUN_DIR / "manifest.tsv").exists(),
    "real-sweep evidence absent (explicit command not run): see "
    "docs/fleet/TBL_REAL_VERIFY.md")
class RealEvidenceRegressionTest(unittest.TestCase):
    """Pins the documented run-001 headline; doc drift fails loudly."""

    def setUp(self):
        opened, rejected = parse_verify_tsv(RUN_DIR / "verify.tsv")
        self.head = aggregate(opened, rejected)
        with open(RUN_DIR / "manifest.tsv", newline="") as f:
            self.sample = sum(1 for _ in f) - 1

    def test_sample_universe_and_open_rate(self):
        self.assertEqual(self.head["files_listed"], self.sample)
        self.assertEqual(self.head["files_listed"], 29)
        self.assertEqual(self.head["files_opened"], 27)
        self.assertEqual(self.head["files_rejected"], 2)

    def test_record_indexing_is_fully_self_consistent(self):
        self.assertEqual(self.head["at_ok"], 60809)
        self.assertEqual(self.head["at_inactive"], 0)
        self.assertEqual(self.head["at_err"], 0)
        self.assertEqual(self.head["idx_hit"], self.head["at_ok"])
        self.assertEqual(self.head["idx_miss"], 0)

    def test_historical_run001_sdbm_failure_is_preserved(self):
        # Immutable pre-repair evidence, not a test of current C lookup.
        self.assertEqual(self.head["named"], 57174)
        self.assertEqual(self.head["name_hit"], 0)
        self.assertEqual(self.head["name_miss"], self.head["named"])
        self.assertEqual(self.head["name_shadow"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
