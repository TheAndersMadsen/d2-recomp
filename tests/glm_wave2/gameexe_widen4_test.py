#!/usr/bin/env python3
"""gameexe_widen4_test.py — fast machinery tests for widen round 4
(docs/reversing/GAMEEXE_WIDEN4.md): +96 NEW Game.exe census bodies
stratified 32 float-stratum / 24 small / 32 medium / 8 non-leaf
(6 plain + 2 NON-LEAF FLOAT-HINTED), disjoint from ALL FIVE prior gameexe
corpora via chained --exclude (316 unique priors). Round 4 is the first
round under ALL landed policies — fixed comparator, astra --prefix 20001,
and the flag-policy record-time flag self-consistency (UNSAT lifted flag
records → `record-artifact`) — and delivered ZERO DIVERGED rows.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the full round-4 run is an explicit opt-in documented in
the doc). Covers:

  * stratification math (scale.select_candidates): the leaf float-hinted
    pool at TRUE zero (round 3 exhausted it at both the 200 and 600 insn
    bounds) — a float-count stratum must spill ALL slots to non-float
    controls; strata stay disjoint under chained excludes;
    --nonleaf + --nonleaf-float compose disjointly; determinism;
  * the five-corpus exclude chain (corpus 24 + widen 96 + float 26 +
    widen2 96 + widen3 96, with the widen/float 22-entry overlap the
    chain must dodge → 316 unique priors);
  * the 4x24 export batch partition of the merged 96;
  * per-function x87 mode choice: the float lane's generated wrapper
    (gameexe_float_corpus_test.write_wrapper) lifts float-op functions
    fp80-standalone and everything else binary64 — round 4 reuses it
    unchanged;
  * round-4 corpus artifacts under build/glm2-gameexe-widen4/
    (selection composition incl. the zero-hint float stratum and the 2
    nonleaf-float slots, prepared jsonl with real-float rows exactly
    {0x50a9a0}, merged report verdicts 86/9/1/0 + the --prefix 20001
    policy pin, reduction probes): checked when present, SKIP-not-fail
    when absent.

    python3 tests/glm_wave2/gameexe_widen4_test.py

Scratch output: build/glm2-gameexe-widen4/test/run-*/ (unique per run,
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

SCRATCH_BASE = ROOT / "build/glm2-gameexe-widen4/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)

# prior corpora the round-4 selection excludes (chained --exclude files)
PRIOR = [
    ROOT / "build/glm2-gameexe-corpus/gameexe_entries.txt",
    ROOT / "build/glm2-gameexe-widen/all_entries.txt",
    ROOT / "build/glm2-gameexe-float/float_entries.txt",
    ROOT / "build/glm2-gameexe-widen2/all_entries.txt",
    ROOT / "build/glm2-gameexe-widen3/all_entries.txt",
]
BUILD = ROOT / "build/glm2-gameexe-widen4"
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
    def test_true_zero_float_pool_spills_to_controls(self):
        # round 4's float stratum: EVERY hinted leaf is already in a
        # prior corpus, so --float-count must reserve 0 of 0 and spill
        # all 32 slots to non-float controls from the same pool
        cen = {"functions": [cfn(0x1000 + 0x100 * i, 300, float_insn=1)
                             for i in range(3)]
               + [cfn(0x2000 + 0x100 * i, 400) for i in range(5)]}
        excl = {f["entry"] for f in cen["functions"] if f["float_insn"]}
        sel = scale.select_candidates(cen, 5, 600, float_count=5,
                                      exclude=excl)
        by = {f["entry"]: f for f in cen["functions"]}
        self.assertEqual(sel["float_picked"], 0)
        self.assertEqual(sel["float_pool"], 0)   # pool zero POST-exclude
        for e in sel["entries"]:                 # all slots spill to controls
            self.assertFalse(by[e]["float_insn"])
        self.assertEqual(len(sel["entries"]), 5)
        # with no excludes the same call still prefers the hints
        sel0 = scale.select_candidates(cen, 5, 600, float_count=5)
        self.assertEqual(sel0["float_picked"], 3)

    def test_strata_disjoint_via_chained_exclude(self):
        # the round-4 driver: stratum N+1 excludes stratum N's file
        cen = {"functions": [
            cfn(0x1000, 40, float_insn=1),             # hinted leaf
            cfn(0x1100, 44),                           # leaf
            cfn(0x1200, 48, leaf=False),               # plain non-leaf
            cfn(0x1300, 52, float_insn=1),             # hinted leaf
            cfn(0x1400, 56),                           # leaf
            cfn(0x1500, 60, leaf=False, float_insn=1),  # nonleaf float
            cfn(0x1600, 64),                           # leaf
            cfn(0x1700, 68),                           # leaf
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
            cfn(0x1000, 90),                           # leaf control
            cfn(0x1100, 95, leaf=False),               # plain non-leaf
            cfn(0x1200, 100, leaf=False, float_insn=2),  # nonleaf float
            cfn(0x1300, 105, leaf=False, computed_jump=True),
            cfn(0x1400, 110, float_insn=3)]}           # hinted leaf
        sel = scale.select_candidates(cen, 1, 200, float_count=1,
                                      nonleaf_count=1, nonleaf_float_count=1)
        by = {f["entry"]: f for f in cen["functions"]}
        leaves = [e for e in sel["entries"] if by[e]["leaf"]]
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        self.assertEqual(len(sel["entries"]), 3)
        self.assertEqual(len(leaves), 1)
        self.assertEqual(len(nonleaves), 2)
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


class PriorChainTest(unittest.TestCase):
    def test_five_corpus_chain_union_is_316(self):
        # 24 + 96 + 26 + 96 + 96 = 338 rows, but widen1 and the float
        # corpus overlap on 22 entries (both selected concurrently), so
        # the chained exclude union is 316 unique entries
        corpus, widen1 = ({0x400000 + i for i in range(24)},
                          {0x500000 + i for i in range(96)})
        flt = {0x500000 + i for i in range(22)} | \
              {0x600000 + i for i in range(4)}
        widen2 = {0x700000 + i for i in range(96)}
        widen3 = {0x800000 + i for i in range(96)}
        rows = [corpus, widen1, flt, widen2, widen3]
        self.assertEqual(sum(len(r) for r in rows), 338)
        union: set[int] = set()
        for r in rows:
            union |= r
        self.assertEqual(len(union), 316)
        self.assertEqual(len(widen1 & flt), 22)
        # every prior file (when present) feeds the chain; the widen1 and
        # float files DO overlap each other by 22 entries (both lanes
        # selected concurrently) — the chained exclude unions them, so
        # the union count is the invariant, not pairwise disjointness
        disk: set[int] = set()
        for p in PRIOR:
            if p.exists():
                disk |= hexset(p)
        if disk:
            self.assertEqual(len(disk), 316)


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
    """Round 4 lifts the whole corpus through the float lane's generated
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


