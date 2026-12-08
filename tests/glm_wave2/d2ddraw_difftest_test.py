#!/usr/bin/env python3
"""d2ddraw_difftest_test.py — machinery tests for the fourteenth-module difftest
lane (docs/fleet/D2DDRAW_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2DDraw.dll (`d2ddraw-w1`, 54 NEW rows — the DirectDraw
wrapper module: surface management, blit, display-mode helpers).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2DDRAW_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: the SINGLE-EXPORT
    collapse (D2DDraw.dll exports exactly one slot — ordinal 10000 — so
    the proven ordinal-leaf/ordinal-call strata reduce to the complete
    eligible export surface), the no-float rule, chained-exclude
    disjointness, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6f8e0000, ordinal base 10000, ONE slot / zero
    named exports at VA 0x6f8e1000) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2DDraw.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2DDraw target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2ddraw-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 49/5/0/0 with `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap/
    inconclusive anywhere in run 1; the 5 non-pass rows are the named
    budget-edge dead-flag class) and the doubled-budget probe pins.

    python3 tests/glm_wave2/d2ddraw_difftest_test.py

Scratch: build/glm2-d2ddraw-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2ddraw-difftest"
SANDBOX = BUILD / "sandbox/D2DDraw.dll"
PRIV_PE = ROOT / "priv/game/1.14b/PC-100x/D2DDraw.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2DDRAW_SHA256 = (
    "718754ff75cd81f506ede297cf0fb96aa95d663952464f467c2e66a7c49104c4")
IMAGE_BASE = 0x6F8E0000
ORD_BASE = 10000
EXPORT_SLOTS = 1           # zero empty, zero named
CODE_ORDS = 1              # ord 10000 == VA 0x6f8e1000
SINGLE_EXPORT_VA = 0x6F8E1000
ENTRIES = 54               # unique bodies in the corpus
STRATA_ROWS = {"ordinal": 1, "leaf": 38, "nonleaf": 15}
# the 5 non-pass rows (D2DDRAW_MODULE_DIFFTEST.md): ALL untriaged-liveness,
# the budget-edge dead-flag class (LIFTER.md §11)
UL_ROWS = {
    0x6F8E3A40: {"0": "pass", "1": "pass", "2": "pass",
                 "3": "untriaged-liveness"},
    0x6F8E8AC0: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6F8E98B0: {"0": "untriaged-liveness", "1": "record-artifact",
                 "2": "pass", "3": "untriaged-liveness"},
    0x6F8E9970: {"0": "pass", "1": "pass", "2": "pass",
                 "3": "untriaged-liveness"},
    0x6F8EA95A: {"0": "pass", "1": "untriaged-liveness", "2": "pass",
                 "3": "pass"},
}
PROBE = {"rows": 5, "pairs": 40, "prefix": 40001, "seeds": 8,
         "ra_producers": {0x6F8E3A40: ("0x6f8e3a42", "sub"),
                          0x6F8E98B0: ("0x6f8e98b1", "cmp")}}
# the 2678-row canonical 25-family table (CANONICAL_CORPUS_REPORT.md,
# landed) + the landed post-canonical fog-w1 family (96 rows,
# FOG_MODULE_DIFFTEST.md) = 2774 unique rows before this lane
COMBINED_BEFORE = 2678 + 96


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


def export_slots(data: bytes) -> tuple[dict[int, int], dict[str, int]]:
    """(ordinal -> absolute VA for every .text export slot,
    name -> ordinal) — mirrors build/glm2-d2ddraw-difftest/
    select_d2ddraw.py."""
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
    o = r2o(struct.unpack_from("<I", data, opt + 96)[0])
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, nnames,
     afuncs, anames, _ao) = struct.unpack_from("<IIHHIIIIIII", data, o)
    funcs = struct.unpack_from(f"<{nrva}I", data, r2o(afuncs))
    named = {}
    if nnames:
        aord = struct.unpack_from("<I", data, o + 36)[0]
        nameords = struct.unpack_from(f"<{nnames}H", data, r2o(aord))
        ap = struct.unpack_from("<I", data, o + 32)[0]
        for i, slot in enumerate(nameords):
            nr = struct.unpack_from("<I", data, r2o(ap) + 4 * i)[0]
            off = r2o(nr)
            named[data[off:data.index(b"\0", off)].decode("latin-1")] = \
                ordbase + slot
    text = {i + ordbase: base + r for i, r in enumerate(funcs)
            if r and 0x1000 <= r < 0xB000}
    return text, named


def pick_strata(cen: dict, ords: dict[int, int], nonleaf_n: int = 15):
    """The d2ddraw-w1 recipe: the complete eligible export surface, then
    ALL eligible census leaves, then banded non-leaves — chained excludes,
    deterministic (select_d2ddraw.py's logic; the d2cmp/d2net no-float
    rule extends everywhere; the single-export collapse is structural)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ordinal = sorted(f["entry"] for f in rows)      # complete surface
    ord_set = set(ordinal)

    def cpool(bound, want_leaf):
        return [f for f in cen.values()
                if not f["thunk"] and f["leaf"] is want_leaf
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= bound and f["entry"] not in ord_set]

    leaf = sorted(f["entry"] for f in cpool(400, True))
    leaf_set = set(leaf)
    nonleaf = band([f for f in cpool(400, False)
                    if f["entry"] not in leaf_set], nonleaf_n)
    return {"ordinal": ordinal, "leaf": leaf, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    no-float-in-any-stratum, single-export collapse, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 3..120 insns
            fns.append(cfn(0x6F8E1000 + 0x40 * i, 3 + 2 * i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6F8E8000 + 0x40 * i, 5 + 4 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # the single-export fact: exactly ONE code ordinal
        return {ORD_BASE: 0x6F8E1000}

    def _cen_with_float(self):
        cen = self._cen()
        fva = 0x6F8E7000
        cen[fva] = cfn(fva, 30, float_insn=4)     # float-hinted leaf
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_float()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ordinal"]), 1)   # complete export surface
        self.assertEqual(sel["ordinal"], [0x6F8E1000])
        self.assertGreaterEqual(len(sel["leaf"]), 1)
        self.assertEqual(len(sel["nonleaf"]), 15)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        for e in flat:                                    # bounds hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])             # no-float rule
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)

    def test_float_hinted_leaf_excluded(self):
        cen = self._cen_with_float()
        sel = pick_strata(cen, self._ords())
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(0x6F8E7000, flat)

    def test_ordinal_is_leaf_still_takes_whole_surface(self):
        # D2DDraw's single export is a census LEAF (2 insns): the
        # complete-surface stratum takes it regardless of leafness —
        # the pre-run fact pinned from the real selection.
        cen = self._cen()
        cen[SINGLE_EXPORT_VA] = cfn(SINGLE_EXPORT_VA, 2)   # a leaf
        sel = pick_strata(cen, self._ords())
        self.assertEqual(sel["ordinal"], [SINGLE_EXPORT_VA])
        self.assertNotIn(SINGLE_EXPORT_VA, sel["leaf"])    # chained exclude

    def test_deterministic(self):
        cen = self._cen_with_float()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2DDraw.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_PE.exists():
            self.skipTest("no sandbox/priv D2DDraw.dll")
        import hashlib
        for p in (SANDBOX, PRIV_PE):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2DDRAW_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2DDraw.dll (run not done)")
        code, named = export_slots(SANDBOX.read_bytes())
        self.assertEqual(len(code), EXPORT_SLOTS)  # exactly ONE slot
        self.assertEqual(min(code), ORD_BASE)      # ordinal base 10000
        self.assertEqual(max(code), ORD_BASE)
        self.assertEqual(code[ORD_BASE], SINGLE_EXPORT_VA)
        self.assertEqual(len(named), 0)            # zero named exports
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2DDraw.dll of its own."""

    def test_manifest_lists_no_d2ddraw(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2DDraw.dll", m.read_text())

    def test_patch_lst_has_zero_d2ddraw_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2ddraw_targets"], [], tag)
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
                              if "d2ddraw" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2ddrawW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("ddw1-run1", "ddw1-run2", "ddw1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["ddw1_ordinal.txt", "ddw1_leaf.txt", "ddw1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 3:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:
                self.assertEqual(len(hexset(BUILD / s)), rows[s[5:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2ddraw" / "d2ddraw_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("ddw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 49)
        self.assertEqual(c["untriaged-liveness"], 5)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"]
                         + c["inconclusive"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("ddw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO semantic-divergence verdicts anywhere; every non-pass row
        # is the named budget-edge dead-flag class
        for f in r["functions"]:
            self.assertNotIn(f["verdict"], ("fail", "flags", "lift-trap"))
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
        # and the non-pass rows are exactly the 5 named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("ddw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e, want in UL_ROWS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, want, hex(e))
        # every non-pass seed names the liveness-elided dead-flag class;
        # 0x6f8e98b0 seed 1 additionally carries a lifted flag record
        # UNSAT for its own operand images after the cmp @ 0x6f8e98b1
        ra = by[0x6F8E98B0]["seeds"]["1"]
        self.assertIn("0x6f8e98b1", ra["why"])
        self.assertIn("UNSAT", ra["why"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("ddw1-run1")
        j = BUILD / "d2ddraw" / "d2ddraw_pcode.jsonl"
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
        s1 = snap(self.reports["ddw1-run1"])
        self.assertEqual(s1, snap(self.reports["ddw1-run2"]))
        # refresh-64: run3 (the canonical citation) carries the wrapper
        # fold in-place — 5 UL rows re-cite 3 VD + 2 RA via the
        # promoted wrapper (w83-ulfold/d2ddraw-w1-r1/r2, x2); run1/run2
        # stay the frozen pre-fold generation
        s3 = snap(self.reports["ddw1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f8e3a40, 0x6f8e8ac0, 0x6f8e98b0,
                                 0x6f8e9970, 0x6f8ea95a})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), PROBE["rows"])
        self.assertEqual(prob["meta"]["prefix"], PROBE["prefix"])
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            for v in f["seeds"].values():
                # zero seed lands on a semantic-divergence class at 2x budget
                self.assertNotIn(v["outcome"],
                                 ("fail", "flags", "lift-trap"),
                                 hex(f["entry"]))
        self.assertEqual(pairs, PROBE["pairs"])   # 5 rows x 8 seeds
        # the record seeds keep naming the SAME per-row producers
        by = {f["entry"]: f for f in prob["functions"]}
        for e, (site, op) in PROBE["ra_producers"].items():
            ra = [v for v in by[e]["seeds"].values()
                  if v["outcome"] == "record-artifact"]
            self.assertGreaterEqual(len(ra), 1, hex(e))
            for v in ra:
                self.assertIn(site, v["why"])
                self.assertIn("UNSAT", v["why"])
                self.assertIn(op, v["why"])

    def test_combined_corpus_delta(self):
        # canonical 25-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed fog-w1 family = 2774 unique rows before
        # this lane; +54 -> 2828. D2DDraw module corpus 0 -> 54 (49 V /
        # 5 UL / 0 RA / 0 D / 0 INC).
        r = self.reports.get("ddw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(COMBINED_BEFORE + len(r["functions"]),
                         COMBINED_BEFORE + 54)


if __name__ == "__main__":
    unittest.main(verbosity=2)
