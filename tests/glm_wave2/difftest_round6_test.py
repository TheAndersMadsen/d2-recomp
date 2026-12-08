#!/usr/bin/env python3
"""difftest_round6_test.py — fast machinery tests for difftest round 6
(docs/fleet/DIFFTEST_ROUND6.md): +96 NEW Game.exe census bodies grown onto
the round-5 corpus (530 rows -> 626), the identical proven recipe (32
float-stratum slots that spill to controls at the TRUE-zero leaf float
pool / 24 small / 32 medium / 8 non-leaf with 6 plain + 2 NON-LEAF
FLOAT-HINTED), disjoint from ALL SEVEN prior gameexe corpora via chained
--exclude (508 unique priors). Round 6 runs under ALL landed policies —
fixed comparator, astra --prefix 20001, flag-policy record-time flag
self-consistency — and must keep the rounds-4/5 invariant: ZERO
unexplained DIVERGED.

PLUS the round-5 closure lever: the 7 round-5 budget-edge rows
(untriaged-liveness at the 20,001-insn prefix) go through the widen4
probe recipe (--seeds 8, --prefix 40001). The probe may upgrade a row to
VERIFIED (pass / pass-prefix) but must NEVER produce a new DIVERGED.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the full round-6 run is an explicit opt-in documented in
docs/fleet/DIFFTEST_ROUND6.md). Covers:

  * stratification math (scale.select_candidates): true-zero float pool
    spilling all reserved slots to non-float controls; strata disjoint
    under chained excludes; --nonleaf + --nonleaf-float composition;
    determinism;
  * the seven-corpus exclude chain (corpus 24 + widen 96 + float 26 +
    widen2 96 + widen3 96 + widen4 96 + widen5 96 = 530 rows, widen1∩float
    overlap 22 -> 508 unique priors);
  * the 4x24 export batch partition of the merged 96;
  * per-function x87 mode choice: the float lane's generated wrapper
    (gameexe_float_corpus_test.write_wrapper) lifts float-op functions
    fp80-standalone and everything else binary64 — round 6 reuses it
    unchanged (wrapper sha256 3006113ef605…, identical to rounds 4-5);
  * round-6 artifacts under build/glm2-difftest-round6/ (selection
    disjointness/shapes, prepared jsonl, merged report verdicts +
    --prefix 20001 policy pin, rerun stability, the widen5 fresh-rerun
    control, the carryover probe outcomes, the 626-row cumulative
    roll-up): checked when present, SKIP-not-fail when absent;
  * the DIVERGED-classification invariant: EVERY `fail` row in the
    cumulative roll-up must be one of the nine classified entries
    (7 record-artifact class per FLAG_POLICY.md, 1 fixed upstream by
    sw-exact, 1 real fistp STORE divergence named in DIFFTEST_ROUND5.md)
    and the fresh round-6 module itself must carry ZERO fail rows.

    python3 tests/glm_wave2/difftest_round6_test.py

Scratch output: build/glm2-difftest-round6/test/run-*/ (unique per run,
removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import os
import shutil
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

sys.path.insert(0, str(ROOT / "tests/glm_wave2"))
import gameexe_float_corpus_test as float_lane  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-difftest-round6/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)

# prior corpora the round-6 selection excludes (chained --exclude files);
# round 5's own selection is the seventh prior
PRIOR = [
    ROOT / "build/glm2-gameexe-corpus/gameexe_entries.txt",
    ROOT / "build/glm2-gameexe-widen/all_entries.txt",
    ROOT / "build/glm2-gameexe-float/float_entries.txt",
    ROOT / "build/glm2-gameexe-widen2/all_entries.txt",
    ROOT / "build/glm2-gameexe-widen3/all_entries.txt",
    ROOT / "build/glm2-gameexe-widen4/all_entries.txt",
    ROOT / "build/glm2-difftest-round5/all_entries.txt",
]
BUILD = ROOT / "build/glm2-difftest-round6"
STRATA = ["stratum_f_float.txt", "stratum_s_small.txt",
          "stratum_m_medium.txt", "stratum_n_nonleaf.txt"]

# the round-5 closure lever: the 7 budget-edge (untriaged-liveness) rows,
# re-probed with the widen4 recipe (--seeds 8 --prefix 40001)
CARRYOVER = [0x00410C40, 0x0042BE10, 0x0042C6A0, 0x005452C0,
             0x006072F0, 0x00607680, 0x006B1E30]
# a probe must land the row in one of these buckets; anything else
# (fail/flags/lift-trap) would be a NEW unexplained DIVERGED
PROBE_OK = {"pass", "pass-prefix", "untriaged-liveness", "record-artifact"}

# the classified DIVERGED set — every cumulative `fail` row must be one of
# these nine (DIFFTEST_ROUND5.md §"The frozen DIVERGED rows, classified")
CLASSIFIED_DIVERGED = {
    0x004B7180,  # widen1 sub @ 0x4b7183 — record-artifact (UNSAT record)
    0x00674920,  # widen2 sub @ 0x674943 — record-artifact
    0x00512930,  # widen2 sub @ 0x512933 — record-artifact + liveness fold
    0x006082E0,  # widen2 sub @ 0x6082e3 — record-artifact + liveness fold
    0x0047F8C0,  # widen3 xor @ 0x47f8c4 — record-artifact
    0x004F7850,  # widen3 shl @ 0x4f786c — record-artifact
    0x00607480,  # widen3 sub @ 0x607483 — record-artifact + liveness fold
    0x00604FE0,  # widen1 fnstsw DT-010 — FIXED upstream (sw-exact)
    0x0069D0BE,  # float fistp @ 0x69d0cf — real STORE divergence (root
                 # cause named; flipped to verified by fist-recognizer)
}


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


def prior_union() -> set[int]:
    out: set[int] = set()
    for p in PRIOR:
        if p.exists():
            out |= hexset(p)
    return out


class StratificationMathTest(unittest.TestCase):
    def test_true_zero_float_pool_spills_to_controls(self):
        # round 6's float stratum: every hinted leaf <= 600 insns is
        # already in a prior corpus (round 3 exhausted the pool, rounds
        # 4-6 keep it at TRUE zero), so --float-count must reserve 0 of 0
        # and spill all 32 slots to non-float controls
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
        # the round-6 driver: stratum N+1 excludes every earlier file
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
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        self.assertEqual(len(sel["entries"]), 3)
        self.assertEqual(len(nonleaves), 2)
        self.assertTrue(any(by[e]["float_insn"] for e in nonleaves))
        self.assertNotIn(0x1300, sel["entries"])   # computed jump: no pool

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
    def test_seven_corpus_chain_union_is_508(self):
        # 24 + 96 + 26 + 96 + 96 + 96 + 96 = 530 rows, but widen1 and the
        # float corpus overlap on 22 entries (both selected
        # concurrently), so the chained-exclude union is 508 unique
        # entries; round 6 adds its 96 disjointly on top (626 rows)
        corpus, widen1 = ({0x400000 + i for i in range(24)},
                          {0x500000 + i for i in range(96)})
        flt = {0x500000 + i for i in range(22)} | \
              {0x600000 + i for i in range(4)}
        widen2 = {0x700000 + i for i in range(96)}
        widen3 = {0x800000 + i for i in range(96)}
        widen4 = {0x900000 + i for i in range(96)}
        widen5 = {0xA00000 + i for i in range(96)}
        rows = [corpus, widen1, flt, widen2, widen3, widen4]
        self.assertEqual(sum(len(r) for r in rows), 434)
        union: set[int] = set()
        for r in rows:
            union |= r
        self.assertEqual(len(union), 412)      # 22 widen1∩float overlap
        self.assertEqual(len(widen1 & flt), 22)
        self.assertTrue(widen5.isdisjoint(union))
        self.assertEqual(len(union | widen5), 508)
        # every prior file (when present) feeds the chain; the union
        # count is the invariant, not pairwise disjointness
        disk = prior_union()
        if disk:
            self.assertEqual(len(disk), 508)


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
    """Round 6 lifts the whole corpus through the float lane's generated
    per-function wrapper: float-op rows fp80-standalone, everything else
    binary64 (regenerated from the tracked source; rounds 4-5's wrapper
    was byte-identical, sha256 3006113ef605…)."""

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


class Round6ArtifactsTest(unittest.TestCase):
    """The opt-in round-6 run's artifacts, SKIP-not-fail when absent."""

    def test_selection_disjoint_from_all_seven_prior_corpora(self):
        if not (BUILD / "all_entries.txt").exists():
            self.skipTest("no round-6 selection (run not done)")
        prior = prior_union()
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
        # and disjoint from the chained prior union itself
        self.assertEqual(len(merged | prior), 508 + 96)

    def test_stratum_shapes(self):
        cen_path = ROOT / "build/glm2-gameexe-corpus/gameexe_census.json"
        if not (BUILD / "stratum_f_float.txt").exists() or not cen_path.exists():
            self.skipTest("no round-6 selection or census (run not done)")
        cen = {g["entry"]: g for g in json.loads(cen_path.read_text())["functions"]}
        flt = hexset(BUILD / "stratum_f_float.txt")
        # TRUE-zero float stratum: 32 controls with NO hint at all
        self.assertEqual(len(flt), 32)
        for e in flt:
            self.assertEqual(cen[e]["float_insn"], 0)
            self.assertLessEqual(cen[e]["insns"], 600)
        self.assertEqual(len(hexset(BUILD / "stratum_s_small.txt")), 24)
        for e in hexset(BUILD / "stratum_s_small.txt"):
            self.assertLessEqual(cen[e]["insns"], 48)
        self.assertEqual(len(hexset(BUILD / "stratum_m_medium.txt")), 32)
        for e in hexset(BUILD / "stratum_m_medium.txt"):
            self.assertLessEqual(cen[e]["insns"], 200)
        nl = hexset(BUILD / "stratum_n_nonleaf.txt")
        self.assertEqual(len(nl), 8)
        nfloat = [e for e in nl if cen[e]["float_insn"]]
        self.assertEqual(len(nfloat), 2)            # the --nonleaf-float slots
        for e in nl:
            self.assertFalse(cen[e]["leaf"])
            self.assertFalse(cen[e]["computed_jump"])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "gameexe114d-widen6" / "gameexe114d-widen6_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_merged_report_verdicts_and_prefix_policy(self):
        r = BUILD / "widen6-run2-fallback" / "report.json"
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
        c = Counter(x["verdict"] for x in doc["functions"])
        # the fresh round keeps the rounds-4/5 invariant: ZERO DIVERGED
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged_cumulative(self):
        # roll-up invariant over the whole 626-row corpus: every `fail`
        # row is one of the nine classified entries; the fresh widen6
        # module contributes none
        reports = [
            ("gameexe114d",
             ROOT / "build/glm2-flag-policy/corpus/flag-run1/report.json"),
            ("gameexe114d-widen",
             ROOT / "build/glm2-gameexe-widen/widen-merged-fp80/report.json"),
            ("gameexe114d-widen2",
             ROOT / "build/glm2-gameexe-widen2/widen2-run2-fallback/report.json"),
            ("gameexe114d-widen3",
             ROOT / "build/glm2-gameexe-widen3/widen3-run2-fallback/report.json"),
            ("gameexe114d-widen4",
             ROOT / "build/glm2-gameexe-widen4/widen4-run2-fallback/report.json"),
            ("gameexe114dfloat",
             ROOT / "build/glm2-gameexe-float/float-run2-fallback/report.json"),
            ("gameexe114d-widen5",
             ROOT / "build/glm2-difftest-round5/widen5-run2-fallback/report.json"),
            ("gameexe114d-widen6",
             BUILD / "widen6-run2-fallback" / "report.json"),
        ]
        if not all(p.exists() for _, p in reports):
            self.skipTest("not all eight roll-up reports present")
        total, fails = 0, []
        for _, p in reports:
            doc = json.loads(p.read_text())
            total += len(doc["functions"])
            for row in doc["functions"]:
                if row["verdict"] == "fail":
                    fails.append(row["entry"])
        self.assertEqual(total, 626)
        self.assertEqual(len(fails), len(CLASSIFIED_DIVERGED))
        for e in fails:
            self.assertIn(e, CLASSIFIED_DIVERGED,
                          f"unexplained DIVERGED row {e:#010x}")

    def test_rerun_stable(self):
        # an independent rerun of the same 96 rows must reproduce the
        # merged run's verdicts exactly (determinism of the round)
        r1 = BUILD / "widen6-run2-fallback" / "report.json"
        r2 = BUILD / "widen6-run3-rerun" / "report.json"
        if not r1.exists() or not r2.exists():
            self.skipTest("no rerun pair (run not done)")
        v1 = {f["entry"]: f["verdict"] for f
              in json.loads(r1.read_text())["functions"]}
        v2 = {f["entry"]: f["verdict"] for f
              in json.loads(r2.read_text())["functions"]}
        self.assertEqual(v1, v2)

    def test_widen5_fresh_rerun_stable(self):
        # control: the frozen round-5 rows re-run under TODAY's harness
        # must reproduce the frozen widen5 verdicts (stability across
        # rounds; nothing drifted)
        frozen = (ROOT / "build/glm2-difftest-round5"
                  / "widen5-run2-fallback" / "report.json")
        fresh = BUILD / "widen5-r6-run1" / "report.json"
        if not frozen.exists() or not fresh.exists():
            self.skipTest("no widen5 fresh rerun (run not done)")
        vf = {f["entry"]: f["verdict"] for f
              in json.loads(frozen.read_text())["functions"]}
        vn = {f["entry"]: f["verdict"] for f
              in json.loads(fresh.read_text())["functions"]}
        self.assertEqual(vf, vn)

    def test_carryover_probe_outcomes(self):
        # the round-5 closure lever: the 7 budget-edge rows under the
        # widen4 probe recipe (--seeds 8 --prefix 40001). A pass or
        # pass-prefix CLOSES the row (named win); whatever happens, the
        # probe must NOT produce a new unexplained DIVERGED.
        r = BUILD / "probe-carryover" / "report.json"
        if not r.exists():
            self.skipTest("no carryover probe (run not done)")
        doc = json.loads(r.read_text())
        self.assertEqual(doc["meta"]["seeds"], 8)
        self.assertEqual(doc["meta"]["prefix"], 40001)
        rows = {f["entry"]: f["verdict"] for f in doc["functions"]}
        self.assertEqual(set(rows), set(CARRYOVER))
        for e, v in sorted(rows.items()):
            self.assertIn(v, PROBE_OK,
                          f"probe produced unexplained DIVERGED on {e:#010x}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
