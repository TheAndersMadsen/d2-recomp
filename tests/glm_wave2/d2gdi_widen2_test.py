#!/usr/bin/env python3
"""d2gdi_widen2_test.py — machinery tests for the D2Gdi census-body
widening lane (docs/fleet/D2GDI_WIDEN2.md): the same-lane successor to
the landed twelfth-module corpus (d2gdi-w1, 42 rows) that extends
D2Gdi.dll into the CENSUS-BODY pool (`d2gdi-w2`, 72 NEW rows — the
entire remaining non-thunk census; the module's non-thunk census CLOSES
at 114/114 when the families are unioned).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GDI_WIDEN2.md). Covers:

  * the widen recipe on synthetic census data: chained exclusion over
    the w1 picks, exhaustive remainder strata (float_cen / cen_leaf /
    cen_nonleaf), disjointness, determinism, the >=40-row bar — and
    the w2 float-question shape (a float-hinted census body carries
    zero FLOAT_* p-code ops in the flat export; the census hint is
    mnemonic-conservative);
  * the REAL module facts (stdlib PE walk + fresh census vs the
    recorded facts: sha256 8a630729… == priv, 132 functions / 18
    thunks / 30 non-thunk leaves, 114/114 closure with w1, 18 thunks
    excluded by design) when the artifacts are present;
  * 1.14d provenance: no D2Gdi.dll in the 1.14d MANIFEST and zero
    D2Gdi patch.lst targets in either 1.14d installer (pinned scan;
    live re-parse when the pack is present);
  * the corpus artifacts under build/glm2-d2gdi-widen2/ (SKIP when
    absent): selection shapes and w1 disjointness, prepared jsonl ==
    selection, verdict table 70/2/0 at `--prefix 20001`, the
    zero-unexplained-DIVERGED invariant (zero DIVERGED, zero
    record-artifact, zero lift-traps anywhere), the two named
    non-pass rows' per-seed dead-flag pins, op-type coverage 36/36
    over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), the doubled-budget probe pins and the canonical delta
    3760 -> 3832.

    python3 tests/glm_wave2/d2gdi_widen2_test.py
"""
from __future__ import annotations

import json
import shutil
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-d2gdi-widen2"
W1 = ROOT / "build/glm2-d2gdi-difftest"
SANDBOX = BUILD / "sandbox/D2Gdi.dll"
PRIV_D2GDI = ROOT / "priv/game/1.14b/PC-100x/D2Gdi.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2GDI_SHA256 = (
    "8a63072935d74b4a783985deabe3756ea4c048b3a5a481be01bce1b1e102840e")
NONTHUNK_CENSUS = 114        # 132 census functions - 18 thunks
W1_ROWS = 42                 # the landed first stratum
W2_ROWS = 72                 # this lane: the entire remainder
STRATA_ROWS = {"float_cen": 2, "cen_leaf": 3, "cen_nonleaf": 67}
REMAINING_POOLS = {"remaining_float": 2, "remaining_leaf": 3,
                   "remaining_nonleaf": 67, "remaining_total": 72,
                   "w1_picked": W1_ROWS, "nonthunk_census": NONTHUNK_CENSUS,
                   "thunks_excluded_by_design": 18}
# the two non-pass rows (D2GDI_WIDEN2.md) — both census-leaf 231-insn
# bodies, both the named budget-edge dead-flag class (zero trace
# divergence, zero DIVERGED anywhere):
UL_ROWS = (0x6F894930, 0x6F8967F0)
# run1 per-seed outcome pins (seeds 0-3):
RUN1_SEEDS = {0x6F894930: {"0": "untriaged-liveness", "1": "pass",
                           "2": "pass", "3": "untriaged-liveness"},
              0x6F8967F0: {"0": "untriaged-liveness", "1": "pass",
                           "2": "pass", "3": "pass"}}
CANONICAL_ROWS = 3760        # CANONICAL_CORPUS_REPORT.md (40 families)
COMBINED_AFTER = 3832        # canonical + d2gdi-w2 (zero w1 overlap)


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry,
            "size": insns * 3, "insns": insns, "thunk": thunk,
            "calls": 0 if leaf else 1, "callind": not leaf,
            "computed_jump": False, "out_jump": False,
            "float_insn": float_insn, "leaf": leaf}


