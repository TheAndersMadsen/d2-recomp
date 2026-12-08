#!/usr/bin/env python3
"""d2launch_difftest_test.py — machinery tests for the seventeenth-module
difftest lane (docs/fleet/D2LAUNCH_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at D2Launch.dll (`d2launch-w1`, 41 NEW rows — the
game-launcher module, process management / splash screen / config loading).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2LAUNCH_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: the ONE-export module
    shape (ord_leaf exhaustive, ord_call pool empty — the d2net
    inverse), the d2glide sizing note (nonleaf 16), the d2cmp/d2net
    no-float rule, strata shapes, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6fa70000, ordinal base 1, exactly ONE slot
    — the named "QueryInterface" export, ord 1 -> 0x6fa76330, a 2-insn
    census leaf; zero empty) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Launch.dll and
    NEITHER 1.14d patch installer's patch.lst carries a D2Launch target
    (re-parsed live with tools/intake.py when the pack is present;
    pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2launch-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, the RAW
    verdict table 36/4/1 at the frozen `--prefix 20001` recipe, the
    placement row's full witness chain (its fail exists ONLY at 20001;
    prefix 20002 and 40001 both classify seed 3 untriaged-liveness —
    the comparator's "interval opens at the last index" conservative
    rule; the astra 20,000/20,001 boundary class), the doubled-budget
    probe (zero fail/flags/lift-trap seeds, 40 pairs), op-type coverage
    37/37 over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), zero unexplained DIVERGED, and the corpus delta
    2879 -> 2920 with the six-family reconciliation.

    python3 tests/glm_wave2/d2launch_difftest_test.py

Scratch: none (fixtures only; corpus artifacts read-only).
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

BUILD = ROOT / "build/glm2-d2launch-difftest"
SANDBOX = BUILD / "sandbox/D2Launch.dll"
PRIV = ROOT / "priv/game/1.14b/PC-100x/D2Launch.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2LAUNCH_SHA256 = (
    "292ed20df036d6bb21cf2df5ace0f4b6d346ef769da2099b3b141eab77bff36b")
IMAGE_BASE = 0x6FA70000
ORD_BASE = 1
EXPORT_SLOTS = 1            # zero empty
NAMED_EXPORT = ("QueryInterface", 1)
EXPORT_VA = 0x6FA76330
ENTRIES = 41                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 1, "ord_call": 0, "small": 12, "medium": 12,
               "nonleaf": 16}
# the 5 non-pass rows (D2LAUNCH_MODULE_DIFFTEST.md):
UL_ROWS = (0x6FA73380,      # nonleaf — s1/s3 UL(18710); s0/s2 RA seeds
           0x6FA85600,      # medium — s0/s2/s3 UL(2562); s1 RA seed
           0x6FA85630,      # medium, static-CRT _strncpy — s0/s1/s3 UL(20001)
           0x6FA89320,      # small, static-CRT _memset — s0 UL(24)
           0x6FA858D0)      # small — s0-2 pass; s3 the placement row
PLACEMENT_ROW = 0x6FA858D0  # raw fail @20001; witnessed UL @20002 & @40001
PLACEMENT_PC = 0x6FA858E3   # the 32-bit dec whose SF image opens the window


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
    if count <= 0 or not pool:
        return []
    picked, _ = scale._band_pick(pool, count)
    return sorted(f["entry"] for f in picked)


def export_slots(data: bytes) -> tuple[dict[int, int], dict[str, int]]:
    """(ordinal -> absolute VA for every .text export slot,
    name -> ordinal) — mirrors build/glm2-d2launch-difftest/
    select_d2launch.py."""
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
            if r and 0x1000 <= r < 0x30000}
    return text, named


def pick_strata(cen: dict, ords: dict[int, int],
                nonleaf_n: int = 16):
    """The d2launch-w1 recipe: ALL census-leaf code ordinals (a 1-slot
    export surface), ord_call EMPTY when no non-leaf code ordinal exists,
    then small/12 + medium/12 census leaves and the d2glide-sized
    nonleaf/16 census stratum — chained excludes, deterministic
    (select_d2launch.py's logic; the d2cmp/d2net no-float rule extends to
    every stratum)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted({f["entry"] for f in rows if f["leaf"]})
    on_pool = [f for f in rows if not f["leaf"]]
    ord_call = band(on_pool, 15)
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
                    if f["entry"] not in used], nonleaf_n)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: the 1-export module shape,
    disjointness, no-float, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 3..62 insns
            fns.append(cfn(0x6FA70000 + 0x40 * i, 3 + i))
        for i in range(60):                       # non-leaves 5..200
            fns.append(cfn(0x6FA78000 + 0x40 * i, 5 + 3 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords_one_export(cen):
        """A D2Launch-shaped module: exactly ONE export, a census LEAF
        (the named QueryInterface COM stub) — no non-leaf ordinals."""
        va = 0x6FA70100
        cen[va] = cfn(va, 2)
        return {1: va}

    def test_one_export_shape(self):
        cen = self._cen()
        sel = pick_strata(cen, self._ords_one_export(cen))
        self.assertEqual(len(sel["ord_leaf"]), 1)   # the whole surface
        self.assertEqual(len(sel["ord_call"]), 0)   # pool empty
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 16)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))  # strata disjoint
        for e in flat:                               # bounds hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])        # no-float rule
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)

    def test_float_hinted_body_never_picked(self):
        cen = self._cen()
        fva = 0x6FA7F000
        cen[fva] = cfn(fva, 30, float_insn=4)
        sel = pick_strata(cen, self._ords_one_export(cen))
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(fva, flat)

    def test_nonleaf_sizing_note(self):
        """The d2glide sizing note: a 1-export module clears the >=40 bar
        only with nonleaf 16 (12+12+16+1 = 41)."""
        cen = self._cen()
        sel8 = pick_strata(cen, self._ords_one_export(cen), nonleaf_n=8)
        self.assertLess(len(sel8["nonleaf"]), 16)
        flat8 = sum(len(v) for v in sel8.values())
        self.assertLess(flat8, 40)
        sel16 = pick_strata(cen, self._ords_one_export(cen), nonleaf_n=16)
        self.assertEqual(sum(len(v) for v in sel16.values()), 41)

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_strata(cen, self._ords_one_export(cen)),
                         pick_strata(cen, self._ords_one_export(cen)))


