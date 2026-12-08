#!/usr/bin/env python3
"""d2common_widen2_test.py — machinery tests for the d2common-widen2 lane
(docs/fleet/D2COMMON_WIDEN2.md): the wide non-leaf ordinal band + the
float-hinted stratum of D2Common.dll (`d2common-w2`, 977 NEW rows —
successor to the fifth-module lane's `d2common-w1`, 280 rows).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2COMMON_WIDEN2.md). Covers:

  * the selection recipe on synthetic census data: the wide band is
    EXHAUSTIVE (every qualifying non-leaf ordinal, no banding), the float
    stratum takes ALL float-hinted bodies, both exclude the frozen w1
    priors, strata are disjoint and deterministic, export aliases
    collapse to unique bodies;
  * the real selection artifacts under build/glm2-d2common-widen2/
    (SKIP when absent): shapes 957 + 20 = 977, disjoint from ALL 280 w1
    entries, prepared jsonl == selection, the pinned alias collapse;
  * the corpus run (SKIP when absent): verdict table 964 / 11 / 2 / 0 at
    `--prefix 20001` x 4 seeds, ZERO DIVERGED rows of any class (the
    zero-unexplained invariant holds trivially), the two RECORD-ARTIFACT
    rows pinned to their UNSAT record sites (FLAG_POLICY.md class), the
    float stratum 19/20 with 10 real-float rows, op-type coverage 52/52
    over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), the doubled-budget probe (zero class exits), and the
    delta pins (1143 -> 2120; canonical 958 + 280 + 977 = 2215).

    python3 tests/glm_wave2/d2common_widen2_test.py
"""
from __future__ import annotations

import json
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BUILD = ROOT / "build/glm2-d2common-widen2"
W1 = ROOT / "build/glm2-d2common-difftest"
SANDBOX = BUILD / "sandbox/D2Common.dll"
D2COMMON_SHA256 = (
    "646f0dc49a50be136437e42acf8a0c8e5c0e5c5c8984d32811312cf3075f6e1b")
ORD_BASE = 10000
ENTRIES = 977                # unique bodies in the corpus
BAND_ROWS = 961              # non-leaf ordinal rows in the wide band
BAND_UNIQUE = 957            # 3 aliased VAs carry 4 surplus rows
FLOAT_N = 20                 # ALL float-hinted census bodies
# run1 verdict table (seeds 0-3, prefix 20001, fp80 wrapper lifter)
VERDICTS = {"pass": 964, "untriaged-liveness": 11, "record-artifact": 2}
RA_ROWS = {0x6FDD4940: (0x6FDD497E, "shr"),   # seeds 1-3
           0x6FD9D8A0: (0x6FD9D8AF, "xor")}   # seed 1
FLOAT_NONPASS = {0x6FDDD2BC: "untriaged-liveness"}
FLOAT_REAL = 10              # float rows whose p-code has float ops
OPS_DISTINCT = 52            # all 52 exercised in VERIFIED rows
W1_ROWS = 280
COMBINED_BEFORE = 1143       # w1's all-track roll-up denominator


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


