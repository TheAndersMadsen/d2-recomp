#!/usr/bin/env python3
"""Unit tests for tools/revert_probe.py — the revert.lst-style join logic
(wave 44 glm2-revert-lst lane). Everything runs on synthetic fixtures:
a tiny MPQ built with tools/mpq.py build_test_mpq (names in the hash
table, no listfile — the exact 1.14b patch_d2.mpq situation), temp
manifest files and temp block files. No Blizzard inputs are required;
the REAL run is the explicit command documented in
docs/fleet/REVERT_PROBE.md and skips here when its inputs are absent.

Python stdlib only.
"""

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
import revert_probe as rp  # noqa: E402


def build_named_mpq(names_bytes):
    """Build an in-memory MPQ whose hash table knows `names_bytes` (a
    list of (name, payload)) but which carries no (listfile)."""
    files = [(name, data, 0, None) for name, data in names_bytes]
    return mpq.build_test_mpq(files)


class NormalizeNameTest(unittest.TestCase):
    def test_separators_and_prefix(self):
        self.assertEqual(rp.normalize_name("data/global/x.dc6"),
                         "data\\global\\x.dc6")
        self.assertEqual(rp.normalize_name("\\data\\x.dc6"), "data\\x.dc6")
        self.assertEqual(rp.normalize_name("files\\data\\x.dc6"),
                         "data\\x.dc6")
        self.assertEqual(rp.normalize_name("Files\\DATA\\x.dc6"),
                         "DATA\\x.dc6")

    def test_case_preserved(self):
        self.assertEqual(rp.normalize_name("data\\global\\invrVex.dc6"),
                         "data\\global\\invrVex.dc6")


class ExtOfTest(unittest.TestCase):
    def test_basename_only(self):
        self.assertEqual(rp.ext_of("data\\global\\armor.txt"), "txt")
        self.assertEqual(rp.ext_of("data\\iamexpansion"), "")
        self.assertEqual(rp.ext_of("archive.tar.gz"), "gz")


class ParseManifestLineTest(unittest.TestCase):
    def test_three_columns(self):
        e = rp.parse_manifest_line("data\\global\\armor.txt 76370 0x1A2B3C4D")
        self.assertEqual(e, {"name": "data\\global\\armor.txt",
                             "size": 76370, "crc32": 0x1A2B3C4D})

    def test_tab_separated_decimal(self):
        e = rp.parse_manifest_line("data\\x.bin\t100\t4294967295")
        self.assertEqual(e["size"], 100)
        self.assertEqual(e["crc32"], 0xFFFFFFFF)

    def test_two_and_one_columns(self):
        self.assertEqual(rp.parse_manifest_line("a.txt 12"),
                         {"name": "a.txt", "size": 12, "crc32": None})
        self.assertEqual(rp.parse_manifest_line("a.txt"),
                         {"name": "a.txt", "size": None, "crc32": None})

    def test_comments_blanks_garbage(self):
        self.assertIsNone(rp.parse_manifest_line("# comment"))
        self.assertIsNone(rp.parse_manifest_line("; comment"))
        self.assertIsNone(rp.parse_manifest_line(""))
        self.assertIsNone(rp.parse_manifest_line("a.txt notanumber"))


class ProbeHashTableTest(unittest.TestCase):
    REAL = [("data\\global\\excel\\armor.txt", b"armor-table-bytes"),
            ("data\\global\\items\\invbet.dc6", b"dc6-bytes"),
            ("data\\iamexpansion", b"")]

    def test_probe_resolves_names_without_listfile(self):
        blob = build_named_mpq(self.REAL)
        arc = mpq.MpqArchive(blob, "synthetic")
        self.assertEqual(len(arc.names), 0)  # no listfile: blocks unnamed
        hits = rp.probe_hash_table(arc, {"data\\global\\excel\\armor.txt",
                                         "data\\global\\items\\invbet.dc6",
                                         "data\\iamexpansion",
                                         "absent\\name.txt"})
        self.assertEqual(len(hits), 3)  # distractor not resolved
        named = {next(iter(h["names"])) for h in hits.values()}
        self.assertEqual(named, {n for n, _ in self.REAL})

    def test_probe_is_case_insensitive(self):
        blob = build_named_mpq(self.REAL)
        arc = mpq.MpqArchive(blob, "synthetic")
        hits = rp.probe_hash_table(arc, {"DATA\\GLOBAL\\EXCEL\\ARMOR.TXT"})
        self.assertEqual(len(hits), 1)
        self.assertTrue(all(h["exists"] for h in hits.values()))


