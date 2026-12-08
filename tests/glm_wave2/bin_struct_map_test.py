#!/usr/bin/env python3
"""Tests for tools/bin_struct_map.py (wave 44 glm2-txt-bin-structs).

Pure stdlib unittest on SYNTHETIC fixtures, mirroring
tests/glm_wave2/txt_census_test.py:

  * map derivation from census column classes (int/float/flag/string/
    empty priors) incl. unknown-class handling,
  * record-size prediction + ceil-to-4 alignment,
  * .bin header parsing and derived record size on synthetic bytes
    (divisible / non-divisible / truncated / zero-count),
  * count verdicts (exact / rows-1 drop / mismatch),
  * size verdicts (match / mismatch / underivable),
  * census<->probe stem join (bins without census, txt without bin),
  * best uniform class-cost calibration fit on a solvable system,
  * an end-to-end main() run over a synthetic census + probe + bins dir
    into a unique per-invocation output dir.

An optional REAL run over the staged 1.14b archive + census/probe outputs
is SKIPPED — never failed — when those inputs are absent.

Run:  python3 tests/glm_wave2/bin_struct_map_test.py
Real: python3 tools/bin_struct_map.py --out-dir build/glm2-txt-bin/run-001
"""
from __future__ import annotations

import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import bin_struct_map as bsm  # noqa: E402

CENSUS = ROOT / "build" / "glm2-txt-census" / "run-001" / "census.json"
PROBE = ROOT / "build" / "glm2-revert-probe" / "run-001" / "probe.json"
PATCH_MPQ = ROOT / "build" / "glm2-asset-sweep" / "mpq" / "patch_d2_114b.mpq"


def fact(name, columns, rows=3, family="f"):
    return {"name": f"data\\global\\excel\\{name}", "family": family,
            "data_rows": rows, "columns": columns}


def col(name, cls):
    return {"name": name, "class": cls}


def binbytes(count, rec, word2=0, extra=b""):
    """A synthetic .bin: u16 count, u16 word2, count*rec payload bytes."""
    return struct.pack("<HH", count, word2) + bytes(count * rec) + extra


class FieldMapTests(unittest.TestCase):
    def test_classes_map_to_prior_types(self):
        fields = bsm.derive_field_map([
            col("level", "int"), col("rare", "flag"),
            col("code", "string"), col("drop", "float"),
            col("unused", "empty")])
        self.assertEqual([f["c_type"] for f in fields],
                         ["s32", "u8", "u32", "f32", "u32"])
        self.assertEqual([f["prior_size"] for f in fields],
                         [4, 1, 4, 4, 4])

    def test_unknown_class_handled(self):
        fields = bsm.derive_field_map([col("weird", "blob"), col("ok", "int")])
        self.assertEqual(fields[0]["c_type"], "?")
        self.assertEqual(fields[0]["prior_size"], 0)
        self.assertIn("weird", bsm.predict_record_size(fields)["unknown_columns"])
        self.assertNotIn("ok", bsm.predict_record_size(fields)["unknown_columns"])

    def test_predict_size_and_alignment(self):
        # 2 ints + 3 flags + 1 string = 8 + 3 + 4 = 15 -> aligned 16
        fields = bsm.derive_field_map([
            col("a", "int"), col("b", "int"), col("f1", "flag"),
            col("f2", "flag"), col("f3", "flag"), col("s", "string")])
        pred = bsm.predict_record_size(fields)
        self.assertEqual(pred["predicted_size"], 15)
        self.assertEqual(pred["predicted_aligned"], 16)

    def test_empty_map_predicts_zero(self):
        pred = bsm.predict_record_size([])
        self.assertEqual((pred["predicted_size"], pred["predicted_aligned"]),
                         (0, 0))


