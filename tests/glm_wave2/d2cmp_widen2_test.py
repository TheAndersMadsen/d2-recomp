#!/usr/bin/env python3
"""d2cmp_widen2_test.py — machinery tests for the d2cmp-widen2 lane
(docs/fleet/D2CMP_WIDEN2.md): the second D2CMP stratum (`d2cmp-w2`,
343 NEW rows) — the entire remaining non-leaf ordinal band + ALL
float-hinted census bodies under exact fp80 + the remaining non-leaf
census bodies, disjoint from all 67 w1 entries.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2CMP_WIDEN2.md). Covers:

  * the widen2 selection recipe on synthetic census data: EXHAUSTED
    pools (no banding) — ord_nonleaf (w1-filtered, <= 400 insns),
    float (ALL float-hinted, no insn bound), census_nonleaf (<= 200,
    minus everything above, minus unresolved-BRANCHIND bodies),
    disjointness from w1, determinism;
  * the REAL frozen facts (SKIP when the sandbox is absent): sandbox
    reflink sha256 == priv, census shape 523/28/116 with exactly 18
    float-hinted bodies, the float ordinal 10000 -> 0x6fe19640, pool
    sizes 63/18/262, the unresolved-BRANCHIND exclusion, zero w1
    overlap, prepared jsonl == 343 + the excluded body;
  * the corpus artifacts under build/glm2-d2cmp-widen2/ (SKIP when
    absent): verdict table 317/21/5 at `--prefix 20001`, zero
    record-artifact/flags/lift-trap rows, all 26 non-pass rows named
    with per-seed outcome pins, RA producer pins, op coverage 50/52
    over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), the doubled-budget probe (26 rows x 8 seeds x prefix
    40001: no forbidden classes, row-movement pins incl. the 12f90
    RA upgrade and the IE rows' stable fails, budget-edge
    inconclusive seeds) and the 4125 -> 4468 canonical delta.

    python3 tests/glm_wave2/d2cmp_widen2_test.py

Scratch: none (read-only over build/glm2-d2cmp-widen2/).
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-d2cmp-widen2"
SANDBOX = BUILD / "sandbox/D2CMP.dll"
PRIV = ROOT / "priv/game/1.14b/PC-100x/D2CMP.dll"
CEN_W1 = BUILD / "d2cmp_census_w1.json"
W1 = BUILD / "w1_all_entries.txt"
SEL = BUILD / "selection.json"
ALL = BUILD / "all_entries.txt"
PREPARED = BUILD / "d2cmp-w2/d2cmp-w2_pcode.jsonl"

D2CMP_SHA256 = (
    "08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765")
ENTRIES = 343
STRATA = {"ord_nonleaf": 63, "float": 18, "census_nonleaf": 262}
FLOAT_ORDINAL = (10000, 0x6FE19640)
UNRESOLVED_BI = 0x6FE26EF2
CENSUS = {"functions": 523, "thunks": 28, "non_thunk_leaves": 116}
FLOAT_BODIES = 18
VERDICTS = {"pass": 317, "untriaged-liveness": 21, "fail": 5}
FORBIDDEN = {"flags", "lift-trap", "lift-error", "compile-error",
             "driver-error"}
# the five classified DIVERGED rows: per-seed outcomes frozen from
# run1 (seeds 0-3, prefix 20001). Classifications in D2CMP_WIDEN2.md:
# 0x6fe1a290/0x6fe1afd0 = fnstsw IE-bit fidelity; 0x6fe20070 = oracle
# tail-CALLIND stop; 0x6fe210fb/0x6fe2365d = stale flags,
# FLAG_POLICY-uncovered producers.
FAIL_ROWS = {
    0x6FE1A290: {"0": "pass", "1": "fail", "2": "fail", "3": "pass"},
    0x6FE1AFD0: {"0": "pass", "1": "untriaged-liveness", "2": "fail",
                 "3": "pass"},
    0x6FE20070: {"0": "pass", "1": "fail", "2": "pass", "3": "pass"},
    0x6FE210FB: {"0": "fail", "1": "pass", "2": "pass", "3": "pass"},
    0x6FE2365D: {"0": "pass", "1": "fail", "2": "pass", "3": "pass"},
}
# the 21 UNTRIAGED-LIVENESS rows, per-seed outcomes frozen from run1
# (the §11 budget-edge dead-flag class; 0x6fe13d60 s1 and 0x6fe18630
# s1 are the run's 2 record-artifact seeds, RANK-folded into UL).
UL_ROWS = {
    0x6FE11030: ["UL", "UL", "pass", "UL"],
    0x6FE11950: ["UL", "pass", "pass", "UL"],
    0x6FE11E30: ["UL", "UL", "UL", "UL"],
    0x6FE121C0: ["pass", "UL", "pass", "pass"],
    0x6FE12C00: ["UL", "pass", "pass", "UL"],
    0x6FE12CB0: ["pass", "UL", "pass", "pass"],
    0x6FE12F90: ["UL", "UL", "pass", "pass"],
    0x6FE131D0: ["UL", "pass", "UL", "pass"],
    0x6FE134C0: ["pass", "pass", "pass", "UL"],
    0x6FE13540: ["pass", "pass", "pass", "UL"],
    0x6FE138F0: ["pass", "UL", "UL", "pass"],
    0x6FE13D60: ["pass", "RA", "UL", "pass"],
    0x6FE18630: ["pass", "RA", "UL", "pass"],
    0x6FE19070: ["UL", "UL", "pass", "pass"],
    0x6FE19130: ["pass", "UL", "pass", "pass"],
    0x6FE19170: ["pass", "pass", "UL", "pass"],
    0x6FE1EF00: ["pass", "UL", "pass", "pass"],
    0x6FE20000: ["pass", "pass", "pass", "UL"],
    0x6FE2362C: ["pass", "pass", "UL", "pass"],
    0x6FE27CAF: ["UL", "pass", "pass", "pass"],
    0x6FE28A1A: ["pass", "UL", "pass", "pass"],
}
# RA producer pins (run1 artifact-log): (entry, producer, mnemonic)
RA_PRODUCERS = [(0x6FE13D60, 0x6FE13D81, "test"),
                (0x6FE18630, 0x6FE18630, "sub")]
UNCOVERED_OPS = {"BRANCHIND", "FLOAT_SQRT"}
# canonical refresh-5 (CANONICAL_CORPUS_REPORT.md, 44 families) = the
# combined denominator BEFORE this lane (which it did NOT fold).
CANONICAL = {"rows": 4125, "VERIFIED": 3915, "VD": 48, "UNTRI": 107,
             "RA": 38, "DIV": 11, "INC": 2, "UOPS": 4}


def outcome(tag: str) -> str:
    return {"UL": "untriaged-liveness", "RA": "record-artifact",
            "pass": "pass", "fail": "fail"}[tag]


def seeds_of(tags: list[str]) -> dict[str, str]:
    return {str(i): outcome(t) for i, t in enumerate(tags)}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def cenrow(entry: int, insns: int, leaf: bool = True,
           float_insn: int = 0, computed_jump: bool = False,
           thunk: bool = False) -> dict:
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": computed_jump, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def widen2_pick(cen: dict, ords: dict[int, int], w1: set[int],
                unresolved_bi: set[int]):
    """The select_widen2.py recipe on any census: three EXHAUSTED
    pools (no banding), chained excludes, deterministic."""
    by_va: dict[int, int] = {}
    for _o, va in sorted(ords.items()):
        by_va.setdefault(va, 0)
    band = sorted(
        va for va in by_va
        if va in cen and va not in w1
        and not cen[va]["thunk"] and not cen[va]["computed_jump"]
        and not cen[va]["float_insn"] and not cen[va]["leaf"]
        and cen[va]["insns"] <= 400)
    floats = sorted(
        f["entry"] for f in cen.values()
        if f.get("float_insn") and not f["thunk"] and f["entry"] not in w1)
    used = w1 | set(band) | set(floats)
    nl = sorted(
        f["entry"] for f in cen.values()
        if not f["thunk"] and not f["leaf"] and not f["float_insn"]
        and not f["computed_jump"] and f["insns"] <= 200
        and f["entry"] not in used and f["entry"] not in unresolved_bi)
    return {"ord_nonleaf": band, "float": floats, "census_nonleaf": nl}


class SelectionRecipeTest(unittest.TestCase):
    """The exhausted-pool recipe on synthetic fixtures."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                    # leaves
            fns.append(cenrow(0x6FE10000 + 0x40 * i, 5 + i))
        for i in range(30):                    # non-leaf bodies
            fl = 4 if i % 10 == 3 else 0       # some float-hinted
            fns.append(cenrow(0x6FE12000 + 0x40 * i, 10 + 7 * i,
                              leaf=False, float_insn=fl))
        for i in range(5):                     # one over-400, thunks
            fns.append(cenrow(0x6FE15000 + 0x40 * i, 500, leaf=False))
        for i in range(3):
            fns.append(cenrow(0x6FE16000 + 0x40 * i, 30, thunk=True))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(6):                     # non-leaf ordinals
            ords[10000 + i] = 0x6FE12000 + 0x40 * i
        ords[10006] = 0x6FE12000               # aliased with 10000
        return ords

    def test_exhausted_pools_and_disjointness(self):
        cen = self._cen()
        ords = self._ords()
        w1 = {0x6FE12000}                      # one w1 pick
        sel = widen2_pick(cen, ords, w1, set())
        # ord_nonleaf: 6 unique non-leaf ordinal VAs minus the w1 pick
        # minus the float-hinted ordinal body (0x6FE120C0, i=3)
        self.assertEqual(sel["ord_nonleaf"],
                         sorted(set(ords.values()) - w1
                                - {0x6FE120C0}))
        # float: ALL float-hinted non-thunk bodies (w1 excluded float)
        want = sorted(e for e, f in cen.items()
                      if f["float_insn"] and not f["thunk"]
                      and e not in w1)
        self.assertEqual(sel["float"], want)
        # census_nonleaf: the rest, minus used, minus unresolved-BI
        nl = widen2_pick(cen, ords, w1, {0x6FE12110})["census_nonleaf"]
        self.assertNotIn(0x6FE12110, nl)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))
        self.assertFalse(set(flat) & w1)
        for e in flat:
            f = cen[e]
            self.assertFalse(f["thunk"])
            if e in set(sel["ord_nonleaf"]):
                self.assertLessEqual(f["insns"], 400)
                self.assertFalse(f["leaf"])
                self.assertFalse(f["float_insn"])
            if e in set(sel["census_nonleaf"]):
                self.assertLessEqual(f["insns"], 200)
                self.assertFalse(f["leaf"])

    def test_exhaustion_is_deterministic(self):
        cen = self._cen()
        self.assertEqual(widen2_pick(cen, self._ords(), set(), set()),
                         widen2_pick(cen, self._ords(), set(), set()))


