#!/usr/bin/env python3
"""d2game_widen2_test.py — machinery tests for the second D2Game.dll
differential stratum (docs/fleet/D2GAME_WIDEN2.md): the d2game-w1 recipe
extended past the first corpus stratum (`d2game-widen2`, 57 NEW rows,
disjoint from the landed 57).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GAME_WIDEN2.md). Covers:

  * the widen2 selection recipe on synthetic census data: prior
    exclusion (chained --exclude semantics), the remaining-ordinal
    stratum taken wholesale, the 201-400 / 401-800 non-leaf bands, the
    leaves-above-200 stratum, the float-hinted band (the gameexe-widen2
    --float-count pattern), shapes, disjointness, determinism;
  * the REAL sandbox facts (sha256 == priv bytes; the recorded
    selection's ord_rest pool is exactly the eligible code-bearing
    ordinals the w1 corpus did not take) when the sandbox is present;
  * the corpus artifacts under build/glm2-d2game-widen2/ (SKIP when
    absent): frozen selection shapes (57 = 24+12+3+12+3+3), disjointness
    from ALL 57 landed d2game-w1 entries, prepared jsonl == selection,
    verdict table 52/2/2/1 at `--prefix 20001` seeds 4, the
    zero-unexplained-DIVERGED invariant (no DIVERGED/FAIL/flags row at
    all), the five named non-pass rows' seed-level pins (two
    FLAG_POLICY record-artifact rows with exact producer sites; two
    budget-edge dead-flag rows; one HL-003 inconclusive row), the
    6/6 float stratum, op-type coverage over VERIFIED rows, rerun
    stability x2 (verdicts AND per-seed outcomes), and the 8-seed /
    40001-prefix probe verdict stability.

    python3 tests/glm_wave2/d2game_widen2_test.py

Scratch: none (read-only over build/glm2-d2game-widen2/ artifacts).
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

BUILD = ROOT / "build/glm2-d2game-widen2"
SANDBOX = BUILD / "sandbox/D2Game.dll"
PRIV_D2GAME = ROOT / "priv/game/1.14b/PC-100x/D2Game.dll"
W1 = ROOT / "build/glm2-d2game-module-difftest"
D2GAME_SHA256 = (
    "a9f8f9c014a760b568212c99f17f2c1b4e0e4d60"
    "82f9971d04bd3250fa931927")
# the five named non-pass rows (D2GAME_WIDEN2.md Result):
RECORD_ARTIFACT = {0x6FC695E0, 0x6FC696D0}          # FLAG_POLICY class
UNTRIAGED = {0x6FC69EF0, 0x6FD252F0}                # budget-edge dead flags
INCONCLUSIVE = {0x6FC680B0}                         # HL-003, budget-edge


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


def export_ords(data: bytes) -> dict[int, int]:
    """ordinal -> absolute VA for every code-bearing export slot
    (mirrors build/glm2-d2game-widen2/select_d2game_widen2.py)."""
    import struct
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", d := data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        s = sec0 + 40 * i
        vs, va, rs, ra = struct.unpack_from("<IIII", d, s + 8)
        secs.append((va, vs, ra, rs))

    def r2o(rva):
        for va, vs, ra, rs in secs:
            if va <= rva < va + max(vs, rs):
                return ra + (rva - va)
        return None

    base = struct.unpack_from("<I", d, opt + 28)[0]
    exp_rva = struct.unpack_from("<I", d, opt + 96)[0]
    o = r2o(exp_rva)
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, _nn, afuncs, _an, _ao) = \
        struct.unpack_from("<IIHHIIIIIII", d, o)
    funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
    return {i + ordbase: base + r for i, r in enumerate(funcs) if r}


def pick_strata_widen2(cen: dict, ords: dict[int, int],
                       priors: set[int]):
    """The d2game-widen2 recipe on any census: ord_rest (ALL remaining
    eligible code-bearing ordinals) + banded function strata, chained
    excludes, deterministic (select_d2game_widen2.py's logic)."""
    rest = [dict(entry=va, ord=o, insns=cen[va]["insns"],
                 leaf=cen[va]["leaf"])
            for o, va in sorted(ords.items())
            if va not in priors and va in cen
            and not cen[va]["thunk"] and not cen[va]["computed_jump"]
            and cen[va]["insns"] <= 400]
    ord_rest = sorted(f["entry"] for f in rest)
    excl = priors | set(ord_rest)

    def fpool(lo, hi, leaf, want_float):
        return [dict(entry=f["entry"], insns=f["insns"])
                for f in cen.values()
                if not f["thunk"] and f["leaf"] is leaf
                and (f["float_insn"] if want_float else not f["float_insn"])
                and not f["computed_jump"]
                and lo <= f["insns"] <= hi
                and f["entry"] not in excl]

    nonleaf_mid = band(fpool(201, 400, False, False), 12)
    leaf_mid = sorted(f["entry"] for f in fpool(201, 400, True, False))
    nonleaf_deep = band(fpool(401, 800, False, False), 12)
    fl_leaf = band(fpool(1, 400, True, True), 3)
    fl_nonleaf = band(fpool(1, 400, False, True), 3)
    return {"ord_rest": ord_rest, "nonleaf_mid": nonleaf_mid,
            "leaf_mid": leaf_mid, "nonleaf_deep": nonleaf_deep,
            "float_leaf": fl_leaf, "float_nonleaf": fl_nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data: prior exclusion,
    strata shapes, disjointness, determinism."""

    @staticmethod
    def _world():
        fns = []
        for i in range(120):                      # leaves 3..360 insns
            fns.append(cfn(0x6FC60000 + 0x40 * i, 3 + 3 * i))
        for i in range(80):                       # non-leaves 5..400
            fns.append(cfn(0x6FD00000 + 0x40 * i, 5 + 5 * i, leaf=False))
        for i in range(30):                       # non-leaves 401..700
            fns.append(cfn(0x6FD80000 + 0x40 * i, 401 + 10 * i, leaf=False))
        # float-hinted bodies in both leaf camps
        for i in range(6):
            fns.append(cfn(0x6FDC0000 + 0x40 * i, 20 + 30 * i,
                           float_insn=2))
            fns.append(cfn(0x6FDD0000 + 0x40 * i, 20 + 30 * i, leaf=False,
                           float_insn=2))
        # thunks and a computed-jump body must never be picked
        fns.append(cfn(0x6FDE0000, 50, leaf=False, thunk=True))
        fns.append(cfn(0x6FDE0040, 50, leaf=False, computed_jump=True))
        cen = {f["entry"]: f for f in fns}
        ords = {10001 + i: 0x6FC60000 + 0x40 * i for i in range(20)}
        # w1 priors over part of the ordinal block + some census bodies
        priors = {0x6FC60000 + 0x40 * i for i in range(0, 40, 2)}
        priors |= {0x6FD00000, 0x6FD00040}
        return cen, ords, priors

    def test_shapes(self):
        cen, ords, priors = self._world()
        sel = pick_strata_widen2(cen, ords, priors)
        self.assertEqual(len(sel["ord_rest"]), 10)   # 20 ords, 10 in priors
        self.assertEqual(len(sel["nonleaf_mid"]), 12)
        self.assertEqual(len(sel["nonleaf_deep"]), 12)
        self.assertEqual(len(sel["float_leaf"]), 3)
        self.assertEqual(len(sel["float_nonleaf"]), 3)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))  # strata disjoint

    def test_priors_never_return(self):
        cen, ords, priors = self._world()
        sel = pick_strata_widen2(cen, ords, priors)
        flat = {e for v in sel.values() for e in v}
        self.assertFalse(flat & priors)

    def test_gates_hold(self):
        cen, ords, priors = self._world()
        sel = pick_strata_widen2(cen, ords, priors)
        for name, entries in sel.items():
            for e in entries:
                f = cen[e]
                self.assertFalse(f["thunk"], name)
                self.assertFalse(f["computed_jump"], name)
                if name.startswith("float"):
                    self.assertTrue(f["float_insn"], name)
                else:
                    self.assertFalse(f["float_insn"], name)
                if name == "ord_rest":
                    self.assertLessEqual(f["insns"], 400)
                    self.assertIn(e, set(ords.values()))
                elif name == "nonleaf_mid":
                    self.assertTrue(201 <= f["insns"] <= 400)
                    self.assertFalse(f["leaf"])
                elif name == "leaf_mid":
                    self.assertTrue(201 <= f["insns"] <= 400)
                    self.assertTrue(f["leaf"])
                elif name == "nonleaf_deep":
                    self.assertTrue(401 <= f["insns"] <= 800)
                    self.assertFalse(f["leaf"])
                else:
                    self.assertLessEqual(f["insns"], 400)

    def test_deterministic(self):
        self.assertEqual(pick_strata_widen2(*self._world()),
                         pick_strata_widen2(*self._world()))

    def test_empty_pool_bands_returns_empty(self):
        cen, ords, priors = self._world()
        sel = pick_strata_widen2(cen, {}, priors)   # no ordinals at all
        self.assertEqual(sel["ord_rest"], [])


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

    def test_ord_rest_is_the_w1_disjoint_eligible_set(self):
        if not SANDBOX.exists() or not (W1 / "all_entries.txt").exists():
            self.skipTest("sandbox or w1 priors absent")
        sel = json.loads((BUILD / "selection.json").read_text())
        cen = {f["entry"]: f for f in
               json.loads((BUILD / "d2game_census.json").read_text())[
                   "functions"]}
        priors = hexset(W1 / "all_entries.txt")
        ords = export_ords(SANDBOX.read_bytes())
        want = sorted(
            va for va in ords.values()
            if va not in priors and va in cen
            and not cen[va]["thunk"] and not cen[va]["computed_jump"]
            and cen[va]["insns"] <= 400)
        self.assertEqual(sel["strata"]["ord_rest"], want)


class D2GameWiden2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w2-run1", "d2w2-run2", "d2w2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_w1_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), 57)
        strata = ["d2w2_ord_rest.txt", "d2w2_nonleaf_mid.txt",
                  "d2w2_leaf_mid.txt", "d2w2_nonleaf_deep.txt",
                  "d2w2_float_leaf.txt", "d2w2_float_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 6:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertEqual(set().union(*parts), sel)
        if (W1 / "all_entries.txt").exists():
            self.assertFalse(sel & hexset(W1 / "all_entries.txt"),
                             "widen2 overlaps the landed d2game-w1 rows")

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 57)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 52)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["inconclusive"], 1)
        self.assertEqual(c["fail"], 0)
        self.assertEqual(c["flags"] + c["lift-trap"] +
                         c["lift-error"] + c["compile-error"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(fails, [])               # zero DIVERGED at all
        nonpass = {f["entry"] for f in r["functions"]
                   if f["verdict"] != "pass"}
        self.assertEqual(nonpass,
                         RECORD_ARTIFACT | UNTRIAGED | INCONCLUSIVE)

    def test_record_artifact_rows_flag_policy_pins(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # 0x6fc696d0: UNSAT xor record after 0x6fc696e2, UNSAT shr after
        # 0x6fc696ea — stream identical both sides (FLAG_POLICY.md class)
        a = by[0x6FC696D0]
        arts = [v["why"] for v in a["seeds"].values()
                if v["outcome"] == "record-artifact"]
        self.assertGreaterEqual(len(arts), 2)
        self.assertTrue(any("0x6fc696e2" in w for w in arts))
        self.assertTrue(any("0x6fc696ea" in w for w in arts))
        # 0x6fc695e0: UNSAT shr record after 0x6fc695fb (+ xor 0x6fc695f3)
        b = by[0x6FC695E0]
        arts_b = [v["why"] for v in b["seeds"].values()
                  if v["outcome"] == "record-artifact"]
        self.assertTrue(any("0x6fc695fb" in w for w in arts_b))
        for w in arts + arts_b:                   # every artifact names it
            self.assertIn("stale dead-write image", w)
            self.assertIn("FLAG_POLICY", w)

    def test_budget_edge_rows_honestly_named(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in UNTRIAGED:                       # prefix dead-flag class
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertIn("untriaged-liveness", outs.values())
            for v in by[e]["seeds"].values():
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("dead flag writes", v["why"])
        e = next(iter(INCONCLUSIVE))              # HL-003 budget edge
        outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
        self.assertEqual(set(outs.values()), {"inconclusive"})
        self.assertIn("no complete shared log reference",
                      by[e]["seeds"]["0"]["why"])

    def test_float_stratum_all_verified(self):
        r = self.reports.get("d2w2-run1")
        f = BUILD / "d2w2_float_leaf.txt"
        g = BUILD / "d2w2_float_nonleaf.txt"
        if r is None or not f.exists() or not g.exists():
            self.skipTest("no run artifacts (run not done)")
        fl = hexset(f) | hexset(g)
        self.assertEqual(len(fl), 6)
        by = {f["entry"]: f for f in r["functions"]}
        for e in fl:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w2-run1")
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
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2w2-run1"])
        self.assertEqual(s1, snap(self.reports["d2w2-run2"]))
        self.assertEqual(s1, snap(self.reports["d2w2-run3"]))

    def test_probe_budget_stability(self):
        p = BUILD / "d2w2-probe-seeds8" / "report.json"
        r = self.reports.get("d2w2-run1")
        if not p.exists() or r is None:
            self.skipTest("no probe report (run not done)")
        probe = json.loads(p.read_text())
        self.assertEqual(probe["meta"]["seeds"], 8)
        self.assertEqual(probe["meta"]["prefix"], 40001)
        want = {f["entry"]: f["verdict"] for f in r["functions"]
                if f["verdict"] != "pass"}
        self.assertEqual(len(probe["functions"]), len(want))
        for f in probe["functions"]:
            self.assertEqual(f["verdict"], want[f["entry"]],
                             "probe flipped a verdict")

    def test_combined_corpus_delta(self):
        # combined corpus: the frozen 727-row roll-up (D2GAME_MODULE_
        # DIFFTEST.md) + this lane's 57 = 784 rows; the D2Game module
        # corpus itself is 57 + 57 = 114 (107 V / 4 UL / 2 RA / 1 INC)
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 57)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual((c["pass"], c["record-artifact"],
                          c["untriaged-liveness"], c["inconclusive"]),
                         (52, 2, 2, 1))
        combined = 727 + len(r["functions"])
        self.assertEqual(combined, 784)


if __name__ == "__main__":
    unittest.main(verbosity=2)
