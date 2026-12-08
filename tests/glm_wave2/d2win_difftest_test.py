#!/usr/bin/env python3
"""d2win_difftest_test.py — machinery tests for the seventh-module difftest
lane (docs/fleet/D2WIN_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Win.dll (`d2win-w1`, 70 NEW rows — the windowing/
UI-control module, first D2Win selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2WIN_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, strata shapes, determinism (the d2common-w1 recipe unchanged —
    D2Win has no priors);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6f900000, ordinal base 10000, 206 slots ALL
    code-bearing, zero named exports, zero empty slots, 202 unique code
    VAs — 4 surplus ordinal rows are intra-table aliases) when the
    sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Win.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Win target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2win-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict table
    66/3/1/0 with `--prefix 20001`, op-type coverage 100% over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), the
    zero-unexplained-DIVERGED invariant (zero DIVERGED at all; the four
    non-pass rows are the named budget-edge / FLAG_POLICY classes) and
    the doubled-budget probe pins.

    python3 tests/glm_wave2/d2win_difftest_test.py

Scratch: build/glm2-d2win-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2win-difftest"
SANDBOX = BUILD / "sandbox/D2Win.dll"
PRIV_D2WIN = ROOT / "priv/game/1.14b/PC-100x/D2Win.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2WIN_SHA256 = (
    "5db1c83b1f57dbfc65b835eb09a6b2925e340e64196263b6b30b9e51a2c40e6a")
IMAGE_BASE = 0x6F900000
ORD_BASE = 10000
CODE_ORDS = 206
UNIQUE_CODE_VAS = 202      # 4 surplus ordinal rows re-export 4 VAs
ENTRIES = 70               # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 23, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the four non-pass rows (D2WIN_MODULE_DIFFTEST.md):
RECORD_ROW = 0x6F90C380    # ord 10124, ord_call — FLAG_POLICY record class
RECORD_PRODUCER = 0x6F90C3B5   # the add whose lifted record proves UNSAT
UL_ROWS = (0x6F914570,     # _strncpy, medium — prefix dead-flag class
           0x6F90F5D0,     # ord 10168, ord_call — prefix dead-flag class
           0x6F9172D0)     # _memset, small — prefix dead-flag class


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
    (mirrors build/glm2-d2win-difftest/select_d2win.py)."""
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
    """The d2win-w1 recipe: ALL census-leaf ordinals, banded non-leaf
    ordinals, then small/medium/nonleaf census strata — chained excludes,
    deterministic (select_d2win.py's logic on any census; no priors —
    D2Win is the corpus's seventh module, first selection)."""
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
            fns.append(cfn(0x6F900000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6F930000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(15):
            ords[ORD_BASE + i] = 0x6F910000 + 0x40 * i
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6F950000 + 0x40 * i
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
    """The real D2Win.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2WIN.exists():
            self.skipTest("no sandbox/priv D2Win.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2WIN):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2WIN_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Win.dll (run not done)")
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
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Win.dll of its own."""

    def test_manifest_lists_no_d2win(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Win.dll", m.read_text())

    def test_patch_lst_has_zero_d2win_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2win_targets"], [], tag)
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
                              if "d2win" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2WinW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2u1-run1", "d2u1-run2", "d2u1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2u1_ord_leaf.txt", "d2u1_ord_call.txt",
                  "d2u1_small.txt", "d2u1_medium.txt", "d2u1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            # every stratum list is unique VAs (206 slots -> 202 VAs; the
            # 4 aliased VAs did not land inside the picked strata)
            for s in strata:
                self.assertEqual(len(hexset(BUILD / s)), rows[s[5:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2win" / "d2win_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2u1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 66)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2u1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness", "record-artifact"))
        # and the non-pass rows are exactly the four named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass,
                         sorted((RECORD_ROW,) + UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2u1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # RECORD_ROW: seeds 0-1 policy-proven UNSAT add record, 2-3 pass
        row = by[RECORD_ROW]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs["0"], "record-artifact")
        self.assertEqual(outs["1"], "record-artifact")
        self.assertEqual(outs["2"], "pass")
        self.assertEqual(outs["3"], "pass")
        for k in ("0", "1"):
            self.assertIn(f"{RECORD_PRODUCER:#x}",
                          row["seeds"][k]["why"])
            self.assertIn("UNSAT", row["seeds"][k]["why"])
        # each UL row: at least one prefix dead-flag seed, no fail seed
        for e in UL_ROWS:
            outs = {k: v["outcome"]
                    for k, v in by[e]["seeds"].items()}
            self.assertIn("untriaged-liveness", outs.values())
            self.assertNotIn("fail", outs.values())
        # _memset's prefix is a tiny 24-instruction window (named in doc)
        why = by[0x6F9172D0]["seeds"]["0"]["why"]
        self.assertIn("24 instructions", why)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2u1-run1")
        j = BUILD / "d2win" / "d2win_pcode.jsonl"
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
        s1 = snap(self.reports["d2u1-run1"])
        self.assertEqual(s1, snap(self.reports["d2u1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 3 UL rows re-cite 3 VD; run1/run2 stay
        # the frozen pre-fold generation
        s3 = snap(self.reports["d2u1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f90f5d0, 0x6f914570, 0x6f9172d0})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 4)
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero seed lands on a semantic-divergence class at 2x budget
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            if f["entry"] == RECORD_ROW:
                # every record-artifact seed names the SAME producer
                for v in f["seeds"].values():
                    if v["outcome"] == "record-artifact":
                        self.assertIn(f"{RECORD_PRODUCER:#x}", v["why"])

    def test_combined_corpus_delta(self):
        # canonical 17-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed d2common-w1 family = 1238 unique rows
        # before this lane; +70 -> 1308. D2Win module corpus 0 -> 70
        # (66 V / 3 UL / 1 RA / 0 D).
        r = self.reports.get("d2u1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(958 + 280 + len(r["functions"]), 1308)


if __name__ == "__main__":
    unittest.main(verbosity=2)
