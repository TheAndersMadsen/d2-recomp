#!/usr/bin/env python3
"""bnclient_widen2_test.py — the Bnclient.dll widen round (lane
glm2-bnclient-widen2; docs/fleet/BNCLIENT_WIDEN2.md).

Successor to bnclient_difftest_test.py (bnclient-w1, 54 rows): the
census remainder as `bnclient-w2` — the largest clean slice, selection
FROZEN pre-run with the chained --exclude over ALL 54 w1 entries.

Shape: 236 rows = 229 VERIFIED-IDENTICAL + 7 UNTRIAGED-LIVENESS (the
LIFTER.md §11 budget-edge dead-flag prefix class, one of them the
static-CRT `_memset` body), zero fail/lift-trap/record-artifact/
inconclusive at prefix 20001; probe-seeds8 (7 rows x 8 seeds x prefix
40001) keeps every row in-class. The 3 float-hinted census bodies run
under the lane-local pcodelift_fp80 wrapper (live lifter
7610c85fe06bfbf1, the shr-record-repair succession) — and carry ZERO
float-arithmetic p-code ops (the census mnemonic hint is x87
environment shuffling), closing the module float question conclusive.

Stdlib only; SKIP-not-fail when build/ evidence is pruned.

    python3 tests/glm_wave2/bnclient_widen2_test.py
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

W1 = ROOT / "build/glm2-bnclient-difftest"
BUILD = ROOT / "build/glm2-bnclient-widen2"
SANDBOX = BUILD / "sandbox/Bnclient.dll"
PRIV = ROOT / "priv/game/1.14b/PC-100x/Bnclient.dll"
W1_SANDBOX = W1 / "sandbox/Bnclient.dll"
BNCLIENT_SHA256 = (
    "e72b6065ae0a6e72a49245e4824276036fb0c4cb542702f1b24139bee69ffcb8")
ENTRIES = 236
STRATA_ROWS = {"float": 3, "cen_leaf": 33, "cen_nonleaf": 200}
UL_ROWS = (0x6FF21F90, 0x6FF2ACD0, 0x6FF2B240, 0x6FF2D8C2,
           0x6FF2EF29, 0x6FF2FD50, 0x6FF31180)
MEMSET_ROW = 0x6FF2FD50    # static-CRT _memset — the w1 _strncpy class
FLOAT_ROWS = (0x6FF2BB54, 0x6FF30C77, 0x6FF30EA1)
UNRESOLVED_BI = 0x6FF30E24  # pre-run p-code exclusion (2 unresolved)
WRAPPER_SHA16 = "3006113ef6050e1f"
LIVE_LIFTER_SHA16 = "7610c85fe06bfbf1"  # shr-record-repair succession
CANONICAL_BASE = 5140       # canonical refresh-11 (50 families)
CANONICAL_AFTER = 5376


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def load(path: str):
    return json.loads((ROOT / path).read_text())


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def pick_widen2(cen: dict, w1: set[int], unresolved: set[int]):
    """The bnclient-w2 recipe (select_widen2.py's logic): float = ALL
    float-hinted non-thunk bodies minus w1; cen_leaf/cen_nonleaf = ALL
    remaining clean census bodies <= 400 insns minus w1, the float
    stratum, and the unresolved-BRANCHIND exclusion."""
    float_pool = sorted(
        f["entry"] for f in cen.values()
        if f.get("float_insn") and not f["thunk"] and f["entry"] not in w1)
    used = w1 | set(float_pool) | set(unresolved)

    def pool(want_leaf):
        return sorted(
            f["entry"] for f in cen.values()
            if not f["thunk"] and f["leaf"] is want_leaf
            and not f["float_insn"] and not f["computed_jump"]
            and f["insns"] <= 400 and f["entry"] not in used)

    return {"float": float_pool, "cen_leaf": pool(True),
            "cen_nonleaf": pool(False)}


class SelectionRecipeTest(unittest.TestCase):
    """The band-exhaustion recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                    # clean leaves 5..180
            fns.append(cfn(0x6FF21000 + 0x40 * i, 5 + 3 * i))
        for i in range(40):                    # clean non-leaves
            fns.append(cfn(0x6FF24000 + 0x40 * i, 10 + 4 * i, leaf=False))
        for i in range(5):                     # float-hinted bodies
            fns.append(cfn(0x6FF26000 + 0x40 * i, 20 + i, float_insn=3))
        for i in range(4):                     # over-400 non-thunk
            fns.append(cfn(0x6FF27000 + 0x40 * i, 401 + 10 * i,
                           leaf=False))
        for i in range(6):                     # thunks (never picked)
            fns.append(cfn(0x6FF28000 + 0x40 * i, 3, thunk=True))
        return {f["entry"]: f for f in fns}

    def test_exhaustion_shapes_and_disjointness(self):
        cen = self._cen()
        w1 = {0x6FF21000, 0x6FF24040}          # one prior row per pool
        sel = pick_widen2(cen, w1, unresolved=set())
        self.assertEqual({k: len(v) for k, v in sel.items()},
                         {"float": 5, "cen_leaf": 59, "cen_nonleaf": 39})
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))
        self.assertFalse(set(flat) & w1)       # zero prior overlap
        for e in flat:
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)
        # the float stratum is exactly the float-hinted remainder
        self.assertEqual(sorted(sel["float"]),
                         sorted(e for e, f in cen.items()
                                if f["float_insn"]))

    def test_unresolved_branchind_excluded(self):
        cen = self._cen()
        bad = 0x6FF24008                        # a clean-shaped non-leaf
        sel = pick_widen2(cen, w1=set(), unresolved={bad})
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(bad, flat)

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_widen2(cen, set(), set()),
                         pick_widen2(cen, set(), set()))


