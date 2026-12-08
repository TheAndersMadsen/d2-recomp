#!/usr/bin/env python3
"""Unit tests for the three-tier asset identity (wave 44
glm2-crc-identity lane): tier 1 size, tier 2 name/probe, tier 3 CRC32.

Covers the CRC32 fold-in on both identity consumers, on synthetic
fixtures only (no Blizzard inputs required):

  - tools/asset_sweep_full.py: one-pass sha256+CRC32 file hashing;
    extract-time crc32/ship_crc32/crc_ok per record (including the
    Blizzard "0 == not set" rule); resume backfill that restores CRC32
    without re-deciding verdicts; the census report identity block.
  - tools/revert_probe.py: (attributes)-CRC attachment to hash-probe
    hits, the shipped-CRC-by-name join, and the per-row `identity`
    three-tier dict incl. missing-CRC handling.

CRC32 is a transport-integrity check, NOT cryptographic; sha256 remains
the primary evidence hash (verified here only as the other output of
the same read pass).

Python stdlib only.
"""

import hashlib
import json
import os
import sys
import tempfile
import unittest
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mpq  # noqa: E402
import asset_sweep_full as asf  # noqa: E402
import revert_probe as rp  # noqa: E402

CHECK = b"123456789"  # CRC-32 standard check value


def build_attrs_mpq(payloads, crcs=None):
    """In-memory MPQ with named files + a v100 (attributes) table that
    covers every block slot. `crcs` (list, one entry per block slot
    incl. (attributes) itself) overrides the true content CRCs — pass
    wrong values to exercise the mismatch path; trailing/absent entries
    read as 0 = Blizzard "not set"."""
    n = len(payloads) + 1  # + the (attributes) member itself
    if crcs is None:
        crcs = [zlib.crc32(data) & 0xFFFFFFFF for _name, data in payloads]
        crcs.append(0)  # (attributes) cannot contain its own CRC
    attrs = mpq.build_attributes(n, crcs=crcs)
    files = [(name, data, 0, None) for name, data in payloads]
    files.append((mpq.ATTRIB_FILENAME, attrs, 0, None))
    return mpq.build_test_mpq(files)


def rec_of(name, block, **kw):
    """A sweep-state-shaped record for one archive block."""
    rec = {"n": name, "fmt": None, "sz": block.fsize, "bi": block.index,
           "sha": None, "v": "", "d": "", "s": 0.0, "p": None}
    rec.update(kw)
    return rec


class Crc32CorrectnessTest(unittest.TestCase):
    def test_zlib_check_value(self):
        self.assertEqual(zlib.crc32(CHECK) & 0xFFFFFFFF, 0xCBF43926)

    def test_one_pass_file_helper(self):
        # > 2 MiB so the 1 MiB chunk loop really iterates
        data = CHECK * 300_000
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, "blob")
            with open(path, "wb") as fh:
                fh.write(data)
            sha, crc = asf.sha256_crc32_file(path)
        self.assertEqual(sha, hashlib.sha256(data).hexdigest())
        self.assertEqual(crc, zlib.crc32(data) & 0xFFFFFFFF)

    def test_shipped_crc_rules(self):
        self.assertIsNone(rp.shipped_crc(None, 0))
        payloads = [("data\\a.txt", b"aaa"), ("data\\zero.bin", b"zz")]
        blob = build_attrs_mpq(payloads, crcs=[1, 0, 0])  # slot 1: not set
        arc = mpq.MpqArchive(blob, "synthetic")
        attrs = arc.attributes()
        self.assertEqual(rp.shipped_crc(attrs, 0), 1)
        self.assertIsNone(rp.shipped_crc(attrs, 1))  # 0 == "not set"
        self.assertIsNone(rp.shipped_crc(attrs, 99))  # out of range