class BinParseTests(unittest.TestCase):
    def test_parse_divisible(self):
        hdr = bsm.parse_bin(binbytes(count=5, rec=12))
        self.assertEqual(hdr["count"], 5)
        self.assertEqual(hdr["word2"], 0)
        self.assertEqual(hdr["body"], 60)
        self.assertTrue(hdr["divisible"])
        self.assertEqual(hdr["derived_record_size"], 12)

    def test_parse_nondivisible(self):
        hdr = bsm.parse_bin(binbytes(count=5, rec=12) + b"\x00")
        self.assertFalse(hdr["divisible"])
        self.assertIsNone(hdr["derived_record_size"])

    def test_parse_truncated(self):
        hdr = bsm.parse_bin(b"\x01")
        self.assertTrue(hdr["truncated"])
        self.assertIsNone(hdr["count"])

    def test_parse_zero_count(self):
        hdr = bsm.parse_bin(struct.pack("<HH", 0, 0) + b"\x00\x00\x00\x00")
        self.assertFalse(hdr["divisible"])
        self.assertIsNone(hdr["derived_record_size"])

    def test_word2_preserved_when_present(self):
        hdr = bsm.parse_bin(struct.pack("<HH", 3, 8) + bytes(3 * 32))
        self.assertEqual(hdr["word2"], 8)
        self.assertEqual(hdr["derived_record_size"], 32)


class ShapeTests(unittest.TestCase):
    def test_u16_index_sequence_detected(self):
        body = b"".join(struct.pack("<H", i) for i in range(5))
        self.assertEqual(bsm.sniff_shape(struct.pack("<HH", 5, 0) + body, 2),
                         "u16-index")

    def test_nonzero_start_is_not_index(self):
        body = b"".join(struct.pack("<H", 2702 + i) for i in range(3))
        self.assertEqual(bsm.sniff_shape(struct.pack("<HH", 3, 0) + body, 2),
                         "")

    def test_ascii_inline_detected(self):
        self.assertEqual(
            bsm.sniff_shape(struct.pack("<HH", 2, 0) + b"nil lit ", 4),
            "ascii-inline")

    def test_binary_body_no_shape(self):
        self.assertEqual(
            bsm.sniff_shape(struct.pack("<HH", 2, 0) + b"\x00\xff" * 4, 4),
            "")

    def test_no_derived_no_shape(self):
        self.assertEqual(bsm.sniff_shape(b"\x00" * 8, None), "")


class VerdictTests(unittest.TestCase):
    def test_count_verdict_exact(self):
        self.assertEqual(bsm.count_verdict(203, 203), "exact")

    def test_count_verdict_rows_minus_one(self):
        self.assertEqual(
            bsm.count_verdict(202, 203), "rows-1 (one compiled-out row)")

    def test_count_verdict_mismatch_and_nobin(self):
        self.assertEqual(bsm.count_verdict(5, 203), "mismatch")
        self.assertEqual(bsm.count_verdict(None, 203), "no-bin")

    def test_size_verdict(self):
        self.assertEqual(bsm.size_verdict(16, 16), "match")
        self.assertIn("mismatch", bsm.size_verdict(16, 12))
        self.assertEqual(bsm.size_verdict(16, None), "underivable")


class JoinTests(unittest.TestCase):
    CENSUS_FACTS = [
        fact("armor.txt", [col("name", "string")], rows=203),
        fact("books.txt", [col("Name", "string")], rows=3),
    ]
    PROBE_BLOCKS = [
        {"block": 0, "size": 10, "names": ["data\\global\\excel\\armor.bin"]},
        {"block": 1, "size": 10,
         "names": ["data\\global\\excel\\orphan.bin"]},
    ]

    def test_join_matches_by_stem(self):
        join = bsm.join_tables(self.CENSUS_FACTS, self.PROBE_BLOCKS)
        self.assertEqual(len(join["joined"]), 1)
        joined_fact, meta = join["joined"][0]
        self.assertEqual(joined_fact["name"], "data\\global\\excel\\armor.txt")
        self.assertEqual(meta["block"], 0)
        self.assertEqual(
            [b["name"] for b in join["bins_no_census"]],
            ["data\\global\\excel\\orphan.bin"])
        self.assertEqual(
            [f["name"] for f in join["txt_no_bin"]],
            ["data\\global\\excel\\books.txt"])

    def test_case_insensitive_stem(self):
        blocks = [{"block": 0, "names": ["data\\global\\excel\\ARMOR.bin"]}]
        join = bsm.join_tables(self.CENSUS_FACTS, blocks)
        self.assertEqual(len(join["joined"]), 1)


