#!/usr/bin/env python3
"""gameexe_widen_test.py — fast machinery tests for the gameexe widen
lane (selection widened from 24 to 96 stratified leaves of the 1.14d
Game.exe monolith).

Covers, on authored synthetic fixtures only (no game bytes, no Unicorn,
no Ghidra, no compilation — the full widen run is an explicit opt-in
documented in docs/reversing/GAMEEXE_WIDEN.md):

  * stratified selection (scale.py select_candidates): the --nonleaf
    stratum reserves slots for NON-leaf census candidates disjoint from
    the leaf picks, keeping float-hinted and computed-jump rows out;
    strata compose (leaf + float + nonleaf picks sorted, disjoint);
    counts clamp to their pools; existing leaf/float behaviour and
    rejection counts unchanged;
  * cmd_select plumbing: --nonleaf writes the merged entries file and
    names the nonleaf reservation in the rationale; repeated --exclude
    keeps strata and earlier corpora disjoint;
  * the widen batch split: stratum files partition the selection (no
    dupes across or within batches, every batch <= the split size);
  * the fp80-standalone lifter variant used for the float stratum: the
    one-string patch anchor exists exactly once in the live lifter and
    the generated variant parses (compile check only).

    python3 tests/glm_wave2/gameexe_widen_test.py

Scratch output: build/glm2-gameexe-widen/test/run-*/ (ignored; unique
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

SCRATCH_BASE = ROOT / "build/glm2-gameexe-widen/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


class NonleafStratumTest(unittest.TestCase):
    CEN = {"functions": [
        cfn(0x1000, 10),                       # leaf, band 0 pick
        cfn(0x1100, 200, leaf=False),          # non-leaf candidate
        cfn(0x1200, 150, leaf=False),          # non-leaf candidate
        cfn(0x1300, 90, leaf=False, computed_jump=True),   # kept out
        cfn(0x1400, 80, leaf=False, float_insn=1),         # kept out
        cfn(0x5000, 50),                       # leaf, band 1 pick
        cfn(0x9000, 30),                       # leaf, band 2 pick
    ]}

    def test_nonleaf_reservations_disjoint_from_leaves(self):
        sel = scale.select_candidates(self.CEN, 3, 200, nonleaf_count=2)
        self.assertEqual(sel["nonleaf_picked"], 2)
        self.assertEqual(sel["entries"],
                         [0x1000, 0x1100, 0x1200, 0x5000, 0x9000])
        self.assertEqual(len(sel["entries"]), len(set(sel["entries"])))

    def test_nonleaf_keeps_out_float_and_computed_jumps(self):
        sel = scale.select_candidates(self.CEN, 0, 200, nonleaf_count=8)
        self.assertEqual(sel["nonleaf_picked"], 2)   # clamps to the pool
        self.assertEqual(sel["entries"], [0x1100, 0x1200])
        self.assertEqual(sel["bands"], 2)            # 2 bands for 2 picks

    def test_strata_compose_float_plus_nonleaf(self):
        sel = scale.select_candidates(self.CEN, 1, 200, float_count=1,
                                      nonleaf_count=1)
        # no leaf carries a float hint here (0x1400 is non-leaf), so the
        # float slot returns to the leaf bands: one band -> biggest leaf
        # 0x5000; the nonleaf slot takes the biggest callable body
        self.assertEqual(sel["entries"], [0x1100, 0x5000])
        self.assertEqual(sel["float_picked"], 0)

    def test_float_stratum_still_reserves_from_leaf_pool(self):
        cen = {"functions": [cfn(0x1000, 10, float_insn=1),
                             cfn(0x2000, 20),
                             cfn(0x3000, 200, leaf=False)]}
        sel = scale.select_candidates(cen, 2, 200, float_count=1)
        self.assertEqual(sel["entries"], [0x1000, 0x2000])
        self.assertEqual(sel["float_picked"], 1)

    def test_leaf_behaviour_unchanged_without_nonleaf(self):
        sel = scale.select_candidates(self.CEN, 3, 200)
        self.assertEqual(sel["nonleaf_picked"], 0)
        self.assertEqual(sel["entries"], [0x1000, 0x5000, 0x9000])
        self.assertEqual(sel["rejected"]["non_leaf"], 4)

    def test_nonleaf_respects_insns_bound_and_exclude(self):
        sel = scale.select_candidates(self.CEN, 0, 120, exclude={0x1100},
                                      nonleaf_count=4)
        # 0x1100 excluded by --exclude; 0x1200 (150 insns) is over the
        # 120 bound; 0x1300 (computed jump) and 0x1400 (float) are never
        # non-leaf candidates -> the pool is empty
        self.assertEqual(sel["entries"], [])

    def test_nonleaf_respects_insns_bound_admitting_one(self):
        sel = scale.select_candidates(self.CEN, 0, 160, exclude={0x1100},
                                      nonleaf_count=4)
        self.assertEqual(sel["entries"], [0x1200])

    def test_deterministic(self):
        a = scale.select_candidates(self.CEN, 3, 200, nonleaf_count=2)
        b = scale.select_candidates(self.CEN, 3, 200, nonleaf_count=2)
        self.assertEqual(a, b)


class StrataPlumbingTest(unittest.TestCase):
    def test_cmd_select_nonleaf_entries_and_rationale(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            cj = d / "census.json"
            cj.write_text(json.dumps({"functions": [
                cfn(0x1000, 10), cfn(0x1100, 200, leaf=False),
                cfn(0x5000, 12)]}))
            out = d / "entries.txt"
            rc = scale.main(["select", "--census", str(cj), "--count", "1",
                             "--max-insns", "200", "--nonleaf", "1",
                             "--out", str(out)])
            self.assertEqual(rc, 0)
            entries = [int(x, 16) for x in out.read_text().split()]
            # leaf band (one band over 0x1000/0x5000) -> biggest 0x5000;
            # nonleaf slot -> 0x1100
            self.assertEqual(entries, [0x1100, 0x5000])
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)

    def test_exclude_chain_keeps_strata_disjoint(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            cj = d / "census.json"
            cj.write_text(json.dumps({"functions": [
                cfn(0x1000, 40), cfn(0x2000, 80), cfn(0x3000, 120)]}))
            f1 = d / "s1.txt"
            f2 = d / "s2.txt"
            scale.main(["select", "--census", str(cj), "--count", "1",
                        "--max-insns", "200", "--out", str(f1)])
            scale.main(["select", "--census", str(cj), "--count", "1",
                        "--max-insns", "200", "--exclude", str(f1),
                        "--out", str(f2)])
            e1 = [int(x, 16) for x in f1.read_text().split()]
            e2 = [int(x, 16) for x in f2.read_text().split()]
            self.assertFalse(set(e1) & set(e2))
            self.assertEqual(len(e1) + len(e2), 2)
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


class BatchSplitTest(unittest.TestCase):
    def test_batches_partition_selection(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            rows = [cfn(0x1000 + 0x10 * i, 30 + i % 170) for i in range(96)]
            cj = d / "census.json"
            cj.write_text(json.dumps({"functions": rows}))
            allf = d / "all.txt"
            scale.main(["select", "--census", str(cj), "--count", "96",
                        "--max-insns", "200", "--out", str(allf)])
            entries = [int(x, 16) for x in allf.read_text().split()]
            self.assertEqual(len(entries), 96)
            seen: set[int] = set()
            for b in range(4):
                chunk = entries[b * 24:(b + 1) * 24]
                self.assertLessEqual(len(chunk), 24)
                self.assertFalse(set(chunk) & seen)
                seen |= set(chunk)
            self.assertEqual(len(seen), 96)
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


class Fp80VariantTest(unittest.TestCase):
    """The float stratum lifts with a private lifter variant (run.py
    --lifter): the live pcodelift.py with FuncLifter's default x87 flipped
    to fp80-standalone (DIFFTEST_FLOAT.md). Machinery only: the patch
    anchor is unique and the variant parses."""

    ANCHOR = 'x87: str = "binary64"'
    FLIP = 'x87: str = "fp80-standalone"'

    def test_anchor_unique_and_variant_parses(self):
        import py_compile
        src = (ROOT / "tools/recomp/pcodelift.py").read_text()
        self.assertEqual(src.count(self.ANCHOR), 1)
        variant = src.replace(self.ANCHOR, self.FLIP, 1)
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            vf = d / "lifter_fp80.py"
            vf.write_text(variant)
            py_compile.compile(str(vf), doraise=True)
        finally:
            if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
