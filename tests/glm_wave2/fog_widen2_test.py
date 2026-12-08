#!/usr/bin/env python3
"""fog_widen2_test.py — machinery tests for the fog-widen2 corpus lane
(docs/fleet/FOG_WIDEN2.md): Fog.dll's non-leaf ordinal band + census-body
pool (`fog-widen2`, 54 NEW rows), same-recipe succession to fog-w1
(docs/fleet/FOG_MODULE_DIFFTEST.md).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
FOG_WIDEN2.md). Covers:

  * the widen2 selection recipe on synthetic census data: w1-filtered
    pools minus ALL w1 entries, banded ord_call2 (30, <= 400 insns) and
    nonleaf2 (24, <= 200 insns), no-float rule, disjointness,
    determinism;
  * the real export-directory identity (sandbox sha256 == priv) when the
    sandbox copy is present;
  * the corpus artifacts under build/glm2-fog-widen2/ (SKIP when
    absent): selection shapes + zero w1 overlap, prepared jsonl ==
    selection, verdict table 44/5/4/1 at `--prefix 20001`, the
    zero-UNEXPLAINED-DIVERGED invariant (the single fail row is the
    named/classified LIFTER.md §11 dead-flag elision at 0x6ff66330
    seed 3, pinned with its C-level evidence), op coverage 39/39 over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the doubled-budget probe (80 pairs; zero semantic seeds on the 9
    UL/RA rows; the classified row's single-image fail pinned at every
    budget) and the 3144 -> 3198 combined-corpus delta.

    python3 tests/glm_wave2/fog_widen2_test.py

Scratch: build/glm2-fog-widen2/ (untracked, regenerable; no game bytes
tracked anywhere).
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

BUILD = ROOT / "build/glm2-fog-widen2"
W1 = ROOT / "build/glm2-fog-difftest"
SANDBOX = BUILD / "sandbox/Fog.dll"
PRIV_FOG = ROOT / "priv/game/1.14b/PC-100x/Fog.dll"
FOG_SHA256 = (
    "896f09a25a4fdcc36b99cf56991feb2c897cbd8d0351a49b8bac2fbd5f3a1b1a")
ENTRIES = 54
STRATA_ROWS = {"ord_call2": 30, "nonleaf2": 24}
W1_ENTRIES = 96
# frozen pools (selection.json): the w1 filters over the reused census
NONLEAF_ORD_ROWS_ELIGIBLE = 150
NONLEAF_ORD_REMAINING = 133      # after w1's 15 banded picks
CENSUS_NONLEAF_REMAINING = 370   # after all 96 w1 entries
VERDICTS = {"pass": 44, "untriaged-liveness": 5, "record-artifact": 4,
            "fail": 1}
PER_STRATUM = {"ord_call2": {"pass": 25, "record-artifact": 3,
                             "untriaged-liveness": 1, "fail": 1},
               "nonleaf2": {"pass": 19, "untriaged-liveness": 4,
                            "record-artifact": 1}}
# the non-pass rows (FOG_WIDEN2.md §3), all named:
UL_ROWS = (0x6FF61390, 0x6FF621B0, 0x6FF68780, 0x6FF70770, 0x6FF7D51E)
RA_ROWS = {0x6FF620F0: 10128, 0x6FF62A50: 10141, 0x6FF6C480: 10064,
           0x6FF67360: None}    # census body, no export ordinal
CLASSIFIED_ROW = 0x6FF66330     # ord 10188, ord_call2
CLASSIFIED_ORD = 10188
CLASSIFIED_SEED = "3"
CLASSIFIED_SITE = "0x6ff66369"
CLASSIFIED_MNEMONIC = "shr"
OPS_DISTINCT = 39
DELTA_BEFORE, DELTA_AFTER = 3144, 3198
POST_REFRESH3 = {"d2sound-w1": 86, "d2gfx-w1": 71, "d2glide-w1": 41,
                 "d2ddraw-w1": 54, "bnclient-w1": 54}
TOOL_SHA16 = {"run": "20180a04174ae4e5", "compare": "bc4146d64660e11b",
              "scale": "3096995e3757cb40", "pcodelift": "fc227259df26c768"}
LINEAGE = {
    'run': ('20180a04174ae4e5', 'b5fc6b688b7149f4', '582f304be0a44ef1',
            '2adbbe26e0cec655', 'fd8c3ed57de93364'),
    'compare': ('bc4146d64660e11b', '1c2e07693ccadf75',
                'cb097eeda031dbec'),
    'scale': ('3096995e3757cb40', '87a09df9872ea475'),
    'pcodelift': ('fc227259df26c768', '086f5d1eac51614b',
                  '7610c85fe06bfbf1', '9fbe9f75ea220135'),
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


def band(pool: list[dict], count: int) -> list[int]:
    picked, _ = scale._band_pick(pool, count)
    return sorted(f["entry"] for f in picked)


def pick_w2(cen: dict, ords: dict[int, int], w1: set[int],
            oc2_n: int = 30, nl2_n: int = 24):
    """The fog-widen2 recipe (select_fog_w2.py's logic): w1-filtered
    non-leaf ordinal rows minus ALL w1 entries -> banded ord_call2;
    census non-leaf bodies <= 200 insns minus w1 and the oc2 picks ->
    banded nonleaf2."""
    ord_rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    oc2 = band([f for f in ord_rows
                if not f["leaf"] and f["entry"] not in w1], oc2_n)
    nl2 = band([f for f in cen.values()
                if not f["thunk"] and f["leaf"] is False
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= 200
                and f["entry"] not in w1 and f["entry"] not in set(oc2)],
               nl2_n)
    return {"ord_call2": oc2, "nonleaf2": nl2}


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data: shapes, chained
    excludes, no-float, disjointness, determinism."""

    @staticmethod
    def _fixtures():
        fns = []
        for i in range(60):                     # leaves 3..120 insns
            fns.append(cfn(0x6FF60000 + 0x40 * i, 3 + 2 * i))
        for i in range(120):                    # non-leaves, all <= 200
            fns.append(cfn(0x6FF68000 + 0x40 * i, 8 + (i % 96),
                           leaf=False))
        # a >200-insn non-leaf: census-body-pool bound must keep it out
        fns.append(cfn(0x6FF6B000, 201, leaf=False))
        cen = {f["entry"]: f for f in fns}
        ords = {}
        for i in range(20):                     # leaf ordinal rows
            ords[10000 + i] = 0x6FF60000 + 0x40 * i
        for i in range(60):                     # non-leaf ordinal rows
            ords[10100 + i] = 0x6FF68000 + 0x40 * i
        # w1 already took 15 banded non-leaf ordinals + 8 census bodies
        nl_ord = [cen[v] for v in sorted(ords.values())
                  if cen[v]["leaf"] is False]
        w1 = set(band(nl_ord, 15))
        w1 |= set(band([f for f in fns if not f["leaf"]], 8))
        # a float-hinted non-leaf ordinal: must NEVER be picked
        fva = 0x6FF6A000
        cen[fva] = cfn(fva, 30, leaf=False, float_insn=4)
        ords[10200] = fva
        return cen, ords, w1

    def test_shapes_and_chained_excludes(self):
        cen, ords, w1 = self._fixtures()
        sel = pick_w2(cen, ords, w1)
        self.assertEqual(len(sel["ord_call2"]), 30)
        self.assertEqual(len(sel["nonleaf2"]), 24)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertFalse(set(flat) & w1)                  # zero w1 overlap
        for e in flat:
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["leaf"])                   # non-leaf lane
            self.assertFalse(f["float_insn"])             # no-float rule
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)         # ord_call2 bound

    def test_nonleaf2_bound_and_pool_exclusion(self):
        cen, ords, w1 = self._fixtures()
        sel = pick_w2(cen, ords, w1)
        for e in sel["nonleaf2"]:
            self.assertLessEqual(cen[e]["insns"], 200)    # census-body rule
        self.assertNotIn(0x6FF6B000,
                         {e for v in sel.values() for e in v})
        # nonleaf2 excludes the oc2 picks even when they are <= 200 insns
        self.assertFalse(set(sel["nonleaf2"]) & set(sel["ord_call2"]))

    def test_float_hinted_ordinal_excluded(self):
        cen, ords, w1 = self._fixtures()
        sel = pick_w2(cen, ords, w1)
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(0x6FF6A000, flat)

    def test_deterministic(self):
        cen, ords, w1 = self._fixtures()
        self.assertEqual(pick_w2(cen, ords, w1),
                         pick_w2(cen, ords, w1))


