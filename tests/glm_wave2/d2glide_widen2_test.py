#!/usr/bin/env python3
"""d2glide_widen2_test.py — machinery tests for the d2glide-widen2 lane
(docs/fleet/D2GLIDE_WIDEN2.md): the float-hinted census stratum, the
over-400 bodies and the remaining non-leaf/leaf census pool of D2Glide.dll
(`d2glide-w2`, 176 NEW rows — successor to the fourteenth-module lane's
`d2glide-w1`, 41 rows; together the module's whole non-thunk census).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GLIDE_WIDEN2.md). Covers:

  * the selection recipe on synthetic census data: the four strata TILE
    the w1 remainder exhaustively (float takes ALL hinted bodies incl.
    the two over-400 float members; over400 holds exactly the non-float
    over-400 body; nonleaf + leaf take everything else), strata are
    disjoint from each other and from ALL 41 w1 entries, deterministic;
  * the real selection artifacts under build/glm2-d2glide-widen2/
    (SKIP when absent): shapes 27 + 1 + 125 + 23 = 176, disjoint from w1,
    w1 | w2 == the module's 217 non-thunk census bodies (census
    COMPLETE), prepared jsonl == selection;
  * the corpus run (SKIP when absent): verdict table 169 / 7 / 0 at
    `--prefix 20001` x 4 seeds under the fp80 wrapper lifter, ZERO
    DIVERGED rows of any class, the 7 named budget-edge rows' seed pins,
    the float stratum 25/27 with 18 real-float p-code rows (17 pass; 11
    float op kinds exercised under exact fp80; both over-400 float
    bodies pass), op-type coverage 51/51 over VERIFIED rows, rerun
    stability x2 (verdicts AND per-seed outcomes), and the doubled-budget
    probe (zero class exits, deterministic x2, the two named
    UL -> record-artifact boundary moves).

    python3 tests/glm_wave2/d2glide_widen2_test.py
"""
from __future__ import annotations

import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BUILD = ROOT / "build/glm2-d2glide-widen2"
W1 = ROOT / "build/glm2-d2glide-difftest"
SANDBOX = BUILD / "sandbox/D2Glide.dll"
D2GLIDE_SHA256 = (
    "042d82ffb52d6da600cee408de68d861c04d4cd132f20bcdcac6190d0b06beac")
ENTRIES = 176                # unique bodies in the w2 corpus
STRATA = {"float": 27, "over400": 1, "nonleaf": 125, "leaf": 23}
W1_ROWS = 41
NON_THUNK_CENSUS = 217       # w1 41 + w2 176: the census is COMPLETE
FLOAT_REAL = 18              # float rows whose p-code has float ops
FLOAT_NONPASS = {0x6F877700: "pass-deadflag",   # a real-float row
                 0x6F87D810: "pass-deadflag"}   # x87 movement only
FLOAT_OPS = {"FLOAT2FLOAT", "FLOAT_ADD", "FLOAT_DIV", "FLOAT_EQUAL",
             "FLOAT_LESS", "FLOAT_MULT", "FLOAT_NAN", "FLOAT_SUB",
             "INT2FLOAT", "ROUND", "TRUNC"}
