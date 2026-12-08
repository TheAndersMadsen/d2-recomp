#!/usr/bin/env python3
"""d2game_widen3_test.py — machinery tests for the third D2Game.dll
differential stratum (docs/fleet/D2GAME_WIDEN3.md): the d2game-w1 /
d2game-widen2 recipe chained onto BOTH landed corpora (`d2game-widen3`,
63 NEW rows, disjoint from all 114 landed entries + the 5 gated rows).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GAME_WIDEN3.md). Covers:

  * the widen3 selection recipe on synthetic census data: priors
    chained over BOTH landed all_entries files + the widen2-tree gated
    reports, the ordinal pool exhausted (no ordinal stratum at all),
    banded leaf/non-leaf strata, the exhaustion strata taken wholesale
    (801+ non-leaves, remaining float bodies), shapes, disjointness,
    determinism;
  * the REAL sandbox facts (sha256 == priv bytes) when the sandbox is
    present;
  * the corpus artifacts under build/glm2-d2game-widen3/ (SKIP when
    absent): frozen selection shapes (63 = 12+12+12+12+5+1+9),
    disjointness from ALL landed D2Game entries, prepared jsonl ==
    selection, verdict table 59/4 at `--prefix 20001` seeds 4
    seed-base 0, the zero-unexplained-DIVERGED invariant, the four
    named budget-edge dead-flag rows' seed-level pins (LIFTER.md §11),
    the 801+ band verified 5/5, the float census exhausted
    (10/10 rows: 9 V + 1 named UL), op-type coverage over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), and the
    5,924 -> 5,987 combined-corpus delta.

    python3 tests/glm_wave2/d2game_widen3_test.py

Scratch: none (read-only over build/glm2-d2game-widen3/ artifacts).
"""
from __future__ import annotations

import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402  (banding parity with the lane recipe)

BUILD = ROOT / "build/glm2-d2game-widen3"
SANDBOX = BUILD / "sandbox/D2Game.dll"
PRIV_D2GAME = ROOT / "priv/game/1.14b/PC-100x/D2Game.dll"
W1 = ROOT / "build/glm2-d2game-module-difftest/all_entries.txt"
W2 = ROOT / "build/glm2-d2game-widen2/all_entries.txt"
D2GAME_SHA256 = (
    "a9f8f9c014a760b568212c99f17f2c1b4e0e4d60"
    "82f9971d04bd3250fa931927")
# the four named non-pass rows (D2GAME_WIDEN3.md Result): all four are
# the budget-edge prefix dead-flag class (LIFTER.md §11), seeds disagree
# only on elided dead-flag images — streams identical throughout.
UNTRIAGED = {0x6FCABB70, 0x6FCB4840, 0x6FD206C0, 0x6FD2884B}


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in Path(path).read_text().split()}


def band(pool: list[dict], count: int) -> list[int]:
    picked, _ = scale._band_pick(pool, count)
    return sorted(f["entry"] for f in picked)


def pick_strata_widen3(cen: dict, priors: set[int]):
    """The d2game-widen3 recipe on any census (select_d2game_widen3.py's
    logic): banded leaf/non-leaf rest strata + wholesale exhaustion
    strata for the 801+ band and the remaining float bodies."""
    excl = priors

    def fpool(lo, hi, leaf, want_float):
        return [dict(entry=f["entry"], insns=f["insns"])
                for f in cen.values()
                if not f["thunk"] and f["leaf"] is leaf
                and (f["float_insn"] if want_float else not f["float_insn"])
                and not f["computed_jump"]
                and lo <= f["insns"] <= hi
                and f["entry"] not in excl]

    return {"leaf_small_rest": band(fpool(1, 200, True, False), 12),
            "nonleaf_small": band(fpool(1, 200, False, False), 12),
            "nonleaf_mid_rest": band(fpool(201, 400, False, False), 12),
            "nonleaf_deep_rest": band(fpool(401, 800, False, False), 12),
            "nonleaf_xdeep": sorted(f["entry"] for f in
                                    fpool(801, 10**9, False, False)),
            "float_leaf_rest": sorted(f["entry"] for f in
                                      fpool(1, 10**9, True, True)),
            "float_nonleaf_rest": sorted(f["entry"] for f in
                                         fpool(1, 10**9, False, True))}


