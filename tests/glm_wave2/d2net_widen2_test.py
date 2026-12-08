#!/usr/bin/env python3
"""d2net_widen2_test.py — machinery tests for the D2Net census-closure
lane (docs/fleet/D2NET_WIDEN2.md): the second D2Net selection
(`d2net-w2`, 73 NEW rows — EVERY remaining non-thunk census body, so
w1 + w2 = 136/136 = the module's whole non-thunk census; the
d2sound-widen2 census-closure precedent, D2Net edition).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2NET_WIDEN2.md). Covers:

  * the closure recipe on synthetic census data: remaining = ALL
    non-thunk census bodies not in the frozen w1 strata — no eligibility
    filter (float rides fp80, any insn count), disjoint from w1,
    deterministic, thunks excluded by the frozen recipe;
  * the REAL artifacts under build/glm2-d2net-widen2/ (SKIP when
    absent): sandbox sha256 == priv == the pinned 1.14b bytes,
    selection shapes (73 entries / closure 136 of 136 / disjoint from
    w1's 63 / the two float bodies + 275-insn max pinned), prepared
    jsonl == selection, verdict table 71/2/0/0 at `--prefix 20001`,
    the zero-unexplained-DIVERGED invariant, the nonleaf_rest 70/70
    headline, the two named budget-edge rows' seed pins, the
    unresolved-BRANCHIND + CALLOTHER rows verified, op-type coverage
    36/36 over VERIFIED rows, the duplicate-pair 82-byte
    displacement-only delta, rerun stability x2 (verdicts AND per-seed
    outcomes), the doubled-budget probe pins and the 3760 -> 3833 delta.

    python3 tests/glm_wave2/d2net_widen2_test.py

Scratch: none (artifact reads only; the corpus run's scratch lives
under build/glm2-d2net-widen2/).
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-d2net-widen2"
W1 = ROOT / "build/glm2-d2net-difftest"
SANDBOX = BUILD / "sandbox/D2Net.dll"
PRIV_D2NET = ROOT / "priv/game/1.14b/PC-100x/D2Net.dll"
CEN = W1 / "d2net_census.json"
D2NET_SHA256 = (
    "b2bf278c4f13d457aee701795ebdf3abe5668e8476399c598d272a1fd4028eb2")
ENTRIES = 73                      # w2 rows (3 leaf_rest + 70 nonleaf_rest)
W1_ENTRIES = 63
NONTHUNK = 136                    # census non-thunk bodies (w1 + w2 union)
STRATA_ROWS = {"leaf_rest": 3, "nonleaf_rest": 70}
FLOAT_BODIES = (0x6FC33E5B, 0x6FC34085)   # the census float hints
MAX_INSNS = 275
UL_ROWS = (0x6FC327C0,     # leaf_rest, 664-B CRT dispatcher (copy A)
           0x6FC34250)     # leaf_rest, the SAME body (copy B)
DUP_PAIR_DIFF_BYTES = 82   # displacement/jump-table fields only
CANONICAL_BEFORE = 3760    # CANONICAL_CORPUS_REPORT.md (40 families)
CANONICAL_AFTER = 3833     # + this family's 73 rows


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": False, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def closure_pick(cen: dict, w1: set[int]) -> dict[str, list[int]]:
    """The d2net-w2 recipe (select_d2net_w2.py's logic on any census):
    remaining = EVERY non-thunk census body not in the frozen w1
    strata — no eligibility filter, split leaf/non-leaf, sorted.
    Accepts the census document or a plain entry->row map."""
    rows = cen["functions"] if "functions" in cen else cen.values()
    rem = sorted((f for f in rows
                  if not f["thunk"] and f["entry"] not in w1),
                 key=lambda f: f["entry"])
    return {"leaf_rest": [f["entry"] for f in rem if f["leaf"]],
            "nonleaf_rest": [f["entry"] for f in rem if not f["leaf"]]}


class ClosureRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    no-eligibility-filter closure, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(10):                       # leaves 3..300 insns
            fns.append(cfn(0x6FC50000 + 0x40 * i, 3 + 33 * i))
        for i in range(20):                       # non-leaves 5..200
            fns.append(cfn(0x6FC58000 + 0x40 * i, 5 + 10 * i, leaf=False))
        fns.append(cfn(0x6FC5A000, 90, leaf=False, float_insn=4))
        fns.append(cfn(0x6FC5A100, 12, thunk=True))     # excluded
        fns.append(cfn(0x6FC5A200, 500, leaf=False))    # still picked
        return {f["entry"]: f for f in fns}

    def test_remaining_is_every_unclaimed_non_thunk(self):
        cen = self._cen()
        w1 = {0x6FC50040, 0x6FC58040}             # any 63-style prior set
        sel = closure_pick(cen, w1)
        want = {e for e, f in cen.items()
                if not f["thunk"] and e not in w1}
        got = set(sel["leaf_rest"]) | set(sel["nonleaf_rest"])
        self.assertEqual(got, want)               # closure, no filter
        self.assertIn(0x6FC5A000, got)            # float body included
        self.assertIn(0x6FC5A200, got)            # over-400 included
        self.assertNotIn(0x6FC5A100, got)         # thunks excluded

    def test_leaf_split_and_determinism(self):
        cen = self._cen()
        w1 = set()
        a = closure_pick(cen, w1)
        self.assertEqual(len(a["leaf_rest"]) + len(a["nonleaf_rest"]),
                         sum(1 for f in cen.values() if not f["thunk"]))
        for e in a["leaf_rest"]:
            self.assertTrue(cen[e]["leaf"])
        for e in a["nonleaf_rest"]:
            self.assertFalse(cen[e]["leaf"])
        self.assertEqual(a, closure_pick(cen, w1))  # deterministic


class ArtifactsTest(unittest.TestCase):
    """The lane's frozen artifacts, SKIP-not-fail when absent."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2NET.exists():
            self.skipTest("no sandbox/priv D2Net.dll")
        for p in (SANDBOX, PRIV_D2NET):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2NET_SHA256,
                f"{p} bytes changed")

    def test_selection_shapes_and_closure(self):
        f = BUILD / "selection.json"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = json.loads(f.read_text())
        self.assertEqual(sel["module"], "d2net-w2")
        self.assertEqual(sel["strata"], STRATA_ROWS)
        self.assertEqual(sel["entries"], ENTRIES)
        self.assertEqual(sel["pe_sha256"], D2NET_SHA256)
        self.assertIn("136 of 136", sel["closure"])
        self.assertEqual(sorted(sel["float_bodies"]),
                         sorted(FLOAT_BODIES))
        self.assertEqual(sel["max_insns"], MAX_INSNS)
        # strata files agree, disjoint, union == all_entries
        parts = [hexset(BUILD / "d2n2_leaf_rest.txt"),
                 hexset(BUILD / "d2n2_nonleaf_rest.txt")]
        self.assertFalse(parts[0] & parts[1])
        self.assertEqual(set().union(*parts), hexset(BUILD
                                                     / "all_entries.txt"))
        self.assertEqual(sorted(set().union(*parts)),
                         sorted(sel["leaf_rest"] + sel["nonleaf_rest"]))
    def test_w2_disjoint_from_w1_union_is_full_census(self):
        if not (BUILD / "all_entries.txt").exists() \
                or not (W1 / "all_entries.txt").exists() \
                or not CEN.exists():
            self.skipTest("no w2/w1 selection or census")
        cen = json.loads(CEN.read_text())
        w2 = hexset(BUILD / "all_entries.txt")
        w1 = hexset(W1 / "all_entries.txt")
        self.assertEqual(len(w1), W1_ENTRIES)
        self.assertEqual(len(w2), ENTRIES)
        self.assertFalse(w1 & w2)                 # zero re-verification
        nonthunk = {f["entry"] for f in cen["functions"]
                    if not f["thunk"]}
        self.assertEqual(len(nonthunk), NONTHUNK)
        self.assertEqual(w1 | w2, nonthunk)       # 136/136 closure

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2net" / "d2net_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)
        self.assertEqual(len(fns), ENTRIES)

    def test_duplicate_pair_displacement_only(self):
        # the two UL rows are the SAME 664-byte CRT dispatcher: all
        # differing bytes sit in relative displacement / jump-table
        # fields (82 bytes, each inside a 2+-byte operand)
        if not SANDBOX.exists() or not (BUILD
                                        / "all_entries.txt").exists():
            self.skipTest("no sandbox/selection")
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        secs = []
        for i in range(nsec):
            s = sec0 + 40 * i
            vs, va, rs, ra = struct.unpack_from("<IIII", d, s + 8)
            secs.append((va, vs, ra, rs))
        base = struct.unpack_from("<I", d, opt + 28)[0]

        def off(va):
            rva = va - base
            for va0, vs, ra, rs in secs:
                if va0 <= rva < va0 + max(vs, rs):
                    return ra + (rva - va0)
            raise AssertionError(f"{va:#x} unmapped")

        a, b = off(UL_ROWS[0]), off(UL_ROWS[1])
        body_a, body_b = d[a:a + 664], d[b:b + 664]
        self.assertEqual(len(body_a), 664)
        self.assertEqual(len(body_b), 664)
        diffs = [i for i in range(664) if body_a[i] != body_b[i]]
        self.assertEqual(len(diffs), DUP_PAIR_DIFF_BYTES)
        # every diff sits inside a multi-byte operand: no run of
        # consecutive single-byte gaps wider than the 4-byte fields
        runs = []
        for i in diffs:
            if runs and i - runs[-1][1] <= 1:
                runs[-1][1] = i
            else:
                runs.append([i, i])
        self.assertTrue(all(y - x + 1 >= 2 for x, y in runs))


