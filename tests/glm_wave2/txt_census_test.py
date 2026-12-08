#!/usr/bin/env python3
"""Tests for tools/txt_census.py (wave 44 glm2-txt-structure).

Two layers, mirroring tests/glm_wave2/revert_probe_test.py:

  1. Pure structure analysis on SYNTHETIC TSV fixtures: encoding
     detection (BOM / utf-8 / cp1252 / undecodable-as-utf8 bytes), the
     D2 two-row header convention (row-2 'Expansion' marker row vs real
     data), delimiter verdict, quoted fields with embedded tabs and
     newlines, CRLF vs LF and missing trailing newline, ragged rows,
     NULL frequency, duplicate/whitespace column names, per-column value
     classes, cross-table vocabulary and family grouping, plus an
     end-to-end main() run over a synthetic extract dir into a unique
     per-invocation output dir.
  2. An optional REAL sweep of tools/txt_census.py over the staged 1.14b
     archive + probe output (62 tables). SKIPPED — never failed — when
     those inputs are absent.

Run:  python3 tests/glm_wave2/txt_census_test.py
Real: python3 tools/txt_census.py --out-dir build/glm2-txt-census/run-001
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

import txt_census as tc  # noqa: E402

PROBE = ROOT / "build" / "glm2-revert-probe" / "run-final" / "probe.json"
ARCHIVE = ROOT / "build" / "glm2-asset-sweep" / "mpq" / "patch_d2_114b.mpq"


def tsv(*rows: str, newline: str = "\r\n") -> bytes:
    """Minimal D2-style table bytes: given rows joined by `newline` plus a
    final terminator."""
    return (newline.join(rows) + newline).encode("utf-8")


class EncodingTests(unittest.TestCase):
    def test_plain_ascii_is_utf8_no_bom(self):
        info = tc.detect_encoding(b"a\tb\r\n")
        self.assertFalse(info["bom"])
        self.assertEqual(info["encoding"], "utf-8")
        self.assertEqual(info["replacement_chars"], 0)

    def test_utf8_bom_detected(self):
        info = tc.detect_encoding(b"\xef\xbb\xbfname\r\n")
        self.assertTrue(info["bom"])
        self.assertEqual(info["encoding"], "utf-8-sig")
        self.assertEqual(info["text"], "name\r\n")

    def test_cp1252_fallback(self):
        # 0xE9 = é in cp1252, invalid as utf-8
        info = tc.detect_encoding(b"caf\xe9\r\n")
        self.assertEqual(info["encoding"], "cp1252")
        self.assertIn("café", info["text"])
        self.assertEqual(info["replacement_chars"], 0)

    def test_cp1252_undefined_byte_counts_replacement(self):
        # 0x81 is undefined in cp1252 -> U+FFFD replacement
        info = tc.detect_encoding(b"a\x81b\r\n")
        self.assertEqual(info["encoding"], "cp1252")
        self.assertEqual(info["replacement_chars"], 1)

    def test_nul_bytes_counted(self):
        self.assertEqual(tc.detect_encoding(b"a\x00b\r\n")["nul_bytes"], 1)


class LineEndingTests(unittest.TestCase):
    def test_crlf_counts(self):
        st = tc.line_ending_stats("a\r\nb\r\nc\r\n")
        self.assertEqual(st, {"crlf": 3, "bare_lf": 0, "bare_cr": 0,
                              "trailing_newline": True, "physical_lines": 3})

    def test_bare_lf(self):
        st = tc.line_ending_stats("a\nb\n")
        self.assertEqual((st["crlf"], st["bare_lf"]), (0, 2))
        self.assertTrue(st["trailing_newline"])

    def test_no_trailing_newline(self):
        st = tc.line_ending_stats("a\r\nb")
        self.assertFalse(st["trailing_newline"])
        self.assertEqual(st["physical_lines"], 2)

    def test_empty_text(self):
        self.assertEqual(tc.line_ending_stats("")["physical_lines"], 0)


class TwoRowConventionTests(unittest.TestCase):
    def test_expansion_marker_row_classified_and_excluded(self):
        raw = tsv("name\tcode\tcost",
                  "Expansion\texpand\t1",
                  "Cap\tcap\t5",
                  "Sword\tswd\t10")
        facts = tc.census_table(raw, "data\\global\\excel\\thing.txt")
        self.assertTrue(facts["expansion_row"])
        self.assertEqual(facts["data_rows"], 2)
        self.assertEqual(facts["header_columns"], 3)

    def test_row2_real_data_is_not_an_expansion_row(self):
        # the observed 1.14b behavior: e.g. books.txt row 2 cell 1 'unused'
        raw = tsv("name\tcompleted", "unused\t1", "real\t0")
        facts = tc.census_table(raw, "data\\global\\excel\\books.txt")
        self.assertFalse(facts["expansion_row"])
        self.assertEqual(facts["data_rows"], 2)


class DelimiterTests(unittest.TestCase):
    def test_tab_verdict(self):
        f = tc.census_table(tsv("a\tb\tc", "1\t2\t3"), "t.txt")
        self.assertEqual(f["delimiter"]["verdict"], "tab")

    def test_comma_file_is_not_tab(self):
        raw = b"a,b,c\r\n1,2,3\r\n"
        f = tc.census_table(raw, "t.txt")
        self.assertEqual(f["delimiter"]["verdict"], "not-tab")
        self.assertEqual(f["delimiter"]["counts"][","], 2)


class QuotedFieldTests(unittest.TestCase):
    def test_embedded_tab_and_newline_in_quotes(self):
        raw = (b'name\tdesc\r\n'
               b'x\t"line1\tstill-line1\r\nline2"\r\n'
               b'y\tplain\r\n')
        f = tc.census_table(raw, "q.txt")
        self.assertGreater(f["oddities"]["quote_chars"], 0)
        self.assertEqual(f["oddities"]["fields_with_tab"], 1)
        self.assertEqual(f["oddities"]["embedded_newline_cells"], 1)
        self.assertEqual(f["oddities"]["embedded_newline_rows"], 1)
        self.assertEqual(f["data_rows"], 2)  # csv folded the quote back

    def test_unquoted_tabs_are_delimiters(self):
        raw = tsv("a\tb", "1\t2")
        f = tc.census_table(raw, "u.txt")
        self.assertEqual(f["oddities"]["fields_with_tab"], 0)
        self.assertEqual(f["data_rows"], 1)


class RaggedAndNullTests(unittest.TestCase):
    def test_ragged_rows_counted(self):
        raw = tsv("a\tb\tc", "1\t2\t3", "9\t8", "7\t6")  # two short rows
        f = tc.census_table(raw, "r.txt")
        self.assertEqual(f["ragged_rows"], 2)
        self.assertEqual(f["row_length_min"], 2)
        self.assertEqual(f["row_length_max"], 3)
        self.assertEqual(f["row_length_mode"], 2)

    def test_null_frequency(self):
        raw = tsv("a\tb\tc", "1\t\t3", "\t\t", "x\ty\tz")
        f = tc.census_table(raw, "n.txt")
        self.assertEqual(f["data_rows"], 3)
        self.assertEqual(f["total_cells"], 9)
        self.assertEqual(f["empty_cells"], 4)
        by_name = {c["name"]: c for c in f["columns"]}
        self.assertEqual(by_name["b"]["empty"], 2)
        self.assertEqual(by_name["a"]["empty"], 1)

    def test_duplicate_and_whitespace_names(self):
        raw = tsv("code\tcode\tcode ", "1\t2\t3")
        f = tc.census_table(raw, "d.txt")
        self.assertEqual(f["duplicate_header_names"], 1)
        self.assertEqual(f["whitespace_quirk_names"], 1)


class ValueClassTests(unittest.TestCase):
    def test_flag_int_float_string_empty(self):
        raw = tsv("f\ti\tx\ts\tnone",
                  "0\t-3\t1.5\tcap\t",
                  "1\t4\t2.0\t sword  \t")
        f = tc.census_table(raw, "v.txt")
        classes = {c["name"]: c["class"] for c in f["columns"]}
        self.assertEqual(classes, {"f": "flag", "i": "int", "x": "float",
                                   "s": "string", "none": "empty"})

    def test_int_not_mistaken_for_flag(self):
        raw = tsv("a", "0", "2")
        self.assertEqual(tc.census_table(raw, "i.txt")["columns"][0]["class"],
                         "int")


class AggregateTests(unittest.TestCase):
    def facts_pair(self):
        a = tc.census_table(tsv("name\tcode", "cap\tcap"), "data\\x\\a.txt")
        b = tc.census_table(tsv("name\tcost", "hat\t5"),
                            "data\\x\\b.txt")
        return [a, b]

    def test_vocabulary_counts_shared_columns(self):
        agg = tc.aggregate(self.facts_pair())
        self.assertEqual(agg["tables"], 2)
        self.assertEqual(agg["total_data_rows"], 2)
        vocab = dict(agg["vocabulary"])
        self.assertEqual(vocab["name"], 2)
        self.assertEqual(vocab["code"], 1)
        self.assertEqual(vocab["cost"], 1)
        self.assertEqual(agg["vocab_size"], 3)

    def test_family_grouping(self):
        fam = tc.table_family("data\\global\\excel\\monstats.txt")
        self.assertEqual(fam, "monstats-class")
        self.assertEqual(tc.table_family("data\\x\\levels.txt"),
                         "level-class")
        self.assertEqual(tc.table_family("data\\x\\mystery.txt"), "other")
        agg = tc.aggregate(self.facts_pair())
        self.assertIn("other", agg["families"])

    def test_family_type_map_shape(self):
        facts = [
            tc.census_table(tsv("name\tcode", "a\tb"), "data\\g\\a.txt"),
            tc.census_table(tsv("name\tlvl", "c\t1"), "data\\g\\b.txt"),
        ]
        for f in facts:
            f["family"] = "test-class"
        fmap = tc.family_type_map(facts)
        ent = fmap["test-class"]
        self.assertEqual(ent["tables"], 2)
        self.assertIn("name", ent["core_columns"])
        self.assertNotIn("code", ent["core_columns"])  # only 1/2 tables

    def test_all_named_tables_have_a_known_family(self):
        for tables in tc.FAMILIES.values():
            self.assertTrue(tables)
        total = sum(len(t) for t in tc.FAMILIES.values())
        self.assertEqual(total, 62)  # exactly the revert-named set


class EndToEndTests(unittest.TestCase):
    def test_main_from_dir_synthetic(self):
        base = ROOT / "build" / "glm2-txt-census"
        base.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="txt-census-test-",
                                         dir=str(base)) as tmp:
            src = os.path.join(tmp, "src")
            os.makedirs(src)
            with open(os.path.join(src, "a.txt"), "wb") as fh:
                fh.write(tsv("name\tcode", "Expansion\tx", "cap\tcap"))
            with open(os.path.join(src, "b.txt"), "wb") as fh:
                fh.write(tsv("name\tcost", "hat\t5", newline="\n"))
            out = os.path.join(tmp, f"out-{time.time_ns()}")
            rc = tc.main(["--from-dir", src, "--out-dir", out])
            self.assertEqual(rc, 0)
            with open(os.path.join(out, "census.json")) as fh:
                data = json.load(fh)
            self.assertEqual(data["aggregate"]["tables"], 2)
            self.assertEqual(data["aggregate"]["total_data_rows"], 2)
            self.assertTrue(os.path.exists(os.path.join(out, "census.md")))
            # rerun hits the cache
            rc = tc.main(["--from-dir", src, "--out-dir", out])
            self.assertEqual(rc, 0)


@unittest.skipUnless(PROBE.exists() and ARCHIVE.exists(),
                     "real inputs absent (probe output / staged 1.14b MPQ)")
class RealSweepTests(unittest.TestCase):
    def test_real_census_62_tables(self):
        out = (ROOT / "build" / "glm2-txt-census" /
               f"test-{os.getpid()}-{time.time_ns()}")
        proc = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "txt_census.py"),
             "--out-dir", str(out)],
            capture_output=True, text=True, timeout=600)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("tables=62", proc.stdout)
        data = json.loads((out / "census.json").read_text())
        self.assertEqual(data["aggregate"]["tables"], 62)
        self.assertEqual(data["aggregate"]["total_bytes"], 2_850_189)
        self.assertGreater(data["aggregate"]["total_data_rows"], 10_000)
        self.assertTrue((out / "census.md").exists())
        print(f"\nreal sweep: {proc.stdout.strip().splitlines()[-1]}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
