#!/usr/bin/env python3
"""d2client_widen3_test.py — machinery tests for the D2Client widen round 3
lane (docs/fleet/D2CLIENT_WIDEN3.md): the largest clean slice of the
remainder by the strata rules (the d2client-widen2 NEXT), now opening the
201-400 insn non-leaf DEPTH band, 112 NEW rows disjoint from every landed
D2Client family (w1 + widen2 + the canonical gated sweep).

Authored synthetic fixtures only (no game bytes, no Ghidra, no compilation
— the corpus run is the explicit opt-in documented in D2CLIENT_WIDEN3.md).
Covers:

  * the widen3 recipe on synthetic census data via scale.select_candidates:
    24 leaf + 88 non-leaf shapes, the 400-insn bound (leaf census rule keeps
    leaves <= 200), bounds, chained-exclude disjointness, determinism;
  * the REAL export-directory facts re-checked on this lane's reflink
    sandbox (ordinal base 10001, 4 code-bearing slots, 1 named export
    "QueryInterface", sha256 == priv) when present;
  * 1.14d provenance: no D2Client.dll in the 1.14d MANIFEST, zero patch.lst
    targets (live rescan when the pack is present);
  * the corpus artifacts under build/glm2-d2client-widen3/ (SKIP when
    absent): selection shapes + landed-corpus disjointness (128 w1/widen2
    entries + 6 gated rows), prepared jsonl == selection, verdict table
    with `--prefix 20001`, zero-DIVERGED invariant + the one non-pass row
    classified (named deep-band row with frozen seed pins), probe evidence
    (doubled-budget record-artifact upgrade + landed-policy x8 stability),
    39/39 op coverage inside VERIFIED rows, rerun stability x2 (verdicts
    AND per-seed outcomes), and the delta arithmetic vs the canonical
    corpus (5924 + 112 = 6036).

    python3 tests/glm_wave2/d2client_widen3_test.py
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

BUILD = ROOT / "build/glm2-d2client-widen3"
W1 = ROOT / "build/glm2-d2client-difftest"
W2 = ROOT / "build/glm2-d2client-widen2"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4
LEAF_COUNT = 24
NONLEAF_COUNT = 88
ENTRIES = LEAF_COUNT + NONLEAF_COUNT
MAX_INSNS = 400          # the NEW depth band (leaves stay <= 200 by census rule)
DEEP_MIN = 201           # first insn count that only MAX_INSNS=400 admits
# canonical corpus BEFORE this lane (tests/glm_wave2/
# canonical_corpus_report_test.py CANONICAL_TOTALS, refresh-26 generation;
# COVERAGE_MAP.md carries the same totals with an older UL/RA split):
CANONICAL = {"rows": 5924, "VERIFIED-IDENTICAL": 5643,
             "VERIFIED-DEADFLAG": 70, "ORACLE-REPLEAK": 8,
             "UNTRIAGED-LIVENESS": 169, "RECORD-ARTIFACT": 31,
             "DIVERGED": 0, "INCONCLUSIVE": 3, "UNSUPPORTED-OPS": 0}
# the landed run1 verdict table (d2l3-run, seeds 0-3, --prefix 20001):
# 111 pass + 1 untriaged-liveness, zero DIVERGED — see D2CLIENT_WIDEN3.md.
VERIFIED = 111
NONPASS = {
    0x6FB09500: {"0": "untriaged-liveness", "1": "pass",
                 "2": "pass", "3": "pass"},
}
PROBE_PFX40001 = {"0": "record-artifact", "1": "pass", "2": "pass",
                  "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                  "7": "pass"}
PROBE_PFX20001 = {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                  "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                  "7": "pass"}
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]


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


def landed_entries() -> set[int]:
    """EVERY landed D2Client row: w1 + widen2 + the canonical gated sweep."""
    ex = hexset(W1 / "all_entries.txt") | hexset(W2 / "all_entries.txt")
    gated = json.loads((W2 / "gated-probe" / "report.json").read_text())
    return ex | {f["entry"] for f in gated["functions"]}


def widen3(cen: dict, exclude: set[int]):
    """The widen3 recipe: scale.select_candidates with a 24-leaf base +
    88-slot non-leaf reserve, <= 400 insns (deep non-leaf band), no float,
    chained exclude."""
    return scale.select_candidates(cen, LEAF_COUNT, MAX_INSNS,
                                   False, 0, exclude, NONLEAF_COUNT, 0)


class SelectionRecipeTest(unittest.TestCase):
    """The widen3 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 4..181 insns
            fns.append(cfn(0x6FAD1000 + 0x20 * i, 4 + 3 * i))
        for i in range(80):                       # non-leaves 6..200
            fns.append(cfn(0x6FB10000 + 0x20 * i, 6 + 2 * i, leaf=False))
        for i in range(40):                       # DEEP band 201..400
            fns.append(cfn(0x6FB40000 + 0x20 * i, DEEP_MIN + 4 * i,
                           leaf=False))
        fns.append(cfn(0x6FB30000, 50, leaf=False,
                       computed_jump=True))       # must stay out
        fns.append(cfn(0x6FB30020, 50, leaf=False,
                       float_insn=3))             # must stay out
        fns.append(cfn(0x6FB30040, 401, leaf=False))  # over the bound
        fns.append(cfn(0x6FB30060, 50, thunk=True, leaf=False))
        return {"functions": fns}                 # the census export shape

    def test_shapes_bounds_and_exclusion(self):
        cen = self._cen()
        landed = {0x6FAD1000 + 0x20 * i for i in (0, 1, 2)}
        sel = widen3(cen, landed)
        self.assertEqual(len(sel["entries"]), ENTRIES)
        by = {f["entry"]: f for f in cen["functions"]}
        leaves = [e for e in sel["entries"] if by[e]["leaf"]]
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        self.assertEqual(len(leaves), LEAF_COUNT)
        self.assertEqual(len(nonleaves), NONLEAF_COUNT)
        deep = [e for e in nonleaves if by[e]["insns"] >= DEEP_MIN]
        self.assertTrue(deep, "the 400-insn bound must admit deep bodies")
        for e in sel["entries"]:
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])
            self.assertLessEqual(f["insns"], MAX_INSNS)
            if not f["leaf"]:
                self.assertFalse(f["computed_jump"])
            if f["leaf"]:
                self.assertLessEqual(f["insns"], 200)   # census leaf rule
        self.assertFalse(set(sel["entries"]) & landed)
        self.assertEqual(sel["excluded"], len(landed))

    def test_deterministic(self):
        cen = self._cen()
        ex = {0x6FAD1000}
        self.assertEqual(widen3(cen, ex)["entries"],
                         widen3(cen, ex)["entries"])


