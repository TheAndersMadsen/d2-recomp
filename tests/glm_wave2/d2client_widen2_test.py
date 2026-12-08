#!/usr/bin/env python3
"""d2client_widen2_test.py — machinery tests for the D2Client widen round 2
lane (docs/fleet/D2CLIENT_WIDEN2.md): a wide NON-LEAF census band over the
frozen w1 census (the d2client-difftest NEXT, gameexe-widen recipe), 64 NEW
rows disjoint from w1.

Authored synthetic fixtures only (no game bytes, no Ghidra, no compilation
— the corpus run is the explicit opt-in documented in D2CLIENT_WIDEN2.md).
Covers:

  * the widen2 recipe on synthetic census data via scale.select_candidates:
    12 leaf + 52 non-leaf shapes, bounds, chained-exclude disjointness from
    the w1 corpus, determinism;
  * the REAL export-directory facts re-checked on this lane's reflink
    sandbox (ordinal base 10001, 4 code-bearing slots, 1 named export
    "QueryInterface", sha256 == priv) when present;
  * 1.14d provenance: no D2Client.dll in the 1.14d MANIFEST, zero patch.lst
    targets (live rescan when the pack is present);
  * the corpus artifacts under build/glm2-d2client-widen2/ (SKIP when
    absent): selection shapes + w1 disjointness, prepared jsonl ==
    selection, verdict table with `--prefix 20001`, zero-DIVERGED
    invariant + every non-pass row classified (named rows with frozen
    seed pins), op coverage over VERIFIED rows, rerun stability x2
    (verdicts AND per-seed outcomes), and the delta arithmetic vs the
    combined corpus (2349 + 157 + 67 + 64 = 2637).

    python3 tests/glm_wave2/d2client_widen2_test.py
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

BUILD = ROOT / "build/glm2-d2client-widen2"
W1 = ROOT / "build/glm2-d2client-difftest"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4
LEAF_COUNT = 12
NONLEAF_COUNT = 52
ENTRIES = LEAF_COUNT + NONLEAF_COUNT
MAX_INSNS = 200
# combined corpus BEFORE this lane (each landed lane's own doc):
# canonical 21 families (CANONICAL_CORPUS_REPORT.md) + d2win-widen2 NEW
# (D2WIN_WIDEN2.md) + d2cmp-w1 (D2CMP_MODULE_DIFFTEST.md); disjoint by
# construction (distinct PEs / selections).
CANONICAL = {"rows": 2349, "VERIFIED-IDENTICAL": 2257,
             "VERIFIED-DEADFLAG": 47, "UNTRIAGED-LIVENESS": 20,
             "RECORD-ARTIFACT": 22, "DIVERGED": 2, "INCONCLUSIVE": 1,
             "UNSUPPORTED-OPS": 0}
D2WIN_WIDEN2_NEW = {"rows": 157, "VERIFIED-IDENTICAL": 152,
                    "VERIFIED-DEADFLAG": 0, "UNTRIAGED-LIVENESS": 4,
                    "RECORD-ARTIFACT": 1, "DIVERGED": 0,
                    "INCONCLUSIVE": 0, "UNSUPPORTED-OPS": 0}
D2CMP_W1 = {"rows": 67, "VERIFIED-IDENTICAL": 57,
            "VERIFIED-DEADFLAG": 0, "UNTRIAGED-LIVENESS": 6,
            "RECORD-ARTIFACT": 4, "DIVERGED": 0, "INCONCLUSIVE": 0,
            "UNSUPPORTED-OPS": 0}
COMBINED_BEFORE = 2349 + 157 + 67
# the landed run1 verdict table (d2l2-run1, seeds 0-3, --prefix 20001):
# 59 pass + 5 untriaged-liveness, zero DIVERGED — see D2CLIENT_WIDEN2.md.
VERIFIED = 59
NONPASS = {
    0x6FB61770: {"0": "pass", "1": "untriaged-liveness",
                 "2": "pass", "3": "pass"},
    0x6FB00B60: {"0": "pass", "1": "pass",
                 "2": "untriaged-liveness", "3": "pass"},
    0x6FB83E70: {"0": "untriaged-liveness", "1": "inconclusive",
                 "2": "inconclusive", "3": "untriaged-liveness"},
    0x6FADC940: {"0": "untriaged-liveness", "1": "untriaged-liveness",
                 "2": "pass", "3": "untriaged-liveness"},
    0x6FB70CD0: {"0": "pass", "1": "pass",
                 "2": "pass", "3": "untriaged-liveness"},
}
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


def widen2(cen: dict, exclude: set[int]):
    """The widen2 recipe: scale.select_candidates with a 12-leaf base +
    52-slot non-leaf reserve, <= 200 insns, no float, chained exclude."""
    return scale.select_candidates(cen, LEAF_COUNT, MAX_INSNS,
                                   False, 0, exclude, NONLEAF_COUNT, 0)


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 4..200 insns
            fns.append(cfn(0x6FAD1000 + 0x20 * i, 4 + 4 * i))
        for i in range(80):                       # non-leaves 6..200
            fns.append(cfn(0x6FB10000 + 0x20 * i, 6 + 2 * i, leaf=False))
        fns.append(cfn(0x6FB30000, 50, leaf=False,
                       computed_jump=True))       # must stay out
        fns.append(cfn(0x6FB30020, 50, leaf=False,
                       float_insn=3))             # must stay out
        fns.append(cfn(0x6FB30040, 250, leaf=False))   # over the bound
        fns.append(cfn(0x6FB30060, 50, thunk=True, leaf=False))
        return {"functions": fns}                 # the census export shape

    def test_shapes_bounds_and_exclusion(self):
        cen = self._cen()
        w1_like = {0x6FAD1000 + 0x20 * i for i in (0, 1, 2)}
        sel = widen2(cen, w1_like)
        self.assertEqual(len(sel["entries"]), ENTRIES)
        by = {f["entry"]: f for f in cen["functions"]}
        leaves = [e for e in sel["entries"] if by[e]["leaf"]]
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        self.assertEqual(len(leaves), LEAF_COUNT)
        self.assertEqual(len(nonleaves), NONLEAF_COUNT)
        for e in sel["entries"]:
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])
            self.assertLessEqual(f["insns"], MAX_INSNS)
            if not f["leaf"]:
                self.assertFalse(f["computed_jump"])
        self.assertFalse(set(sel["entries"]) & w1_like)
        self.assertEqual(sel["excluded"], len(w1_like))

    def test_deterministic(self):
        cen = self._cen()
        ex = {0x6FAD1000}
        self.assertEqual(widen2(cen, ex)["entries"],
                         widen2(cen, ex)["entries"])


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


class Widen2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l2-run1", "d2l2-run2", "d2l2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_w1_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        leaf = hexset(BUILD / "d2l2_leaf.txt")
        nonleaf = hexset(BUILD / "d2l2_nonleaf.txt")
        self.assertEqual(len(leaf), LEAF_COUNT)
        self.assertEqual(len(nonleaf), NONLEAF_COUNT)
        self.assertFalse(leaf & nonleaf)
        self.assertEqual(leaf | nonleaf, sel)
        if (W1 / "all_entries.txt").exists():
            self.assertFalse(sel & hexset(W1 / "all_entries.txt"))

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], VERIFIED)
        self.assertEqual(c["untriaged-liveness"], ENTRIES - VERIFIED)
        # every non-pass row is UNTRIAGED-LIVENESS under the landed
        # policy — no fail/flags/lift-trap/record-artifact rows at all
        for verdict in ("fail", "flags", "lift-trap", "record-artifact",
                        "lift-error", "compile-error", "driver-error"):
            self.assertEqual(c[verdict], 0, verdict)

    def test_zero_diverged_and_nonpass_classified(self):
        r = self.reports.get("d2l2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED rows anywhere in the corpus
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        # every non-pass row is a named, classified row and its per-seed
        # outcomes match the frozen pins (0x6fb83e70's seeds 1/2 are the
        # documented HL-003 log-length boundary class — see the probe)
        by = {f["entry"]: f for f in r["functions"]}
        for entry, pins in NONPASS.items():
            self.assertIn(entry, by)
            self.assertEqual(by[entry]["verdict"], "untriaged-liveness")
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins, hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l2-run1")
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
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        # 37/39 distinct ops exercised inside VERIFIED rows; the two
        # exceptions (INT_DIV/INT_REM) appear ONLY inside the 5 named
        # classified-UL bodies — 39/39 across the corpus
        self.assertEqual(uncovered, ["INT_DIV", "INT_REM"])
        for op in uncovered:
            self.assertFalse(ops[op] & verified, op)
            self.assertTrue(ops[op] <= ({f["entry"] for f in
                                         r["functions"]}
                                        - verified), op)
        self.assertEqual(len(ops), 39)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2l2-run1"])
        self.assertEqual(s1, snap(self.reports["d2l2-run2"]))
        # refresh-46: run3 (the canonical citation) carries the wrapper
        # fold in-place — the 5 UL rows re-cite 5 VD; run1/run2 stay
        # the frozen pre-fold generation
        s3 = snap(self.reports["d2l2-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6fadc940, 0x6fb00b60, 0x6fb61770,
                                 0x6fb70cd0, 0x6fb83e70})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_class_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual({f["entry"] for f in prob["functions"]}, set(NONPASS))
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        fails = set()
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            # no seed anywhere lands on a lift/driver error class
            self.assertTrue(
                set(outs.values())
                <= {"pass", "untriaged-liveness", "record-artifact",
                    "inconclusive", "fail"}, hex(f["entry"]))
            for k, o in outs.items():
                if o == "fail":
                    fails.add((f["entry"], k))
        # the ONLY fail at doubled budget is the named prefix-boundary
        # placement artifact (see test_probe_boundary_artifacts_named):
        # the same seed is classified at prefix 40000 AND 40002
        self.assertEqual(fails, {(0x6FADC940, "5")})
        # 0x6fb83e70's two run1 INCONCLUSIVE seeds (HL-003 log-length
        # boundary class) resolve to untriaged-liveness at the deeper
        # prefix — named, not re-litigated
        by = {f["entry"]: f for f in prob["functions"]}
        self.assertEqual(
            {v["outcome"] for v in by[0x6FB83E70]["seeds"].values()},
            {"untriaged-liveness"})

    def test_probe_boundary_artifacts_named(self):
        # prefix -> seed -> outcome for 0x6fadc940 across the boundary
        # probes (40001 comes from the all-rows probe-seeds8 run)
        rows: dict[int, dict[str, str]] = {}
        sources = [("probe-seeds8", 0x6FADC940),
                   ("probe-seeds8-pfx20001", 0x6FADC940),
                   ("probe-pfx40000", 0x6FADC940),
                   ("probe-pfx40002", 0x6FADC940)]
        for d, entry in sources:
            p = BUILD / d / "report.json"
            if not p.exists():
                self.skipTest(f"no {d} report (run not done)")
            doc = json.loads(p.read_text())
            f = next(x for x in doc["functions"] if x["entry"] == entry)
            rows[doc["meta"]["prefix"]] = {
                k: v["outcome"] for k, v in f["seeds"].items()}
        # under the LANDED policy (prefix 20001) all 8 seeds stay in
        # {pass, untriaged-liveness} — zero fail at any seed
        self.assertEqual(
            set(rows[20001].values()) - {"pass", "untriaged-liveness"},
            set())
        # seed 5 is classified at prefix 40000 and 40002; the fail
        # verdict exists ONLY at the exact 40001 boundary, and the
        # 40002 run's two flips (seed 3 fail, seed 1 record-artifact)
        # are the same placement class — every flip reverts at +/- 1
        self.assertEqual(rows[40000]["5"], "untriaged-liveness")
        self.assertEqual(rows[40002]["5"], "untriaged-liveness")
        self.assertEqual(rows[40001]["5"], "fail")
        self.assertEqual(rows[40002]["3"], "fail")
        self.assertEqual(rows[40002]["1"], "record-artifact")
        for seed in ("0", "2", "4", "6", "7"):
            self.assertIn(rows[40002][seed], ("pass", "untriaged-liveness"))

    def test_combined_delta(self):
        # delta vs the combined corpus: canonical 2349 (21 families,
        # CANONICAL_CORPUS_REPORT.md) + d2win-widen2 NEW 157
        # (D2WIN_WIDEN2.md) + d2cmp-w1 67 (D2CMP_MODULE_DIFFTEST.md)
        # = 2573 before; + this lane's 64 = 2637 unique rows — zero
        # overlap possible (distinct PEs / selections)
        r = self.reports.get("d2l2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        combined = {k: (CANONICAL[k] + D2WIN_WIDEN2_NEW[k] + D2CMP_W1[k])
                    for k in CANONICAL}
        self.assertEqual(combined["rows"], COMBINED_BEFORE)
        self.assertEqual(COMBINED_BEFORE, 2573)
        c = Counter(f["verdict"] for f in r["functions"])
        combined["rows"] += ENTRIES
        combined["VERIFIED-IDENTICAL"] += c["pass"]
        combined["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        combined["RECORD-ARTIFACT"] += c["record-artifact"]
        combined["DIVERGED"] += c["fail"]
        combined["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(combined["rows"], COMBINED_BEFORE + ENTRIES)
        self.assertEqual(combined["rows"], 2637)
        self.assertEqual(sum(v for k, v in combined.items() if k != "rows"),
                         combined["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
