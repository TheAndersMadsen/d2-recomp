#!/usr/bin/env python3
"""d2game_difftest_test.py — machinery tests for the third-module difftest
lane (docs/fleet/D2GAME_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Game.dll (`d2game-w1`, 57 NEW rows — the gameplay
module, first D2Game selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GAME_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, chained excludes, strata shapes, determinism (the storm-widen1
    recipe minus the prior-exclusion step — D2Game has no priors);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: ordinal base 10001, 53 code-bearing slots, zero named
    exports) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Game.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Game target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2game-module-difftest/ (SKIP
    when absent): selection shapes, prepared jsonl == selection, verdict
    table 55/2/0/0 with `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (no DIVERGED row at all) and
    the two named UNTRIAGED-LIVENESS rows' seed-level pins.

    python3 tests/glm_wave2/d2game_difftest_test.py

Scratch: build/glm2-d2game-module-difftest/test/run-*/ (removed unless
D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

BUILD = ROOT / "build/glm2-d2game-module-difftest"
SANDBOX = BUILD / "sandbox/D2Game.dll"
PRIV_D2GAME = ROOT / "priv/game/1.14b/PC-100x/D2Game.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2GAME_SHA256 = (
    "a9f8f9c014a760b568212c99f17f2c1b4e0e4d60"
    "82f9971d04bd3250fa931927")
ORD_BASE = 10001
CODE_ORDS = 53
# the two named UNTRIAGED-LIVENESS rows (D2GAME_MODULE_DIFFTEST.md):
# FUN_6fcbaaa0 (ordinal stratum, folds a policy-proven UNSAT record at
# seed 1) and FUN_6fce5940 (census medium stratum).
UNTRIAGED = [0x6FCBAAA0, 0x6FCE5940]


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
    (mirrors build/glm2-d2game-module-difftest/select_d2game.py)."""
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


def pick_strata(cen: dict, ords: dict[int, int],
                ord_leaf_all: bool = True, ord_call_n: int = 15):
    """The d2game-w1 recipe: leaf ordinals wholesale, banded non-leaf
    ordinals, then small/medium/nonleaf census strata — chained excludes,
    deterministic (select_d2game.py's logic on any census; no priors —
    D2Game is the corpus's third module, first selection)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]], ord_call_n)
    used = set(ord_leaf) | set(ord_call)

    def cpool(bound, want_leaf):
        return [f for f in cen.values()
                if not f["thunk"] and f["leaf"] is want_leaf
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= bound and f["entry"] not in used]

    small = band(cpool(48, True), 12)
    used |= set(small)
    medium = band([f for f in cpool(200, True)
                   if f["entry"] not in set(small)], 12)
    used |= set(medium)
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in used], 8)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism, exclude chaining."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FC60000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FD00000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # a synthetic export map over a DEDICATED block: 15 leaf entries
        # (all wholesale, like the real ord_leaf stratum) + 40 non-leaf
        ords = {}
        for i in range(15):
            ords[10001 + i] = 0x6FC90000 + 0x40 * i
        for i in range(40):
            ords[10101 + i] = 0x6FCB0000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < 10100:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 15)
        self.assertEqual(len(sel["ord_call"]), 15)
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 8)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        for e in flat:                                    # bounds hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])
            self.assertLessEqual(f["insns"], 400)
            if e in set(sel["small"]):
                self.assertLessEqual(f["insns"], 48)
                self.assertTrue(f["leaf"])
            if e in set(sel["nonleaf"]):
                self.assertFalse(f["leaf"])
                self.assertFalse(f["computed_jump"])

    def test_all_ordinals_are_export_entries(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        for e in set(sel["ord_leaf"]) | set(sel["ord_call"]):
            self.assertIn(e, set(self._ords().values()))

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Game.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GAME.exists():
            self.skipTest("no sandbox/priv D2Game.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GAME):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GAME_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Game.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), CODE_ORDS)    # code-bearing slots
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10001
        self.assertEqual(max(ords), 10056)
        # zero named exports: NumberOfNames field is 0
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", d, sec0 + 8)
        o = ra + (struct.unpack_from("<I", d, opt + 96)[0] - va)
        nnames = struct.unpack_from("<I", d, o + 24)[0]
        self.assertEqual(nnames, 0)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Game.dll of its own."""

    def test_manifest_lists_no_d2game(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Game.dll", m.read_text())

    def test_patch_lst_has_zero_d2game_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2game_targets"], [], tag)
            self.assertEqual(row["bad"], 0, tag)
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)

    def test_patch_lst_live_rescan_matches(self):
        if not all(e.exists() for e in PATCH_EXES):
            self.skipTest("1.14d pack not present")
        sys.path.insert(0, str(ROOT / "tools"))
        import intake
        for exe in PATCH_EXES:
            lines, bad = intake.parse_patch_lst(
                intake.open_archive(str(exe)).read("patch.lst"), exe.name)
            self.assertEqual([str(l) for l in lines
                              if "d2game" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2GameW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w1-run1", "d2w1-run2", "d2w1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), 57)
        strata = ["d2w1_ord_leaf.txt", "d2w1_ord_call.txt",
                  "d2w1_small.txt", "d2w1_medium.txt",
                  "d2w1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 57)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 55)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"], 0)
        self.assertEqual(c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2w1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # zero DIVERGED rows at all in this corpus
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(fails, [])
        # the two non-pass rows are exactly the named UNTRIAGED pair
        untri = sorted(f["entry"] for f in r["functions"]
                       if f["verdict"] == "untriaged-liveness")
        self.assertEqual(untri, sorted(UNTRIAGED))

    def test_untriaged_rows_seed_pins(self):
        r = self.reports.get("d2w1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # 0x6fcbaaa0: seed 1 is the FLAG_POLICY-proven UNSAT record at
        # the `test` producer 0x6fcbaaa6; stream identical both sides
        r1 = by[0x6FCBAAA0]
        outs = {k: v["outcome"] for k, v in r1["seeds"].items()}
        self.assertEqual(outs.get("1"), "record-artifact")
        self.assertIn("0x6fcbaaa6", r1["seeds"]["1"]["why"])
        self.assertIn("stale dead-write image", r1["seeds"]["1"]["why"])
        # 0x6fce5940: pure dead-flag prefix class, no record artifacts
        r2 = by[0x6FCE5940]
        outs2 = {k: v["outcome"] for k, v in r2["seeds"].items()}
        self.assertNotIn("record-artifact", outs2.values())
        self.assertEqual(sum(1 for v in outs2.values() if v == "pass"), 3)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w1-run1")
        j = BUILD / "d2game" / "d2game_pcode.jsonl"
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

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2w1-run1"])
        self.assertEqual(s1, snap(self.reports["d2w1-run2"]))
        self.assertEqual(s1, snap(self.reports["d2w1-run3"]))

    def test_d2game_corpus_delta(self):
        # combined corpus: the frozen 670-row roll-up (STORM_MODULE_
        # DIFFTEST.md) + this lane's 57 = 727 rows; D2Game module
        # corpus itself is 57 (55 V / 2 UL)
        r = self.reports.get("d2w1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 57)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual((c["pass"], c["untriaged-liveness"]), (55, 2))
        combined = 670 + len(r["functions"])
        self.assertEqual(combined, 727)


if __name__ == "__main__":
    unittest.main(verbosity=2)