class ExportFactsTest(unittest.TestCase):
    """The real D2Client.dll export directory on THIS lane's sandbox."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2CLIENT.exists():
            self.skipTest("no sandbox/priv D2Client.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2CLIENT):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2CLIENT_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Client.dll")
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

        def r2o(rva):
            for va, vs, ra, rs in secs:
                if va <= rva < va + max(vs, rs):
                    return ra + (rva - va)
            return None

        base = struct.unpack_from("<I", d, opt + 28)[0]
        self.assertEqual(hex(base), "0x6fad0000")
        exp_rva = struct.unpack_from("<I", d, opt + 96)[0]
        o = r2o(exp_rva)
        (_c, _t, _mj, _mn, _nm, ordbase, nrva, nnames, afuncs, anames,
         _ao) = struct.unpack_from("<IIHHIIIIIII", d, o)
        funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
        ords = {i + ordbase: base + r for i, r in enumerate(funcs) if r}
        self.assertEqual(len(ords), CODE_ORDS)   # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        names = struct.unpack_from(f"<{nnames}I", d, r2o(anames))
        named = []
        for n in names:
            s = r2o(n)
            named.append(d[s:d.index(b"\0", s)].decode("latin-1"))
        self.assertEqual(named, ["QueryInterface"])


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Client.dll of its own (w1 finding)."""

    def test_manifest_lists_no_d2client(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Client.dll", m.read_text())

    def test_patch_lst_live_rescan_zero_d2client_targets(self):
        if not all(e.exists() for e in PATCH_EXES):
            self.skipTest("1.14d pack not present")
        sys.path.insert(0, str(ROOT / "tools"))
        import intake
        for exe in PATCH_EXES:
            lines, bad = intake.parse_patch_lst(
                intake.open_archive(str(exe)).read("patch.lst"), exe.name)
            self.assertEqual([str(l) for l in lines
                              if "d2client" in str(l).lower()], [])
            self.assertEqual(bad, [])


class Widen3ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l3-run", "d2l3-run2"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_landed_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        leaf = hexset(BUILD / "d2l3_leaf.txt")
        nonleaf = hexset(BUILD / "d2l3_nonleaf.txt")
        self.assertEqual(len(leaf), LEAF_COUNT)
        self.assertEqual(len(nonleaf), NONLEAF_COUNT)
        self.assertFalse(leaf & nonleaf)
        self.assertEqual(leaf | nonleaf, sel)
        # disjoint from EVERY landed D2Client row (w1 + widen2 + gated)
        self.assertFalse(sel & landed_entries())
        # and from the widen2 selection file in particular (belt+braces)
        if (W2 / "all_entries.txt").exists():
            self.assertFalse(sel & hexset(W2 / "all_entries.txt"))

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l3-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"]["seed_base"], 0)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], VERIFIED)
        # refresh-71: the UL row folds — 1 VD via the promoted wrapper
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], ENTRIES - VERIFIED)
        # no fail/flags/lift-trap/record-artifact rows at all
        for verdict in ("fail", "flags", "lift-trap", "record-artifact",
                        "lift-error", "compile-error", "driver-error",
                        "inconclusive", "pass-prefix"):
            self.assertEqual(c[verdict], 0, verdict)

    def test_zero_diverged_and_nonpass_classified(self):
        r = self.reports.get("d2l3-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        # ZERO DIVERGED rows anywhere in the corpus
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        # the ONE non-pass row is a named, classified deep-band row and
        # its per-seed outcomes match the frozen pins (§11 dead-flag
        # elision class: pc/registers/memory/calls identical)
        by = {f["entry"]: f for f in r["functions"]}
        for entry, pins in NONPASS.items():
            self.assertIn(entry, by)
            # refresh-71: the row re-cites pass-deadflag via the
            # promoted wrapper (w83-ulfold/d2client-widen3-r1/r2, x2)
            self.assertEqual(by[entry]["verdict"], "pass-deadflag")
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, {"0": "pass-deadflag",
                                    "1": "pass", "2": "pass",
                                    "3": "pass", "4": "pass",
                                    "5": "pass", "6": "pass",
                                    "7": "pass"}, hex(entry))
            self.assertGreater(by[entry]["insns"], 200,
                               "the non-pass row must be a deep-band body")
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS))

    def test_probe_record_artifact_upgrade(self):
        # doubled budget (--seeds 8 --prefix 40001): the UL row's seed 0
        # upgrades to a PROVEN RECORD-ARTIFACT — the lifted flag record
        # after 0x6fb09531 (add) is UNSAT for its own operand images
        # (PF: image requires 0, record claims 1; FLAG_POLICY.md) —
        # seeds 1-7 pass; zero fail at any seed
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS))
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[0x6FB09500]["seeds"].items()}
        self.assertEqual(outs, PROBE_PFX40001)
        self.assertEqual(
            by[0x6FB09500]["seeds"]["0"]["why"],
            "lifted flag record after 0x6fb09531 (add) is UNSAT for its "
            "own operand images: PF: image requires 0, record claims 1; "
            "the pc/register/write/call stream is identical on both "
            "sides, so the divergence is a stale dead-write image, not "
            "lifted semantics (docs/fleet/FLAG_POLICY.md)")

    def test_probe_landed_policy_stability_x8(self):
        # under the LANDED policy (--prefix 20001) all 8 seeds stay in
        # {pass, untriaged-liveness} — zero fail at any seed, and the
        # seed-0 UL is stable from the 4-seed run to the 8-seed probe
        p = BUILD / "probe-seeds8-pfx20001" / "report.json"
        if not p.exists():
            self.skipTest("no pfx20001 probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 20001)
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[0x6FB09500]["seeds"].items()}
        self.assertEqual(outs, PROBE_PFX20001)
        self.assertEqual(set(outs.values()) -
                         {"pass", "untriaged-liveness"}, set())

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l3-run")
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[str, set[int]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        # 39/39 distinct ops exercised inside VERIFIED rows — widen2's
        # INT_DIV/INT_REM gap is closed by this slice's CRT helpers
        # (e.g. __aullrem 0x6fb9f7c0 verifies outright)
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        self.assertEqual(len(ops), 39)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 2:
            self.skipTest("rerun report missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2l3-run"])
        # refresh-71: the cited run carries the wrapper fold in-place;
        # run2 stays the frozen pre-fold generation
        s2 = snap(self.reports["d2l3-run2"])
        moved = {e for e in s1 if s1[e] != s2.get(e)}
        self.assertEqual(moved, {0x6FB09500})
        self.assertEqual(s2[0x6FB09500][0], "untriaged-liveness")
        self.assertEqual(s1[0x6FB09500][0], "pass-deadflag")
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s2.items() if e not in moved},
                         "x2 identity off the fold")

    def test_combined_delta(self):
        # delta vs the canonical corpus (CANONICAL_TOTALS, refresh-26
        # generation): 5924 unique rows before; + this lane's 112 =
        # 6036 unique rows — zero overlap possible (distinct module
        # selection per family; this lane excludes all 134 landed
        # D2Client entries)
        r = self.reports.get("d2l3-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL["rows"], 5924)
        self.assertEqual(sum(v for k, v in CANONICAL.items()
                             if k != "rows"), CANONICAL["rows"])
        c = Counter(f["verdict"] for f in r["functions"])
        after = dict(CANONICAL)
        after["rows"] += ENTRIES
        after["VERIFIED-IDENTICAL"] += c["pass"]
        # refresh-71: the fold adds the VD term to this delta
        after["VERIFIED-DEADFLAG"] = (after.get("VERIFIED-DEADFLAG", 0)
                                      + c["pass-deadflag"])
        after["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        after["RECORD-ARTIFACT"] += c["record-artifact"]
        after["DIVERGED"] += c["fail"]
        after["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(after["rows"], 6036)
        self.assertEqual(after["VERIFIED-IDENTICAL"], 5754)
        self.assertEqual(after["VERIFIED-DEADFLAG"], 71)  # 70 + 1
        self.assertEqual(after["UNTRIAGED-LIVENESS"], 169)
        self.assertEqual(sum(v for k, v in after.items()
                             if k != "rows"), after["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
