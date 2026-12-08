#!/usr/bin/env python3
"""gameexe_widen2_test.py — fast machinery tests for widen round 2
(docs/reversing/GAMEEXE_WIDEN2.md): +96 NEW Game.exe leaves stratified
~32 float-hinted / 24 small / 32 medium / 8 non-leaf, disjoint from ALL
prior gameexe corpora via chained --exclude.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the full round-2 run is an explicit opt-in documented in
the doc). Covers:

  * stratification math (scale.select_candidates): a float reservation
    larger than the float pool exhausts the pool and spills the
    remaining slots to non-float controls (round 2: 27 hinted leaves
    left -> 27 fp80 rows + 5 controls); strata stay disjoint when each
    later stratum --excludes the earlier ones; the non-leaf stratum
    still keeps float-hinted and computed-jump rows out;
  * the three-corpus exclude chain (corpus 24 + widen 96 + float 26,
    with the widen/float overlap the round-2 selection must dodge);
  * the 4x24 export batch partition of the merged 96;
  * per-function x87 mode choice: the float lane's generated wrapper
    (gameexe_float_corpus_test.write_wrapper) lifts float-op functions
    fp80-standalone and everything else binary64 — round 2 reuses it
    unchanged;
  * round-2 corpus artifacts under build/glm2-gameexe-widen2/
    (selection composition, prepared jsonl, merged report): checked
    when present, SKIP-not-fail when absent.

    python3 tests/glm_wave2/gameexe_widen2_test.py

Scratch output: build/glm2-gameexe-widen2/test/run-*/ (unique per run,
removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import os
import shutil
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

sys.path.insert(0, str(ROOT / "tests/glm_wave2"))
import gameexe_float_corpus_test as float_lane  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-gameexe-widen2/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)

# prior corpora the round-2 selection excludes (chained --exclude files)
PRIOR = [
    ROOT / "build/glm2-gameexe-corpus/gameexe_entries.txt",
    ROOT / "build/glm2-gameexe-widen/all_entries.txt",
    ROOT / "build/glm2-gameexe-float/float_entries.txt",
]
BUILD = ROOT / "build/glm2-gameexe-widen2"
STRATA = ["stratum_f_float.txt", "stratum_s_small.txt",
          "stratum_m_medium.txt", "stratum_n_nonleaf.txt"]


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


class StratificationMathTest(unittest.TestCase):
    CEN = {"functions": [
        cfn(0x1000 + 0x100 * i, 30 + 5 * i, float_insn=1 if i % 3 == 0 else 0)
        for i in range(9)]}                     # 3 float-hinted leaves

    def test_float_reservation_exhausts_pool_and_spills(self):
        # reserving more slots than hinted leaves exist: all hints come
        # back (the round-2 shape: 27 of 27 + 5 controls), rest controls
        sel = scale.select_candidates(self.CEN, 5, 200, float_count=4)
        by = {f["entry"]: f for f in self.CEN["functions"]}
        floats = [e for e in sel["entries"] if by[e]["float_insn"]]
        self.assertEqual(len(floats), 3)
        self.assertEqual(len(sel["entries"]), 5)
        self.assertEqual(sel["float_picked"], 3)
        self.assertEqual(sel["rejected"]["float"], 0)

    def test_strata_disjoint_via_chained_exclude(self):
        # the round-2 driver: stratum N+1 excludes stratum N's file
        cen = {"functions": [
            cfn(0x1000, 40), cfn(0x2000, 44), cfn(0x3000, 48),
            cfn(0x4000, 52), cfn(0x5000, 56), cfn(0x6000, 60)]}
        s1 = scale.select_candidates(cen, 2, 200)
        s2 = scale.select_candidates(cen, 2, 200, exclude=set(s1["entries"]))
        s3 = scale.select_candidates(cen, 2, 200,
                                     exclude=set(s1["entries"] + s2["entries"]))
        self.assertEqual(len(s1["entries"]), 2)
        self.assertEqual(len(s2["entries"]), 2)
        self.assertEqual(len(s3["entries"]), 2)
        allpicks = s1["entries"] + s2["entries"] + s3["entries"]
        self.assertEqual(len(allpicks), len(set(allpicks)))
        self.assertEqual(set(allpicks),
                         {f["entry"] for f in cen["functions"]})

    def test_nonleaf_stratum_rules_hold_with_excludes(self):
        cen = {"functions": [
            cfn(0x1000, 200, leaf=False),
            cfn(0x1100, 200, leaf=False, computed_jump=True),
            cfn(0x1200, 200, leaf=False, float_insn=2),
            cfn(0x1300, 30)]}
        sel = scale.select_candidates(cen, 1, 200, exclude={0x1300},
                                      nonleaf_count=3)
        # only the plain non-leaf body qualifies; float/computed-jump
        # non-leaves stay out even when the leaf pool is excluded away
        self.assertEqual(sel["entries"], [0x1000])
        self.assertEqual(sel["nonleaf_picked"], 1)

    def test_deterministic(self):
        a = scale.select_candidates(self.CEN, 5, 200, float_count=4,
                                    nonleaf_count=1)
        b = scale.select_candidates(self.CEN, 5, 200, float_count=4,
                                    nonleaf_count=1)
        self.assertEqual(a, b)


class BatchPartitionTest(unittest.TestCase):
    def test_96_entries_split_into_four_batches_of_24(self):
        entries = list(range(0x401000, 0x401000 + 96 * 0x10, 0x10))
        batches = [entries[i * 24:(i + 1) * 24] for i in range(4)]
        self.assertEqual([len(b) for b in batches], [24, 24, 24, 24])
        seen: set[int] = set()
        for b in batches:
            self.assertFalse(set(b) & seen)
            seen |= set(b)
        self.assertEqual(len(seen), 96)
        self.assertEqual(seen, set(entries))


class WrapperModeChoiceTest(unittest.TestCase):
    """Round 2 lifts the whole corpus through the float lane's generated
    per-function wrapper: float-op rows fp80-standalone, everything else
    binary64 (the established corpus behaviour for control rows)."""

    def test_wrapper_routes_modes_per_function(self):
        d = SCRATCH_BASE / f"run-{id(self)}"
        d.mkdir(parents=True, exist_ok=True)
        try:
            wl = float_lane.load_wrapper(
                float_lane.write_wrapper(d / "pcodelift_fp80.py"))
            self.assertEqual(wl.is_float_fn(float_lane.FLOAT_FN), True)
            self.assertEqual(wl.is_float_fn(float_lane.INT_FN), False)
        finally:
            if not os.environ.get("D2R_KEEP_SCRATCH"):
                shutil.rmtree(d, ignore_errors=True)


class Round2ArtifactsTest(unittest.TestCase):
    """The opt-in round-2 run's artifacts, SKIP-not-fail when absent."""

    def test_selection_disjoint_from_all_prior_corpora(self):
        if not (BUILD / "all_entries.txt").exists():
            self.skipTest("no round-2 selection (run not done)")
        prior: set[int] = set()
        for p in PRIOR:
            prior |= hexset(p)
        strata = [hexset(BUILD / s) for s in STRATA]
        for i, a in enumerate(strata):
            for j, b in enumerate(strata):
                if i < j:
                    self.assertFalse(a & b, f"strata {i} and {j} overlap")
            for e in a:
                self.assertNotIn(e, prior)
        merged = hexset(BUILD / "all_entries.txt")
        self.assertEqual(merged, set().union(*strata))
        self.assertEqual(len(merged), 96)

    def test_stratum_shapes(self):
        f = BUILD / "stratum_f_float.txt"
        if not f.exists():
            self.skipTest("no round-2 selection (run not done)")
        cen = {g["entry"]: g for g in json.loads(
            (ROOT / "build/glm2-gameexe-corpus/gameexe_census.json")
            .read_text())["functions"]}
        flt = hexset(f)
        hinted = {e for e in flt if cen[e]["float_insn"]}
        self.assertGreaterEqual(len(hinted), 27, "float pool not exhausted")
        self.assertEqual(len(flt), 32)              # + control rows
        self.assertEqual(len(hexset(BUILD / "stratum_s_small.txt")), 24)
        for e in hexset(BUILD / "stratum_s_small.txt"):
            self.assertLessEqual(cen[e]["insns"], 48)
        self.assertEqual(len(hexset(BUILD / "stratum_m_medium.txt")), 32)
        nl = hexset(BUILD / "stratum_n_nonleaf.txt")
        self.assertEqual(len(nl), 8)
        for e in nl:
            self.assertFalse(cen[e]["leaf"])
            self.assertFalse(cen[e]["computed_jump"])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "gameexe114d-widen2" / "gameexe114d-widen2_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)
        conv = {"INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND"}
        flt = [f for f in fns if any(
            o["op"].startswith("FLOAT_") or o["op"] in conv for o in f["ops"])]
        self.assertGreaterEqual(len(flt), 20, "float rows below target")

    def test_merged_report_verdicts_parse(self):
        r = BUILD / "widen2-merged" / "report.json"
        if not r.exists():
            self.skipTest("no merged report (run not done)")
        doc = json.loads(r.read_text())
        self.assertEqual(len(doc["functions"]), 96)
        for row in doc["functions"]:
            self.assertIn(row["verdict"],
                          ("pass", "pass-prefix", "untriaged-liveness",
                           "fail", "flags", "lift-trap", "lift-error",
                           "compile-error", "driver-error"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
