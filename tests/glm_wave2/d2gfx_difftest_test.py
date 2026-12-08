#!/usr/bin/env python3
"""d2gfx_difftest_test.py — machinery tests for the fourteenth-module
difftest lane (docs/fleet/D2GFX_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at D2gfx.dll (`d2gfx-w1`, 71 NEW rows — the
graphics module: cel rendering, palette, drawing primitives, directly
adjacent to the landed render vertical).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GFX_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, alias dedupe (lowest ordinal wins), float exclusion,
    strata shapes, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6faa0000, ordinal base 10000, 83 slots ALL
    code-bearing, zero named exports, zero empty slots, 82 unique VAs)
    when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2gfx.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2gfx target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2gfx-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 68/2/1/0 at `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero DIVERGED at all; the
    three non-pass rows are the named budget-edge classes) and the
    doubled-budget probe pins (24 seed-pairs, zero semantic-divergence
    seeds; the 20001 record row resolves to the prefix class at 40001 —
    placement drift between adjacent policy buckets, not semantics).

    python3 tests/glm_wave2/d2gfx_difftest_test.py

Scratch: build/glm2-d2gfx-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2gfx-difftest"
SANDBOX = BUILD / "sandbox/D2gfx.dll"
PRIV_D2GFX = ROOT / "priv/game/1.14b/PC-100x/D2gfx.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2GFX_SHA256 = (
    "e0368aa137784da3897b000605bbbcc059b324ece0c39d1157349ead20e3b7e5")
IMAGE_BASE = 0x6FAA0000
ORD_BASE = 10000
CODE_ORDS = 83              # every slot code-bearing
UNIQUE_CODE_VAS = 82        # one intra-table alias
ENTRIES = 71                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 24, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the three non-pass rows (D2GFX_MODULE_DIFFTEST.md) — all budget-edge
# (no trace divergence; zero DIVERGED anywhere):
UL_ROWS = (0x6FAA1720,      # medium — s0/s1 prefix dead-flag, s2/s3 pass
           0x6FAAAC30,      # small (_memset) — 24/29-insn prefix, all seeds
           0x6FAA2570)      # nonleaf — RECORD-ARTIFACT, all 4 seeds
RECORD_ENTRY = 0x6FAA2570
RECORD_PRODUCER = 0x6FAA2570   # the `sub` at the function's OWN entry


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
    (mirrors build/glm2-d2gfx-difftest/select_d2gfx.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", d := data, pe + 6)[0]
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
    exp_rva = struct.unpack_from("<I", d, opt + 96)[0]
    o = r2o(exp_rva)
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, _nn, afuncs, _an, _ao) = \
        struct.unpack_from("<IIHHIIIIIII", d, o)
    funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
    return {i + ordbase: base + r for i, r in enumerate(funcs) if r}


def pick_strata(cen: dict, ords: dict[int, int]):
    """The d2gfx-w1 recipe: ALL census-leaf unique-VA ordinals (alias
    dedupe to the lowest ordinal, no float, no computed jump, <=400
    insns) + 15 banded non-leaf ordinals, then small/medium census
    strata and the 8-row nonleaf stratum — chained excludes,
    deterministic (select_d2gfx.py's logic on any census; no priors —
    D2gfx is the corpus's fourteenth module, first selection)."""
    by_va: dict[int, int] = {}
    for o, va in sorted(ords.items()):
        by_va.setdefault(va, o)
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for va in by_va
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"] and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]], 15)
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
                    if f["entry"] not in used], 8)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 3..90 insns
            fns.append(cfn(0x6FA90000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FAA0000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # the real shape: many slots over NON-leaf bodies, two aliased
        # onto one leaf VA, one float-hinted body
        return {ORD_BASE + i: 0x6FAA0000 + 0x40 * (i % 30)
                for i in range(20)} | \
               {ORD_BASE + 30: 0x6FA90000,          # leaf ordinal
                ORD_BASE + 31: 0x6FA90000,          # ALIAS of ord 30
                ORD_BASE + 32: 0x6F999991}          # float-hinted body

    def _cen_with_ords(self):
        cen = self._cen()
        cen[0x6F999991] = cfn(0x6F999991, 30, float_insn=2)
        # ord 30/31's shared target is a census leaf
        cen[0x6FA90000] = cfn(0x6FA90000, 44)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 1)    # aliased pair -> 1 VA
        self.assertEqual(len(sel["ord_call"]), 15)
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 8)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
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

    def test_alias_dedupes_to_lowest_ordinal(self):
        cen = self._cen_with_ords()
        ords = self._ords()
        by_va: dict[int, int] = {}
        for o, va in sorted(ords.items()):
            by_va.setdefault(va, o)
        self.assertEqual(by_va[0x6FA90000], ORD_BASE + 30)  # lowest wins
        sel = pick_strata(cen, ords)
        self.assertIn(0x6FA90000, set(sel["ord_leaf"]))

    def test_float_hinted_ordinal_excluded(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertNotIn(0x6F999991,
                         {e for v in sel.values() for e in v})
        # and its ordinal row never enters the selection either
        picked_ords = {e for e in sel["ord_leaf"]} | set(sel["ord_call"])
        self.assertNotIn(0x6F999991, picked_ords)

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2gfx.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GFX.exists():
            self.skipTest("no sandbox/priv D2gfx.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GFX):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GFX_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2gfx.dll (run not done)")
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
    """A 1.14d install ships no D2gfx.dll of its own."""

    def test_manifest_lists_no_d2gfx(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2gfx.dll", m.read_text())

    def test_patch_lst_has_zero_d2gfx_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2gfx_targets"], [], tag)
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
                              if "d2gfx" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2GfxW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2f1-run1", "d2f1-run2", "d2f1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2f1_ord_leaf.txt", "d2f1_ord_call.txt",
                  "d2f1_small.txt", "d2f1_medium.txt", "d2f1_nonleaf.txt"]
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
        j = BUILD / "d2gfx" / "d2gfx_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2f1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 68)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2f1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness", "record-artifact"))
        # and the non-pass rows are exactly the three named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2f1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # 0x6faa1720 (medium): s0/s1 prefix dead-flag, s2/s3 pass
        outs = {k: v["outcome"] for k, v in by[0x6FAA1720]["seeds"].items()}
        self.assertEqual(outs, {"0": "untriaged-liveness",
                                "1": "untriaged-liveness",
                                "2": "pass", "3": "pass"})
        # 0x6faaac30 (small, _memset): all 4 seeds the prefix class
        outs = {k: v["outcome"] for k, v in by[0x6FAAAC30]["seeds"].items()}
        self.assertEqual(set(outs.values()), {"untriaged-liveness"})
        self.assertIn("24 instructions",
                      by[0x6FAAAC30]["seeds"]["0"]["why"])
        # 0x6faa2570 (nonleaf): all 4 seeds the record class, each naming
        # the SAME `sub` producer at the function's OWN entry
        outs = {k: v["outcome"] for k, v in by[RECORD_ENTRY]["seeds"].items()}
        self.assertEqual(set(outs.values()), {"record-artifact"})
        for k, v in by[RECORD_ENTRY]["seeds"].items():
            self.assertIn(f"{RECORD_PRODUCER:#x}", v["why"], f"seed {k}")
            self.assertIn("UNSAT", v["why"])
            self.assertIn("(sub)", v["why"])

    def test_ordinal_surface_fully_verified(self):
        """The module's census-eligible 39-ordinal export surface passes
        (24 leaf + 15 call; census-missing 10030/10033 excluded by the
        recipe)."""
        r = self.reports.get("d2f1-run1")
        j = BUILD / "selection.json"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        sel = json.loads(j.read_text())
        self.assertEqual(len(sel["ordinal_rows"]), 39)
        for row in sel["ordinal_rows"]:
            self.assertEqual(by[row["entry"]], "pass",
                             f"ord {row['ord']} {row['entry']:#x}")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2f1-run1")
        j = BUILD / "d2gfx" / "d2gfx_pcode.jsonl"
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
        self.assertEqual(len(ops), 38)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2f1-run1"])
        self.assertEqual(s1, snap(self.reports["d2f1-run2"]))
        # refresh-71: run3 (the cited report) carries the wrapper fold
        # in-place — 2 UL rows re-cite 2 VD (w83-ulfold/d2gfx-w1-r1/r2)
        s3 = snap(self.reports["d2f1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6faa1720, 0x6faaac30})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))

    def test_probe_budget_stability(self):
        """24 seed-pairs at seeds 8 / prefix 40001: no seed lands on a
        semantic-divergence class; run1's seeds 0-3 keep their outcomes;
        the 20001 record row resolves into the prefix dead-flag class
        (placement drift between adjacent policy buckets)."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 3)
        r1 = {f["entry"]: f for f in
              self.reports["d2f1-run1"]["functions"]}
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            if f["entry"] == RECORD_ENTRY:
                # doubled budget: the record class is gone entirely —
                # all 8 seeds the untriaged-liveness prefix class (the
                # d2gdi/d2cmp placement-drift precedent, zero semantic
                # divergence; run1's seeds 0-3 included)
                self.assertEqual(set(v["outcome"] for v in
                                     f["seeds"].values()),
                                 {"untriaged-liveness"})
                continue
            for k in ("0", "1", "2", "3"):   # run1 seeds keep outcomes
                self.assertEqual(
                    f["seeds"][k]["outcome"],
                    r1[f["entry"]]["seeds"][k]["outcome"],
                    f"{f['entry']:#x} seed {k}")
            if f["entry"] == 0x6FAA1720:
                # any record seed at doubled budget names a producer site
                for v in f["seeds"].values():
                    if v["outcome"] == "record-artifact":
                        self.assertIn("UNSAT", v["why"])
                        self.assertIn("(xor)", v["why"])

    def test_combined_corpus_delta(self):
        # canonical 25-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed post-canonical families fog-w1 (96) and
        # d2client-widen2 (64) = 2838 unique rows before this lane;
        # +71 -> 2909. D2gfx module corpus 0 -> 71 (68 V / 2 UL / 1 RA /
        # 0 D).
        r = self.reports.get("d2f1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2678 + 96 + 64 + len(r["functions"]), 2909)


if __name__ == "__main__":
    unittest.main(verbosity=2)