def hexset(path: Path) -> set[int]:
    return {int(x, 16) for x in path.read_text().split()}


def pick_w2(cen: dict, w1: set[int]):
    """The d2gdi-w2 recipe (select_d2gdi_w2.py's logic on any census):
    the ENTIRE remaining non-thunk census beyond `w1`, in three
    exhaustive strata; thunks stay excluded by design."""
    def remaining(want_leaf, want_float):
        return sorted(e for e, f in cen.items()
                      if not f["thunk"] and f["leaf"] is want_leaf
                      and bool(f["float_insn"]) is want_float
                      and not f["computed_jump"] and e not in w1)
    return {"float_cen": remaining(True, True) + remaining(False, True),
            "cen_leaf": remaining(True, False),
            "cen_nonleaf": remaining(False, False)}


class SelectionRecipeTest(unittest.TestCase):
    """The widen recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(50):                       # non-thunk leaves
            fns.append(cfn(0x6F8A0000 + 0x40 * i, 3 + i,
                           float_insn=1 if i == 40 else 0))
        for i in range(50):                       # non-thunk non-leaves
            fns.append(cfn(0x6F8B0000 + 0x40 * i, 5 + 5 * i, leaf=False,
                           float_insn=1 if i == 10 else 0))
        for i in range(6):                        # thunks, excluded by design
            fns.append(cfn(0x6F8C0000 + 0x40 * i, 1, leaf=False, thunk=True))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _w1(cen):
        """A w1-shaped pick: non-thunk, NON-FLOAT bodies only (the real
        w1 recipe dropped float hints from every stratum)."""
        return sorted(e for e, f in cen.items()
                      if not f["thunk"] and not f["float_insn"]
                      and (e // 0x40) % 9 == 0)

    def test_exhaustive_remainder_shapes(self):
        cen = self._cen()
        w1 = set(self._w1(cen))
        sel = pick_w2(cen, w1)
        self.assertEqual(len(sel["float_cen"]), 2)    # 1 leaf + 1 nonleaf
        all_f = [f for e, f in cen.items()
                 if f["float_insn"] and not f["thunk"]]
        self.assertEqual(set(sel["float_cen"]),
                         {f["entry"] for f in all_f})
        self.assertEqual(set(sel["cen_leaf"]),
                         {e for e, f in cen.items() if f["leaf"]
                          and not f["thunk"] and not f["float_insn"]
                          and e not in w1})
        self.assertEqual(set(sel["cen_nonleaf"]),
                         {e for e, f in cen.items() if not f["leaf"]
                          and not f["thunk"] and not f["float_insn"]
                          and e not in w1})
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertFalse(set(flat) & w1)                  # chained exclude
        self.assertFalse({e for e in flat if cen[e]["thunk"]})
        nonthunk = {e for e, f in cen.items() if not f["thunk"]}
        self.assertEqual(len(flat), len(nonthunk) - len(w1))  # remainder

    def test_closure_and_bar(self):
        """w1 + w2 partition the non-thunk census; w2 clears the bar."""
        cen = self._cen()
        w1 = set(self._w1(cen))
        flat = {e for v in pick_w2(cen, w1).values() for e in v}
        nonthunk = {e for e, f in cen.items() if not f["thunk"]}
        self.assertEqual(w1 | flat, nonthunk)             # 114/114 shape
        self.assertGreaterEqual(len(flat), 40)            # the lane bar

    def test_deterministic(self):
        cen = self._cen()
        w1 = set(self._w1(cen))
        self.assertEqual(pick_w2(cen, w1), pick_w2(cen, w1))

    def test_float_hint_needs_no_float_ops(self):
        """The w2 float-question shape: a float-hinted census body may
        carry ZERO FLOAT_* p-code ops (mnemonic-conservative hint —
        the x87 control/status class); the flat export decides."""
        cen = self._cen()
        hinted = [e for e, f in cen.items()
                  if f["float_insn"] and not f["thunk"]]
        self.assertEqual(len(hinted), 2)
        # the exported p-code (authored stand-in) decides: zero FLOAT_*
        ops = [{"op": "COPY", "pc": hinted[0]},
               {"op": "INT_ADD", "pc": hinted[1]}]
        self.assertEqual(sum(1 for o in ops if "FLOAT" in o["op"]), 0)


class ModuleFactsTest(unittest.TestCase):
    """The real D2Gdi.dll facts (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GDI.exists():
            self.skipTest("no sandbox/priv D2Gdi.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GDI):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GDI_SHA256,
                f"{p} bytes changed")

    def test_export_directory_unchanged_from_w1(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Gdi.dll (run not done)")
        data = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", data, sec0 + 8)
        o = ra + (struct.unpack_from("<I", data, opt + 96)[0] - va)
        (_c, _ts, _mj, _mn, _nm, _ob, nrva, nnames, afuncs, _an, _ao) = \
            struct.unpack_from("<IIHHIIIIIII", data, o)
        self.assertEqual(nnames, 0)                    # zero named exports
        self.assertEqual(nrva, 4)                      # 4 slots, as in w1
        self.assertEqual(
            struct.unpack_from("<I", data, opt + 28)[0], 0x6F890000)

    def test_fresh_census_matches_w1_facts(self):
        c = BUILD / "d2w2_census.json"
        if not c.exists():
            self.skipTest("no fresh census (run not done)")
        doc = json.loads(c.read_text())
        self.assertEqual(doc["function_count"], 132)
        self.assertEqual(doc["thunk_count"], 18)
        nonthunk = [f for f in doc["functions"] if not int(f["thunk"])]
        self.assertEqual(len(nonthunk), NONTHUNK_CENSUS)
        leaves = [f for f in nonthunk if int(f["leaf"])]
        self.assertEqual(len(leaves), 30)
        hinted = sorted((hex(f["entry"]), int(f["float_insn"]))
                        for f in nonthunk if int(f["float_insn"]))
        self.assertEqual(hinted, [("0x6f89453b", 6), ("0x6f894765", 3)])

    def test_modulewide_zero_float_pcode_ops(self):
        """The float question CLOSES: zero FLOAT_* ops module-wide."""
        j = BUILD / "d2gdiw2" / "d2gdiw2_pcode.jsonl"
        j1 = W1 / "d2gdi" / "d2gdi_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        for path, label in ((j, "w2"), (j1, "w1") if j1.exists() else ()):
            if not path:
                continue
            n = 0
            for l in path.read_text().splitlines():
                f = json.loads(l)
                n += sum(1 for o in f["ops"] if "FLOAT" in o["op"])
            self.assertEqual(n, 0, f"{label}: float p-code ops exist")


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Gdi.dll of its own."""

    def test_manifest_lists_no_d2gdi(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Gdi.dll", m.read_text())

    def test_patch_lst_pinned_scan(self):
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        scan = json.loads(PROVENANCE.read_text())[
            "one14d_provenance"]["patch_lst_scan"]
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2gdi_targets"], [], tag)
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
                              if "d2gdi" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2GdiW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2w2-run1", "d2w2-run2", "d2w2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def _selection(self):
        f = BUILD / "selection.json"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        return json.loads(f.read_text())

    def test_selection_shapes_and_w1_disjointness(self):
        sel = self._selection()
        self.assertEqual(sel["module"], "d2gdi-w2")
        self.assertEqual(sel["pools"], REMAINING_POOLS)
        strata = {k: set(v) for k, v in sel["strata"].items()}
        self.assertEqual({k: len(v) for k, v in strata.items()}, STRATA_ROWS)
        flat = [e for v in strata.values() for e in v]
        self.assertEqual(len(flat), W2_ROWS)
        self.assertEqual(len(set(flat)), W2_ROWS)          # unique VAs
        w1 = hexset(W1 / "all_entries.txt") if (W1 / "all_entries.txt") \
            .exists() else set()
        if w1:
            self.assertFalse(set(flat) & w1)               # zero overlap
        # census facts behind the pools
        cen = {f["entry"]: f for f in json.loads(
            (BUILD / "d2w2_census.json").read_text())["functions"]}
        for e in strata["float_cen"]:
            self.assertTrue(int(cen[e]["float_insn"]))
        for e in strata["cen_leaf"]:
            self.assertTrue(int(cen[e]["leaf"]))
            self.assertFalse(int(cen[e]["float_insn"]))
        for e in strata["cen_nonleaf"]:
            self.assertFalse(int(cen[e]["leaf"]))
            self.assertFalse(int(cen[e]["float_insn"]))
        self.assertFalse({e for e in flat if int(cen[e]["thunk"])})
        # 114/114 closure with w1
        nonthunk = {e for e, f in cen.items() if not int(f["thunk"])}
        self.assertEqual(set(flat) | w1, nonthunk)

    def test_strata_files_match_selection(self):
        sel = self._selection()
        for name, entries in sel["strata"].items():
            f = BUILD / f"d2w2_{name}.txt"
            if not f.exists():
                self.skipTest(f"no stratum file {name}")
            self.assertEqual(hexset(f), set(entries))

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2gdiw2" / "d2gdiw2_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = self._selection()
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns},
                         {e for v in sel["strata"].values() for e in v})

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W2_ROWS)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 70)
        self.assertEqual(c["untriaged-liveness"], 2)
        for v in ("record-artifact", "fail", "flags", "lift-trap",
                  "lift-error", "compile-error", "inconclusive",
                  "driver-error", "pass-prefix"):
            self.assertEqual(c[v], 0, v)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        for f in r["functions"]:
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_per_stratum_verdicts(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        sel = self._selection()
        self.assertEqual(
            Counter(by[e] for e in sel["strata"]["float_cen"]),
            {"pass": 2})                      # the float stratum PASSES
        self.assertEqual(
            Counter(by[e] for e in sel["strata"]["cen_nonleaf"]),
            {"pass": 67})                     # the wide remainder PASSES
        c = Counter(by[e] for e in sel["strata"]["cen_leaf"])
        self.assertEqual(c["pass"], 1)
        self.assertEqual(c["untriaged-liveness"], 2)

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in UL_ROWS:
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertNotIn("fail", outs.values())
            for k, want in RUN1_SEEDS[e].items():
                self.assertEqual(outs[k], want, f"{hex(e)} seed {k}")
            why = next(v.get("why", "") for v in by[e]["seeds"].values()
                       if v["outcome"] == "untriaged-liveness")
            self.assertIn("dead flag writes", why)
            self.assertIn("identical throughout", why)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2w2-run1")
        j = BUILD / "d2gdiw2" / "d2gdiw2_pcode.jsonl"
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
        big = max((f for f in r["functions"] if f["verdict"] == "pass"),
                  key=lambda f: f["ops"])
        self.assertEqual(big["entry"], 0x6F8950C2)     # 1,844 ops
        self.assertGreater(big["ops"], 1800)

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
        # refresh-71: run3 (the cited report) carries the wrapper fold
        # in-place — 2 UL rows re-cite 2 VD (w83-ulfold/d2gdi-widen2-r1/r2)
        s3 = snap(self.reports["d2w2-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f894930, 0x6f8967f0})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(UL_ROWS))
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"] + outs["record-artifact"],
                             0, hex(f["entry"]))
            self.assertEqual(outs["untriaged-liveness"] + outs["pass"], 8)
            for k in ("0", "1", "2", "3"):     # run1 seeds byte-stable
                self.assertEqual(
                    f["seeds"][k]["outcome"], RUN1_SEEDS[f["entry"]][k],
                    f"{hex(f['entry'])} probe seed {k}")

    def test_canonical_delta(self):
        # canonical 40-family denominator (CANONICAL_CORPUS_REPORT.md)
        # + this lane's 72 NEW rows (zero w1 overlap) -> 3832.
        r = self.reports.get("d2w2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W2_ROWS)
        self.assertEqual(CANONICAL_ROWS + W2_ROWS, COMBINED_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