class FitTests(unittest.TestCase):
    def test_exact_linear_system_recovered(self):
        # Derived sizes built from costs int=2 flag=1 string=4 empty=0.
        rows = [
            {"int": 3, "flag": 2, "string": 1, "empty": 4, "derived": 6 + 2 + 4},
            {"int": 1, "flag": 0, "string": 2, "empty": 0, "derived": 2 + 8},
            {"int": 0, "flag": 1, "string": 0, "empty": 0, "derived": 1},
        ]
        fit = bsm.fit_class_cost_model(rows)
        self.assertEqual(fit["matches"], 3)
        self.assertEqual(fit["tables"], 3)
        self.assertEqual(fit["int"], 2)
        self.assertEqual(fit["flag"], 1)
        self.assertEqual(fit["string"], 4)
        self.assertEqual(fit["empty"], 0)

    def test_unsolvable_system_counts_partial(self):
        rows = [{"int": 1, "flag": 0, "string": 0, "empty": 0, "derived": 2},
                {"int": 2, "flag": 0, "string": 0, "empty": 0, "derived": 5}]
        fit = bsm.fit_class_cost_model(rows)
        self.assertEqual(fit["matches"], 1)

    def test_rows_without_derived_excluded(self):
        rows = [{"int": 1, "flag": 0, "string": 0, "empty": 0, "derived": None},
                {"int": 2, "flag": 0, "string": 0, "empty": 0, "derived": 8}]
        fit = bsm.fit_class_cost_model(rows)
        self.assertEqual((fit["matches"], fit["tables"]), (1, 1))


class AnalyzeTests(unittest.TestCase):
    def test_analyze_end_to_end_synthetic(self):
        facts = [
            # word model: 1 string (4) + 2 flags (2) -> 6, aligned 6 -> 8
            fact("things.txt", [col("name", "string"),
                                col("a", "flag"), col("b", "flag")], rows=4),
            fact("drops.txt", [col("n", "int")], rows=2),
        ]
        blocks = [
            {"block": 0, "names": ["data\\global\\excel\\things.bin"]},
            {"block": 1, "names": ["data\\global\\excel\\drops.bin"]},
            {"block": 2, "names": ["data\\global\\excel\\nojoin.bin"]},
        ]
        payloads = {
            # count 4 == rows 4, rec 8 -> word model match
            "things": binbytes(count=4, rec=8),
            # count 3 vs rows 2 -> mismatch; body 13 % 3 != 0 -> underivable
            "drops": binbytes(count=3, rec=4, extra=b"\x00"),
        }
        res = bsm.analyze(facts, blocks, payloads)
        self.assertEqual(len(res["tables"]), 2)
        things = next(t for t in res["tables"] if t["table"] == "things.txt")
        self.assertEqual(things["count_verdict"], "exact")
        self.assertEqual(things["derived_record_size"], 8)
        self.assertEqual(things["size_verdict"], "match")
        drops = next(t for t in res["tables"] if t["table"] == "drops.txt")
        self.assertEqual(drops["count_verdict"], "mismatch")
        self.assertIn("underivable", drops["size_verdict"])
        self.assertEqual(len(res["join"]["bins_no_census"]), 1)

    def test_headline_counts_payload_rows(self):
        facts = [fact("things.txt", [col("name", "string")], rows=4)]
        blocks = [{"block": 0,
                   "names": ["data\\global\\excel\\things.bin"]}]
        res = bsm.analyze(facts, blocks,
                          {"things": binbytes(count=4, rec=4)})
        self.assertIn("payloads 1/1", bsm.headline(res))
        self.assertIn("count exact 1", bsm.headline(res))