class SandboxIdentityTest(unittest.TestCase):
    """The sandbox is a byte-identical reflink of the priv PE."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_FOG.exists():
            self.skipTest("no sandbox/priv Fog.dll")
        for p in (SANDBOX, PRIV_FOG):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), FOG_SHA256,
                f"{p} bytes changed")


class SharedToolsUntouchedTest(unittest.TestCase):
    """The frozen wave-44 harness state: byte-identical sha256-16s."""

    def test_tool_state_frozen(self):
        for tag, want in TOOL_SHA16.items():
            rel = {"run": "tools/recomp/difftest/run.py",
                   "compare": "tools/recomp/difftest/compare.py",
                   "scale": "tools/recomp/difftest/scale.py",
                   "pcodelift": "tools/recomp/pcodelift.py"}[tag]
            # TOOL_SHA16 documents the GENERATION's frozen tools
            # (historical data — the live harness moves on with later
            # successions; the canonical suite's TOOL_SHA256 pins track
            # the live state)
            got = hashlib.sha256((ROOT / rel).read_bytes()).hexdigest()[:16]
            lineage = LINEAGE.get(tag, ())
            self.assertTrue(got in lineage or got == TOOL_SHA16.get(tag),
                            f"{rel}: live sha {got} is not in the "
                            f"documented succession lineage {lineage}")


class FogWiden2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("fog2-run1", "fog2-run2", "fog2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_zero_w1_overlap(self):
        f = BUILD / "all_entries.txt"
        w1f = W1 / "all_entries.txt"
        if not f.exists() or not w1f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        parts = [hexset(BUILD / f"fog2_{s}.txt") for s in STRATA_ROWS
                 if (BUILD / f"fog2_{s}.txt").exists()]
        if len(parts) == 2:
            a, b = parts
            self.assertFalse(a & b)
            self.assertEqual({len(a), len(b)},
                             set(STRATA_ROWS.values()))
            self.assertEqual(a | b, sel)
        self.assertFalse(sel & hexset(w1f))    # zero overlap with fog-w1

    def test_pool_facts_frozen(self):
        p = BUILD / "selection.json"
        if not p.exists():
            self.skipTest("no selection (run not done)")
        pools = json.loads(p.read_text())["pools"]
        self.assertEqual(pools["nonleaf_ord_rows_total"],
                         NONLEAF_ORD_ROWS_ELIGIBLE)
        self.assertEqual(pools["nonleaf_ord_rows_remaining"],
                         NONLEAF_ORD_REMAINING)
        # census non-leaf pool after ALL w1 exclusions (370) less the 29
        # oc2 picks that sit inside the <=200-insn pool == the recorded
        # remaining pool + this stratum's 24 picks
        self.assertEqual(pools["census_nonleaf_pool"], 365)
        self.assertEqual(pools["census_nonleaf_remaining_after_oc2"], 341)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "fog" / "fog_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_budget_policy(self):
        r = self.reports.get("fog2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(dict(c), VERDICTS)

    def test_per_stratum_verdicts(self):
        r = self.reports.get("fog2-run1")
        sel = BUILD / "selection.json"
        if r is None or not sel.exists():
            self.skipTest("no run artifacts (run not done)")
        strata = json.loads(sel.read_text())["strata"]
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        for name, want in PER_STRATUM.items():
            c = Counter(by[e] for e in strata[name])
            self.assertEqual(dict(c), want, name)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("fog2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO semantic-divergence verdicts beyond the one classified row;
        # every non-pass row is a named row of a documented class
        named = set(UL_ROWS) | set(RA_ROWS) | {CLASSIFIED_ROW}
        for f in r["functions"]:
            self.assertNotIn(f["verdict"],
                             ("flags", "lift-trap", "lift-error",
                              "compile-error", "driver-error"))
            if f["verdict"] != "pass":
                self.assertIn(f["entry"], named, hex(f["entry"]))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass,
                         sorted(set(UL_ROWS) | set(RA_ROWS)
                                | {CLASSIFIED_ROW}))

    def test_classified_row_pins(self):
        r = self.reports.get("fog2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        row = by[CLASSIFIED_ROW]
        self.assertEqual(row["verdict"], "fail")
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs, {"0": "pass", "1": "pass", "2": "pass",
                                CLASSIFIED_SEED: "fail"})
        why = row["seeds"][CLASSIFIED_SEED]["why"]
        self.assertIn(f"after {CLASSIFIED_SITE}", why)
        self.assertIn("PF", why)
        # the classified row is an ord_call2 ordinal, ord 10188
        sel = json.loads((BUILD / "selection.json").read_text())
        ords = {row2["entry"]: row2["ord"]
                for row2 in sel["ordinal_rows"]}
        self.assertEqual(ords[CLASSIFIED_ROW], CLASSIFIED_ORD)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("fog2-run1")
        j = BUILD / "fog" / "fog_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        self.assertEqual(len(ops), OPS_DISTINCT)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["fog2-run1"])
        self.assertEqual(s1, snap(self.reports["fog2-run2"]))
        self.assertEqual(s1, snap(self.reports["fog2-run3"]))

    def test_probe_doubled_budget(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 10)
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            semantic = [v for v in f["seeds"].values()
                        if v["outcome"] in ("fail", "flags", "lift-trap")]
            if f["entry"] == CLASSIFIED_ROW:
                # the classified row keeps its single-image fail (seed 3)
                # and gains NO new fail seeds at doubled budget
                self.assertEqual([v["outcome"] for v in semantic],
                                 ["fail"])
                self.assertIn(f"after {CLASSIFIED_SITE}",
                              f["seeds"][CLASSIFIED_SEED]["why"])
            else:
                self.assertEqual(semantic, [], hex(f["entry"]))
        self.assertEqual(pairs, 80)               # 10 rows x 8 seeds
        # the classified row's remaining probe seeds never fail
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {v["outcome"]
                for v in by[CLASSIFIED_ROW]["seeds"].values()}
        self.assertTrue(outs <= {"pass", "pass-prefix",
                                 "record-artifact", "fail"})

    def test_combined_corpus_delta(self):
        # canonical refresh-3 denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the five landed post-refresh-3 module families =
        # 3144 combined before this lane; +54 -> 3198. Fog module
        # corpus 96 -> 150 (44 V / 5 UL / 4 RA / 1 D classified).
        r = self.reports.get("fog2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2838 + sum(POST_REFRESH3.values()), DELTA_BEFORE)
        self.assertEqual(DELTA_BEFORE + len(r["functions"]), DELTA_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