class RunArtifactsTest(unittest.TestCase):
    """The corpus run's verdicts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2n2-run1", "d2n2-run2", "d2n2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2n2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 71)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"] +
                         c.get("lift-error", 0) +
                         c.get("compile-error", 0), 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2n2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        for f in r["functions"]:
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness",
                                         "record-artifact"),
                          hex(f["entry"]))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_nonleaf_rest_fully_verified(self):
        # the headline: ALL 70 remaining non-leaf bodies verified
        r = self.reports.get("d2n2-run1")
        f = BUILD / "d2n2_nonleaf_rest.txt"
        if r is None or not f.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {fn["entry"]: fn for fn in r["functions"]}
        nl = hexset(f)
        self.assertEqual(len(nl), STRATA_ROWS["nonleaf_rest"])
        for e in nl:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2n2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[UL_ROWS[0]]["seeds"].items()}
        self.assertEqual(outs["2"], "pass")
        self.assertEqual(outs["3"], "pass")
        for k in ("0", "1"):
            self.assertEqual(outs[k], "untriaged-liveness")
        outs = {k: v["outcome"] for k, v in
                by[UL_ROWS[1]]["seeds"].items()}
        for k in ("0", "1", "2"):
            self.assertEqual(outs[k], "pass")
        self.assertEqual(outs["3"], "untriaged-liveness")
        for e in UL_ROWS:                    # no fail seed anywhere
            self.assertNotIn(
                "fail", {v["outcome"] for v in by[e]["seeds"].values()})

    def test_named_hard_rows_verified(self):
        # float-hinted bodies ride the default path (no FP p-code ops in
        # these bodies); the unresolved-BRANCHIND row and both
        # CALLOTHER (LOCK-family) rows verify 4/4
        r = self.reports.get("d2n2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in (0x6FC33E5B, 0x6FC34085, 0x6FC34008,
                  0x6FC36220, 0x6FC362F0, 0x6FC32BCE):
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        self.assertTrue(by[0x6FC36220]["has_callother"])
        self.assertTrue(by[0x6FC362F0]["has_callother"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2n2-run1")
        j = BUILD / "d2net" / "d2net_pcode.jsonl"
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
        self.assertEqual(len(ops), 36)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2n2-run1"])
        self.assertEqual(len(s1), ENTRIES)
        self.assertEqual(s1, snap(self.reports["d2n2-run2"]))
        # refresh-71: run3 (the cited report) carries the wrapper fold
        # in-place — 2 UL rows re-cite 2 VD (w83-ulfold/d2net-widen2-r1/r2)
        s3 = snap(self.reports["d2n2-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6fc327c0, 0x6fc34250})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))

    def test_probe_budget_stability(self):
        p = BUILD / "d2n2-probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 2)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        for f in prob["functions"]:
            self.assertIn(f["entry"], UL_ROWS)
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero seed lands on a semantic-divergence class at 2x
            # budget: the class stays the budget-edge dead-flag one
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"] +
                             outs["record-artifact"], 0, hex(f["entry"]))
            self.assertEqual(outs["pass"] + outs["untriaged-liveness"],
                             8, hex(f["entry"]))

    def test_combined_corpus_delta(self):
        # CANONICAL_CORPUS_REPORT.md (40 families, 3760 unique rows,
        # d2net-w1's 63 among them) + this lane's 73 rows -> 3833.
        # D2Net module corpus 63 -> 136 (census closure).
        r = self.reports.get("d2n2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL_BEFORE + len(r["functions"]),
                         CANONICAL_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