class SandboxFactsTest(unittest.TestCase):
    """The sandbox reflink is the priv bytes (skip when absent)."""

    def test_sandbox_sha256_matches_priv_and_w1(self):
        if not SANDBOX.exists() or not PRIV.exists():
            self.skipTest("no sandbox/priv Bnclient.dll")
        for p in (SANDBOX, PRIV):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(),
                BNCLIENT_SHA256, f"{p} bytes changed")
        if W1_SANDBOX.exists():
            self.assertEqual(
                hashlib.sha256(W1_SANDBOX.read_bytes()).hexdigest(),
                BNCLIENT_SHA256, "w1 sandbox drifted")


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install runs the base-install 1.14b bytes (w1 finding)."""

    def test_manifest_lists_no_bnclient(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("Bnclient.dll", m.read_text())

    def test_patch_lst_scan_still_zero_targets(self):
        f = W1 / "patch_lst_scan.json"
        if not f.exists():
            self.skipTest("w1 scan artifact pruned")
        scan = json.loads(f.read_text())
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)
        for tag in ("classic_114d", "lod_114d"):
            self.assertEqual(scan[tag]["bnclient_targets"], [], tag)
            self.assertEqual(scan[tag]["bad"], 0, tag)


class WrapperProvenanceTest(unittest.TestCase):
    """The lane-local fp80 wrapper and the live lifter it imports."""

    def test_wrapper_sha(self):
        f = BUILD / "pcodelift_fp80.py"
        if not f.exists():
            self.skipTest("wrapper pruned")
        self.assertEqual(
            hashlib.sha256(f.read_bytes()).hexdigest()[:16],
            WRAPPER_SHA16)

    def test_live_lifter_is_the_cited_generation(self):
        # the live tree moves on from the landing-era generation: the
        # current lifter is 9fbe9f75 (the refresh-42+ era); the
        # provenance citation above stays the historical 7610c85f
        p = ROOT / "tools/recomp/pcodelift.py"
        self.assertEqual(
            hashlib.sha256(p.read_bytes()).hexdigest()[:16],
            "9fbe9f75ea220135")
        prov = BUILD / "provenance.json"
        if prov.exists():
            # the recorded citation is HISTORICAL data (the lifter the
            # lane actually ran at landing time — the shr-record-repair
            # generation); the live tree moves on (the b1669f1e hygiene)
            self.assertEqual(json.loads(prov.read_text())["wrapper"]
                             ["pcodelift_live_sha256_16"],
                             LIVE_LIFTER_SHA16)


class BnclientW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("bnc2-run1", "bnc2-run2", "bnc2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        parts = []
        for name, n in STRATA_ROWS.items():
            sf = BUILD / f"bnc2_{name}.txt"
            self.assertTrue(sf.exists(), name)
            rows = hexset(sf)
            self.assertEqual(len(rows), n, name)
            parts.append(rows)
        for i, a in enumerate(parts):
            for b in parts[i + 1:]:
                self.assertFalse(a & b)
        self.assertEqual(set().union(*parts), sel)

    def test_disjoint_from_w1(self):
        """ZERO overlap with the w1 round: chained --exclude over ALL
        54 entries — 54 + 236 = 290 of the module's census."""
        w1f = W1 / "all_entries.txt"
        f = BUILD / "all_entries.txt"
        if not w1f.exists() or not f.exists():
            self.skipTest("selection artifacts pruned")
        w1 = hexset(w1f)
        self.assertEqual(len(w1), 54)
        new = hexset(f)
        self.assertFalse(w1 & new, "w1 overlap!")
        self.assertEqual(len(w1 | new), 290)
        if "bnc2-run1" in self.reports:
            run_e = {f["entry"] for f in
                     self.reports["bnc2-run1"]["functions"]}
            self.assertFalse(w1 & run_e)

    def test_excluded_unresolved_branchind_absent(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        self.assertNotIn(UNRESOLVED_BI, hexset(f))
        sel = BUILD / "selection.json"
        if sel.exists():
            self.assertEqual(
                json.loads(sel.read_text())["pools"]
                ["unresolved_branchind_excluded"],
                [UNRESOLVED_BI])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "bnc2" / "bnc2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("prepared corpus pruned")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("bnc2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 229)
        self.assertEqual(c["untriaged-liveness"], 7)
        # ZERO non-pass rows of any other class at the recipe budget
        self.assertEqual(c["record-artifact"] + c["fail"] + c["flags"]
                         + c["lift-trap"] + c["inconclusive"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("bnc2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = []
        for f in r["functions"]:
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
            if f["verdict"] != "pass":
                nonpass.append(f["entry"])
                for v in f["seeds"].values():
                    self.assertNotIn(v["outcome"],
                                     ("fail", "flags", "lift-trap"))
        self.assertEqual(sorted(nonpass), sorted(UL_ROWS))
        # every non-pass seed carries the §11 dead-flag witness
        by = {f["entry"]: f for f in r["functions"]}
        for e in UL_ROWS:
            uls = [v for v in by[e]["seeds"].values()
                   if v["outcome"] == "untriaged-liveness"]
            self.assertTrue(uls, hex(e))
            for v in uls:
                self.assertIn("dead flag", v["why"], hex(e))

    def test_memset_row_seed_pins(self):
        """_memset: the static-CRT budget-edge body (w1's _strncpy
        class) — seeds 0/3 budget-edge, 1/2 pass."""
        r = self.reports.get("bnc2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        outs = {k: v["outcome"] for k, v in by[MEMSET_ROW]["seeds"].items()}
        self.assertEqual(outs, {"0": "untriaged-liveness", "1": "pass",
                                "2": "pass",
                                "3": "untriaged-liveness"})

    def test_float_rows(self):
        """The 3 float strata rows: all VERIFIED; the float hint is x87
        environment shuffling — ZERO float-arithmetic p-code ops (the
        module float question closes conclusive, w1's 38 op types
        identical)."""
        r = self.reports.get("bnc2-run1")
        j = BUILD / "bnc2" / "bnc2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in FLOAT_ROWS:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        conv = ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC",
                "ROUND")
        ops = set()
        float_ops = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.add(o["op"])
                if f["entry"] in FLOAT_ROWS and (
                        o["op"].startswith("FLOAT_")
                        or o["op"] in conv):
                    float_ops[f["entry"]] = o["op"]
        self.assertEqual(float_ops, {})
        # zero float-arithmetic op types corpus-wide
        self.assertFalse(any(o.startswith("FLOAT_") or o in conv
                             for o in ops))
        self.assertEqual(len(ops), 38)
        w1prep = W1 / "bnclient" / "prepare.json"
        if w1prep.exists():
            w1ops = set(json.loads(w1prep.read_text())["distinct_ops"])
            # the two rounds' op-type sets differ only by the resolved
            # switch dispatchers + CALLOTHER (w2) vs the integer
            # div/rem static-CRT bodies (w1's __aulldiv/__aullrem)
            self.assertEqual(ops - w1ops, {"BRANCHIND", "CALLOTHER"})
            self.assertEqual(w1ops - ops, {"INT_DIV", "INT_REM"})

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("bnc2-run1")
        j = BUILD / "bnc2" / "bnc2_pcode.jsonl"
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
        self.assertEqual(len(ops), 38)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["bnc2-run1"])
        self.assertEqual(s1, snap(self.reports["bnc2-run2"]))
        self.assertEqual(s1, snap(self.reports["bnc2-run3"]))

    def test_probe_inclass_at_doubled_budget(self):
        """7 rows x 8 seeds at prefix 40001: every row stays
        untriaged-liveness in-class; zero machinery-class seeds; RA
        seeds (probe evidence) only on the named FLAG_POLICY row."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        rows = {f["entry"]: f for f in prob["functions"]}
        self.assertEqual(sorted(rows), sorted(UL_ROWS))
        pairs = 0
        ra_rows = set()
        for e, f in rows.items():
            for v in f["seeds"].values():
                pairs += 1
                self.assertIn(v["outcome"],
                              ("pass", "untriaged-liveness",
                               "record-artifact"), hex(e))
                self.assertNotIn(v["outcome"], ("fail", "flags",
                                                "lift-trap"), hex(e))
            outs = {v["outcome"] for v in f["seeds"].values()}
            self.assertNotIn("fail", outs, hex(e))
            if "record-artifact" in outs:
                ra_rows.add(e)
        self.assertEqual(pairs, 56)
        self.assertEqual(sorted(ra_rows), [0x6FF2B240])


class CanonicalDeltaTest(unittest.TestCase):
    """canonical refresh-11 (50 families) 5140 + 236 -> 5376 pre-fold;
    the bnclient family corpus 54 -> 290."""

    def test_delta_arithmetic(self):
        r = self.reports.get("bnc2-run1") if hasattr(self, "reports") \
            else None
        if r is None:
            p = BUILD / "bnc2-run1" / "report.json"
            if not p.exists():
                self.skipTest("no run1 report (run not done)")
            r = json.loads(p.read_text())
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL_BASE + len(r["functions"]),
                         CANONICAL_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
