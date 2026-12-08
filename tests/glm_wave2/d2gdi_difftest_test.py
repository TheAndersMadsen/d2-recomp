#!/usr/bin/env python3
"""d2gdi_difftest_test.py — machinery tests for the twelfth-module difftest
lane (docs/fleet/D2GDI_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Gdi.dll (`d2gdi-w1`, 42 NEW rows — the graphics-
abstraction module: palette/surface/clip helpers, directly adjacent to
the landed render vertical).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GDI_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, strata shapes, determinism — including the d2gdi sizing note
    (nonleaf raised 8 -> 14; a 4-ordinal module needs the deeper stratum
    to clear the >=40-row bar);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6f890000, ordinal base 10000, exactly 4
    slots ALL code-bearing, zero named exports, zero empty slots, zero
    aliases, ALL ordinals census-backed) when the sandbox copy is
    present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Gdi.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Gdi target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2gdi-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 39/3/0 at `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero DIVERGED at all; the
    three non-pass rows are the named budget-edge classes) and the
    doubled-budget probe pins.

    python3 tests/glm_wave2/d2gdi_difftest_test.py

Scratch: build/glm2-d2gdi-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2gdi-difftest"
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
IMAGE_BASE = 0x6F890000
ORD_BASE = 10000
CODE_ORDS = 4               # exactly 4 export slots, ALL code-bearing
UNIQUE_CODE_VAS = 4         # zero aliases
ENTRIES = 42                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 2, "ord_call": 2, "small": 12, "medium": 12,
               "nonleaf": 14}
# the three non-pass rows (D2GDI_MODULE_DIFFTEST.md) — all budget-edge
# (no trace divergence; zero DIVERGED anywhere):
UL_ROWS = (0x6F895F50,      # medium — s2 RA shr @0x6f895f6d, s3 UL prefix
           0x6F896240,      # small — 24-insn prefix dead-flag class
           0x6F895020)      # medium — RA cmp @0x6f895021 seeds 0/2/3
RECORD_PRODUCERS = {0x6F895F50: 0x6F895F6D,   # shr
                    0x6F895020: 0x6F895021}   # cmp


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
    (mirrors build/glm2-d2gdi-difftest/select_d2gdi.py)."""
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


