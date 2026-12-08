#!/usr/bin/env python3
"""d2sound_widen2_test.py — machinery tests for the d2sound-w2 widen lane
(docs/fleet/D2SOUND_WIDEN2.md): D2sound.dll's census-closing stratum
(172 NEW rows on top of w1's 86 — float_ord/float_cen through the exact
fp80 path, the re-created census-missing ordinals, the remaining leaf and
non-leaf census pools).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2SOUND_WIDEN2.md). Covers:

  * the widen2 selection recipe on synthetic census data: float_ord /
    float_cen take ALL float-hinted bodies (the d2common-w2 rule), the
    re-created census-missing ordinal VAs ride `ord_missing`,
    cen_leaf / cen_nonleaf take the ENTIRE remaining no-float pools
    unbounded, everything disjoint from all w1 entries, deterministic;
  * the REAL export-directory facts + the census-closure accounting
    (sandbox sha256 == priv, 71 slots / 70 unique VAs / zero named,
    252/252 closable census bodies covered by w1+w2 with the 6
    re-created VAs, 70/70 unique export VAs witnessed, the
    10067/10068 alias) when the artifacts are present;
  * the corpus artifacts under build/glm2-d2sound-widen2/ (SKIP when
    absent): prepared jsonl == selection, verdict table 161/6/1/4 at
    `--prefix 20001`, the fp80 lifter pin (report lifter_sha256 ==
    the tracked wrapper template's product), op coverage 51/54 over
    VERIFIED rows (the 3 uncovered named), rerun stability x2
    (verdicts AND per-seed outcomes), the zero-unexplained-DIVERGED
    invariant (the 11 non-pass rows are exactly the named
    FLAG_POLICY / budget-edge / documented-fp80-gap sets) and the
    doubled-budget probe pins (88 pairs, zero semantic-divergence
    seeds).

    python3 tests/glm_wave2/d2sound_widen2_test.py

Scratch: build/glm2-d2sound-widen2/test-run-*/ (removed unless
D2R_KEEP_SCRATCH is set).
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

BUILD = ROOT / "build/glm2-d2sound-widen2"
BUILD_W1 = ROOT / "build/glm2-d2sound-difftest"
SANDBOX = BUILD / "sandbox/D2sound.dll"
PRIV_D2SOUND = ROOT / "priv/game/1.14b/PC-100x/D2sound.dll"
D2SOUND_SHA256 = (
    "2c2625b5371f9f2c7e9b1125563edc9c5645b18344d1b3f239fdeb02915a84b7")
ORD_BASE = 10000
EXPORT_SLOTS = 71
UNIQUE_CODE_VAS = 70
NAMED_EXPORTS = 0
W1_ENTRIES = 86
ENTRIES = 172               # w2 unique bodies
STRATA_ROWS = {"float_ord": 10, "float_cen": 36, "cen_leaf": 15,
               "cen_nonleaf": 105, "ord_missing": 6}
SEED_VAS = (0x6F9E40A0, 0x6F9E42A0, 0x6F9E4580, 0x6F9E4A90,
            0x6F9E4B50, 0x6F9E4F10)       # the re-created missing VAs
ALIAS_ORDS = (10067, 10068)   # the single intra-table alias -> 0x6f9e4a90
VERDICTS = {"pass": 161, "untriaged-liveness": 6, "record-artifact": 1,
            "lift-trap": 4}
# the 11 named non-pass rows (D2SOUND_WIDEN2.md):
RECORD_ROW = 0x6F9E3770     # cen_nonleaf — FLAG_POLICY class, seed 2
RECORD_PRODUCER = 0x6F9E37EB  # the shr AT 0x6f9e3770's body
UL_ROWS = (0x6F9E4580,      # ord_missing (re-created ord 10029)
           0x6F9E7F40,      # cen_nonleaf
           0x6F9E85C0, 0x6F9E9F10, 0x6F9EA600,   # cen_leaf
           0x6F9EBABB)      # float_cen
# the documented fp80 transcendental gap (DIFFTEST_FLOAT.md: "no
# transcendentals in exact mode") — CALLOTHER log2 / f2xm1:
FP80_ROWS = {0x6F9E5B32: (0x6F9E5B7F, "log2"),
             0x6F9E5200: (0x6F9E5244, "log2"),
             0x6F9E4FE0: (0x6F9E504B, "log2"),
             0x6F9E6C50: (0x6F9E6C5A, "f2xm1")}
# ops whose only corpus exposure sits in non-pass rows (honest note):
UNCOVERED_OPS = {"FLOAT_SQRT": {0x6F9E5200},
                 "INT_DIV": {0x6F9E4580}, "INT_REM": {0x6F9E4580}}
DISTINCT_OPS = 54
OPS_IN_VERIFIED = 51
COMBINED_BEFORE = 2838 + 86 + 71 + 41 + 54 + 54 + 54 + 41   # 3239
COMBINED_AFTER = COMBINED_BEFORE + ENTRIES                  # 3411


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": False, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def pick_widen2(cen: dict, ords: dict[int, int], w1: set[int]):
    """The d2sound-widen2 recipe (select_widen2.py's logic, synthetic):
    float_ord / float_cen take ALL float-hinted bodies; cen_leaf /
    cen_nonleaf take the ENTIRE remaining no-float pools (no insn
    bound); ord_missing = the export VAs the census does not know."""
    ord_vas = set(ords.values())
    missing_vas = sorted(va for va in ord_vas if va not in cen)
    float_ord, float_cen = [], []
    cen_leaf, cen_nonleaf = [], []
    for e, f in sorted(cen.items()):
        if f["thunk"] or e in w1:
            continue
        if e in ord_vas and f["float_insn"]:
            float_ord.append(e)
        elif f["float_insn"]:
            float_cen.append(e)
        elif f["leaf"]:
            cen_leaf.append(e)
        else:
            cen_nonleaf.append(e)
    return {"float_ord": float_ord, "float_cen": float_cen,
            "cen_leaf": cen_leaf, "cen_nonleaf": cen_nonleaf,
            "ord_missing": missing_vas}


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data."""

    @staticmethod
    def _fixture():
        fns = []
        for i in range(60):                    # no-float leaves
            fns.append(cfn(0x6F9E10000 + 0x40 * i, 3 + i))
        for i in range(80):                    # no-float non-leaves
            fns.append(cfn(0x6F9E80000 + 0x40 * i, 5 + 4 * i, leaf=False))
        for i in range(6):                     # float bodies (mixed leaf)
            fns.append(cfn(0x6F9E30000 + 0x40 * i, 10 + 3 * i,
                           leaf=i % 2 == 0, float_insn=2 + i))
        cen = {f["entry"]: f for f in fns}
        ords = {ORD_BASE + 0: 0x6F9E30000,     # float ordinal
                ORD_BASE + 1: 0x6F9E30040,     # float ordinal (non-leaf)
                ORD_BASE + 2: 0x6F9E80000}     # plain non-leaf ordinal
        w1 = {0x6F9E10000, 0x6F9E80040}        # two prior entries
        # two census-missing ordinal VAs (the pre-seed census gap)
        ords[ORD_BASE + 3] = 0x6F9E40000
        ords[ORD_BASE + 4] = 0x6F9E40040
        return cen, ords, w1

    def test_float_strata_take_all_float_bodies(self):
        cen, ords, w1 = self._fixture()
        sel = pick_widen2(cen, ords, w1)
        self.assertEqual(sel["float_ord"],
                         [0x6F9E30000, 0x6F9E30040])
        floats = {e for e, f in cen.items() if f["float_insn"]}
        self.assertEqual(floats - w1,
                         set(sel["float_ord"]) | set(sel["float_cen"]))

    def test_census_missing_ordinals_ride_ord_missing(self):
        cen, ords, w1 = self._fixture()
        sel = pick_widen2(cen, ords, w1)
        self.assertEqual(sel["ord_missing"],
                         [0x6F9E40000, 0x6F9E40040])

    def test_rest_strata_unbounded_and_disjoint(self):
        cen, ords, w1 = self._fixture()
        long_leaf = 0x6F9E10900
        cen[long_leaf] = cfn(long_leaf, 900)   # > the w1 200-insn bound
        sel = pick_widen2(cen, ords, w1)
        self.assertIn(long_leaf, sel["cen_leaf"])
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))
        self.assertFalse(set(flat) & w1)

    def test_full_census_closure_accounting(self):
        cen, ords, w1 = self._fixture()
        sel = pick_widen2(cen, ords, w1)
        covered = w1 | {e for v in sel.values() for e in v}
        nth = {e for e, f in cen.items() if not f["thunk"]}
        self.assertEqual(covered & nth, nth)   # EVERY body witnessed
        # and every export VA is either covered or ord_missing
        self.assertEqual({va for va in ords.values()}
                         - (covered | set(sel["ord_missing"])), set())

    def test_deterministic(self):
        cen, ords, w1 = self._fixture()
        self.assertEqual(pick_widen2(cen, ords, w1),
                         pick_widen2(cen, ords, w1))


