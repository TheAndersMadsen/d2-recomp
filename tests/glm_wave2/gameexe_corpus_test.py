#!/usr/bin/env python3
"""gameexe_corpus_test.py — fast machinery tests for the gameexe corpus
lane (the 1.14d Game.exe monolith as a 4th differential-corpus module).

Covers, on authored synthetic fixtures only (no game bytes, no Unicorn,
no Ghidra, no compilation — the full corpus run is an explicit opt-in
documented in docs/reversing/GAMEEXE_CORPUS.md):

  * scale.py select_candidates / select: census rows (export_pcode.py
    --census: per-function facts, no P-code) -> non-thunk census-leaf
    candidates bounded by instruction count with float-hinted rows
    dropped unless allowed; equal-width bands over the pool's entry
    range pick the biggest candidate per band (op coverage scales with
    body size; entry breaks ties); unfilled bands rest-fill biggest-
    first; rejection counts record the rationale; deterministic and
    sorted; degenerate inputs empty;
  * scale.py prepare with batched filtered exports (repeated
    --pcode-json): one JSONL with every function, entries as ints, ops
    and per-function jumptables preserved, duplicate entries rejected,
    provenance covering every batch (single-input shape unchanged);
  * the 4-module roll-up: report aggregation keeps four module labels
    distinct with correct totals (scale.py report).

    python3 tests/glm_wave2/gameexe_corpus_test.py

Scratch output: build/glm2-gameexe-corpus/test/run-*/ (ignored; unique
per run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import shutil
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import scale  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-gameexe-corpus/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0, size=None,
        name=None):
    """One export_pcode.py --census row."""
    return {"name": name or f"FUN_{entry:08x}", "entry": entry,
            "size": size if size is not None else insns * 3,
            "insns": insns, "thunk": thunk, "calls": 0 if leaf else 1,
            "callind": False, "computed_jump": False, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


class SelectCandidatesTest(unittest.TestCase):
    def test_band_spread_picks_biggest_per_band(self):
        # three bands over [0x1000, 0x9000]; per band the biggest under
        # the bound wins, not the smallest (op coverage scales with size)
        cen = {"functions": [
            cfn(0x1000, 10), cfn(0x1010, 50),        # band 0 -> 0x1010
            cfn(0x5000, 12),                          # band 1 -> 0x5000
            cfn(0x9000, 11), cfn(0x9010, 4),          # band 2 -> 0x9000
        ]}
        sel = scale.select_candidates(cen, 3, 200)
        self.assertEqual(sel["entries"], [0x1010, 0x5000, 0x9000])
        self.assertEqual(sel["bands"], 3)
        self.assertEqual(sel["pool"], 5)
        self.assertEqual(sel["rejected"],
                         {"thunks": 0, "non_leaf": 0, "over_insns": 0,
                          "float": 0})

    def test_band_tie_breaks_to_lower_entry(self):
        cen = {"functions": [cfn(0x2000, 40), cfn(0x1000, 40)]}
        sel = scale.select_candidates(cen, 2, 200)
        self.assertEqual(sel["entries"], [0x1000, 0x2000])

    def test_filters_and_rejection_counts(self):
        cen = {"functions": [
            cfn(0x1000, 10),                    # kept
            cfn(0x1100, 3, thunk=True),         # thunk
            cfn(0x1200, 9, leaf=False),         # calls out
            cfn(0x1300, 201),                   # over the insn bound
            cfn(0x1400, 9, float_insn=1),       # float hint
        ]}
        sel = scale.select_candidates(cen, 8, 200)
        self.assertEqual(sel["entries"], [0x1000])
        self.assertEqual(sel["rejected"], {"thunks": 1, "non_leaf": 1,
                                           "over_insns": 1, "float": 1})

    def test_insns_bound_respected(self):
        cen = {"functions": [cfn(0x1000, 200), cfn(0x2000, 201)]}
        sel = scale.select_candidates(cen, 8, 200)
        self.assertEqual(sel["entries"], [0x1000])
        self.assertEqual(sel["rejected"]["over_insns"], 1)

    def test_allow_float_keeps_hinted_rows(self):
        cen = {"functions": [cfn(0x1000, 10, float_insn=1)]}
        self.assertEqual(scale.select_candidates(cen, 4, 200)["entries"], [])
        sel = scale.select_candidates(cen, 4, 200, allow_float=True)
        self.assertEqual(sel["entries"], [0x1000])
        self.assertEqual(sel["rejected"]["float"], 0)

    def test_rest_fill_biggest_first(self):
        # two bands, both already served: rest-fill only runs when a band
        # is empty — cluster everything in one band, keep one wide gap
        cen = {"functions": [cfn(0x1000, 5), cfn(0x1010, 7),
                             cfn(0x1018, 9), cfn(0x8000, 3)]}
        sel = scale.select_candidates(cen, 4, 200)
        # band 0 picks 0x1018 (9 insns); band 1 (empty band at the wide
        # gap) rest-fills biggest-first: 0x1010 (7), then 0x1000 (5),
        # then 0x8000 (3)
        self.assertEqual(sel["entries"], [0x1000, 0x1010, 0x1018, 0x8000])

    def test_deterministic_sorted_and_degenerate(self):
        cen = {"functions": [cfn(0x5000, 10), cfn(0x1000, 20)]}
        a = scale.select_candidates(cen, 5, 200)
        b = scale.select_candidates(cen, 5, 200)
        self.assertEqual(a, b)
        self.assertEqual(a["entries"], sorted(a["entries"]))
        self.assertEqual(a["entries"], [0x1000, 0x5000])
        self.assertEqual(scale.select_candidates({"functions": []}, 4,
                                                 200)["entries"], [])
        self.assertEqual(scale.select_candidates(cen, 0, 200)["entries"],
                         [])

    def test_cmd_select_writes_entries_and_rationale(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            cj = d / "census.json"
            cj.write_text(json.dumps({"functions": [
                cfn(0x1000, 10), cfn(0x1010, 50),
                cfn(0x1100, 3, thunk=True),
                cfn(0x5000, 12)]}))
            out = d / "entries.txt"
            rc = scale.main(["select", "--census", str(cj), "--count", "2",
                             "--max-insns", "200", "--out", str(out)])
            self.assertEqual(rc, 0)
            entries = [int(x, 16) for x in out.read_text().split()]
            self.assertEqual(entries, [0x1010, 0x5000])
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


def vn(space, off, size):
    return {"space": space, "offset": off, "size": size}


def synth_fn(entry, name=None, jumptables=None):
    ops = [
        {"pc": entry, "next": entry + 3, "seq": 0, "op": "INT_ADD",
         "inputs": [vn("register", 0, 4), vn("const", 1, 4)],
         "out": [vn("register", 0, 4)]},
        {"pc": entry + 3, "next": entry + 4, "seq": 1, "op": "RETURN",
         "inputs": [], "out": []},
    ]
    rec = {"name": name or f"FUN_{entry:08x}", "entry": entry,
           "size": 4, "op_count": 2, "ops": ops}
    if jumptables is not None:
        rec["jumptables"] = jumptables
    return rec


def synth_doc(funcs):
    return {"binary": "SYNTH.dll", "language_id": "x86:LE:32:default",
            "compiler_spec": "windows", "image_base": 0x400000,
            "function_count": len(funcs),
            "op_count": sum(len(f["ops"]) for f in funcs),
            "functions": funcs}


class PrepareBatchMergeTest(unittest.TestCase):
    """Repeated --pcode-json (batched filtered exports) -> one JSONL."""

    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    def _pe(self):
        from difftest_scale_test import build_pe
        pe_bytes, _ = build_pe([], base=0x400000)
        pe_path = self.dir / "SYNTH.dll"
        pe_path.write_bytes(pe_bytes)
        return pe_path

    def test_batches_merge_into_one_jsonl(self):
        pe_path = self._pe()
        b0 = self.dir / "b0.json"
        b0.write_text(json.dumps(synth_doc([
            synth_fn(0x401000),
            synth_fn(0x401040, name="DISP",
                     jumptables=[{"pc": 0x401040, "targets": [0x4010a0],
                                  "resolved": True}])]))) 
        b1 = self.dir / "b1.json"
        b1.write_text(json.dumps(synth_doc([synth_fn(0x401020)])))
        out = self.dir / "out"
        rc = scale.main(["prepare", "--name", "synth",
                         "--pe", str(pe_path),
                         "--pcode-json", str(b0),
                         "--pcode-json", str(b1),
                         "--out", str(out)])
        self.assertEqual(rc, 0)
        lines = [json.loads(x) for x in
                 (out / "synth_pcode.jsonl").read_text().splitlines()]
        self.assertEqual([x["entry"] for x in lines],
                         [0x401000, 0x401020, 0x401040])   # merged, sorted
        disp = lines[2]
        self.assertEqual(disp["name"], "DISP")
        self.assertEqual(disp["jumptables"],
                         [{"pc": 0x401040, "targets": [0x4010a0],
                           "resolved": True}])
        prov = json.loads((out / "prepare.json").read_text())
        paths = prov["pcode_json"]["paths"]
        self.assertEqual([Path(p["path"]).name for p in paths], ["b0.json",
                                                                 "b1.json"])
        self.assertTrue(all(p["sha256"] for p in paths))
        self.assertEqual(len(prov["pcode_json"]["sha256"]), 64)
        # the merged JSONL loads in the lifter's module loader
        import pcodelift
        mod = pcodelift._load_module(str(out / "synth_pcode.jsonl"))
        self.assertEqual(sorted(mod.functions),
                         [0x401000, 0x401020, 0x401040])

    def test_single_batch_keeps_provenance_shape(self):
        pe_path = self._pe()
        b0 = self.dir / "b0.json"
        b0.write_text(json.dumps(synth_doc([synth_fn(0x401000)])))
        out = self.dir / "out"
        rc = scale.main(["prepare", "--name", "synth", "--pe", str(pe_path),
                         "--pcode-json", str(b0), "--out", str(out)])
        self.assertEqual(rc, 0)
        prov = json.loads((out / "prepare.json").read_text())
        self.assertEqual(Path(prov["pcode_json"]["path"]).name, "b0.json")
        self.assertNotIn("paths", prov["pcode_json"])

    def test_duplicate_entry_across_batches_rejected(self):
        pe_path = self._pe()
        for name in ("b0", "b1"):
            (self.dir / f"{name}.json").write_text(json.dumps(
                synth_doc([synth_fn(0x401000)])))
        with self.assertRaises(SystemExit):
            scale.main(["prepare", "--name", "synth", "--pe", str(pe_path),
                        "--pcode-json", str(self.dir / "b0.json"),
                        "--pcode-json", str(self.dir / "b1.json"),
                        "--out", str(self.dir / "out")])


class FourModuleRollupTest(unittest.TestCase):
    def test_report_keeps_four_modules_distinct(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            specs = []
            for i, (mod, verdict) in enumerate([
                    ("dsetup", "pass"), ("storm", "pass"),
                    ("stormcrypto", "pass"), ("gameexe114d",
                                              "untriaged-liveness")]):
                fn = {"entry": 0x401000 + 0x10 * i, "name": f"f{i}",
                      "group": "leaf", "size": 16, "ops": 8,
                      "coverage": 0.5, "verdict": verdict, "seeds": {}}
                rp = d / f"{mod}.json"
                rp.write_text(json.dumps(
                    {"meta": {"inputs": {}}, "functions": [fn]}))
                specs.append(f"{mod}={rp}")
            md = d / "rollup.md"
            rc = scale.main(["report", *specs, "--md", str(md)])
            self.assertEqual(rc, 0)
            text = md.read_text()
            for mod in ("dsetup", "storm", "stormcrypto", "gameexe114d"):
                self.assertIn(f"| {mod} ", text)
            # totals: 3 pass + 1 untriaged-liveness over 4 functions
            self.assertIn("| **total** | **3** | **1** | **4** |", text)
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


if __name__ == "__main__":
    unittest.main()