def pick_strata(cen: dict, ords: dict[int, int]):
    """The d2gdi-w1 recipe: exhaustive ordinal strata (ALL census-leaf
    ordinals + ALL remaining code ordinals — the module exports only 4
    slots), then small/medium census strata and the RAISED nonleaf
    stratum (14) — chained excludes, deterministic (select_d2gdi.py's
    logic on any census; no priors — D2Gdi is the corpus's twelfth
    module, first selection)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"] and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]],
                    len([f for f in rows if not f["leaf"]]))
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
                    if f["entry"] not in used], 14)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 3..90 insns
            fns.append(cfn(0x6F8A0000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6F8B0000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # the real shape: 2 leaf + 2 non-leaf code ordinals
        return {ORD_BASE: 0x6F890000,
                ORD_BASE + 1: 0x6F8A1000,
                ORD_BASE + 2: 0x6F8B1000,
                ORD_BASE + 3: 0x6F890100}

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o in (ORD_BASE, ORD_BASE + 3):
                cen[va] = cfn(va, 2 + o % 40)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 190, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 2)
        self.assertEqual(len(sel["ord_call"]), 2)   # exhaustive
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 14)   # the sizing note
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertGreaterEqual(len(flat), 40)            # the lane bar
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
        picked = set(sel["ord_leaf"]) | set(sel["ord_call"])
        self.assertEqual(picked, set(self._ords().values()))  # exhaustive

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Gdi.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GDI.exists():
            self.skipTest("no sandbox/priv D2Gdi.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GDI):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GDI_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Gdi.dll (run not done)")
        data = SANDBOX.read_bytes()
        ords = export_ords(data)
        self.assertEqual(len(ords), CODE_ORDS)    # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        self.assertEqual(len(set(ords.values())), UNIQUE_CODE_VAS)
        # zero named exports: NumberOfNames field is 0
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", data, sec0 + 8)
        o = ra + (struct.unpack_from("<I", data, opt + 96)[0] - va)
        nnames, afuncs = struct.unpack_from("<II", data, o + 24)
        self.assertEqual(nnames, 0)
        funcs = struct.unpack_from(f"<{CODE_ORDS}I", data,
                                   afuncs - va + ra)
        self.assertEqual(sum(1 for r in funcs if r), CODE_ORDS)
        self.assertEqual(
            struct.unpack_from("<I", data, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Gdi.dll of its own."""

    def test_manifest_lists_no_d2gdi(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Gdi.dll", m.read_text())

    def test_patch_lst_has_zero_d2gdi_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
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


class D2GdiW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2g1-run1", "d2g1-run2", "d2g1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2g1_ord_leaf.txt", "d2g1_ord_call.txt",
                  "d2g1_small.txt", "d2g1_medium.txt", "d2g1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:      # every stratum list is unique VAs
                self.assertEqual(len(hexset(BUILD / s)), rows[s[5:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2gdi" / "d2gdi_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2g1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 39)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2g1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
        # and the non-pass rows are exactly the three named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2g1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # each UL row: at least one prefix dead-flag seed, no fail seed
        for e in UL_ROWS:
            outs = {k: v["outcome"]
                    for k, v in by[e]["seeds"].items()}
            self.assertNotIn("fail", outs.values())
            self.assertTrue({"untriaged-liveness",
                             "record-artifact"} & set(outs.values()), hex(e))
        # 0x6f895f50: s2 carries the shr record, s3 the prefix class
        outs = {k: v["outcome"] for k, v in by[0x6F895F50]["seeds"].items()}
        self.assertEqual(outs["2"], "record-artifact")
        self.assertIn("pass", outs.values())
        self.assertIn(f"{RECORD_PRODUCERS[0x6F895F50]:#x}",
                      by[0x6F895F50]["seeds"]["2"]["why"])
        self.assertIn("UNSAT", by[0x6F895F50]["seeds"]["2"]["why"])
        # 0x6f896240: the tiny 24-instruction prefix window (named in doc)
        self.assertIn("24 instructions",
                      by[0x6F896240]["seeds"]["0"]["why"])
        # 0x6f895020: every record seed names the SAME cmp producer
        for k, v in by[0x6F895020]["seeds"].items():
            if v["outcome"] == "record-artifact":
                self.assertIn(f"{RECORD_PRODUCERS[0x6F895020]:#x}",
                              v["why"], f"seed {k}")

    def test_ordinal_surface_fully_verified(self):
        """The module's COMPLETE 4-ordinal export surface passes."""
        r = self.reports.get("d2g1-run1")
        j = BUILD / "selection.json"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        ords = json.loads(j.read_text())["ordinal_rows"]
        self.assertEqual(len(ords), CODE_ORDS)
        for row in ords:
            self.assertEqual(by[row["entry"]], "pass",
                             f"ord {row['ord']} {row['entry']:#x}")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2g1-run1")
        j = BUILD / "d2gdi" / "d2gdi_pcode.jsonl"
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
        self.assertEqual(len(ops), 40)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2g1-run1"])
        self.assertEqual(s1, snap(self.reports["d2g1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 3 UL rows re-cite via the promoted
        # wrapper; run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["d2g1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f895020, 0x6f895f50, 0x6f896240})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 3)
        r1 = {f["entry"]: f for f in
              self.reports["d2g1-run1"]["functions"]}
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero seed lands on a semantic-divergence class at 2x budget
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            for k, v in f["seeds"].items():
                if v["outcome"] == "record-artifact":
                    self.assertIn(
                        f"{RECORD_PRODUCERS[f['entry']]:#x}", v["why"])
            # 0x6f896240 keeps its run1 seeds 0-3 exactly
            if f["entry"] == 0x6F896240:
                for k in ("0", "1", "2", "3"):
                    self.assertEqual(
                        f["seeds"][k]["outcome"],
                        r1[f["entry"]]["seeds"][k]["outcome"])

    def test_combined_corpus_delta(self):
        # canonical 21-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed d2cmp-w1 family = 2416 unique rows before
        # this lane; +42 -> 2458. D2Gdi module corpus 0 -> 42 (39 V /
        # 3 UL / 0 RA / 0 D).
        r = self.reports.get("d2g1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2349 + 67 + len(r["functions"]), 2458)


if __name__ == "__main__":
    unittest.main(verbosity=2)