class FrozenFactsTest(unittest.TestCase):
    """The real sandbox/census facts (skip when pruned)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV.exists():
            self.skipTest("no sandbox/priv D2CMP.dll")
        for p in (SANDBOX, PRIV):
            self.assertEqual(hashlib.sha256(p.read_bytes()).hexdigest(),
                             D2CMP_SHA256, f"{p} bytes changed")

    def test_census_shape_and_float_bodies(self):
        if not CEN_W1.exists():
            self.skipTest("no frozen census")
        doc = json.loads(CEN_W1.read_text())
        fns = doc["functions"]
        self.assertEqual(len(fns), CENSUS["functions"])
        self.assertEqual(sum(1 for f in fns if f["thunk"]),
                         CENSUS["thunks"])
        self.assertEqual(sum(1 for f in fns
                             if f["leaf"] and not f["thunk"]),
                         CENSUS["non_thunk_leaves"])
        self.assertEqual(sum(1 for f in fns if f.get("float_insn")),
                         FLOAT_BODIES)

    def test_selection_facts(self):
        if not SEL.exists() or not ALL.exists() or not W1.exists():
            self.skipTest("no selection artifacts")
        sel = json.loads(SEL.read_text())
        self.assertEqual(sel["module"], "d2cmp-w2")
        self.assertEqual({k: len(v) for k, v in sel["strata"].items()},
                         STRATA)
        self.assertEqual(sel["pools"]["float_ordinals"],
                         [[FLOAT_ORDINAL[0]]])
        allsel = hexset(ALL)
        self.assertEqual(len(allsel), ENTRIES)
        self.assertEqual(allsel, set().union(*sel["strata"].values()))
        self.assertIn(FLOAT_ORDINAL[1], set(sel["strata"]["float"]))
        self.assertNotIn(UNRESOLVED_BI, allsel)
        w1 = hexset(W1)
        self.assertEqual(len(w1), 67)
        self.assertFalse(allsel & w1)
        self.assertEqual(sel["pools"]["unresolved_branchind_excluded"],
                         [UNRESOLVED_BI])

    def test_prepared_jsonl_covers_selection(self):
        if not PREPARED.exists() or not ALL.exists():
            self.skipTest("no prepared jsonl")
        fns = [json.loads(l) for l in PREPARED.read_text().splitlines()
               if l.strip()]
        self.assertEqual({f["entry"] for f in fns} - hexset(ALL),
                         {UNRESOLVED_BI})
        ops = {o["op"] for f in fns for o in f["ops"]}
        self.assertEqual(len(ops), 52)


class CorpusArtifactsTest(unittest.TestCase):
    """The run/probe artifacts, SKIP-not-fail when absent."""

    @staticmethod
    def _report(name: str):
        p = BUILD / name / "report.json"
        return json.loads(p.read_text()) if p.exists() else None

    @classmethod
    def setUpClass(cls):
        cls.runs = {w: cls._report(w) for w in
                    ("d2m2-run1", "d2m2-run2", "d2m2-run3")}

    def test_verdict_table_and_prefix_policy(self):
        r = self.runs["d2m2-run1"]
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual({k: c[k] for k in VERDICTS}, VERDICTS)
        self.assertEqual(sum(c[k] for k in FORBIDDEN
                             if k in c) + c.get("record-artifact", 0)
                         + c.get("inconclusive", 0), 0)

    def test_all_nonpass_rows_named_with_seed_pins(self):
        r = self.runs["d2m2-run1"]
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        nonpass = {f["entry"] for f in r["functions"]
                   if f["verdict"] != "pass"}
        self.assertEqual(nonpass, set(FAIL_ROWS) | set(UL_ROWS))
        for e, pins in FAIL_ROWS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, pins, hex(e))
        for e, tags in UL_ROWS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, seeds_of(tags), hex(e))

    def test_ra_producer_pins(self):
        log = BUILD / "d2m2-run1" / "artifact-log.jsonl"
        if not log.exists() or self.runs["d2m2-run1"] is None:
            self.skipTest("no artifact log (run not done)")
        by = {f["entry"]: f for f in self.runs["d2m2-run1"]["functions"]}
        seen: dict[int, dict] = {}
        for line in log.read_text().splitlines():
            d = json.loads(line)
            seen.setdefault(d["entry"], {}).setdefault(
                (d["producer"], d["mnemonic"]), set()).add(d["seed"])
        for e, prod, mn in RA_PRODUCERS:
            self.assertIn((prod, mn), seen.get(e, {}), hex(e))
            ra_seeds = {int(k) for k, v in by[e]["seeds"].items()
                        if v["outcome"] == "record-artifact"}
            self.assertEqual(seen[e][(prod, mn)], ra_seeds, hex(e))

    def test_op_coverage_over_verified_rows(self):
        r = self.runs["d2m2-run1"]
        if r is None or not PREPARED.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for line in PREPARED.read_text().splitlines():
            f = json.loads(line)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        self.assertEqual({op for op, es in ops.items()
                          if not (es & verified)}, UNCOVERED_OPS)
        self.assertEqual(len(ops), 52)

    def test_rerun_stable_x2(self):
        if any(self.runs[w] is None for w in self.runs):
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.runs["d2m2-run1"])
        self.assertEqual(s1, snap(self.runs["d2m2-run2"]))
        self.assertEqual(s1, snap(self.runs["d2m2-run3"]))

    def test_probe_budget_stability(self):
        p = self._report("probe-seeds8")
        if p is None:
            self.skipTest("no probe report (run not done)")
        self.assertEqual(p["meta"]["prefix"], 40001)
        self.assertEqual(p["meta"]["seeds"], 8)
        self.assertEqual(len(p["functions"]), 26)
        run1 = {f["entry"]: f for f in self.runs["d2m2-run1"]["functions"]}
        want_verdict = {
            0x6FE1A290: "fail", 0x6FE1AFD0: "fail", 0x6FE20070: "fail",
            0x6FE210FB: "untriaged-liveness",
            0x6FE2365D: "untriaged-liveness",
            0x6FE13540: "record-artifact", 0x6FE28A1A: "pass"}
        for f in p["functions"]:
            e = f["entry"]
            for v in f["seeds"].values():
                self.assertNotIn(v["outcome"], FORBIDDEN, hex(e))
            if e in want_verdict:
                self.assertEqual(f["verdict"], want_verdict[e], hex(e))
            else:
                self.assertEqual(f["verdict"], "untriaged-liveness",
                                 hex(e))
            # run1's failing seeds never become pass at 2x budget on
            # the three stable-fail rows
            if e in (0x6FE1A290, 0x6FE1AFD0, 0x6FE20070):
                for k, v in run1[e]["seeds"].items():
                    if v["outcome"] == "fail":
                        self.assertEqual(
                            f["seeds"][k]["outcome"], "fail",
                            f"{hex(e)} seed {k}")
        # budget-edge oracle-stop inconclusive seeds
        inc = {f["entry"]: sorted(int(k) for k, v in
                                  f["seeds"].items()
                                  if v["outcome"] == "inconclusive")
               for f in p["functions"]}
        self.assertEqual({e: s for e, s in inc.items() if s},
                         {0x6FE28A1A: [1], 0x6FE138F0: [2]})
        # the a290 probe RA seed keeps the run1 producer site
        plog = BUILD / "probe-seeds8" / "artifact-log.jsonl"
        if plog.exists():
            prods = set()
            for line in plog.read_text().splitlines():
                d = json.loads(line)
                if d["entry"] == 0x6FE1A290 and d["seed"] == 6:
                    prods.add((d["producer"], d["mnemonic"]))
            self.assertIn((0x6FE1A2A4, "xor"), prods)

    def test_all_track_delta(self):
        r = self.runs["d2m2-run1"]
        if r is None:
            self.skipTest("no run1 report (run not done)")
        c = Counter(f["verdict"] for f in r["functions"])
        combined = dict(CANONICAL)
        combined["rows"] += ENTRIES
        combined["VERIFIED"] += c["pass"]
        combined["UNTRI"] += c["untriaged-liveness"]
        combined["DIV"] += c["fail"]
        self.assertEqual(combined, {"rows": 4468, "VERIFIED": 4232,
                                    "VD": 48, "UNTRI": 128, "RA": 38,
                                    "DIV": 16, "INC": 2, "UOPS": 4})
        self.assertEqual(sum(v for k, v in combined.items()
                             if k != "rows"), combined["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
