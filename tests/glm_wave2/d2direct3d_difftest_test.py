#!/usr/bin/env python3
"""d2direct3d_difftest_test.py — machinery tests for the fifteenth-module
difftest lane (docs/fleet/D2DIRECT3D_MODULE_DIFFTEST.md): the module-
agnostic difftest harness pointed at D2Direct3D.dll (`d2direct3d-w1`,
41 NEW rows — the Direct3D renderer module: texture, vertex, transform
helpers; the last of the four render-wrapper families).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2DIRECT3D_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: the one-ordinal
    collapse (d2glide-w1 recipe — ord_leaf exhaustive, ord_call empty,
    nonleaf raised 8 -> 16), float exclusion, strata shapes,
    determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6f8a0000, ordinal base 10000, exactly ONE
    code-bearing slot — ordinal 10000 -> 0x6f8a1000, zero named
    exports, zero empty slots — the d2ddraw/d2glide dispatch shape)
    when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Direct3D.dll and
    NEITHER 1.14d patch installer's patch.lst carries a D2Direct3D
    target (re-parsed live with tools/intake.py when the pack is
    present; pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2direct3d-difftest/ (SKIP
    when absent): selection shapes, prepared jsonl == selection,
    verdict table 36/5/0/0 at `--prefix 20001`, op-type coverage 100%
    over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), the zero-unexplained-DIVERGED invariant (zero fail/
    flags/lift-trap at all; the five non-pass rows are the named
    budget-edge dead-flag classes) and the doubled-budget probe pins
    (40 seed-pairs, zero semantic-divergence seeds; the seed-level
    record-artifacts name stable per-row producers; the two placement
    drifts are UL -> record between adjacent policy buckets).

    python3 tests/glm_wave2/d2direct3d_difftest_test.py

Scratch: build/glm2-d2direct3d-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2direct3d-difftest"
SANDBOX = BUILD / "sandbox/D2Direct3D.dll"
PRIV_D3D = ROOT / "priv/game/1.14b/PC-100x/D2Direct3D.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D3D_SHA256 = (
    "cb1437e7aa435748842042f123398ba51152d9b7b879dad1afb877d16ce48fe8")
IMAGE_BASE = 0x6F8A0000
ORD_BASE = 10000
CODE_ORDS = 1               # the single slot, code-bearing
UNIQUE_CODE_VAS = 1
ORD10000_VA = 0x6F8A1000    # a 2-insn census leaf (dispatch shape)
ENTRIES = 41                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 1, "ord_call": 0, "small": 12, "medium": 12,
               "nonleaf": 16}
# the five non-pass rows (D2DIRECT3D_MODULE_DIFFTEST.md) — ALL the
# budget-edge dead-flag class (no trace divergence; zero DIVERGED):
UL_ROWS = (0x6F8A3390,      # small — s3 prefix dead-flag, s0/s1/s2 pass
           0x6F8A6690,      # medium — s0 CF/OF/PF prefix, s1/s2/s3 pass
           0x6F8A9420,      # medium — s0/s2 prefixes, s1/s3 pass
           0x6F8AB210,      # small — ALL 4 seeds, 2562-insn stream class
           0x6F8AFA10)      # medium (_strncpy) — s1/s3 prefixes
# static-CRT FunctionID names in the corpus (facts, not bytes)
NAMED_ROWS = {"_memset": (0x6F8AD530, "pass"),
              "_strlen": (0x6F8AD8D0, "pass"),
              "_strchr": (0x6F8AF800, "pass"),
              "_strncpy": (0x6F8AFA10, "untriaged-liveness")}
# probe (8 seeds x prefix 40001): the two seed-level record producers
PROBE_RECORDS = {0x6F8A3390: ("0x6f8a33a8", "(test)"),
                 0x6F8AFA10: ("0x6f8afa2d", "(shr)")}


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
    (mirrors build/glm2-d2direct3d-difftest/select_d2direct3d.py)."""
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
    """The d2direct3d-w1 recipe: the ONE-slot export module collapses
    the ordinal strata — ord_leaf = ALL census-leaf unique-VA ordinals
    (no float, no computed jump, <=400 insns), ord_call = empty — then
    small/medium census strata and the NONLEAF-RAISED 16-row stratum
    (the d2glide sizing note that clears the >=40-row evidence bar);
    chained excludes, deterministic (select_d2direct3d.py's logic on
    any census; no priors — D2Direct3D is the corpus's fifteenth
    module, first selection)."""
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
    ord_call = band([f for f in rows if not f["leaf"]], 0)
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
                    if f["entry"] not in used], 16)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism, the one-ordinal collapse."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 3..90 insns
            fns.append(cfn(0x6F890000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6F8A0000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # the real shape: exactly ONE slot over a leaf body; plus a
        # float-hinted body OFF the export table for the exclusion test
        return {ORD_BASE: 0x6F890000}

    def _cen_with_ords(self):
        cen = self._cen()
        cen[0x6F999991] = cfn(0x6F999991, 30, float_insn=2)
        # the ordinal's target is a census leaf
        cen[0x6F890000] = cfn(0x6F890000, 2)
        return cen

    def test_one_ordinal_collapse(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 1)    # the whole surface
        self.assertEqual(sel["ord_leaf"], [0x6F890000])
        self.assertEqual(sel["ord_call"], [])        # empty pool
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 16)    # the d2glide sizing

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), 41)                   # >=40 bar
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
        self.assertNotIn(0x6F999991, flat)                # float excluded

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Direct3D.dll export directory (skip when sandbox
    absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D3D.exists():
            self.skipTest("no sandbox/priv D2Direct3D.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D3D):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D3D_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Direct3D.dll (run not done)")
        data = SANDBOX.read_bytes()
        ords = export_ords(data)
        self.assertEqual(len(ords), CODE_ORDS)    # the ONE slot
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(set(ords.values()), {ORD10000_VA})
        # zero named exports: NumberOfNames field is 0
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", data, sec0 + 8)
        o = ra + (struct.unpack_from("<I", data, opt + 96)[0] - va)
        nnames, afuncs = struct.unpack_from("<II", data, o + 24)
        self.assertEqual(nnames, 0)
        self.assertEqual(
            struct.unpack_from("<I", data, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Direct3D.dll of its own."""

    def test_manifest_lists_no_d2direct3d(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Direct3D.dll", m.read_text())

    def test_patch_lst_has_zero_d2direct3d_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2direct3d_targets"], [], tag)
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
                              if "d2direct3d" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2Direct3DW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d3r1-run1", "d3r1-run2", "d3r1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d3r1_ord_leaf.txt", "d3r1_ord_call.txt",
                  "d3r1_small.txt", "d3r1_medium.txt", "d3r1_nonleaf.txt"]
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
        j = BUILD / "d2direct3d" / "d2direct3d_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d3r1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 36)
        self.assertEqual(c["untriaged-liveness"], 5)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d3r1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness", "record-artifact"))
        # and the non-pass rows are exactly the five named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d3r1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        expected = {0x6F8A3390: {"0": "pass", "1": "pass", "2": "pass",
                                 "3": "untriaged-liveness"},
                    0x6F8A6690: {"0": "untriaged-liveness", "1": "pass",
                                 "2": "pass", "3": "pass"},
                    0x6F8A9420: {"0": "untriaged-liveness", "1": "pass",
                                 "2": "untriaged-liveness", "3": "pass"},
                    0x6F8AB210: {str(i): "untriaged-liveness"
                                 for i in range(4)},
                    0x6F8AFA10: {"0": "pass", "1": "untriaged-liveness",
                                 "2": "pass", "3": "untriaged-liveness"}}
        for entry, outs in expected.items():
            got = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(got, outs, hex(entry))
        # _strncpy's seeds name the LIFTER.md §11 elision class
        why = by[0x6F8AFA10]["seeds"]["1"]["why"]
        self.assertIn("dead flag writes", why)
        self.assertIn("LIFTER.md §11", why)

    def test_ordinal_surface_fully_verified(self):
        """The module's COMPLETE eligible export surface passes: the one
        slot (ord 10000 -> 0x6f8a1000, the 2-insn dispatch body)."""
        r = self.reports.get("d3r1-run1")
        j = BUILD / "selection.json"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        sel = json.loads(j.read_text())
        self.assertEqual(sel["pools"]["code_ordinals_total"], 1)
        self.assertEqual(len(sel["ordinal_rows"]), 1)
        row = sel["ordinal_rows"][0]
        self.assertEqual((row["ord"], row["entry"]),
                         (ORD_BASE, ORD10000_VA))
        self.assertEqual(by[ORD10000_VA], "pass")

    def test_static_crt_named_rows(self):
        """FunctionID facts: _memset/_strlen/_strchr verify; _strncpy is
        budget-edge (the SAME static-CRT body D2Win/Fog/D2Glide/D2Client
        saw)."""
        r = self.reports.get("d3r1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for name, (entry, verdict) in NAMED_ROWS.items():
            self.assertEqual(by[entry]["name"], name, name)
            self.assertEqual(by[entry]["verdict"], verdict, name)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d3r1-run1")
        j = BUILD / "d2direct3d" / "d2direct3d_pcode.jsonl"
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
        s1 = snap(self.reports["d3r1-run1"])
        self.assertEqual(s1, snap(self.reports["d3r1-run2"]))
        # refresh-52: run3 (the canonical citation) carries the w1
        # wrapper fold in-place — the 5 UL rows re-cite 4 VD + 1 RA
        # via the promoted wrapper; run1/run2 stay frozen
        s3 = snap(self.reports["d3r1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f8a3390, 0x6f8a6690, 0x6f8a9420,
                                 0x6f8ab210, 0x6f8afa10})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))

    def test_probe_budget_stability(self):
        """40 seed-pairs at seeds 8 / prefix 40001: no seed lands on a
        semantic-divergence class; run1's seeds keep their outcomes
        except ONE named placement drift (0x6f8a3390 seed 3: UL ->
        record between adjacent policy buckets); both seed-level record
        classes name stable per-row producers."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(sum(len(f["seeds"]) for f in prob["functions"]),
                         40)
        r1 = {f["entry"]: f for f in
              self.reports["d3r1-run1"]["functions"]}
        # the TWO placement drifts: seed 3 of both rows UL -> record
        # (adjacent policy buckets), the d2cmp/d2gdi/d2gfx precedent
        drift = {(0x6F8A3390, "3"), (0x6F8AFA10, "3")}
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            for k in ("0", "1", "2", "3"):   # run1 seeds keep outcomes
                want = r1[f["entry"]]["seeds"][k]["outcome"]
                got = f["seeds"][k]["outcome"]
                if (f["entry"], k) in drift:
                    self.assertEqual(got, "record-artifact")
                    continue
                self.assertEqual(got, want,
                                 f"{f['entry']:#x} seed {k}")
            if f["entry"] in PROBE_RECORDS:
                site, mnem = PROBE_RECORDS[f["entry"]]
                for v in f["seeds"].values():
                    if v["outcome"] == "record-artifact":
                        self.assertIn("UNSAT", v["why"])
                        self.assertIn(site, v["why"])
                        self.assertIn(mnem, v["why"])

    def test_combined_corpus_delta(self):
        # canonical 27-family denominator (CANONICAL_CORPUS_REPORT.md,
        # refresh-3, 2838) + the five landed post-refresh-3 families
        # d2sound-w1 86 + d2gfx-w1 71 + d2ddraw-w1 54 + d2glide-w1 41 +
        # bnclient-w1 54 = 3144 unique rows before this lane; +41 ->
        # 3185. D2Direct3D module corpus 0 -> 41 (36 V / 5 UL / 0 RA /
        # 0 D) — the corpus's 17th distinct PE.
        r = self.reports.get("d3r1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2838 + 86 + 71 + 54 + 41 + 54
                         + len(r["functions"]), 3185)


if __name__ == "__main__":
    unittest.main(verbosity=2)