class ExportAndClosureFactsTest(unittest.TestCase):
    """Real PE + post-seed census facts (skip when artifacts absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2SOUND.exists():
            self.skipTest("no sandbox/priv D2sound.dll")
        self.assertEqual(hashlib.sha256(SANDBOX.read_bytes()).hexdigest(),
                         D2SOUND_SHA256)
        self.assertEqual(hashlib.sha256(PRIV_D2SOUND.read_bytes())
                         .hexdigest(), D2SOUND_SHA256)

    def test_selection_shapes_and_w1_disjointness(self):
        f = BUILD / "all_entries.txt"
        w1f = BUILD_W1 / "all_entries.txt"
        if not f.exists() or not w1f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        w1 = hexset(w1f)
        self.assertEqual(len(sel), ENTRIES)
        self.assertFalse(sel & w1)
        parts = {n: hexset(BUILD / f"d2w2_{n}.txt")
                 for n in STRATA_ROWS
                 if (BUILD / f"d2w2_{n}.txt").exists()}
        if len(parts) == len(STRATA_ROWS):
            names = sorted(parts)
            for i, a in enumerate(names):
                for b in names[i + 1:]:
                    self.assertFalse(parts[a] & parts[b])
            self.assertEqual({k: len(v) for k, v in parts.items()},
                             STRATA_ROWS)
            self.assertEqual(set().union(*parts.values()), sel)

    def test_census_closure_accounting(self):
        j = BUILD / "selection.json"
        if not j.exists():
            self.skipTest("no selection.json (run not done)")
        selj = json.loads(j.read_text())
        self.assertEqual(selj["closure"]["census_bodies_after"],
                         selj["closure"]["closable_census"])
        self.assertEqual(selj["closure"]["ordinal_vas_after"],
                         selj["closure"]["unique_code_vas"])
        self.assertEqual(selj["closure"]["unique_code_vas"],
                         UNIQUE_CODE_VAS)
        self.assertEqual(selj["pools"]["ord_missing_rows"], 7)
        self.assertEqual(selj["pools"]["ord_missing_unique_vas"], 6)
        self.assertEqual(sorted(selj["pools"]["missing_ordinals"]),
                         [10017, 10029, 10031, 10034, 10064,
                          10067, 10068])
        self.assertEqual(selj["pools"]["code_ordinals_total"],
                         EXPORT_SLOTS)
        self.assertEqual(selj["w1_entries_excluded"], W1_ENTRIES)

    def test_recreated_seed_bodies(self):
        sf = BUILD / "missing_seeds.json"
        cen = BUILD / "d2sound_census_w2.json"
        if not sf.exists() or not cen.exists():
            self.skipTest("no seed/census artifacts (run not done)")
        seeds = {int(x, 16) for x in json.loads(sf.read_text())}
        self.assertEqual(sorted(seeds), sorted(SEED_VAS))
        doc = json.loads(cen.read_text())
        self.assertEqual(doc["function_count"], 274 + 6)   # 280
        self.assertEqual(doc["thunk_count"], 22)
        by = {f["entry"]: f for f in doc["functions"]}
        for va in SEED_VAS:
            self.assertIn(va, by, hex(va))
            self.assertFalse(by[va]["thunk"])


class D2SoundW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w2-run1", "d2w2-run2", "d2w2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2sound-w2" / "d2sound-w2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l]
        self.assertEqual({f["entry"] for f in fns}, sel)
        self.assertEqual(len(fns), ENTRIES)

    def test_fp80_lifter_pin(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        sys.path.insert(0, str(ROOT / "tests/glm_wave2"))
        import gameexe_float_corpus_test as gen
        want = hashlib.sha256(gen.WRAPPER.encode()).hexdigest()
        self.assertEqual(r["meta"]["lifter_sha256"], want)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(dict(c), VERDICTS)
        self.assertEqual(c["fail"] + c["flags"], 0)
        self.assertEqual(c["inconclusive"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(
            nonpass,
            sorted((RECORD_ROW,) + UL_ROWS + tuple(FP80_ROWS)))

    def test_non_pass_row_class_pins(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # RECORD_ROW: seed 2, the shr record UNSAT for its own images
        row = by[RECORD_ROW]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs, {"0": "pass", "1": "pass",
                                "2": "record-artifact", "3": "pass"})
        why = row["seeds"]["2"]["why"]
        self.assertIn(f"{RECORD_PRODUCER:#x}", why)
        self.assertIn("UNSAT", why)
        self.assertIn("shr", why)
        # each UL row: no fail seed, at least one liveness seed
        for e in UL_ROWS:
            outs = {v["outcome"] for v in by[e]["seeds"].values()}
            self.assertNotIn("fail", outs, hex(e))
            self.assertIn("untriaged-liveness", outs, hex(e))
        # each fp80 row: the documented trap at its named site
        for e, (site, _userop) in FP80_ROWS.items():
            traps = [v for v in by[e]["seeds"].values()
                     if v["outcome"] == "lift-trap"]
            self.assertTrue(traps, hex(e))
            self.assertIn("fp80-unsupported-operation", traps[0]["why"])
            self.assertIn(f"{site:#x}", traps[0]["why"])

    def test_op_coverage_over_verified_rows(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2sound-w2" / "d2sound-w2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        self.assertEqual(len(ops), DISTINCT_OPS)
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = {op: es - verified for op, es in ops.items()
                     if not (es & verified)}
        self.assertEqual(
            {op: set(es) for op, es in uncovered.items()}, UNCOVERED_OPS)
        self.assertEqual(sum(1 for op, es in ops.items()
                             if es & verified), OPS_IN_VERIFIED)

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
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 11)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        pairs = 0
        by = {f["entry"]: f for f in prob["functions"]}
        for e, f in by.items():
            for v in f["seeds"].values():
                pairs += 1
                # zero seed lands on a semantic-divergence class at 2x
                self.assertNotIn(v["outcome"],
                                 ("fail", "flags", "lift-error",
                                  "compile-error", "driver-error"),
                                 hex(e))
                # lift-trap ONLY on the four named fp80-gap rows
                if v["outcome"] == "lift-trap":
                    self.assertIn(e, FP80_ROWS, hex(e))
        self.assertEqual(pairs, 88)               # 11 rows x 8 seeds
        # the record row keeps the FLAG_POLICY shape at doubled budget
        ra = [v for v in by[RECORD_ROW]["seeds"].values()
              if v["outcome"] == "record-artifact"]
        self.assertTrue(ra)
        self.assertIn(f"{RECORD_PRODUCER:#x}", ra[0]["why"])

    def test_combined_corpus_delta(self):
        # canonical refresh-3 denominator (27 families / 2838) + the
        # seven landed post-refresh families (d2sound-w1 86, d2gfx-w1
        # 71, d2glide-w1 41, d2ddraw-w1 54, bnclient-w1 54,
        # fog-widen2 54, d2direct3d-w1 41) before this lane;
        # +172 -> 3411. D2sound module corpus 86 -> 258.
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(COMBINED_BEFORE, 3239)
        self.assertEqual(COMBINED_BEFORE + len(r["functions"]),
                         COMBINED_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
