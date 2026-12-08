#!/usr/bin/env python3
"""scale_report_test.py — summary-table rendering tests for
tools/recomp/difftest/scale.py cmd_report, focused on the verdict
`order` list: every corpus category present in a report.json — incl.
round-4's record-artifact -> RECORD-ARTIFACT — must get its own summary
column in its canonical position, and absent categories must not add
columns.

Authored synthetic fixtures only (no game bytes, no Unicorn, no
compilation).

    python3 tests/glm_wave2/scale_report_test.py

Scratch output: build/glm2-scale-report/test/run-*/ (ignored; unique per
run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import shutil
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-scale-report/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)


def header(text: str) -> list[str]:
    """Cells of the summary table's header row (the md's first line)."""
    line = text.splitlines()[0]
    assert line.startswith("| module |"), line
    return [c.strip() for c in line.strip("|").split("|")][1:]


class SummaryOrderTest(unittest.TestCase):
    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    @staticmethod
    def fn(entry, verdict, **kw):
        d = {"entry": entry, "name": f"FUN_{entry:08x}", "group": "leaf",
             "size": 16, "ops": 8, "coverage": 0.5,
             "verdict": verdict, "seeds": {}}
        d.update(kw)
        return d

    def write(self, functions, name="report.json") -> Path:
        doc = {"meta": {"inputs": {"pcode": {"sha256": "pc"},
                                   "pe": {"sha256": "pe"}}},
               "functions": functions}
        rp = self.dir / name
        rp.write_text(json.dumps(doc))
        return rp

    def run_report(self, rp: Path, md_name="corpus.md") -> str:
        md = self.dir / md_name
        rc = scale.main(["report", f"moda={rp}", "--md", str(md)])
        self.assertEqual(rc, 0)
        return md.read_text()

    def test_record_artifact_row_gets_summary_column(self):
        rp = self.write([
            self.fn(0x401000, "pass"),
            self.fn(0x401010, "untriaged-liveness"),
            # a round-4-shaped record-artifact row: one seed's lifted flag
            # record UNSAT for its own operand images (docs/FLAG_POLICY.md)
            self.fn(0x401020, "record-artifact", seeds={
                "0": {"outcome": "pass", "why": ""},
                "1": {"outcome": "record-artifact",
                      "why": "lifted flag record after 0x401023 (sub) is "
                             "UNSAT for its own operand images: CF: image "
                             "requires 0, record claims 1"}}),
        ])
        text = self.run_report(rp)
        # one column per present category + TOTAL, in the order list's order
        self.assertEqual(
            header(text),
            ["VERIFIED-IDENTICAL", "UNTRIAGED-LIVENESS", "RECORD-ARTIFACT",
             "TOTAL"])
        self.assertIn("| moda | 1 | 1 | 1 | 3 |", text)
        self.assertIn("| **total** | **1** | **1** | **1** | **3** |", text)
        # the detail table names verdict and category explicitly
        self.assertIn("| record-artifact | RECORD-ARTIFACT |", text)
        self.assertIn("`0x00401020`", text)

    def test_record_artifact_sits_between_liveness_and_diverged(self):
        rp = self.write([
            self.fn(0x401000, "pass"),
            self.fn(0x401010, "record-artifact"),
            self.fn(0x401020, "untriaged-liveness"),
            self.fn(0x401030, "fail"),
        ])
        text = self.run_report(rp)
        hdr = header(text)
        self.assertEqual(
            hdr, ["VERIFIED-IDENTICAL", "UNTRIAGED-LIVENESS",
                  "RECORD-ARTIFACT", "DIVERGED", "TOTAL"])
        self.assertIn("| moda | 1 | 1 | 1 | 1 | 4 |", text)

    def test_absent_record_artifact_adds_no_column(self):
        # regression guard for rounds 1-3 tables: no record-artifact rows
        # -> no RECORD-ARTIFACT column (hdr filters on presence)
        rp = self.write([
            self.fn(0x401000, "pass"),
            self.fn(0x401010, "fail"),
        ])
        text = self.run_report(rp)
        self.assertEqual(header(text),
                         ["VERIFIED-IDENTICAL", "DIVERGED", "TOTAL"])
        self.assertNotIn("RECORD-ARTIFACT", text)
        self.assertIn("| moda | 1 | 1 | 2 |", text)

    def test_record_artifact_with_triage_facts_renders(self):
        # a row that also carries triage facts keeps them in its notes
        rp = self.write([
            self.fn(0x401000, "record-artifact", triage={
                "pc": 0x401004, "mnemonic": "sub",
                "ops": {"suspect_ops": ["INT_SUB"]}}),
        ])
        text = self.run_report(rp)
        self.assertEqual(header(text), ["RECORD-ARTIFACT", "TOTAL"])
        self.assertIn("| moda | 1 | 1 |", text)
        self.assertIn("first divergence @ 0x401004 (sub) [INT_SUB]", text)


if __name__ == "__main__":
    unittest.main()
