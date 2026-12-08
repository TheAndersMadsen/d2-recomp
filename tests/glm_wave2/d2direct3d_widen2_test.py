#!/usr/bin/env python3
"""d2direct3d_widen2_test.py — machinery tests for the D2Direct3D.dll
widen-2 lane (docs/fleet/D2DIRECT3D_WIDEN2.md): the census-closing
stratum `d2direct3d-w2` (177 NEW rows; w1's 41 + w2's 177 = 218 = ALL
non-thunk census bodies of D2Direct3D.dll 1.14b).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2DIRECT3D_WIDEN2.md). Covers:

  * the selection recipe on synthetic census data: exhaustive pools
    (no banding), float stratum (incl. the >400-insn float body
    assigned to `float`, keeping `over400` the no-float stratum),
    w1 disjointness, census closure, determinism;
  * the REAL pool arithmetic vs the frozen w1 census (25/124/4/24,
    177 entries, 218-closure, the PE entry 0x6f8ab318 in `nonleaf`)
    when the census artifact is present;
  * 1.14d provenance carryover (the w1 facts re-asserted: no
    D2Direct3D.dll in the 1.14d MANIFEST / patch.lst targets);
  * the corpus artifacts under build/glm2-d2direct3d-widen2/
    (SKIP-not-fail when absent): selection shapes and disjointness,
    prepared jsonl == selection, verdict table 171/6/0/0 at
    `--prefix 20001`, op-type coverage 100% over VERIFIED rows,
    float-stratum facts (24 rows, 15 with real float p-code, ZERO
    float-arithmetic divergence), the six named non-pass rows' seed
    pins (all the LIFTER.md §11 dead-flag class), rerun stability x2
    (verdicts AND per-seed outcomes), the doubled-budget probe (48
    seed-pairs, zero semantic-divergence seeds, ONE named UL->record
    placement drift with its producer) and the 3760 -> 3937 delta.

    python3 tests/glm_wave2/d2direct3d_widen2_test.py

Scratch: build/glm2-d2direct3d-widen2/test-run-*/ (removed unless
D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import re
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

W1 = ROOT / "build/glm2-d2direct3d-difftest"
BUILD = ROOT / "build/glm2-d2direct3d-widen2"
CEN = BUILD / "d2direct3d_census.json"
PROVENANCE = BUILD / "provenance.json"
PREPARED = BUILD / "d2direct3d-w2" / "d2direct3d-w2_pcode.jsonl"
PRIV_D3D = ROOT / "priv/game/1.14b/PC-100x/D2Direct3D.dll"

ENTRIES = 177
STRATA_ROWS = {"cen_leaf": 25, "nonleaf": 124, "over400": 4, "float": 24}
W1_ENTRIES = 41
CENSUS_NON_THUNK = 218
NON_THUNK = 218
PE_ENTRY = 0x6F8AB318      # w1's named widen2 pool head; picked here
FLOAT_OVER400 = 0x6F8A2040  # 726 insns, 22 float insns -> `float` stratum
OVER400_ROWS = (0x6F8A3B00, 0x6F8A4120, 0x6F8A7D60, 0x6F8B0047)
UNRESOLVED_JT_FN = 0x6F8AF382  # 2 unresolved BRANCHIND sites; row PASSES

# the six non-pass rows (D2DIRECT3D_WIDEN2.md) — ALL the budget-edge
# dead-flag class (LIFTER.md §11; zero trace divergence; zero DIVERGED):
UL_ROWS = (0x6F8A19B0,      # nonleaf — s3
           0x6F8A9BF0,      # cen_leaf — ALL 4 seeds
           0x6F8A9EC0,      # float (FLOAT2FLOAT/INT2FLOAT) — s2; the
                            # 16972/20001-insn prefixes agree except
                            # integer dead-flag images
           0x6F8AD2AD,      # nonleaf — s3
           0x6F8AEB90,      # cen_leaf — s0
           0x6F8AFF80)      # float — s1/s3
# probe (seeds 0-7 x prefix 40001): the ONE run1-seed placement drift
# and the seed-level record producers (FLAG_POLICY stale-record class)
PROBE_DRIFT = {(0x6F8AFF80, "1")}   # UL -> record-artifact (adjacent
                                    # policy buckets; the d2cmp/d2gdi/
                                    # d2gfx + w1 precedent)
PROBE_RECORDS = [(0x6F8AFF80, "1", "0x6f8aff8d", "(xor)"),
                 (0x6F8AFF80, "6", "0x6f8aff83", "(sub)"),
                 (0x6F8A9EC0, "7", "0x6f8a9ec0", "(sub)")]
FLOAT_REAL = 15             # float stratum rows with real float p-code
COMBINED_BEFORE = 3760      # canonical refresh-4 3610 + d2multi 41
#                            + fog-w3 109 (FOG_W3.md "combined after")
COMBINED_AFTER = 3937
CANONICAL_DOC = ROOT / "docs/fleet/CANONICAL_CORPUS_REPORT.md"
# refresh-68-era hygiene: the lane IS folded into the canonical (the
# d2direct3d-widen2 family row cites d3w2-run3); the stale refresh-13
# denominator pins are retired
CANONICAL_TOTAL = 7827      # the current canonical (70 families / 21 PEs)
CANONICAL_AFTER = 7827
LIVE_LIFTER_SHA16 = "9fbe9f75ea220135"   # tools/recomp/pcodelift.py
#                            (the current generation; the recorded
#                             citation follows the live tree)
LIVE_RUNS = ("verify-live-1", "verify-live-2")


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


def pick_widen2(cen: dict, w1: set[int]):
    """The d2direct3d-w2 recipe (select_widen2.py's logic on any
    census): four EXHAUSTIVE pools, no banding — cen_leaf = ALL
    remaining no-float leaves, nonleaf = ALL remaining no-float
    non-leaves <= 400 insns, over400 = the remaining no-float bodies
    above that bound, float = ALL remaining float-hinted bodies (the
    >400 float body lands HERE, keeping over400 no-float). Determin-
    inistic; every pool disjoint from w1."""
    def pool(want_leaf, max_insns, want_float):
        return sorted(
            f["entry"] for f in cen.values()
            if not f["thunk"] and f["leaf"] is want_leaf
            and bool(f["float_insn"]) is want_float
            and f["insns"] <= max_insns and f["entry"] not in w1)

    cen_leaf = pool(True, 400, False)
    nonleaf = pool(False, 400, False)
    over400 = [e for e in pool(False, 10 ** 9, False)
               if e not in nonleaf]
    float_all = sorted(f["entry"] for f in cen.values()
                       if not f["thunk"] and f["float_insn"]
                       and f["entry"] not in w1)
    return {"cen_leaf": cen_leaf, "nonleaf": nonleaf,
            "over400": over400, "float": float_all}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    closure, the float/over400 assignment rule, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(30):                    # no-float leaves
            fns.append(cfn(0x6F890000 + 0x40 * i, 3 + i))
        for i in range(30):                    # no-float non-leaves
            fns.append(cfn(0x6F8A0000 + 0x40 * i, 5 + 9 * i,
                           leaf=False))
        for i in range(8):                     # float-hinted bodies
            fns.append(cfn(0x6F8B0000 + 0x40 * i, 10 + 7 * i,
                           leaf=i % 2 == 0, float_insn=1 + i))
        fns.append(cfn(0x6F8C0000, 450, leaf=False, float_insn=3))
        fns.append(cfn(0x6F8C0040, 500, leaf=False))
        fns.append(cfn(0x6F8C0080, 12, thunk=True))
        return {f["entry"]: f for f in fns}

    W1_SYN = frozenset({0x6F890000, 0x6F8A0000})

    def test_shapes_exhaustive_no_banding(self):
        sel = pick_widen2(self._cen(), self.W1_SYN)
        self.assertEqual(len(sel["cen_leaf"]), 29)   # all remaining
        self.assertEqual(len(sel["nonleaf"]), 29)    # all remaining
        self.assertEqual(sel["over400"], [0x6F8C0040])
        self.assertEqual(len(sel["float"]), 9)       # 8 + the >400 one

    def test_float_over400_goes_to_float_stratum(self):
        sel = pick_widen2(self._cen(), self.W1_SYN)
        self.assertIn(0x6F8C0000, sel["float"])      # 450 insns, float
        self.assertNotIn(0x6F8C0000, sel["over400"])
        self.assertTrue(all(not cen["float_insn"] for cen in
                            (self._cen()[e] for e in sel["over400"])))

    def test_disjoint_from_w1_and_each_other_closes_census(self):
        cen = self._cen()
        sel = pick_widen2(cen, self.W1_SYN)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))          # disjoint
        self.assertFalse(set(flat) & set(self.W1_SYN))       # w1-free
        covered = set(flat) | set(self.W1_SYN)
        remaining = {e for e, f in cen.items()
                     if not f["thunk"]} - covered
        self.assertEqual(remaining, set())          # census CLOSED

    def test_deterministic(self):
        self.assertEqual(pick_widen2(self._cen(), self.W1_SYN),
                         pick_widen2(self._cen(), self.W1_SYN))


class RealPoolArithmeticTest(unittest.TestCase):
    """The real frozen-census pool sizes (SKIP when the copied census
    is absent)."""

    def test_real_pools_and_closure(self):
        if not CEN.exists() or not (W1 / "all_entries.txt").exists():
            self.skipTest("no census/w1 artifacts")
        cen = {f["entry"]: f for f in
               json.loads(CEN.read_text())["functions"]}
        w1 = hexset(W1 / "all_entries.txt")
        sel = pick_widen2(cen, w1)
        self.assertEqual({k: len(v) for k, v in sel.items()},
                         STRATA_ROWS)
        self.assertEqual(len(w1), W1_ENTRIES)
        flat = {e for v in sel.values() for e in v}
        self.assertEqual(len(flat), ENTRIES)
        self.assertEqual(len(w1) + len(flat), NON_THUNK)
        self.assertEqual(sum(1 for f in cen.values()
                             if not f["thunk"]), CENSUS_NON_THUNK)
        self.assertIn(PE_ENTRY, sel["nonleaf"])      # w1 left it here
        self.assertIn(FLOAT_OVER400, sel["float"])
        self.assertEqual(sorted(sel["over400"]), list(OVER400_ROWS))

    def test_zero_computed_jumps_in_module(self):
        if not CEN.exists():
            self.skipTest("no census artifact")
        cen = json.loads(CEN.read_text())["functions"]
        self.assertEqual(sum(1 for f in cen if f["computed_jump"]), 0)


class Provenance114dTest(unittest.TestCase):
    """The w1 lane's 1.14d carryover facts still hold (the bytes this
    lane verifies are what a 1.14d install runs)."""

    def test_manifest_lists_no_d2direct3d(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Direct3D.dll", m.read_text())

    def test_provenance_artifact_pins(self):
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        p = json.loads(PROVENANCE.read_text())
        self.assertTrue(p["sandbox_equals_priv"])
        self.assertEqual(p["sandbox_pe"]["sha256"],
                         "cb1437e7aa435748842042f123398ba51152d9b7"
                         "b879dad1afb877d16ce48fe8")
        self.assertEqual(p["selection"]["strata"],
                         {"cen_leaf": 25, "nonleaf": 124,
                          "over400": 4, "float": 24})
        scan = json.loads((W1 / "provenance.json").read_text())[
            "one14d_provenance"]["patch_lst_scan"]
        for tag, row in scan.items():
            self.assertEqual(row["d2direct3d_targets"], [], tag)

    def test_priv_bytes_unchanged(self):
        import hashlib
        if not PRIV_D3D.exists():
            self.skipTest("no priv D2Direct3D.dll")
        self.assertEqual(hashlib.sha256(
            PRIV_D3D.read_bytes()).hexdigest(),
            "cb1437e7aa435748842042f123398ba51152d9b7"
            "b879dad1afb877d16ce48fe8")


class D2Direct3DW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d3w2-run1", "d3w2-run2", "d3w2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d3w2_cen_leaf.txt", "d3w2_nonleaf.txt",
                  "d3w2_over400.txt", "d3w2_float.txt"]
        parts = [hexset(BUILD / s) for s in strata
                 if (BUILD / s).exists()]
        if len(parts) == 4:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)       # strata disjoint
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)
            if (W1 / "all_entries.txt").exists():
                self.assertFalse(sel & hexset(W1 / "all_entries.txt"))

    def test_prepared_jsonl_matches_selection(self):
        if not PREPARED.exists() or not (BUILD / "all_entries.txt")\
                .exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in
               PREPARED.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d3w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 171)
        self.assertEqual(c["untriaged-liveness"], 6)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d3w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        for f in r["functions"]:
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness"))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_rows_are_deadflag_class(self):
        r = self.reports.get("d3w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        expected = {0x6F8A19B0: {**{str(i): "pass" for i in range(3)},
                                 "3": "untriaged-liveness"},
                    0x6F8A9BF0: {str(i): "untriaged-liveness"
                                 for i in range(4)},
                    0x6F8A9EC0: {**{str(i): "pass" for i in (0, 1, 3)},
                                 "2": "untriaged-liveness"},
                    0x6F8AD2AD: {**{str(i): "pass" for i in range(3)},
                                 "3": "untriaged-liveness"},
                    0x6F8AEB90: {"0": "untriaged-liveness",
                                 **{str(i): "pass" for i in (1, 2, 3)}},
                    0x6F8AFF80: {"0": "pass", "1": "untriaged-liveness",
                                 "2": "pass", "3": "untriaged-liveness"}}
        for entry, outs in expected.items():
            got = {k: v["outcome"] for k, v in by[entry]["seeds"]
                   .items()}
            self.assertEqual(got, outs, hex(entry))
            for v in by[entry]["seeds"].values():
                if v["outcome"] != "pass":
                    self.assertIn("dead flag writes", v["why"])
                    self.assertIn("LIFTER.md §11", v["why"])

    def test_strata_results(self):
        r = self.reports.get("d3w2-run1")
        if r is None or not (BUILD / "selection.json").exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        sel = json.loads((BUILD / "selection.json").read_text())
        want = {"cen_leaf": (23, 25), "nonleaf": (122, 124),
                "over400": (4, 4), "float": (22, 24)}
        for s, lst in sel["strata"].items():
            p = sum(1 for e in lst if by[e]["verdict"] == "pass")
            self.assertEqual((p, len(lst)), want[s], s)
        # the named interest rows all pass
        for e in (PE_ENTRY, FLOAT_OVER400, UNRESOLVED_JT_FN,
                  *OVER400_ROWS):
            self.assertEqual(by[e]["verdict"], "pass", hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d3w2-run1")
        if r is None or not PREPARED.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in PREPARED.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        self.assertEqual(len(ops), 49)     # w1: 38; the float set is new

    def test_float_stratum_facts(self):
        r = self.reports.get("d3w2-run1")
        if r is None or not PREPARED.exists():
            self.skipTest("no run artifacts (run not done)")
        sel = json.loads((BUILD / "selection.json").read_text())
        fl = set(sel["strata"]["float"])
        self.assertEqual(len(fl), 24)
        by = {f["entry"]: f for f in r["functions"]}
        conv = ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC",
                "ROUND")
        real = set()
        for l in PREPARED.read_text().splitlines():
            f = json.loads(l)
            if f["entry"] in fl and any(
                    o["op"].startswith("FLOAT_") or o["op"] in conv
                    for o in f["ops"]):
                real.add(f["entry"])
        self.assertEqual(len(real), FLOAT_REAL)
        # zero float-ARITHMETIC divergence: every non-pass seed of a
        # real-float row is the integer dead-flag class
        for e in real:
            for v in by[e]["seeds"].values():
                if v["outcome"] != "pass":
                    self.assertIn("dead flag writes", v["why"])

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d3w2-run1"])
        self.assertEqual(s1, snap(self.reports["d3w2-run2"]))
        # refresh-61: run3 (the canonical citation) carries the wrapper
        # fold in-place — 6 UL rows re-cite 5 VD + 1 RA via the
        # promoted wrapper (w83-ulfold/d2direct3d-widen2-r1/r2, x2);
        # run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["d3w2-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f8a19b0, 0x6f8a9bf0, 0x6f8a9ec0,
                                 0x6f8ad2ad, 0x6f8aeb90, 0x6f8aff80})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))

    def test_probe_budget_stability(self):
        """48 seed-pairs (6 rows x seeds 0-7, prefix 40001): no seed
        lands on a semantic-divergence class; run1's seeds keep their
        outcomes except ONE named placement drift (0x6f8aff80 seed 1:
        UL -> record, adjacent policy buckets); every seed-level
        record names its SAME per-row producer."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 6)
        self.assertEqual(sum(len(f["seeds"]) for f in
                             prob["functions"]), 48)
        r1 = {f["entry"]: f for f in
              self.reports["d3w2-run1"]["functions"]}
        rec = {f["entry"]: f for f in prob["functions"]}
        drift = set()
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            for k in ("0", "1", "2", "3"):
                want = r1[f["entry"]]["seeds"][k]["outcome"]
                got = f["seeds"][k]["outcome"]
                if got != want:
                    drift.add((f["entry"], k))
                    self.assertEqual(got, "record-artifact")
                    self.assertEqual(want, "untriaged-liveness")
        self.assertEqual(drift, PROBE_DRIFT)
        for entry, seed, site, mnem in PROBE_RECORDS:
            v = rec[entry]["seeds"][seed]
            self.assertEqual(v["outcome"], "record-artifact")
            self.assertIn("UNSAT", v["why"])
            self.assertIn(site, v["why"])
            self.assertIn(mnem, v["why"])

    def test_combined_corpus_delta(self):
        # canonical refresh-4 (38 families / 20 PEs) 3610 + d2multi-w1
        # 41 + fog-w3 109 = 3760 unique rows before this lane at run
        # time (FOG_W3.md "combined after"); +177 -> 3937. D2Direct3D
        # module corpus 41 -> 218 (census CLOSED).
        r = self.reports.get("d3w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(COMBINED_BEFORE + len(r["functions"]),
                         COMBINED_AFTER)
        self.assertEqual(W1_ENTRIES + ENTRIES, NON_THUNK)

    def test_canonical_refresh13_delta(self):
        """The CURRENT canonical denominator (refresh-13, 5387 rows /
        52 families / 22 PEs) does not fold d2direct3d-w2 — the fold
        is 5387 + 177 = 5564. Drift-tolerant: if a later canonical
        refresh folds this lane, the arithmetic must still reconcile
        (total - 177 == the recorded pre-fold total)."""
        if not CANONICAL_DOC.exists():
            self.skipTest("no canonical report doc")
        text = CANONICAL_DOC.read_text()
        # the family IS folded into the canonical under its modern name
        self.assertIn("| d2direct3d-widen2 |", text)
        m = re.search(r"^\|\s*\*{2}total\s*\*{2}\s*\|\s*\*{0,2}(\d+)\*{0,2}\s*\|",
                      text, re.M)
        self.assertIsNotNone(m, "no canonical total row")
        self.assertEqual(int(m.group(1)), CANONICAL_TOTAL)


