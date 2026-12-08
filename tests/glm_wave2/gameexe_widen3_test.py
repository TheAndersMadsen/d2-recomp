#!/usr/bin/env python3
"""gameexe_widen3_test.py — fast machinery tests for widen round 3
(docs/reversing/GAMEEXE_WIDEN3.md): +96 NEW Game.exe census bodies
stratified 32 float-stratum / 24 small / 32 medium / 8 non-leaf
(6 plain + 2 NON-LEAF FLOAT-HINTED via the callee-stubs lane's
--nonleaf-float knob), disjoint from ALL FOUR prior gameexe corpora via
chained --exclude (round 3 is the first widen round run against the
fixed comparator, at the astra --prefix 20001 recipe).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the full round-3 run is an explicit opt-in documented in
the doc). Covers:

  * stratification math (scale.select_candidates): a raised insn bound
    lets the float stratum reach the last hint leaves beyond 200 insns
    (round 3: the pool exhausts to TRUE zero — every hinted leaf is in
    some corpus or selected here); strata stay disjoint under chained
    excludes; --nonleaf + --nonleaf-float compose in one invocation and
    stay disjoint from every leaf pick and from each other;
  * the four-corpus exclude chain (corpus 24 + widen 96 + float 26 +
    widen2 96, with the widen/float overlap the chain must dodge);
  * the 4x24 export batch partition of the merged 96;
  * per-function x87 mode choice: the float lane's generated wrapper
    (gameexe_float_corpus_test.write_wrapper) lifts float-op functions
    fp80-standalone and everything else binary64 — round 3 reuses it
    unchanged;
  * round-3 corpus artifacts under build/glm2-gameexe-widen3/
    (selection composition, prepared jsonl, merged report + reduction
    probes, the --prefix 20001 policy): checked when present,
    SKIP-not-fail when absent.

    python3 tests/glm_wave2/gameexe_widen3_test.py

Scratch output: build/glm2-gameexe-widen3/test/run-*/ (unique per run,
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

SCRATCH_BASE = ROOT / "build/glm2-gameexe-widen3/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)

# prior corpora the round-3 selection excludes (chained --exclude files)
PRIOR = [
    ROOT / "build/glm2-gameexe-corpus/gameexe_entries.txt",
    ROOT / "build/glm2-gameexe-widen/all_entries.txt",
    ROOT / "build/glm2-gameexe-float/float_entries.txt",
    ROOT / "build/glm2-gameexe-widen2/all_entries.txt",
]
BUILD = ROOT / "build/glm2-gameexe-widen3"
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
    def test_raised_bound_reaches_deep_hint_leaves(self):
        # round 3's float stratum raises the bound to 600 so the LAST
        # hinted leaves (201-600 insns; every hinted leaf <= 200 is
        # already in a prior corpus) fall in the pool; all hints come
        # back, the rest of the slots go to controls from the same pool
        cen = {"functions": [cfn(0x1000 + 0x100 * i, 300, float_insn=1)
                             for i in range(3)]
               + [cfn(0x2000 + 0x100 * i, 400) for i in range(5)]}
        sel = scale.select_candidates(cen, 5, 600, float_count=5)
        by = {f["entry"]: f for f in cen["functions"]}
        floats = [e for e in sel["entries"] if by[e]["float_insn"]]
        self.assertEqual(len(floats), 3)
        self.assertEqual(sel["float_picked"], 3)
        self.assertEqual(sel["rejected"]["float"], 0)
        for e in sel["entries"]:
            self.assertLessEqual(by[e]["insns"], 600)
        # the old 200-insn bound would have found NO hints at all here
        sel200 = scale.select_candidates(cen, 5, 200, float_count=5)
        self.assertEqual(sel200["float_picked"], 0)

    def test_strata_disjoint_via_chained_exclude(self):
        # the round-3 driver: stratum N+1 excludes stratum N's file
        cen = {"functions": [
            cfn(0x1000, 40, float_insn=1),            # hinted leaf
            cfn(0x1100, 44),                          # leaf
            cfn(0x1200, 48, leaf=False),              # plain non-leaf
            cfn(0x1300, 52, float_insn=1),            # hinted leaf
            cfn(0x1400, 56),                          # leaf
            cfn(0x1500, 60, leaf=False, float_insn=1),  # nonleaf float
            cfn(0x1600, 64),                          # leaf
            cfn(0x1700, 68),                          # leaf
        ]}
        seen: list[int] = []
        s1 = scale.select_candidates(cen, 2, 600, float_count=2)
        seen += s1["entries"]
        self.assertEqual(s1["float_picked"], 2)
        s2 = scale.select_candidates(cen, 2, 600, exclude=set(seen))
        seen += s2["entries"]
        s3 = scale.select_candidates(cen, 2, 600, exclude=set(seen))
        seen += s3["entries"]
        s4 = scale.select_candidates(cen, 0, 600, exclude=set(seen),
                                     nonleaf_count=1, nonleaf_float_count=1)
        seen += s4["entries"]
        self.assertEqual(len(seen), len(set(seen)))
        self.assertEqual(set(s4["entries"]), {0x1200, 0x1500})
        self.assertEqual(s4["nonleaf_picked"], 1)
        self.assertEqual(s4["nonleaf_float_picked"], 1)

    def test_nonleaf_and_nonleaf_float_compose_disjointly(self):
        cen = {"functions": [
            cfn(0x1000, 90),                          # leaf control
            cfn(0x1100, 95, leaf=False),              # plain non-leaf
            cfn(0x1200, 100, leaf=False, float_insn=2),  # nonleaf float
            cfn(0x1300, 105, leaf=False, computed_jump=True),
            cfn(0x1400, 110, float_insn=3)]}          # hinted leaf
        sel = scale.select_candidates(cen, 1, 200, float_count=1,
                                      nonleaf_count=1, nonleaf_float_count=1)
        by = {f["entry"]: f for f in cen["functions"]}
        leaves = [e for e in sel["entries"] if by[e]["leaf"]]
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        self.assertEqual(len(sel["entries"]), 3)
        self.assertEqual(len(leaves), 1)
        self.assertEqual(len(nonleaves), 2)
        self.assertTrue(by[[e for e in nonleaves][0]]["float_insn"] == 0
                        or by[[e for e in nonleaves][1]]["float_insn"] == 0)
        self.assertTrue(any(by[e]["float_insn"] for e in nonleaves))
        # the computed-jump body is in none of the pools
        self.assertNotIn(0x1300, sel["entries"])

    def test_deterministic(self):
        a = scale.select_candidates(self._cen(), 5, 600, float_count=2,
                                    nonleaf_count=1, nonleaf_float_count=1)
        b = scale.select_candidates(self._cen(), 5, 600, float_count=2,
                                    nonleaf_count=1, nonleaf_float_count=1)
        self.assertEqual(a, b)

    @staticmethod
    def _cen():
        return {"functions": [
            cfn(0x1000 + 0x100 * i, 60 + 5 * i,
                float_insn=1 if i % 4 == 0 else 0,
                leaf=(i % 4 != 2)) for i in range(10)]}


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
    """Round 3 lifts the whole corpus through the float lane's generated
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


