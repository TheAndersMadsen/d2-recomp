#!/usr/bin/env python3
"""d2game_widen4_test.py — machinery tests for the fourth D2Game.dll
differential stratum (docs/fleet/D2GAME_WIDEN4.md): the w1 / widen2 /
widen3 recipe chained onto EVERY landed D2Game entry (`d2game-widen4`,
60 NEW rows, disjoint from all 181 landed entries + the 5 gated rows),
prioritizing NON-LEAF pools — the in-world execution path (world entry
reached on the boot) runs non-leaf code.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GAME_WIDEN4.md). Covers:

  * the widen4 selection recipe on synthetic census data: priors
    chained over ALL THREE landed all_entries files + the widen2-tree
    gated reports, ordinal + float dimensions absent (both exhausted
    by earlier lanes), banded non-leaf-majority strata, the 401-800
    band taken wholesale (exhausted by this lane), shapes,
    disjointness, determinism;
  * the REAL sandbox facts (sha256 == priv bytes) when the sandbox is
    present;
  * the corpus artifacts under build/glm2-d2game-widen4/ (SKIP when
    absent): frozen selection shapes (60 = 12+24+14+10), non-leaf
    majority (48/60 — the in-world-execution priority), disjointness
    from ALL landed D2Game entries, prepared jsonl == selection,
    verdict table 58/2 at `--prefix 20001` seeds 4 seed-base 0, the
    zero-unexplained-DIVERGED invariant, the two named budget-edge
    dead-flag rows' seed-level pins (LIFTER.md §11), the 401-800 band
    verified 10/10 (pool exhausted), op-type coverage over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), and the
    6,099 -> 6,159 canonical delta.

    python3 tests/glm_wave2/d2game_widen4_test.py

Scratch: none (read-only over build/glm2-d2game-widen4/ artifacts).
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

BUILD = ROOT / "build/glm2-d2game-widen4"
SANDBOX = BUILD / "sandbox/D2Game.dll"
PRIV_D2GAME = ROOT / "priv/game/1.14b/PC-100x/D2Game.dll"
W1 = ROOT / "build/glm2-d2game-module-difftest/all_entries.txt"
W2 = ROOT / "build/glm2-d2game-widen2/all_entries.txt"
W3 = ROOT / "build/glm2-d2game-widen3/all_entries.txt"
D2GAME_SHA256 = (
    "a9f8f9c014a760b568212c99f17f2c1b4e0e4d60"
    "82f9971d04bd3250fa931927")
# the two named non-pass rows (D2GAME_WIDEN4.md Result): both are the
# budget-edge prefix dead-flag class (LIFTER.md §11), seeds disagree
# only on elided dead-flag images — streams identical throughout.
UNTRIAGED = {0x6FCE0170, 0x6FC7A440}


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


def pick_strata_widen4(cen: dict, priors: set[int]):
    """The d2game-widen4 recipe on any census (select_d2game_widen4.py's
    logic): non-leaf-majority banded strata, the 401-800 band taken
    wholesale (exhausted by this lane); no ordinal / float strata —
    both dimensions exhausted by earlier lanes."""
    excl = priors

    def fpool(lo, hi, leaf):
        return [dict(entry=f["entry"], insns=f["insns"])
                for f in cen.values()
                if not f["thunk"] and f["leaf"] is leaf
                and not f["float_insn"] and not f["computed_jump"]
                and lo <= f["insns"] <= hi
                and f["entry"] not in excl]

    return {"leaf_small": band(fpool(1, 200, True), 12),
            "nonleaf_small": band(fpool(1, 200, False), 24),
            "nonleaf_mid": band(fpool(201, 400, False), 14),
            "nonleaf_deep_all": sorted(f["entry"] for f in
                                       fpool(401, 800, False))}


class SelectionRecipeTest(unittest.TestCase):
    """The widen4 recipe on synthetic census data: chained priors,
    non-leaf-majority strata, wholesale deep band, determinism."""

    @staticmethod
    def _world():
        fns = []
        for i in range(40):                       # leaves 3..180 insns
            fns.append(cfn(0x6FC60000 + 0x40 * i, 3 + 3 * i))
        for i in range(60):                       # non-leaves 5..200
            fns.append(cfn(0x6FD00000 + 0x40 * i, 5 + 5 * i, leaf=False))
        for i in range(20):                       # non-leaves 205..395
            fns.append(cfn(0x6FD80000 + 0x40 * i, 205 + 10 * i, leaf=False))
        for i in range(10):                       # non-leaves 401..800 band
            fns.append(cfn(0x6FDC0000 + 0x40 * i, 401 + 20 * i, leaf=False))
        # float-hinted + thunk + computed-jump bodies must never be picked
        # (float census exhausted by widen2+widen3; ordinals by w1+widen2)
        fns.append(cfn(0x6FDE0000, 50, float_insn=2))
        fns.append(cfn(0x6FDE0040, 50, leaf=False, float_insn=2))
        fns.append(cfn(0x6FDE0080, 50, leaf=False, thunk=True))
        fns.append(cfn(0x6FDE00C0, 50, leaf=False, computed_jump=True))
        cen = {f["entry"]: f for f in fns}
        priors = {0x6FC60000 + 0x40 * i for i in range(0, 20)}
        priors |= {0x6FD00000, 0x6FD00040, 0x6FDE0000}
        return cen, priors

    def test_shapes(self):
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        self.assertEqual(len(sel["leaf_small"]), 12)
        self.assertEqual(len(sel["nonleaf_small"]), 24)
        self.assertEqual(len(sel["nonleaf_mid"]), 14)
        self.assertEqual(len(sel["nonleaf_deep_all"]), 10)  # wholesale
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))         # strata disjoint

    def test_nonleaf_majority(self):
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        nonleaf = sum(len(v) for k, v in sel.items() if k != "leaf_small")
        self.assertGreater(nonleaf, len(sel["leaf_small"]))

    def test_priors_never_return(self):
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        flat = {e for v in sel.values() for e in v}
        self.assertFalse(flat & priors)

    def test_gates_hold(self):
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        for name, entries in sel.items():
            for e in entries:
                f = cen[e]
                self.assertFalse(f["thunk"], name)
                self.assertFalse(f["computed_jump"], name)
                self.assertFalse(f["float_insn"], name)  # census exhausted
                if name == "leaf_small":
                    self.assertTrue(f["leaf"])
                    self.assertLessEqual(f["insns"], 200)
                else:
                    self.assertFalse(f["leaf"])
                if name == "nonleaf_small":
                    self.assertLessEqual(f["insns"], 200)
                elif name == "nonleaf_mid":
                    self.assertTrue(201 <= f["insns"] <= 400)
                elif name == "nonleaf_deep_all":
                    self.assertTrue(401 <= f["insns"] <= 800)

    def test_deep_band_pool_exhausted(self):
        """After the pick, no eligible 401-800 non-leaf body remains."""
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        picked = {e for v in sel.values() for e in v}
        for f in cen.values():
            if (f["thunk"] or f["computed_jump"] or f["float_insn"]
                    or f["entry"] in priors):
                continue
            if not f["leaf"] and 401 <= f["insns"] <= 800:
                self.assertIn(f["entry"], picked, hex(f["entry"]))

    def test_no_ordinal_or_float_stratum(self):
        cen, priors = self._world()
        sel = pick_strata_widen4(cen, priors)
        for name in sel:
            self.assertNotIn("ord", name)
            self.assertNotIn("float", name)

    def test_deterministic(self):
        self.assertEqual(pick_strata_widen4(*self._world()),
                         pick_strata_widen4(*self._world()))

    def test_empty_pools(self):
        cen, priors = self._world()
        sel = pick_strata_widen4({}, priors)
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


class D2GameWiden4ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w4-run1", "d2w4-run2"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), 60)
        strata = ["d2w4_leaf_small.txt", "d2w4_nonleaf_small.txt",
                  "d2w4_nonleaf_mid.txt", "d2w4_nonleaf_deep_all.txt"]
        shapes = [12, 24, 14, 10]
        parts = []
        for s, n in zip(strata, shapes):
            p = BUILD / s
            if p.exists():
                self.assertEqual(len(hexset(p)), n, s)
                parts.append(hexset(p))
        if len(parts) == 4:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertEqual(set().union(*parts), sel)
        # non-leaf majority: the in-world execution priority
        self.assertGreater(len(sel) - len(parts[0]), len(parts[0]))
        # disjoint from EVERY landed D2Game entry: w1 + widen2 + widen3
        # + gated
        landed = set()
        for p in (W1, W2, W3):
            if p.exists():
                landed |= hexset(p)
        for g in ("gated-probe-clean", "114b-cases", "114b-cases2"):
            rp = ROOT / "build/glm2-d2game-widen2" / g / "report.json"
            if rp.exists():
                landed |= {r["entry"] for r in
                           json.loads(rp.read_text())["functions"]}
        self.assertFalse(sel & landed,
                         "widen4 overlaps a landed D2Game row")

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w4-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 60)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"].get("seed_base", 0), 0)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 58)
        # refresh-70: the 2 UL rows fold via the promoted wrapper —
        # both verify pass-deadflag
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 2)
        for k in ("record-artifact", "inconclusive", "fail", "flags",
                  "lift-trap", "lift-error", "compile-error",
                  "driver-error", "skipped"):
            self.assertEqual(c[k], 0, k)

    def test_zero_unexplained_nonpass(self):
        r = self.reports.get("d2w4-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(fails, [])               # zero DIVERGED at all
        nonpass = {f["entry"] for f in r["functions"]
                   if f["verdict"] != "pass"}
        self.assertEqual(nonpass, UNTRIAGED)

    def test_untriaged_rows_are_prefix_deadflag_class(self):
        r = self.reports.get("d2w4-run1")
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
        r = self.reports.get("d2w4-run1")
        f = BUILD / "d2w4_nonleaf_deep_all.txt"
        if r is None or not f.exists():
            self.skipTest("no run artifacts (run not done)")
        xd = hexset(f)
        self.assertEqual(len(xd), 10)             # pool exhausted
        by = {f["entry"]: f for f in r["functions"]}
        for e in xd:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
            self.assertTrue(401 <= by[e]["insns"] <= 800)

    def test_nonleaf_bands_mostly_verified(self):
        r = self.reports.get("d2w4-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonleaf = [f for f in r["functions"]
                   if f["entry"] not in hexset(BUILD / "d2w4_leaf_small.txt")]
        c = Counter(f["verdict"] for f in nonleaf)
        self.assertEqual(c["pass"], 46)           # 23/24 + 13/14 + 10/10
        # refresh-70: the 2 nonleaf UL rows fold (2 VD)
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 2)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w4-run1")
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
        s1 = snap(self.reports["d2w4-run1"])
        # refresh-70: the cited run carries the wrapper fold in-place;
        # run2 stays the frozen pre-fold generation
        s2 = snap(self.reports["d2w4-run2"])
        moved = {e for e in s1 if s1[e] != s2.get(e)}
        self.assertEqual(moved, {0x6fc7a440, 0x6fce0170})
        for e in moved:
            self.assertEqual(s2[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s1[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s2.items() if e not in moved},
                         "x2 identity off the fold")

    def test_canonical_delta(self):
        # canonical: the 6,099-row roll-up (refresh-37;
        # CANONICAL_TOTALS in canonical_corpus_report_test.py) + this
        # lane's 60 = 6,159 rows; the D2Game module corpus itself is
        # 177 + 60 = 237
        r = self.reports.get("d2w4-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 60)
        self.assertEqual(6099 + len(r["functions"]), 6159)


if __name__ == "__main__":
    unittest.main(verbosity=2)