class EndToEndTests(unittest.TestCase):
    def test_main_over_synthetic_fixtures(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "run", f"t{os.getpid()}")
            census_path = os.path.join(tmp, "census.json")
            probe_path = os.path.join(tmp, "probe.json")
            bins_dir = os.path.join(tmp, "bins")
            os.makedirs(bins_dir)
            facts = {"facts": [
                fact("tiny.txt", [col("code", "string"),
                                  col("n", "int")], rows=3)]}
            with open(census_path, "w") as fh:
                json.dump(facts, fh)
            probe = {"blocks": [
                {"block": 7, "size": 16,
                 "names": ["data\\global\\excel\\tiny.bin"]}]}
            with open(probe_path, "w") as fh:
                json.dump(probe, fh)
            # tiny: string(4)+int(4) -> word model 8; real rec 8, count 3
            with open(os.path.join(bins_dir, "tiny.bin"), "wb") as fh:
                fh.write(binbytes(count=3, rec=8))
            rc = bsm.main(["--out-dir", out, "--census-json", census_path,
                           "--probe-json", probe_path, "--bins-dir", bins_dir])
            self.assertEqual(rc, 0)
            with open(os.path.join(out, "struct_map.json")) as fh:
                data = json.load(fh)
            self.assertEqual(len(data["tables"]), 1)
            self.assertEqual(data["tables"][0]["count_verdict"], "exact")
            self.assertEqual(  # per-column field map present in JSON
                [f["c_type"] for f in data["tables"][0]["fields"]],
                ["u32", "s32"])
            report = open(os.path.join(out, "struct_map.md")).read()
            self.assertIn("tiny.txt", report)
            self.assertIn("| table |", report)

    def test_main_bins_dir_missing_files_skip(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "run", f"t{os.getpid()}")
            census_path = os.path.join(tmp, "census.json")
            probe_path = os.path.join(tmp, "probe.json")
            with open(census_path, "w") as fh:
                json.dump({"facts": [fact("tiny.txt", [col("n", "int")])]}, fh)
            with open(probe_path, "w") as fh:
                json.dump({"blocks": [{"block": 0, "names": [
                    "data\\global\\excel\\tiny.bin"]}]}, fh)
            rc = bsm.main(["--out-dir", out, "--census-json", census_path,
                           "--probe-json", probe_path,
                           "--bins-dir", os.path.join(tmp, "empty-bins")])
            self.assertEqual(rc, 0)
            with open(os.path.join(out, "struct_map.json")) as fh:
                data = json.load(fh)
            self.assertEqual(data["tables"][0]["count_verdict"], "no-bin")


class RealRunTests(unittest.TestCase):
    """Optional real tier: staged 1.14b MPQ + census + probe all present."""

    def setUp(self):
        if not (CENSUS.is_file() and PROBE.is_file() and PATCH_MPQ.is_file()):
            self.skipTest("real census/probe/staged MPQ not staged")

    def test_real_bins_dir_payloads(self):
        bins_dir = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
        if not bins_dir.is_dir():
            self.skipTest("real .bin extraction not staged")
        with open(CENSUS) as fh:
            facts = json.load(fh)["facts"]
        with open(PROBE) as fh:
            blocks = json.load(fh)["blocks"]
        payloads = {}
        for path in bins_dir.glob("*.bin"):
            payloads[path.stem.lower()] = path.read_bytes()
        res = bsm.analyze(facts, blocks, payloads)
        real = [t for t in res["tables"] if t.get("count") is not None]
        self.assertGreater(len(real), 0)
        for t in real:
            self.assertEqual(t["word2"], 0,
                             f"{t['table']}: word2 nonzero breaks the "
                             f"1.14b no-record-length observation")


if __name__ == "__main__":
    unittest.main(verbosity=2)