def export_ords(data: bytes) -> dict[int, int]:
    """ordinal -> absolute VA for every code-bearing export slot
    (the w1 frozen parser, select_d2common.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        s = sec0 + 40 * i
        vs, va, rs, ra = struct.unpack_from("<IIII", data, s + 8)
        secs.append((va, vs, ra, rs))

    def r2o(rva):
        for va, vs, ra, rs in secs:
            if va <= rva < va + max(vs, rs):
                return ra + (rva - va)
        return None

    base = struct.unpack_from("<I", data, opt + 28)[0]
    exp_rva = struct.unpack_from("<I", data, opt + 96)[0]
    o = r2o(exp_rva)
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, _nn, afuncs, _an, _ao) = \
        struct.unpack_from("<IIHHIIIIIII", data, o)
    funcs = struct.unpack_from(f"<{nrva}I", data, r2o(afuncs))
    return {i + ordbase: base + r for i, r in enumerate(funcs) if r}


def pick_widen2(cen: dict, ords: dict[int, int], w1: set[int]):
    """The d2common-w2 recipe (select_widen2.py): exhaustive wide band +
    all float-hinted bodies, both minus the frozen w1 priors."""
    band = sorted({va for va in ords.values()
                   if va in cen and va not in w1
                   and not cen[va]["thunk"]
                   and not cen[va]["computed_jump"]
                   and not cen[va]["float_insn"]
                   and not cen[va]["leaf"]
                   and cen[va]["insns"] <= 400})
    flt = sorted(f["entry"] for f in cen.values()
                 if f.get("float_insn") and not f["thunk"]
                 and f["entry"] not in w1)
    return {"ord_nonleaf": band, "float": flt}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: exhaustion, disjointness,
    determinism, alias collapse."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(30):                       # leaves
            fns.append(cfn(0x6FD60000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaf ordinals
            fns.append(cfn(0x6FD90000 + 0x40 * i, 5 + 5 * i, leaf=False))
        for i in range(5):                        # float-hinted bodies
            fns.append(cfn(0x6FDD0000 + 0x40 * i, 6 + 3 * i,
                           leaf=i % 2 == 0, float_insn=2))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(30):
            ords[ORD_BASE + i] = 0x6FD70000 + 0x40 * i   # census leaves
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6FD90000 + 0x40 * i
        # two aliased ordinals on one non-leaf VA (the w1 1246->1230 class)
        ords[ORD_BASE + 200] = 0x6FD90000
        ords[ORD_BASE + 201] = 0x6FD90000
        return ords

    def test_band_is_exhaustive_not_banded(self):
        cen = self._cen()
        sel = pick_widen2(cen, self._ords(), set())
        pool = {va for va in self._ords().values()
                if va in cen and not cen[va]["leaf"]}
        self.assertEqual(set(sel["ord_nonleaf"]), pool)   # EVERY one picked
        self.assertGreater(len(sel["ord_nonleaf"]), 15)   # no band cap

    def test_float_stratum_takes_all_hinted(self):
        cen = self._cen()
        sel = pick_widen2(cen, self._ords(), set())
        hinted = {f["entry"] for f in cen.values() if f["float_insn"]}
        self.assertEqual(set(sel["float"]), hinted)
        self.assertEqual(len(sel["float"]), 5)            # leaf + non-leaf

    def test_w1_exclusion_and_disjointness(self):
        cen = self._cen()
        w1 = {0x6FD90000, 0x6FDD00000 >> 4}               # band + float prior
        sel = pick_widen2(cen, self._ords(), w1)
        self.assertNotIn(0x6FD90000, sel["ord_nonleaf"])
        self.assertNotIn(0x6FDD0000, sel["float"])
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_widen2(cen, self._ords(), set()),
                         pick_widen2(cen, self._ords(), set()))

    def test_alias_collapse_to_unique_bodies(self):
        cen = self._cen()
        sel = pick_widen2(cen, self._ords(), set())
        self.assertIn(0x6FD90000, sel["ord_nonleaf"])     # picked ONCE
        self.assertEqual(sel["ord_nonleaf"].count(0x6FD90000), 1)


class SelectionArtifactsTest(unittest.TestCase):
    """The real frozen selection (SKIP-not-fail when absent)."""

    def test_sandbox_sha256(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Common.dll")
        import hashlib
        self.assertEqual(hashlib.sha256(SANDBOX.read_bytes()).hexdigest(),
                         D2COMMON_SHA256)

    def test_selection_shapes_and_w1_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        band = hexset(BUILD / "d2w2_ord_nonleaf.txt")
        flt = hexset(BUILD / "d2w2_float.txt")
        self.assertEqual(len(band), BAND_UNIQUE)
        self.assertEqual(len(flt), FLOAT_N)
        self.assertFalse(band & flt)
        self.assertEqual(band | flt, sel)
        # disjoint from ALL w1 entries
        if (W1 / "all_entries.txt").exists():
            w1 = hexset(W1 / "all_entries.txt")
            self.assertEqual(len(w1), W1_ROWS)
            self.assertFalse(sel & w1)
        # the pinned alias collapse (961 ordinal rows -> 957 bodies)
        sj = BUILD / "selection.json"
        if sj.exists():
            pools = json.loads(sj.read_text())["pools"]
            self.assertEqual(pools["ord_nonleaf_rows"], BAND_ROWS)
            self.assertEqual(pools["ord_nonleaf_pool"], BAND_UNIQUE)
            self.assertEqual(pools["float_pool"], FLOAT_N)
            self.assertEqual(pools["float_ordinals"], [])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2common-w2" / "d2common-w2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_module_ordinal_coverage(self):
        """The exact module accounting: with w1 + w2, every census-backed
        export ordinal VA is covered except the 6 >400-insn ones."""
        if not SANDBOX.exists() or not (W1 / "all_entries.txt").exists() \
                or not (BUILD / "all_entries.txt").exists():
            self.skipTest("selection artifacts missing")
        cen = {f["entry"]: f for f in json.loads(
            (BUILD / "d2common_census.json").read_text())["functions"]}
        vas = set(export_ords(SANDBOX.read_bytes()).values())
        missing = {va for va in vas if va not in cen}
        backed = vas - missing
        w1 = {int(x, 16) for x
              in (W1 / "all_entries.txt").read_text().split()}
        w2 = hexset(BUILD / "all_entries.txt")
        covered = {va for va in w1 if va in vas} | \
                  {va for va in w2 if va in vas}
        self.assertEqual(len(vas), 1230)
        self.assertEqual(len(missing), 16)
        self.assertEqual(len(backed), 1214)
        self.assertEqual(len(covered), 1208)
        left = backed - covered
        self.assertEqual(len(left), 6)
        self.assertTrue(all(cen[va]["insns"] > 400 for va in left))


class D2CommonW2RunTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w2-run1", "d2w2-run2", "d2w2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_verdict_table(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        for k, n in VERDICTS.items():
            self.assertEqual(c[k], n, k)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)
        self.assertEqual(c["pass-deadflag"], 0)   # default policy, no upgrades

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # no DIVERGED-classified row of ANY kind exists in this corpus
        for f in r["functions"]:
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness",
                                         "record-artifact"))

    def test_record_artifact_rows_pinned(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for entry, (site, op) in RA_ROWS.items():
            row = by[entry]
            self.assertEqual(row["verdict"], "record-artifact")
            ras = [(k, v["why"]) for k, v in row["seeds"].items()
                   if v["outcome"] == "record-artifact"]
            self.assertTrue(ras, entry)
            for _k, why in ras:
                # FLAG_POLICY.md class: the lifted flag record after its
                # own instruction is UNSAT for its own operand images
                self.assertIn(f"{site:#x}", why)
                self.assertIn(f"({op})", why)
                self.assertIn("UNSAT", why)

    def test_float_stratum(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2common-w2" / "d2common-w2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        flt = hexset(BUILD / "d2w2_float.txt")
        by = {f["entry"]: f for f in r["functions"]}
        c = Counter(by[e]["verdict"] for e in flt)
        self.assertEqual(c["pass"], FLOAT_N - len(FLOAT_NONPASS))
        for entry, verdict in FLOAT_NONPASS.items():
            self.assertIn(entry, flt)
            self.assertEqual(by[entry]["verdict"], verdict)
        # the hint is a heuristic: count rows with REAL float p-code
        real = set()
        for l in j.read_text().splitlines():
            f = json.loads(l)
            if any(o["op"].startswith("FLOAT") or o["op"] in
                   ("TRUNC", "ROUND", "INT2FLOAT", "UINT2FLOAT",
                    "FLOAT2FLOAT") for o in f["ops"]):
                if f["entry"] in flt:
                    real.add(f["entry"])
        self.assertEqual(len(real), FLOAT_REAL)
        self.assertEqual({by[e]["verdict"] for e in real}, {"pass"})

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2common-w2" / "d2common-w2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        self.assertEqual(len(ops), OPS_DISTINCT)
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
        p = BUILD / "probe-seeds8" / "report.json"
        r1 = self.reports.get("d2w2-run1")
        if not p.exists() or r1 is None:
            self.skipTest("no probe report (run not done)")
        run1 = {f["entry"]: f for f in r1["functions"]}
        prob = json.loads(p.read_text())
        bad = []
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            if any(o in ("fail", "flags", "lift-trap", "lift-error",
                         "compile-error", "driver-error")
                   for o in outs.values()):
                bad.append(f["entry"])
            for k, o in ((str(i), outs[str(i)]) for i in range(4)):
                o1 = run1[f["entry"]]["seeds"][k]["outcome"]
                if o != o1 and {o, o1} - {"pass", "record-artifact",
                                          "untriaged-liveness"}:
                    bad.append((f["entry"], k, o))
        self.assertEqual(bad, [])

    def test_delta_vs_combined_corpus(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        # the w1 lane's combined denominator + this lane
        self.assertEqual(COMBINED_BEFORE + ENTRIES, 2120)
        # canonical denominator (bench #39) landed mid-flight WITHOUT any
        # d2common family (it predates d2common-w1); with both D2Common
        # strata the unique universe is 958 + 280 + 977. The canonical
        # long since folded BOTH D2Common strata — this lane's
        # landing-era proposal (2215) is pinned in the canonical DRIFT
        # dict; the artifact's family list now includes d2common-w1/w2.
        c = ROOT / "build/glm2-canonical-corpus-report/canonical_report.json"
        if c.exists():
            can = json.loads(c.read_text())
            fams = [f["family"] for f in can["families"]]
            self.assertIn("d2common-w1", fams)
            self.assertIn("d2common-w2", fams)
            self.assertEqual(can["drift"]["w2_proposal_2215"],
                             958 + W1_ROWS + ENTRIES)


if __name__ == "__main__":
    unittest.main(verbosity=2)