class SweepExtractIdentityTest(unittest.TestCase):
    PAYLOADS = [("data\\a.txt", b"A" * 100), ("data\\b.txt", b"B" * 50)]

    def setUp(self):
        self._base = asf.BASE
        self._state = getattr(asf, "STATE_PATH", None)
        self.td = tempfile.TemporaryDirectory()
        asf.BASE = self.td.name
        asf.STATE_PATH = os.path.join(self.td.name, "state.json")
        self.addCleanup(self.td.cleanup)
        self.addCleanup(setattr, asf, "BASE", self._base)
        if self._state is not None:
            self.addCleanup(setattr, asf, "STATE_PATH", self._state)
        else:
            self.addCleanup(delattr, asf, "STATE_PATH")

    def sweep_records(self, blob):
        # records for the PAYLOAD blocks only, with their real names
        # (build_test_mpq ships no listfile, so arc.files() would show
        # "block N" display names — and the (attributes) block itself,
        # whose CRC entry is legitimately "not set")
        arc = mpq.MpqArchive(blob, "synthetic")
        by_bi = {b.index: b for b in arc.blocks}
        return [rec_of(name, by_bi[i])
                for i, (name, _data) in enumerate(self.PAYLOADS)]

    def test_extract_sets_crc32_ship_and_match(self):
        blob = build_attrs_mpq(self.PAYLOADS)
        path = os.path.join(self.td.name, "synth.mpq")
        with open(path, "wb") as fh:
            fh.write(blob)
        st = asf.new_state()
        st["archives"]["d2data"]["records"] = self.sweep_records(blob)
        budgets = asf.Budgets(60, 1 << 30)
        asf.extract_archive({"key": "d2data", "kind": "mpq", "tome": None,
                             "member": None}, st, path, budgets, {})
        by_name = {r["n"]: r for r in st["archives"]["d2data"]["records"]}
        for name, data in self.PAYLOADS:
            rec = by_name[name]
            self.assertEqual(rec["crc32"], zlib.crc32(data) & 0xFFFFFFFF)
            self.assertEqual(rec["ship_crc32"],
                             zlib.crc32(data) & 0xFFFFFFFF)
            self.assertTrue(rec["crc_ok"])
            self.assertEqual(rec["sha"],
                             hashlib.sha256(data).hexdigest())
            self.assertTrue(os.path.isfile(rec["p"]))

    def test_extract_attrs_mismatch_flagged(self):
        bad = [0xDEADBEEF, 0xDEADBEEF, 0]  # shipped table lies
        blob = build_attrs_mpq(self.PAYLOADS, crcs=bad)
        path = os.path.join(self.td.name, "synth.mpq")
        with open(path, "wb") as fh:
            fh.write(blob)
        st = asf.new_state()
        st["archives"]["d2data"]["records"] = self.sweep_records(blob)
        asf.extract_archive({"key": "d2data", "kind": "mpq", "tome": None,
                             "member": None}, st, path,
                            asf.Budgets(60, 1 << 30), {})
        for rec in st["archives"]["d2data"]["records"]:
            self.assertFalse(rec["crc_ok"])
            self.assertEqual(rec["ship_crc32"], 0xDEADBEEF)

    def test_resume_backfill_keeps_verdicts(self):
        blob = build_attrs_mpq(self.PAYLOADS)
        path = os.path.join(self.td.name, "synth.mpq")
        with open(path, "wb") as fh:
            fh.write(blob)
        st = asf.new_state()
        recs = st["archives"]["d2data"]["records"] = self.sweep_records(blob)
        asf.extract_archive({"key": "d2data", "kind": "mpq", "tome": None,
                             "member": None}, st, path,
                            asf.Budgets(60, 1 << 30), {})
        # simulate an OLD state: verdicts settled, identity fields absent
        for i, rec in enumerate(recs):
            rec["v"], rec["d"] = "OK", f"v=6 dirs=1 #{i}"
            rec.pop("crc32", None)
            rec.pop("ship_crc32", None)
            rec.pop("crc_ok", None)
        asf.extract_archive({"key": "d2data", "kind": "mpq", "tome": None,
                             "member": None}, st, path,
                            asf.Budgets(60, 1 << 30), {})
        for i, rec in enumerate(recs):
            self.assertEqual((rec["v"], rec["d"]), ("OK", f"v=6 dirs=1 #{i}"))
            self.assertIsNotNone(rec["crc32"])
            self.assertIsNotNone(rec["ship_crc32"])
            self.assertTrue(rec["crc_ok"])

    def test_report_identity_block(self):
        st = asf.new_state()
        st["archives"]["d2data"]["records"] = [
            rec_of("data\\full.dc6", type("B", (), {"fsize": 10, "index": 0}),
                   sha="a" * 64, crc32=0x1234ABCD, v="OK"),
            rec_of("data\\nocrc.dc6", type("B", (), {"fsize": 20, "index": 1}),
                   sha="b" * 64, v="OK"),                       # missing crc
            rec_of("block 2", type("B", (), {"fsize": 30, "index": 2}),
                   sha="c" * 64, crc32=0x11111111, v="NOFMT"),  # unnamed
        ]
        with tempfile.TemporaryDirectory() as td:
            headline = asf.build_report(st, td, "gcc", 1.0,
                                        asf.Budgets(60, 1 << 30), False)
            with open(os.path.join(td, "sweep.json")) as fh:
                report = json.load(fh)
            with open(os.path.join(td, "sweep.md")) as fh:
                md = fh.read()
        ident = report["identity"]
        self.assertEqual(ident["records"], 3)
        self.assertEqual(ident["named"], 2)
        self.assertEqual(ident["with_size"], 3)
        self.assertEqual(ident["with_crc32"], 2)
        self.assertEqual(ident["three_tier"], 1)  # named + size + crc32
        self.assertIn("crc32 identity on 2/3 records", headline)
        self.assertIn("(1 three-tier rows", headline)
        self.assertIn("Three-tier identity", md)
        row = [r for r in report["archives"] if r["key"] == "d2data"][0]
        self.assertEqual((row["crc32"], row["ship"]), (2, 0))