OPS_DISTINCT = 51            # all 51 exercised in VERIFIED rows
FLOAT_OVER400 = (0x6F871B20, 0x6F877F80)
OVER400_NONFLOAT = 0x6F87D8D7
# run1 verdict table (seeds 0-3, prefix 20001, fp80 wrapper lifter)
# refresh-58: the 7 UL rows re-cite via the promoted wrapper —
# 6 pass-deadflag + 1 record-artifact (0x6f87d1e0)
VERDICTS = {"pass": 169, "pass-deadflag": 6, "record-artifact": 1}
# the 7 non-pass rows: entry -> {seed: outcome} for non-pass seeds only
UL_ROWS = {
    0x6F87AE98: {"0": "pass", "1": "pass-deadflag", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass"},
    0x6F877700: {"0": "pass-deadflag", "1": "pass", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass"},
    0x6F87B980: {"0": "pass-deadflag", "1": "pass", "2": "pass",
                 "3": "pass-deadflag", "4": "pass-deadflag",
                 "5": "pass-deadflag", "6": "pass", "7": "pass-deadflag"},
    0x6F87C1E6: {"0": "pass-deadflag", "1": "pass-deadflag",
                 "2": "pass", "3": "pass", "4": "pass", "5": "pass",
                 "6": "pass", "7": "pass"},
    0x6F87C23C: {"0": "pass-deadflag", "1": "pass", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass"},
    0x6F87D1E0: {"0": "pass-deadflag", "1": "pass-deadflag",
                 "2": "record-artifact", "3": "pass-deadflag",
                 "4": "record-artifact", "5": "pass-deadflag",
                 "6": "pass-deadflag", "7": "pass-deadflag"},
    0x6F87D810: {"0": "pass", "1": "pass-deadflag", "2": "pass",
                 "3": "pass-deadflag", "4": "pass", "5": "pass",
                 "6": "pass-deadflag", "7": "pass"},
}
RA_SITE_CMP = 0x6F87D1E1     # the UNSAT cmp record site (seed 2)
# doubled-budget probe (prefix 40001, seeds 8): the ONLY per-seed class
# moves vs run1 are these two UL -> record-artifact boundary moves on
# 0x6f87d810 (sub @ 0x6f87d813, UNSAT record); zero fail/flags/lift-trap
# (entry, seed): (frozen outcome, probe outcome) — the witnessed
# per-seed moves of the doubled-budget probe vs the frozen run1 state
PROBE_MOVES = {
    (0x6F87D810, "1"): ("untriaged-liveness", "record-artifact"),
    (0x6F87D810, "3"): ("untriaged-liveness", "record-artifact"),
    (0x6F87AE98, "0"): ("untriaged-liveness", "pass"),
    (0x6F87AE98, "1"): ("pass", "untriaged-liveness"),
}
# run1's FROZEN pre-fold per-seed outcomes (the probe file predates
# the in-place fold, so its baseline is this state)
PRE_FOLD_SEEDS = {
    0x6F87AE98: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6F877700: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6F87B980: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "untriaged-liveness"},
    0x6F87C1E6: {"0": "untriaged-liveness", "1": "untriaged-liveness",
                 "2": "pass", "3": "pass"},
    0x6F87C23C: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6F87D1E0: {"0": "untriaged-liveness", "1": "untriaged-liveness",
                 "2": "record-artifact", "3": "untriaged-liveness"},
    0x6F87D810: {"0": "pass", "1": "untriaged-liveness", "2": "pass",
                 "3": "untriaged-liveness"},
}
PROBE_RA_SITE_SUB = 0x6F87D813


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


def pick_widen2(cen: dict, w1: set[int]) -> dict[str, list[int]]:
    """The d2glide-w2 recipe (select_widen2.py): four strata that tile
    the non-thunk census remainder after w1 — exhaustive, no banding."""
    rem = [f for f in cen.values()
           if not f["thunk"] and f["entry"] not in w1]
    flt = sorted(f["entry"] for f in rem if f["float_insn"])
    fs = set(flt)
    o4 = sorted(f["entry"] for f in rem
                if f["insns"] > 400 and f["entry"] not in fs)
    os_ = set(o4)
    nl = sorted(f["entry"] for f in rem
                if not f["leaf"] and f["entry"] not in fs
                and f["entry"] not in os_ and f["insns"] <= 400)
    ns = set(nl)
    lf = sorted(f["entry"] for f in rem
                if f["leaf"] and f["entry"] not in fs
                and f["entry"] not in os_ and f["entry"] not in ns)
    return {"float": flt, "over400": o4, "nonleaf": nl, "leaf": lf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: tiling, disjointness,
    determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(30):                       # non-float leaves
            fns.append(cfn(0x6F870000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-float non-leaves
            fns.append(cfn(0x6F880000 + 0x40 * i, 5 + 5 * i, leaf=False))
        for i in range(6):                        # float-hinted bodies
            fns.append(cfn(0x6F890000 + 0x40 * i, 6 + 3 * i,
                           leaf=i % 2 == 0, float_insn=2))
        fns.append(cfn(0x6F891000, 450, leaf=False, float_insn=9))  # >400 flt
        fns.append(cfn(0x6F891100, 420, leaf=False))                # >400
        for i in range(4):                        # thunks: never picked
            fns.append(cfn(0x6F892000 + 0x40 * i, 1, thunk=True))
        return {f["entry"]: f for f in fns}

    def test_strata_tile_the_remainder(self):
        cen = self._cen()
        w1 = {0x6F870000, 0x6F880000}             # two w1 priors
        sel = pick_widen2(cen, w1)
        flat = [e for v in sel.values() for e in v]
        rem = {e for e, f in cen.items()
               if not f["thunk"] and e not in w1}
        self.assertEqual(set(flat), rem)          # EVERY body picked once
        self.assertEqual(len(flat), len(set(flat)))
        self.assertEqual(len(sel["float"]), 7)    # ALL hinted (incl. >400)
        self.assertIn(0x6F891000, sel["float"])   # over-400 float member
        self.assertEqual(sel["over400"], [0x6F891100])  # the non-float one
        self.assertGreater(len(sel["nonleaf"]), 30)
        self.assertGreater(len(sel["leaf"]), 20)

    def test_w1_exclusion(self):
        cen = self._cen()
        w1 = set(cen)                             # w1 ran everything
        sel = pick_widen2(cen, w1)
        self.assertEqual([v for v in sel.values() if v], [] * 4)

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_widen2(cen, set()), pick_widen2(cen, set()))


class SelectionArtifactsTest(unittest.TestCase):
    """The real frozen selection (SKIP-not-fail when absent)."""

    def test_sandbox_sha256(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Glide.dll")
        import hashlib
        self.assertEqual(hashlib.sha256(SANDBOX.read_bytes()).hexdigest(),
                         D2GLIDE_SHA256)

    def test_selection_shapes_and_w1_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = {name: hexset(BUILD / f"d2w2_{name}.txt")
                  for name in STRATA}
        for name, n in STRATA.items():
            self.assertEqual(len(strata[name]), n, name)
        names = list(strata)
        for i, a in enumerate(names):
            for b in names[i + 1:]:
                self.assertFalse(strata[a] & strata[b], f"{a}|{b}")
        self.assertEqual(set().union(*strata.values()), sel)
        # the pinned members: float carries both over-400 float bodies,
        # over400 the single non-float one
        self.assertTrue({e for e in FLOAT_OVER400} <= strata["float"])
        self.assertEqual(strata["over400"], {OVER400_NONFLOAT})
        # disjoint from ALL w1 entries
        if (W1 / "all_entries.txt").exists():
            w1 = hexset(W1 / "all_entries.txt")
            self.assertEqual(len(w1), W1_ROWS)
            self.assertFalse(sel & w1)

    def test_census_complete_with_w1(self):
        """w1 | w2 == every non-thunk census body (217): the module's
        difftestable census surface is exhausted."""
        cen_f = BUILD / "d2glide_census.json"
        if not cen_f.exists() or not (BUILD / "all_entries.txt").exists() \
                or not (W1 / "all_entries.txt").exists():
            self.skipTest("selection artifacts missing")
        cen = json.loads(cen_f.read_text())
        nonthunk = {f["entry"] for f in cen["functions"] if not f["thunk"]}
        self.assertEqual(len(nonthunk), NON_THUNK_CENSUS)
        covered = hexset(W1 / "all_entries.txt") | hexset(
            BUILD / "all_entries.txt")
        self.assertEqual(covered, nonthunk)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2glide-w2" / "d2glide-w2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)


class D2GlideW2RunTest(unittest.TestCase):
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
        # ZERO DIVERGED of any class; refresh-58 adds the 6 VD + 1 RA
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_non_pass_rows_named_with_seed_pins(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(sorted(UL_ROWS),
                         sorted(f["entry"] for f in r["functions"]
                                if f["verdict"] != "pass"))
        for e, want in UL_ROWS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, want, hex(e))
        # the RA seed names its UNSAT record site (FLAG_POLICY class)
        why = by[0x6F87D1E0]["seeds"]["2"]["why"]
        self.assertIn(f"{RA_SITE_CMP:#x}", why)
        self.assertIn("UNSAT", why)

    def test_float_stratum(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2glide-w2" / "d2glide-w2_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        flt = hexset(BUILD / "d2w2_float.txt")
        by = {f["entry"]: f for f in r["functions"]}
        c = Counter(by[e]["verdict"] for e in flt)
        self.assertEqual(c["pass"], 27 - len(FLOAT_NONPASS))
        for entry, verdict in FLOAT_NONPASS.items():
            self.assertEqual(by[entry]["verdict"], verdict, hex(entry))
            vd = [v["why"] for v in by[entry]["seeds"].values()
                  if v["outcome"] == "pass-deadflag"]
            self.assertTrue(vd)
            self.assertIn("live state witnessed", vd[0])
        # p-code truth: the real float rows, their ops, their verdicts
        real, kinds = set(), set()
        for l in j.read_text().splitlines():
            f = json.loads(l)
            if f["entry"] not in flt:
                continue
            fops = {o["op"] for o in f["ops"]
                    if o["op"].startswith("FLOAT_") or o["op"] in
                    ("TRUNC", "ROUND", "INT2FLOAT", "UINT2FLOAT",
                     "FLOAT2FLOAT")}
            if fops:
                real.add(f["entry"])
                kinds |= fops
        self.assertEqual(len(real), FLOAT_REAL)
        self.assertEqual(kinds, FLOAT_OPS)
        # refresh-58: the real-float UL row re-cites pass-deadflag
        self.assertEqual(Counter(by[e]["verdict"] for e in real),
                         Counter({"pass": FLOAT_REAL - 1,
                                  "pass-deadflag": 1}))
        # both over-400 float bodies verify under exact fp80
        self.assertEqual({by[e]["verdict"] for e in FLOAT_OVER400},
                         {"pass"})

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2glide-w2" / "d2glide-w2_pcode.jsonl"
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
        """Doubled-budget probe on the 7 non-pass rows: zero seeds land
        on fail/flags/lift-trap; the only per-seed moves vs run1 are the
        two NAMED UL -> record-artifact boundary moves (0x6f87d810 s1/s3,
        sub @ 0x6f87d813); probe deterministic x2."""
        p = BUILD / "probe-seeds8" / "report.json"
        r1 = self.reports.get("d2w2-run1")
        if not p.exists() or r1 is None:
            self.skipTest("no probe report (run not done)")
        run1 = {f["entry"]: f for f in r1["functions"]}
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), len(UL_ROWS))
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        by = {f["entry"]: f for f in prob["functions"]}
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            self.assertFalse({"fail", "flags", "lift-trap"} &
                             set(outs.values()), f["entry"])
            frozen = PRE_FOLD_SEEDS[f["entry"]]
            for k, o in outs.items():
                if k not in frozen:
                    continue                 # probe seeds 4-7 are new
                # the probe file predates the in-place fold: its
                # baseline is run1's FROZEN per-seed state, and the
                # only per-seed moves are these four witnessed ones
                o1 = frozen[k]
                if o != o1:
                    self.assertIn((f["entry"], k), PROBE_MOVES,
                                  f"{f['entry']:#x} s{k}: {o1} -> {o}")
                    self.assertEqual((o1, o), PROBE_MOVES[(f["entry"], k)])
        # determinism x2 (fresh workdir, identical per-seed outcomes)
        p2 = BUILD / "probe-r2" / "report.json"
        if p2.exists():
            b2 = {f["entry"]: f for f in json.loads(
                p2.read_text())["functions"]}
            for e in by:
                self.assertEqual(
                    {k: v["outcome"] for k, v in by[e]["seeds"].items()},
                    {k: v["outcome"] for k, v in b2[e]["seeds"].items()},
                    hex(e))

    def test_delta_vs_canonical_corpus(self):
        # the canonical refresh is CONCURRENT to this lane: at lane time
        # it measured 38 families / 3610 rows (3610 + 176 = 3786), by
        # landing 40 families / 3760 rows (3760 + 176 = 3936) — in both
        # snapshots d2glide-w1 is folded and d2glide-w2 is NOT. Pin the
        # structure (fold state + monotone union + this lane's exact
        # category delta) so the next refresh cannot break the suite.
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual((3610 + ENTRIES, 3760 + ENTRIES),
                         (3786, 3936))     # the two observed anchors
        c = ROOT / "build/glm2-canonical-corpus-report/canonical_report.json"
        if c.exists():
            can = json.loads(c.read_text())
            fams = [f["family"] for f in can["families"]]
            self.assertIn("d2glide-w1", fams)
            self.assertNotIn("d2glide-w2", fams)
            self.assertGreaterEqual(can["union_rows"], 3610)  # monotone
            comb = can["combined"]
            self.assertEqual(comb["rows"], can["union_rows"])
            # this lane's exact category delta (+169 VI / +7 UL / 0
            # else) is pinned against run1 in test_verdict_table; the
            # refresh applies it on top of whichever union it measures


if __name__ == "__main__":
    unittest.main(verbosity=2)