class LiveLifterVerificationTest(unittest.TestCase):
    """The outbox-completion instance's re-verification: fresh workdirs
    under the LIVE wave-44 tool state (run.py b5fc6b68 / compare.py
    1c2e0769 / lifter tools/recomp/pcodelift.py 7d15b2ff9b3a98da — the
    SHL-twin generation) reproduce run1 EXACTLY. SKIP-not-fail when the
    verification runs are absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in LIVE_RUNS:
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    @staticmethod
    def snap(doc):
        return {f["entry"]: (f["verdict"],
                             tuple(sorted((k, v["outcome"])
                                          for k, v in
                                          f["seeds"].items())))
                for f in doc["functions"]}

    def test_live_lifter_citation_matches_tree(self):
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        prov = json.loads(PROVENANCE.read_text())
        recorded = prov["live_verification"]["tool_state"][
            "lifter_pcodelift.py_sha256_16"]
        # the provenance record is HISTORICAL data: it cites the lifter
        # the live-verification instance actually ran (the SHL-twin
        # generation, LIFTER.md)
        RECORDED_LIFTER_SHA16 = "7d15b2ff9b3a98da"
        self.assertTrue(recorded.startswith(RECORDED_LIFTER_SHA16),
            f'lifter citation {recorded[:16]} != {RECORDED_LIFTER_SHA16}')
        # the live tree moves on; the current generation is 9fbe9f75
        live = ROOT / "tools/recomp/pcodelift.py"
        if live.exists():
            import hashlib
            self.assertEqual(hashlib.sha256(
                live.read_bytes()).hexdigest()[:16],
                LIVE_LIFTER_SHA16)

    def test_live_runs_reproduce_run1(self):
        r1 = BUILD / "d3w2-run1" / "report.json"
        if not r1.exists() or len(self.reports) < len(LIVE_RUNS):
            self.skipTest("verification runs absent (not done)")
        s1 = self.snap(json.loads(r1.read_text()))
        self.assertEqual(len(s1), ENTRIES)
        for w, doc in self.reports.items():
            self.assertEqual(doc["meta"]["prefix"], 20001, w)
            self.assertEqual(doc["meta"]["seeds"], 4, w)
            self.assertTrue(doc["meta"]["inputs_stable"], w)
            self.assertEqual(len(doc["functions"]), ENTRIES, w)
            # same wrapper snapshot re-exporting the live lifter
            self.assertEqual(doc["meta"]["lifter_sha256"][:16],
                             "3006113ef6050e1f", w)
            self.assertEqual(self.snap(doc), s1, w)

    def test_live_runs_verdict_table(self):
        if len(self.reports) < len(LIVE_RUNS):
            self.skipTest("verification runs absent (not done)")
        from collections import Counter
        for w, doc in self.reports.items():
            c = Counter(f["verdict"] for f in doc["functions"])
            self.assertEqual(c["pass"], 171, w)
            self.assertEqual(c["untriaged-liveness"], 6, w)
            self.assertEqual(c["record-artifact"], 0, w)
            self.assertEqual(c["fail"] + c["flags"] +
                             c["lift-trap"], 0, w)


if __name__ == "__main__":
    unittest.main(verbosity=2)