class Round4ArtifactsTest(unittest.TestCase):
    """The opt-in round-4 run's artifacts, SKIP-not-fail when absent."""

    def test_selection_disjoint_from_all_five_prior_corpora(self):
        if not (BUILD / "all_entries.txt").exists():
            self.skipTest("no round-4 selection (run not done)")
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
        cen_path = ROOT / "build/glm2-gameexe-corpus/gameexe_census.json"
        if not (BUILD / "stratum_f_float.txt").exists() or not cen_path.exists():
            self.skipTest("no round-4 selection or census (run not done)")
        cen = {g["entry"]: g for g in json.loads(cen_path.read_text())["functions"]}
        flt = hexset(BUILD / "stratum_f_float.txt")
        # TRUE-zero float stratum: pool exhausted by round 3 — every
        # remaining hinted leaf <= 600 insns is already in a prior, so
        # the stratum is 32 controls with NO hint at all
        self.assertEqual(len(flt), 32)
        prior = prior_union()
        allhint = {e for e, g in cen.items() if g["leaf"] and not g["thunk"]
                   and g["float_insn"] and g["insns"] <= 600}
        self.assertEqual(allhint - prior, set())
        for e in flt:
            self.assertEqual(cen[e]["float_insn"], 0)
            self.assertLessEqual(cen[e]["insns"], 600)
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
        j = BUILD / "gameexe114d-widen4" / "gameexe114d-widen4_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)
        conv = {"INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND"}
        flt = [f["entry"] for f in fns if any(
            o["op"].startswith("FLOAT_") or o["op"] in conv for o in f["ops"])]
        # the leaf strata carried NO real float p-code (the leaf hint pool
        # is empty); the round-4 float frontier is the nonleaf-float row
        self.assertEqual(set(flt), {0x50a9a0})

    def test_merged_report_verdicts_and_prefix_policy(self):
        r = BUILD / "widen4-run2-fallback" / "report.json"
        if not r.exists():
            self.skipTest("no merged report (run not done)")
        doc = json.loads(r.read_text())
        self.assertEqual(len(doc["functions"]), 96)
        self.assertEqual(doc["meta"]["prefix"], 20001)  # the astra recipe
        self.assertEqual(doc["meta"]["seeds"], 4)
        for row in doc["functions"]:
            self.assertIn(row["verdict"],
                          ("pass", "pass-prefix", "record-artifact",
                           "untriaged-liveness", "fail", "flags",
                           "lift-trap", "lift-error", "compile-error",
                           "driver-error"))
        from collections import Counter
        c = Counter(x["verdict"] for x in doc["functions"])
        self.assertEqual(c["pass"], 86)
        self.assertEqual(c["untriaged-liveness"], 9)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_reduction_probes(self):
        s8 = BUILD / "probe-seeds8" / "report.json"
        p40 = BUILD / "probe-prefix40k" / "report.json"
        if not s8.exists() or not p40.exists():
            self.skipTest("no reduction probes (run not done)")
        d8 = json.loads(s8.read_text())["functions"][0]
        # 0x666e00 (sub @ 0x666e03, UNSAT lifted record): seed 1 only of
        # seeds 0-7 is the artifact, the rest pass
        self.assertEqual(d8["entry"], 0x666e00)
        self.assertEqual(d8["verdict"], "record-artifact")
        outcomes = [v["outcome"] for v in d8["seeds"].values()]
        self.assertEqual(outcomes.count("record-artifact"), 1)
        self.assertEqual(outcomes.count("pass"), 7)
        d40 = json.loads(p40.read_text())["functions"][0]
        # at the 40001 prefix the row crosses to untriaged-liveness —
        # the astra boundary class verbatim
        self.assertEqual(d40["entry"], 0x666e00)
        self.assertEqual(d40["verdict"], "untriaged-liveness")


def prior_union() -> set[int]:
    out: set[int] = set()
    for p in PRIOR:
        if p.exists():
            out |= hexset(p)
    return out


if __name__ == "__main__":
    unittest.main(verbosity=2)
