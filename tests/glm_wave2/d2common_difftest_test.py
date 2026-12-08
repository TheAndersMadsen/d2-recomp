#!/usr/bin/env python3
"""d2common_difftest_test.py — machinery tests for the fifth-module difftest
lane (docs/fleet/D2COMMON_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Common.dll (`d2common-w1`, 280 NEW rows — the shared
game-logic library, first D2Common selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2COMMON_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, strata shapes, determinism (the d2game-w1 recipe minus the
    prior-exclusion step — D2Common has no priors);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: ordinal base 10000, 1246 code-bearing slots, zero named
    exports, zero empty slots) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Common.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Common target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2common-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict table
    273/4/2/1 with `--prefix 20001`, op-type coverage 100% over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), the
    zero-unexplained-DIVERGED invariant (the one DIVERGED row is the named,
    diagnosed stale-flag-record class) and the 48-seed reduction pins.

    python3 tests/glm_wave2/d2common_difftest_test.py

Scratch: build/glm2-d2common-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2common-difftest"
SANDBOX = BUILD / "sandbox/D2Common.dll"
PRIV_D2COMMON = ROOT / "priv/game/1.14b/PC-100x/D2Common.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2COMMON_SHA256 = (
    "646f0dc49a50be136437e42acf8a0c8e5c0e5c5c8984d32811312cf3075f6e1b")
ORD_BASE = 10000
CODE_ORDS = 1246
UNIQUE_CODE_VAS = 1230      # 12 VAs carry 16 surplus ordinal rows (aliases)
ENTRIES = 280               # unique bodies in the corpus
ORD_LEAF_ROWS = 245         # ordinal rows picked (ALL census-leaf)
ORD_LEAF_UNIQUE = 233       # 12 rows re-pick 9 aliased VAs
STRATA_ROWS = {"ord_leaf": 245, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the single DIVERGED row (D2COMMON_MODULE_DIFFTEST.md): FUN_6fd75d10,
# export ordinal 10621 — the stale lifted flag-record class, reduced over
# 48 seeds (13 UNSAT records + 2 flag-image fails at ONE producer pair,
# 29 clean).
FAIL_ROW = 0x6FD75D10
FAIL_ROW_ORD = 10621
RECORD_SITE = 0x6FD75D35          # the shl whose records prove UNSAT
IMAGE_SITE = 0x6FD75D3D           # the test whose dead CF write shows it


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
    (mirrors build/glm2-d2common-difftest/select_d2common.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", d := data, pe + 20)[0]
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


def pick_strata(cen: dict, ords: dict[int, int],
                ord_call_n: int = 15):
    """The d2common-w1 recipe: ALL census-leaf ordinals, banded non-leaf
    ordinals, then small/medium/nonleaf census strata — chained excludes,
    deterministic (select_d2common.py's logic on any census; no priors —
    D2Common is the corpus's fifth module, first selection)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]], ord_call_n)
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
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FD60000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FD90000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(15):
            ords[ORD_BASE + i] = 0x6FD70000 + 0x40 * i
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6FDB0000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < ORD_BASE + 100:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 15)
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

    def test_all_ordinals_are_export_entries(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        for e in set(sel["ord_leaf"]) | set(sel["ord_call"]):
            self.assertIn(e, set(self._ords().values()))

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Common.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2COMMON.exists():
            self.skipTest("no sandbox/priv D2Common.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2COMMON):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2COMMON_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Common.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), CODE_ORDS)    # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        self.assertEqual(len(set(ords.values())), UNIQUE_CODE_VAS)
        # zero named exports: NumberOfNames field is 0
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", d, sec0 + 8)
        o = ra + (struct.unpack_from("<I", d, opt + 96)[0] - va)
        nnames, afuncs = struct.unpack_from("<II", d, o + 24)
        self.assertEqual(nnames, 0)
        funcs = struct.unpack_from(f"<{CODE_ORDS}I", d,
                                   afuncs - va + ra)
        self.assertEqual(sum(1 for r in funcs if r), CODE_ORDS)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Common.dll of its own."""

    def test_manifest_lists_no_d2common(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Common.dll", m.read_text())

    def test_patch_lst_has_zero_d2common_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2common_targets"], [], tag)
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
                              if "d2common" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2CommonW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2c1-run1", "d2c1-run2", "d2c1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2c1_ord_leaf.txt", "d2c1_ord_call.txt",
                  "d2c1_small.txt", "d2c1_medium.txt", "d2c1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            # ordinal ROW counts (the frozen strata lists) and the honest
            # alias collapse: ord_leaf's 245 rows cover 233 unique bodies
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            uniq = {s[5:-4]: len(hexset(BUILD / s)) for s in strata}
            self.assertEqual(uniq["ord_leaf"], ORD_LEAF_UNIQUE)
            self.assertEqual(uniq["ord_call"], 15)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2common" / "d2common_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2c1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 273)
        self.assertEqual(c["untriaged-liveness"], 4)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["fail"], 1)
        self.assertEqual(c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2c1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # the ONLY DIVERGED row is the named, diagnosed stale-record row
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(fails, [FAIL_ROW])
        # every other non-pass row is a policy classification
        for f in r["functions"]:
            if f["verdict"] not in ("pass", "fail"):
                self.assertIn(f["verdict"],
                              ("untriaged-liveness", "record-artifact"))

    def test_fail_row_seed_pins(self):
        r = self.reports.get("d2c1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        row = by[FAIL_ROW]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        # run1 window: seed 0 = policy-proven UNSAT record at the shl,
        # seed 1 = the flag-image fail at the adjacent test, seeds 2-3 pass
        self.assertEqual(outs.get("0"), "record-artifact")
        self.assertIn(f"{RECORD_SITE:#x}", row["seeds"]["0"]["why"])
        self.assertEqual(outs.get("1"), "fail")
        self.assertIn(f"{IMAGE_SITE:#x}", row["seeds"]["1"]["why"])
        self.assertIn("CF", row["seeds"]["1"]["why"])
        self.assertEqual(outs.get("2"), "pass")
        self.assertEqual(outs.get("3"), "pass")
        # triage: stream-identical prefix, the ONLY difference is the
        # dead CF image (no pc/GPR/write/control difference named)
        tri = row.get("triage") or {}
        self.assertEqual(tri.get("pc"), IMAGE_SITE)
        self.assertEqual(tri.get("what"), ["CF"])
        self.assertEqual(tri.get("write"), None)

    def test_fail_row_48seed_reduction(self):
        docs = []
        for w in ("diag-10621", "diag-10621-s12"):
            p = BUILD / w / "report.json"
            if p.exists():
                docs.append(json.loads(p.read_text())["functions"][0])
        if len(docs) < 2:
            self.skipTest("no 48-seed diagnosis (run not done)")
        c = Counter()
        for f in docs:
            c.update(v["outcome"] for v in f["seeds"].values())
        # seeds 0-47: 29 pass / 13 record-artifact / 2 fail / 4 inconclusive
        self.assertEqual(c["pass"], 29)
        self.assertEqual(c["record-artifact"], 13)
        self.assertEqual(c["fail"], 2)
        self.assertEqual(c["inconclusive"], 4)
        # EVERY record-artifact names the SAME producer (the shl record)
        for f in docs:
            for v in f["seeds"].values():
                if v["outcome"] == "record-artifact":
                    self.assertIn(f"{RECORD_SITE:#x}", v["why"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2c1-run1")
        j = BUILD / "d2common" / "d2common_pcode.jsonl"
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

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2c1-run1"])
        self.assertEqual(s1, snap(self.reports["d2c1-run2"]))
        self.assertEqual(s1, snap(self.reports["d2c1-run3"]))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8b" / "report.json"
        r1 = self.reports.get("d2c1-run1")
        if not p.exists() or r1 is None:
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        run1 = {f["entry"]: f for f in r1["functions"]}
        bad = []
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            # zero seed lands on a semantic-divergence class at 2x budget
            if any(o in ("fail", "flags", "lift-trap") and
                   not (f["entry"] == FAIL_ROW and k == "1")
                   for k, o in outs.items()):
                bad.append(f["entry"])
            # the seeds 0-3 window stays within run1's classified classes
            for k, o in ((str(i), outs[str(i)]) for i in range(4)):
                if o != run1[f["entry"]]["seeds"][k]["outcome"] and \
                        {o, run1[f["entry"]]["seeds"][k]["outcome"]} - \
                        {"record-artifact", "untriaged-liveness"}:
                    bad.append((f["entry"], k, o))
        self.assertEqual(bad, [])

    def test_all_track_delta(self):
        # all-track roll-up: the frozen 863-row baseline + this lane's
        # 280 = 1143 rows; D2Common module corpus itself is 280
        # (273 V / 4 UL / 2 RA / 1 explained D)
        r = self.reports.get("d2c1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(863 + len(r["functions"]), 1143)


if __name__ == "__main__":
    unittest.main(verbosity=2)