class ProbeIdentityTest(unittest.TestCase):
    PAYLOADS = [("data\\global\\excel\\armor.txt", b"armor-patch-bytes"),
                ("data\\global\\items\\invbet.dc6", b"dc6-bytes")]

    def test_probe_attaches_attrs_crc(self):
        blob = build_attrs_mpq(self.PAYLOADS, crcs=[0xC0FFEE, 7, 0])
        arc = mpq.MpqArchive(blob, "synthetic")
        hits = rp.probe_hash_table(arc, {n for n, _d in self.PAYLOADS})
        by_name = {h["names"][0]: h for h in hits.values()}
        self.assertEqual(by_name["data\\global\\excel\\armor.txt"]
                         ["attrs_crc"], 0xC0FFEE)
        self.assertEqual(by_name["data\\global\\items\\invbet.dc6"]
                         ["attrs_crc"], 7)

    def test_names_from_mpq_collects_shipped_crcs(self):
        # build_mpq adds the (listfile) member, so arc.names is populated
        # (block order: payloads..., (attributes), (listfile))
        files = [(name, data) for name, data in self.PAYLOADS]
        files.append((mpq.ATTRIB_FILENAME,
                      mpq.build_attributes(len(self.PAYLOADS) + 2,
                                           crcs=[0xC0FFEE, 7, 0, 0])))
        blob = mpq.build_mpq(files)
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, "a.mpq")
            with open(path, "wb") as fh:
                fh.write(blob)
            corpus, crc_by_name = {}, {}
            n = rp.names_from_mpq(path, "mpq:a", corpus, crc_by_name)
        self.assertEqual(n, 3)  # both payloads + "(attributes)"
        self.assertEqual(crc_by_name["data\\global\\excel\\armor.txt"],
                         (0xC0FFEE, "mpq:a"))
        self.assertEqual(crc_by_name["data\\global\\items\\invbet.dc6"],
                         (7, "mpq:a"))

    def test_join_three_tier_identity(self):
        rows = [
            # full row: probe name + computed CRC matching the probe
            # archive's own (attributes) entry
            {"bi": 0, "sz": 18, "sha": None, "v": "NOFMT",
             "n": "block 0", "crc32": 0xC0FFEE},
            # name joined by sha256; shipped CRC of that name matches
            {"bi": 1, "sz": 9, "sha": "f" * 64, "v": "OK",
             "n": "block 1", "crc32": 1},
            # no CRC computed this run (extract failed): tier 3 stays None
            {"bi": 2, "sz": 5, "sha": None, "v": "EXTRACT-ERR",
             "n": "block 2"},
        ]
        hits = {0: {"names": ["data\\global\\excel\\armor.txt"],
                    "sources": ["lst:lod_patch.lst"], "exists": True,
                    "attrs_crc": 0xC0FFEE}}
        sha_names = {"f" * 64: [("d2exp", "data\\global\\excel\\armor.txt")]}
        name_crcs = {"data\\global\\excel\\armor.txt": (1, "mpq:d2exp")}
        rp.join(rows, hits, sha_names, [], name_crcs)
        by_bi = {r["bi"]: r for r in rows}
        ident0 = by_bi[0]["identity"]
        self.assertEqual(ident0["t1_size"], 18)
        self.assertEqual(ident0["t2_name"], "data\\global\\excel\\armor.txt")
        self.assertEqual(ident0["t2_source"], "hash-probe")
        self.assertEqual(ident0["t3_crc32"], f"{0xC0FFEE:08x}")
        self.assertEqual(ident0["t3_check"], "match:attrs")
        self.assertIn("crc32==attrs", by_bi[0]["evidence"])
        ident1 = by_bi[1]["identity"]
        self.assertEqual(ident1["t2_source"], "sha256")
        self.assertEqual(ident1["t3_crc32"], f"{1:08x}")
        self.assertEqual(ident1["t3_check"],
                         "match:mpq:d2exp:data\\global\\excel\\armor.txt")
        self.assertTrue(any(e.startswith("crc32==mpq:d2exp:")
                            for e in by_bi[1]["evidence"]),
                        by_bi[1]["evidence"])
        ident2 = by_bi[2]["identity"]
        self.assertIsNone(ident2["t3_crc32"])
        self.assertIsNone(ident2["t3_check"])
        self.assertIsNone(by_bi[2]["attrs_crc"])

    def test_join_records_crc_mismatch_as_evidence(self):
        rows = [{"bi": 0, "sz": 9, "sha": "f" * 64, "v": "OK",
                 "n": "block 0", "crc32": 2}]
        sha_names = {"f" * 64: [("d2exp", "data\\global\\excel\\armor.txt")]}
        rp.join(rows, {}, sha_names, [],
                {"data\\global\\excel\\armor.txt": (1, "mpq:d2exp")})
        row = rows[0]
        # same name in d2exp ships a different table: the block is a
        # patch VARIANT of that file — recorded, never dropped
        self.assertEqual(row["crc32_mismatch"],
                         ["mpq:d2exp:data\\global\\excel\\armor.txt"])
        self.assertEqual(row["identity"]["t3_check"],
                         "MISMATCH:mpq:d2exp:data\\global\\excel\\armor.txt")
        self.assertTrue(any(e.startswith("crc32!=mpq:d2exp:")
                            for e in row["evidence"]),
                        row["evidence"])

    def test_join_without_crc32_key(self):
        rows = [{"bi": 0, "sz": 3, "sha": None, "v": "NOFMT",
                 "n": "block 0"}]  # legacy row: no crc32 field at all
        rp.join(rows, {}, {}, [], {"data\\x.txt": (5, "mpq:a")})
        self.assertIsNone(rows[0]["identity"]["t3_crc32"])
        self.assertIsNone(rows[0]["identity"]["t3_check"])

    def test_ship_crc_map_skips_unnamed_and_unset(self):
        state = {"archives": {"d2exp": {"records": [
            {"n": "data\\a.txt", "ship_crc32": 42, "sha": "x"},
            {"n": "block 7", "ship_crc32": 43, "sha": "y"},   # unnamed
            {"n": "data\\b.txt", "ship_crc32": None, "sha": "z"},
            {"n": "data\\c.txt", "sha": "w"},                 # field absent
        ]}, "d2data": {"records": []}}}
        self.assertEqual(rp.ship_crc_map(state),
                         {"data\\a.txt": (42, "sweep:d2exp")})

    def test_sha_crc_map_for_inheritance(self):
        state = {"archives": {"d2exp": {"records": [
            {"sha": "s1", "crc32": 100},
            {"sha": "s1", "crc32": 100},   # duplicate content: same value
            {"sha": "s2", "crc32": None},  # never CRCed
            {"sha": None, "crc32": 5},     # no sha to inherit by
        ]}, "d2data": {"records": []}}}
        self.assertEqual(rp.sha_crc_map(state), {"s1": 100})


class AttrsRoundTripTest(unittest.TestCase):
    """The tier-3 source of truth: mpq.py (attributes) parsing (used
    read-only; fixture-built table, not Blizzard bytes)."""

    def test_build_parse_crc_of(self):
        payload = mpq.build_attributes(4, crcs=[1, 2, 3, 0])
        attrs = mpq.parse_attributes(payload, 4)
        self.assertEqual(attrs.version, 100)
        self.assertEqual([attrs.crc_of(i) for i in range(4)], [1, 2, 3, 0])
        self.assertIsNone(attrs.crc_of(4))
        self.assertEqual(attrs.describe(), "v100 flags=0x1 crcs[4]")


if __name__ == "__main__":
    unittest.main()