class Round3ArtifactsTest(unittest.TestCase):
    """The opt-in round-3 run's artifacts, SKIP-not-fail when absent."""

    def test_selection_disjoint_from_all_four_prior_corpora(self):
        if not (BUILD / "all_entries.txt").exists():
            self.skipTest("no round-3 selection (run not done)")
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
            self.skipTest("no round-3 selection (run not done)")
        cen = {g["entry"]: g for g in json.loads(
            (ROOT / "build/glm2-gameexe-corpus/gameexe_census.json")
            .read_text())["functions"]}
        flt = hexset(f)
        hinted = {e for e in flt if cen[e]["float_insn"]}
        # the pool exhausts to TRUE zero: every remaining hinted leaf
        # <= 600 insns is picked here (round 3: 3, all 201-600 insns)
        allhint = {e for e, g in cen.items() if g["leaf"] and not g["thunk"]
                   and g["float_insn"] and g["insns"] <= 600}
        self.assertEqual(allhint - prior_union() - hinted, set())
        self.assertLessEqual(len(hinted), 3)
        for e in hinted:
            self.assertGreater(cen[e]["insns"], 200)
        self.assertEqual(len(flt), 32)              # + control rows
        self.assertEqual(len(hexset(BUILD / "stratum_s_small.txt")), 24)
        for e in hexset(BUILD / "stratum_s_small.txt"):
            self.assertLessEqual(cen[e]["insns"], 48)
        self.assertEqual(len(hexset(BUILD / "stratum_m_medium.txt")), 32)
        nl = hexset(BUILD / "stratum_n_nonleaf.txt")
        self.assertEqual(len(nl), 8)
        nfloat = [e for e in nl if cen[e]["float_insn"]]
        self.assertEqual(len(nfloat), 2)            # the --nonleaf-float slots
        for e in nl:
            self.assertFalse(cen[e]["leaf"])
            self.assertFalse(cen[e]["computed_jump"])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "gameexe114d-widen3" / "gameexe114d-widen3_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)
        conv = {"INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND"}
        flt = [f["entry"] for f in fns if any(
            o["op"].startswith("FLOAT_") or o["op"] in conv for o in f["ops"])]
        # the leaf float pool carried NO real float p-code (hints only);
        # the round-3 float frontier is the two nonleaf-float rows
        self.assertEqual(set(flt), {0x473470, 0x604df0})

    def test_merged_report_verdicts_and_prefix_policy(self):
        r = BUILD / "widen3-run2-fallback" / "report.json"
        if not r.exists():
            self.skipTest("no merged report (run not done)")
        doc = json.loads(r.read_text())
        self.assertEqual(len(doc["functions"]), 96)
        self.assertEqual(doc["meta"]["prefix"], 20001)  # the astra recipe
        self.assertEqual(doc["meta"]["seeds"], 4)
        for row in doc["functions"]:
            self.assertIn(row["verdict"],
                          ("pass", "pass-prefix", "untriaged-liveness",
                           "fail", "flags", "lift-trap", "lift-error",
                           "compile-error", "driver-error"))
        from collections import Counter
        c = Counter(x["verdict"] for x in doc["functions"])
        self.assertEqual(c["pass"], 88)
        self.assertEqual(c["untriaged-liveness"], 5)
        self.assertEqual(c["fail"], 3)
        self.assertEqual(c["lift-trap"], 0)

    def test_reduction_probes(self):
        p40 = BUILD / "probe-prefix40k" / "report.json"
        pin = BUILD / "probe-pin0" / "report.json"
        if not p40.exists() or not pin.exists():
            self.skipTest("no reduction probes (run not done)")
        d40 = {r["entry"]: r for r in json.loads(p40.read_text())["functions"]}
        # 0x47f8c0 (xor esi,esi, UNSAT lifted record) crosses to
        # untriaged-liveness at the 40001 prefix — the astra boundary class
        self.assertEqual(d40[0x47f8c0]["verdict"], "untriaged-liveness")
        dpin = json.loads(pin.read_text())["functions"][0]
        # the nonleaf-float row verifies under the pin=0 stub regime too
        self.assertEqual(dpin["entry"], 0x473470)
        self.assertEqual(dpin["verdict"], "pass")
        self.assertEqual(len(dpin["seeds"]), 8)


def prior_union() -> set[int]:
    out: set[int] = set()
    for p in PRIOR:
        if p.exists():
            out |= hexset(p)
    return out


if __name__ == "__main__":
    unittest.main(verbosity=2)