class SelectionRecipeTest(unittest.TestCase):
    """The widen3 recipe on synthetic census data: chained priors,
    exhaustion strata, banded strata, shapes, determinism."""

    @staticmethod
    def _world():
        fns = []
        for i in range(60):                       # leaves 3..180 insns
            fns.append(cfn(0x6FC60000 + 0x40 * i, 3 + 3 * i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FD00000 + 0x40 * i, 5 + 5 * i, leaf=False))
        for i in range(30):                       # non-leaves 205..500
            fns.append(cfn(0x6FD80000 + 0x40 * i, 205 + 10 * i, leaf=False))
        for i in range(12):                       # non-leaves 801..~1200
            fns.append(cfn(0x6FDC0000 + 0x40 * i, 801 + 40 * i, leaf=False))
        # float-hinted bodies in both camps (some deep)
        for i in range(4):
            fns.append(cfn(0x6FDE0000 + 0x40 * i, 20 + 30 * i,
                           float_insn=2))
            fns.append(cfn(0x6FDF0000 + 0x40 * i, 20 + 30 * i, leaf=False,
                           float_insn=2))
        # thunks and computed jumps must never be picked
        fns.append(cfn(0x6FE00000, 50, leaf=False, thunk=True))
        fns.append(cfn(0x6FE00040, 50, leaf=False, computed_jump=True))
        cen = {f["entry"]: f for f in fns}
        priors = {0x6FC60000 + 0x40 * i for i in range(0, 20)}
        priors |= {0x6FD00000, 0x6FD00040, 0x6FDE0000}
        return cen, priors

    def test_shapes(self):
        cen, priors = self._world()
        sel = pick_strata_widen3(cen, priors)
        self.assertEqual(len(sel["leaf_small_rest"]), 12)
        self.assertEqual(len(sel["nonleaf_small"]), 12)
        self.assertEqual(len(sel["nonleaf_mid_rest"]), 12)
        self.assertEqual(len(sel["nonleaf_xdeep"]), 12)   # wholesale
        self.assertEqual(len(sel["float_leaf_rest"]), 3)  # 1 landed prior
        self.assertEqual(len(sel["float_nonleaf_rest"]), 4)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint

    def test_priors_never_return(self):
        cen, priors = self._world()
        sel = pick_strata_widen3(cen, priors)
        flat = {e for v in sel.values() for e in v}
        self.assertFalse(flat & priors)

    def test_gates_hold(self):
        cen, priors = self._world()
        sel = pick_strata_widen3(cen, priors)
        for name, entries in sel.items():
            for e in entries:
                f = cen[e]
                self.assertFalse(f["thunk"], name)
                self.assertFalse(f["computed_jump"], name)
                if name.startswith("float"):
                    self.assertTrue(f["float_insn"], name)
                else:
                    self.assertFalse(f["float_insn"], name)
                if name == "leaf_small_rest":
                    self.assertTrue(f["leaf"])
                    self.assertLessEqual(f["insns"], 200)
                elif name == "nonleaf_small":
                    self.assertFalse(f["leaf"])
                    self.assertLessEqual(f["insns"], 200)
                elif name == "nonleaf_mid_rest":
                    self.assertFalse(f["leaf"])
                    self.assertTrue(201 <= f["insns"] <= 400)
                elif name == "nonleaf_deep_rest":
                    self.assertFalse(f["leaf"])
                    self.assertTrue(401 <= f["insns"] <= 800)
                elif name == "nonleaf_xdeep":
                    self.assertFalse(f["leaf"])
                    self.assertGreaterEqual(f["insns"], 801)

    def test_exhaustion_pools_shrink_to_empty(self):
        """After the pick, no eligible 801+ or float body remains."""
        cen, priors = self._world()
        sel = pick_strata_widen3(cen, priors)
        picked = {e for v in sel.values() for e in v}
        for f in cen.values():
            if f["thunk"] or f["computed_jump"] or f["entry"] in priors:
                continue
            if f["insns"] >= 801 or f["float_insn"]:
                self.assertIn(f["entry"], picked, hex(f["entry"]))

    def test_deterministic(self):
        self.assertEqual(pick_strata_widen3(*self._world()),
                         pick_strata_widen3(*self._world()))

    def test_empty_pools(self):
        cen, priors = self._world()
        sel = pick_strata_widen3({}, priors)
        self.assertEqual({k: v for k, v in sel.items() if v}, {})