class ExportFactsTest(unittest.TestCase):
    """The real D2Launch.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV.exists():
            self.skipTest("no sandbox/priv D2Launch.dll")
        import hashlib
        for p in (SANDBOX, PRIV):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(),
                D2LAUNCH_SHA256, f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Launch.dll (run not done)")
        code, named = export_slots(SANDBOX.read_bytes())
        self.assertEqual(len(code), EXPORT_SLOTS)
        self.assertEqual(sorted(code), [ORD_BASE])
        self.assertEqual(sorted(named.items()), [NAMED_EXPORT])
        va = code[ORD_BASE]
        self.assertEqual(va, EXPORT_VA)
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Launch.dll of its own."""

    def test_manifest_lists_no_d2launch(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Launch.dll", m.read_text())

    def test_patch_lst_has_zero_d2launch_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2launch_targets"], [], tag)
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
                              if "d2launch" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2LaunchW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l1-run1", "d2l1-run2", "d2l1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2l1_ord_leaf.txt", "d2l1_ord_call.txt",
                  "d2l1_small.txt", "d2l1_medium.txt", "d2l1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata
                 if (BUILD / s).exists() and (BUILD / s).read_text().split()]
        if len(parts) == 4:               # ord_call is EMPTY by design
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertFalse((BUILD / "d2l1_ord_call.txt")
                             .read_text().split())
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)
            self.assertIn(EXPORT_VA, sel)  # the export surface is in

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2launch" / "d2launch_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_raw_verdict_table_at_frozen_recipe(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        # the RAW 20001-recipe table (the placement row still carries its
        # raw verdict here — never masked):
        self.assertEqual(c["pass"], 36)
        self.assertEqual(c["untriaged-liveness"], 4)
        self.assertEqual(c["fail"], 1)
        self.assertEqual(c["flags"] + c["lift-trap"], 0)

    def test_placement_row_witness_chain(self):
        """0x6fa858d0 seed 3's raw `fail` exists ONLY at prefix 20001:
        the SF/PF dead-flag interval after the dec @0x6fa858e3 opens
        exactly at the budget cut (the comparator's conservative
        'interval opens at the last index' rule, compare.py
        dead_flag_prefix); prefix 20002 AND 40001 both witness the row
        as untriaged-liveness (the astra 20,000/20,001 boundary class)."""
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        row = {f["entry"]: f for f in r["functions"]}[PLACEMENT_ROW]
        self.assertEqual(row["verdict"], "fail")
        self.assertEqual({k: v["outcome"] for k, v in
                          row["seeds"].items()},
                         {"0": "pass", "1": "pass", "2": "pass",
                          "3": "fail"})
        self.assertIn(f"{PLACEMENT_PC:#x}", row["seeds"]["3"]["why"])
        self.assertIn("SF", row["seeds"]["3"]["why"])
        # the witnesses (probe workdirs written by the lane's probes)
        for tag, seeds in (("probe-fail-20002", 4),
                           ("probe-fail-40001", 4)):
            p = BUILD / tag / "report.json"
            if not p.exists():
                self.skipTest(f"no {tag} report (probe not done)")
            pr = json.loads(p.read_text())
            self.assertEqual(pr["meta"]["prefix"],
                             20002 if tag.endswith("20002") else 40001)
            prow = {f["entry"]: f for f in pr["functions"]}[PLACEMENT_ROW]
            self.assertEqual(prow["verdict"], "untriaged-liveness")
            self.assertNotIn(
                "fail", {v["outcome"] for v in prow["seeds"].values()})

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO semantic-divergence verdicts beyond the ONE named
        # placement row; every other non-pass row is untriaged-liveness
        # with the dead-flag witness phrasing.
        for f in r["functions"]:
            if f["entry"] == PLACEMENT_ROW:
                continue
            self.assertNotIn(f["verdict"],
                             ("fail", "flags", "lift-trap"), hex(f["entry"]))
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
            for v in f["seeds"].values():
                self.assertNotIn(v["outcome"], ("fail", "flags",
                                                "lift-trap"))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # the two FLAG_POLICY rows carry their RA seeds on UL rows
        ra = by[0x6FA73380]
        self.assertEqual({k: v["outcome"] for k, v in
                          ra["seeds"].items()},
                         {"0": "record-artifact", "1": "untriaged-liveness",
                          "2": "record-artifact", "3": "untriaged-liveness"})
        for k in ("0", "2"):
            self.assertIn("0x6fa733d4", ra["seeds"][k]["why"])
            self.assertIn("UNSAT", ra["seeds"][k]["why"])
            self.assertIn("cmp", ra["seeds"][k]["why"])
        ra2 = by[0x6FA85600]
        self.assertEqual(ra2["seeds"]["1"]["outcome"], "record-artifact")
        self.assertIn("0x6fa85601", ra2["seeds"]["1"]["why"])
        # the static-CRT budget-edge pair (five modules wide)
        self.assertEqual(
            {k: v["outcome"] for k, v in by[0x6FA85630]["seeds"].items()},
            {"0": "untriaged-liveness", "1": "untriaged-liveness",
             "2": "pass", "3": "untriaged-liveness"})
        self.assertEqual(
            {k: v["outcome"] for k, v in by[0x6FA89320]["seeds"].items()},
            {"0": "untriaged-liveness", "1": "pass", "2": "pass",
             "3": "pass"})
        # the remaining nonleaf UL row
        self.assertEqual(
            {k: v["outcome"] for k, v in by[0x6FA73380]["seeds"].items()},
            {"0": "record-artifact", "1": "untriaged-liveness",
             "2": "record-artifact", "3": "untriaged-liveness"})

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(len(prob["functions"]), 5)
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            for v in f["seeds"].values():
                # zero seed lands on a semantic-divergence class at 2x
                self.assertNotIn(v["outcome"],
                                 ("fail", "flags", "lift-trap"),
                                 hex(f["entry"]))
        self.assertEqual(pairs, 40)               # 5 rows x 8 seeds
        # the placement row at 8 seeds: 6 pass outright (seeds 4-7 are
        # fresh seeds — none reproduces the 20001 cut placement)
        by = {f["entry"]: f for f in prob["functions"]}
        row = by[PLACEMENT_ROW]
        outs = Counter(v["outcome"] for v in row["seeds"].values())
        self.assertGreaterEqual(outs["pass"], 6)
        self.assertEqual(outs["fail"], 0)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l1-run1")
        j = BUILD / "d2launch" / "d2launch_pcode.jsonl"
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
        self.assertEqual(len(ops), 37)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2l1-run1"])
        self.assertEqual(s1, snap(self.reports["d2l1-run2"]))
        self.assertEqual(s1, snap(self.reports["d2l1-run3"]))

    def test_combined_corpus_delta(self):
        # canonical 27-family denominator (CANONICAL_CORPUS_REPORT.md,
        # refresh-3, landed) + the landed d2glide-w1 family = 2879
        # unique rows before this lane; +41 -> 2920. The concurrent
        # d2sound-w1/d2gfx-w1/d2ddraw-w1/bnclient-w1 families are NOT
        # folded here (their own docs pin 2924/2909/2828/2892); the
        # six-family union reconciles at 3185 for the next canonical
        # refresh: 2838 + 41 + 86 + 71 + 54 + 54 + 41 (all distinct
        # PEs, disjoint by construction).
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2838 + 41 + len(r["functions"]), 2920)
        self.assertEqual(2838 + 41 + 86 + 71 + 54 + 54
                         + len(r["functions"]), 3185)
        # this lane's classification: +36 V / +5 UL / 0 DIVERGED
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 36)
        self.assertEqual(c["fail"] + c["untriaged-liveness"], 5)
        self.assertEqual(c["flags"] + c["lift-trap"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