class ManifestJoinTest(unittest.TestCase):
    def test_parse_manifest_file(self):
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, "revert.lst")
            with open(path, "w") as fh:
                fh.write("# revert.lst\n"
                         "data\\a.txt 5 0\n"
                         "data\\b.txt 6 42\n"
                         "\n"
                         "garbage line no numbers\n")
            entries, skipped = rp.parse_manifest(path)
            self.assertEqual(len(entries), 2)
            self.assertEqual(skipped, 1)
            self.assertEqual(entries[1]["crc32"], 42)

    def test_join_prefers_crc_and_marks_size_only_low(self):
        rows = [
            {"bi": 0, "sz": 5, "sha": None, "v": "NOFMT", "n": "block 0",
             "crc32": 0},
            {"bi": 1, "sz": 6, "sha": None, "v": "NOFMT", "n": "block 1",
             "crc32": 43},
            {"bi": 2, "sz": 6, "sha": None, "v": "NOFMT", "n": "block 2",
             "crc32": 44},
        ]
        manifests = [("revert.lst", [
            {"name": "data\\b.txt", "size": 6, "crc32": 43},    # crc join
            {"name": "data\\unique.bin", "size": 5, "crc32": None},  # 1 cand
            {"name": "data\\ambiguous.bin", "size": 6, "crc32": None},
        ])]
        rp.join(rows, {}, {}, manifests)
        by_bi = {r["bi"]: r for r in rows}
        self.assertEqual(by_bi[1]["name"], "data\\b.txt")
        self.assertEqual(by_bi[1]["confidence"], rp.CONF_HIGH)
        self.assertEqual(by_bi[0]["name"], "data\\unique.bin")
        self.assertEqual(by_bi[0]["confidence"], rp.CONF_LOW)
        self.assertEqual(by_bi[2]["name"], None)   # size 6 is ambiguous
        self.assertEqual(rp.classify(by_bi[2]), "UNRESOLVED")


class ClassifyTest(unittest.TestCase):
    def test_named_nonasset(self):
        row = {"name": "data\\global\\excel\\armor.txt", "v": "NOFMT"}
        self.assertEqual(rp.classify(row), "NAMED-NONASSET")

    def test_named_asset_conflict(self):
        row = {"name": "data\\global\\items\\invbet.dc6", "v": "NOFMT"}
        self.assertEqual(rp.classify(row), "NAMED-ASSET-CONFLICT")

    def test_unresolved(self):
        self.assertEqual(rp.classify({"name": None, "v": "NOFMT"}),
                         "UNRESOLVED")

    def test_non_nofmt_named_other(self):
        self.assertEqual(rp.classify({"name": "data\\x.txt", "v": "OK"}),
                         "NAMED-OTHER")


class Crc32FileTest(unittest.TestCase):
    def test_matches_zlib(self):
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, "block")
            payload = b"hello diablo" * 1000
            with open(path, "wb") as fh:
                fh.write(payload)
            self.assertEqual(rp.crc32_file(path), zlib.crc32(payload))


class ShaNamedMapTest(unittest.TestCase):
    def test_named_records_indexed_by_sha(self):
        state = {"archives": {"src": {"records": [
            {"n": "data\\a.txt", "sha": "abc", "v": "OK"},
            {"n": "block 7", "sha": "def", "v": "NOFMT"},
        ]}}}
        m = rp.sha_named_map(state)
        self.assertEqual(m, {"abc": [("src", "data\\a.txt")]})


class ParseLstTest(unittest.TestCase):
    def test_blizzard_semicolon_lists(self):
        with tempfile.TemporaryDirectory() as td:
            path = os.path.join(td, "patch.lst")
            with open(path, "wb") as fh:
                fh.write(b"data\\global\\excel\\armor.bin;armor.bin;0x0\r\n"
                         b"data\\global\\AnimData.D2;data\\global\\AnimData.D2\r\n"
                         b"# comment\r\n\r\n")
            corpus = {}
            n = rp.names_from_lst(path, "lst:patch.lst", corpus)
            self.assertEqual(n, 2)
            self.assertEqual(corpus,
                             {"data\\global\\excel\\armor.bin":
                              {"lst:patch.lst"},
                              "data\\global\\AnimData.D2":
                              {"lst:patch.lst"}})


class RealInputsTest(unittest.TestCase):
    """The documented explicit REAL run. Skips when the sweep-state
    inputs are absent (e.g. fresh checkout):

        python3 tools/revert_probe.py --out-dir build/glm2-revert-probe/run-<uniq>
    """

    def test_real_probe_run(self):
        if not (os.path.isfile(rp.SWEEP_STATE)
                and os.path.isfile(rp.PROBE_MPQ)):
            raise unittest.SkipTest(
                "real inputs absent (build/glm2-asset-sweep/); run "
                "tools/asset_sweep_full.py first — see "
                "docs/fleet/REVERT_PROBE.md for the explicit command")
        with tempfile.TemporaryDirectory() as td:
            rc = rp.main(["--out-dir", td])
            self.assertEqual(rc, 0)
            with open(os.path.join(td, "revert_probe.json")) as fh:
                report = json.load(fh)
            nofmt = [r for r in report["blocks"] if r["v"] == "NOFMT"]
            self.assertTrue(nofmt)
            named = [r for r in nofmt if r["name"]]
            self.assertEqual(len(named), len(nofmt))
            self.assertEqual(report["val_disagree"], 0)


if __name__ == "__main__":
    unittest.main()