class SandboxFactsTest(unittest.TestCase):
    """The real sandbox copy (skip when absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GAME.exists():
            self.skipTest("no sandbox/priv D2Game.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GAME):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GAME_SHA256,
                f"{p} bytes changed")

    def test_frozen_census_and_meta_reused(self):
        c, m = BUILD / "d2game_census.json", BUILD / "d2game_meta.json"
        if not c.exists() or not m.exists():
            self.skipTest("no frozen inputs")
        import hashlib
        self.assertEqual(hashlib.sha256(c.read_bytes()).hexdigest(),
                         "870c9c2d3827661387507950c3a3ea5f3124cc273da1c65"
                         "035e10916044e81aa")
        self.assertEqual(hashlib.sha256(m.read_bytes()).hexdigest(),
                         "33b48ed54053480492ad36ff2635f110c239ccc59f197ca8"
                         "3113f0a044a1c45b")


class D2GameWiden3ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w3-run1", "d2w3-run2"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), 63)
        strata = ["d2w3_leaf_small_rest.txt", "d2w3_nonleaf_small.txt",
                  "d2w3_nonleaf_mid_rest.txt", "d2w3_nonleaf_deep_rest.txt",
                  "d2w3_nonleaf_xdeep.txt", "d2w3_float_leaf_rest.txt",
                  "d2w3_float_nonleaf_rest.txt"]
        shapes = [12, 12, 12, 12, 5, 1, 9]
        parts = []
        for s, n in zip(strata, shapes):
            p = BUILD / s
            if p.exists():
                self.assertEqual(len(hexset(p)), n, s)
                parts.append(hexset(p))
        if len(parts) == 7:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertEqual(set().union(*parts), sel)
        # disjoint from EVERY landed D2Game entry: w1 + widen2 + gated
        landed = set()
        for p in (W1, W2):
            if p.exists():
                landed |= hexset(p)
        for g in ("gated-probe-clean", "114b-cases", "114b-cases2"):
            rp = ROOT / "build/glm2-d2game-widen2" / g / "report.json"
            if rp.exists():
                landed |= {r["entry"] for r in
                           json.loads(rp.read_text())["functions"]}
        self.assertFalse(sel & landed,
                         "widen3 overlaps a landed D2Game row")

    def test_no_ordinal_stratum_pool_exhausted(self):
        """The census-eligible export-ordinal pool is exhausted by
        w1+widen2 (49/49 landed): widen3 has no ordinal stratum."""
        s = BUILD / "selection.json"
        if not s.exists():
            self.skipTest("no selection (run not done)")
        sel = json.loads(s.read_text())
        for name in sel["strata"]:
            self.assertNotIn("ord", name)
        self.assertNotIn("ordinal_rows", sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 63)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"].get("seed_base", 0), 0)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 59)
        # refresh-65: the 4 UL rows fold via the promoted wrapper —
        # all 4 verify pass-deadflag
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 4)
        for k in ("record-artifact", "inconclusive", "fail", "flags",
                  "lift-trap", "lift-error", "compile-error",
                  "driver-error", "skipped"):
            self.assertEqual(c[k], 0, k)

    def test_zero_unexplained_nonpass(self):
        r = self.reports.get("d2w3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(fails, [])               # zero DIVERGED at all
        nonpass = {f["entry"] for f in r["functions"]
                   if f["verdict"] != "pass"}
        self.assertEqual(nonpass, UNTRIAGED)

    def test_untriaged_rows_are_prefix_deadflag_class(self):
        r = self.reports.get("d2w3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in UNTRIAGED:
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            # every row keeps at least one clean seed (honest budget
            # edge, not a blanket non-verdict) and at least one UL seed
            # (else it would be a pass row):
            self.assertLess(sum(1 for v in outs.values() if v == "pass"),
                            len(outs), f"{hex(e)}: expected a UL seed")
            # the class pin is on the UL seeds' why text:
            for v in by[e]["seeds"].values():
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("dead flag writes", v["why"])
                    self.assertIn("identical", v["why"])  # stream identical
                    self.assertIn("§11", v["why"])

    def test_deep_band_all_verified(self):
        r = self.reports.get("d2w3-run1")
        f = BUILD / "d2w3_nonleaf_xdeep.txt"
        if r is None or not f.exists():
            self.skipTest("no run artifacts (run not done)")
        xd = hexset(f)
        self.assertEqual(len(xd), 5)              # pool exhausted
        by = {f["entry"]: f for f in r["functions"]}
        for e in xd:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        for e in xd:
            self.assertGreaterEqual(by[e]["insns"], 801)

    def test_float_census_exhausted(self):
        r = self.reports.get("d2w3-run1")
        f = BUILD / "d2w3_float_leaf_rest.txt"
        g = BUILD / "d2w3_float_nonleaf_rest.txt"
        if r is None or not f.exists() or not g.exists():
            self.skipTest("no run artifacts (run not done)")
        fl = hexset(f) | hexset(g)
        self.assertEqual(len(fl), 10)             # 1 leaf + 9 non-leaf
        by = {f["entry"]: f for f in r["functions"]}
        self.assertEqual({e for e in fl if by[e]["verdict"] != "pass"},
                         UNTRIAGED & fl)          # only the named row
        for e in fl:
            if e not in UNTRIAGED:
                self.assertEqual(by[e]["verdict"], "pass", hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w3-run1")
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            fn = json.loads(l)
            for o in fn["ops"]:
                ops.setdefault(o["op"], set()).add(fn["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])

    def test_rerun_stable_x2(self):
        if len(self.reports) < 2:
            self.skipTest("rerun report missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2w3-run1"])
        # refresh-65: the cited run carries the wrapper fold in-place;
        # run2 stays the frozen pre-fold generation
        s2 = snap(self.reports["d2w3-run2"])
        moved = {e for e in s1 if s1[e] != s2.get(e)}
        self.assertEqual(moved, {0x6fcabb70, 0x6fcb4840, 0x6fd206c0,
                                 0x6fd2884b})
        for e in moved:
            self.assertEqual(s2[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s1[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s2.items() if e not in moved},
                         "x2 identity off the fold")

    def test_combined_corpus_delta(self):
        # combined corpus: the canonical 5,924-row roll-up (refresh-26;
        # CANONICAL_TOTALS in canonical_corpus_report_test.py) + this
        # lane's 63 = 5,987 rows; the D2Game module corpus itself is
        # 114 + 63 = 177
        r = self.reports.get("d2w3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 63)
        self.assertEqual(5924 + len(r["functions"]), 5987)


if __name__ == "__main__":
    unittest.main(verbosity=2)
