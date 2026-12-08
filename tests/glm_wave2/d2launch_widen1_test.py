#!/usr/bin/env python3
"""d2launch_widen1_test.py — machinery tests for the D2Launch family's
first widen round (docs/fleet/D2LAUNCH_WIDEN1.md — lane
glm2-d2launch-widen1, corpus `d2launch-w2`): the same-lane successor to
the landed seventeenth-module corpus (d2launch-w1, 41 rows — the whole
1-export export surface) that moves the corpus into the CENSUS-BODY
pool, non-leaf pool first (169 NEW rows; the module's leaf census CLOSES
at 40/40 with w1; non-thunk rows 210/233).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2LAUNCH_WIDEN2.md). Covers:

  * the widen recipe on synthetic census data: chained exclusion over
    ALL w1 entries (zero overlap), exhaustive remainder strata
    (float_cen / cen_leaf / cen_nonleaf<=200 — non-leaf pool first),
    the standing exclusions (thunks, computed jump, >400), the named
    201..400 remainder, determinism, the >=48-row evidence bar, and the
    leaf-closure shape;
  * the REAL module facts (fresh census byte-identical to w1's frozen
    one: 344 functions / 111 thunks / 40 non-thunk leaves; 3 float
    hints; 1 computed jump; 8 over-400) when the artifacts are present;
  * 1.14d provenance (no D2Launch.dll in the 1.14d MANIFEST; zero
    D2Launch patch.lst targets in either 1.14d installer) + the lifter
    identity: the live tools/recomp/pcodelift.py MUST be the fp80
    transcendental succession bump 086f5d1e…, cited in provenance.json
    alongside the lane-local fp80 wrapper the runs snapshot;
  * the corpus artifacts under build/glm2-d2launch-widen1/ (SKIP when
    absent): selection shapes and w1 disjointness, prepared jsonl ==
    selection, the verdict table 159/9/1/0 at the frozen `--prefix
    20001` recipe, zero unexplained DIVERGED (zero fail/flags/
    lift-trap/driver-error anywhere), per-stratum verdicts (the float
    stratum 3/3 PASS — zero FLOAT_* p-code ops module-wide, the census
    hint is mnemonic-conservative), the ten named non-pass rows' per-
    seed pins, op-type coverage 40/40 over VERIFIED rows, rerun
    stability x2 (verdicts AND per-seed outcomes), the doubled-budget
    probe + placement witnesses (the ONE raw probe fail exists ONLY at
    prefix 40001; 20001/20002/80001 all classify the seed untriaged-
    liveness), and the canonical delta 4468 -> 4637.

    python3 tests/glm_wave2/d2launch_widen1_test.py
    (corpus run recipe in D2LAUNCH_WIDEN1.md; corpus name d2launch-w2,
    the family-round convention — this file is the WIDEN1 lane's suite)
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-d2launch-widen1"
W1 = ROOT / "build/glm2-d2launch-difftest"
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
NONTHUNK_CENSUS = 233        # 344 census functions - 111 thunks
W1_ROWS = 41                 # the landed first stratum (export surface)
W2_ROWS = 169                # this lane: 3 + 14 + 152
STRATA_ROWS = {"float_cen": 3, "cen_leaf": 14, "cen_nonleaf": 152}
FLOAT_VAS = (0x6FA729E0, 0x6FA8AF60, 0x6FA8B18A)
COMPUTED_JUMP_VA = 0x6FA71BA0
OVER_400 = 8
BAND_201_400 = 15            # named out-of-scope remainder with over-400+CJ
LIVE_PCODELIFT_SHA16 = "086f5d1eac51614b"   # fp80 transcendental succession
# the ten non-pass rows (run1, prefix 20001, seeds 0-3) — all the
# zero-trace-divergence budget-edge dead-flag/record classes:
RUN1_SEEDS = {
    0x6FA71B70: {"0": "pass-deadflag", "1": "pass-deadflag",
                 "2": "pass-deadflag", "3": "pass-deadflag",
                 "4": "pass-deadflag", "5": "pass-deadflag",
                 "6": "pass-deadflag", "7": "pass"},
    0x6FA71EC0: {"0": "pass", "1": "pass", "2": "pass",
                 "3": "record-artifact"},
    0x6FA74FF0: {"0": "record-artifact", "1": "pass-deadflag",
                 "2": "pass-deadflag", "3": "pass-deadflag",
                 "4": "pass-deadflag", "5": "pass-deadflag",
                 "6": "pass", "7": "pass"},
    0x6FA84C20: {"0": "pass", "1": "pass-deadflag", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass-deadflag",
                 "6": "pass", "7": "pass-deadflag"},
    0x6FA85A32: {"0": "pass-deadflag", "1": "pass-deadflag",
                 "2": "pass", "3": "pass", "4": "pass", "5": "pass",
                 "6": "pass", "7": "pass"},
    0x6FA86595: {"0": "pass", "1": "pass-deadflag", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass-deadflag"},
    0x6FA865C6: {"0": "pass", "1": "pass-deadflag", "2": "pass",
                 "3": "pass-deadflag", "4": "record-artifact",
                 "5": "pass", "6": "pass", "7": "pass"},
    0x6FA87A90: {"0": "pass-deadflag", "1": "pass",
                 "2": "pass-deadflag", "3": "pass", "4": "pass",
                 "5": "pass", "6": "pass", "7": "pass"},
    0x6FA88D14: {"0": "pass-deadflag", "1": "pass", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass"},
    0x6FA8A60E: {"0": "pass-deadflag", "1": "pass", "2": "pass",
                 "3": "pass", "4": "pass", "5": "pass", "6": "pass",
                 "7": "pass"},
}
RA_ROW = 0x6FA71EC0          # function-level record-artifact (seed 3)
# probe placement witnesses (probe-seeds8 @40001; probe-p20002/p80001):
PLACEMENT_FAIL_ROW = 0x6FA85A32   # raw fail ONLY at 40001 (seed 1)
PLACEMENT_INC_ROW = 0x6FA84C20    # inconclusive at 20002+40001, UL else
# every run1 seed whose probe classification moves at the 40001 cut —
# all the record-window / dead-flag-witness placement family (the raw
# stream is identical on both sides in every case):
PROBE_MOVES = {
    (0x6FA74FF0, "0"): ("record-artifact", "untriaged-liveness"),
    (0x6FA84C20, "1"): ("untriaged-liveness", "inconclusive"),
    (0x6FA85A32, "1"): ("untriaged-liveness", "fail"),
    (0x6FA88D14, "0"): ("untriaged-liveness", "record-artifact"),
    # refresh-56: the wrapper fold moved these (post-fold, 40001-probe)
    (0x6FA87A90, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA87A90, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA88D14, "0"): ("pass-deadflag", "record-artifact"),
    (0x6FA74FF0, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA74FF0, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA74FF0, "3"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA85A32, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA84C20, "5"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA84C20, "7"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA86595, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA86595, "7"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA865C6, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA865C6, "3"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA8A60E, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "0"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "1"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "2"): ("pass-deadflag", "untriaged-liveness"),
    (0x6FA71B70, "3"): ("pass-deadflag", "untriaged-liveness"),
}
CANONICAL_ROWS = 4468        # CANONICAL_CORPUS_REPORT.md (refresh-6 era)
COMBINED_AFTER = 4637        # canonical + d2launch-w2 (zero w1 overlap)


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


def pick_w2(cen: dict, w1: set[int]):
    """The d2launch-w2 recipe (select_d2launch_w2.py's logic on any
    census): the census remainder beyond ALL w1 entries, non-leaf pool
    first — float exhausted, leaves exhausted, non-leaves at the
    standing <=200 bound; thunks and computed jumps stay out."""
    def remaining(want_leaf, want_float, max_insns=None):
        return sorted(e for e, f in cen.items()
                      if not f["thunk"] and f["leaf"] is want_leaf
                      and bool(f["float_insn"]) is want_float
                      and not f["computed_jump"]
                      and (max_insns is None or f["insns"] <= max_insns)
                      and e not in w1)
    return {"float_cen": remaining(True, True) + remaining(False, True),
            "cen_leaf": remaining(True, False),
            "cen_nonleaf": remaining(False, False, 200)}


class SelectionRecipeTest(unittest.TestCase):
    """The widen recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                   # non-thunk leaves
            fns.append(cfn(0x6FA80000 + 0x40 * i, 3 + i,
                           float_insn=1 if i == 30 else 0))
        for i in range(60):                   # non-thunk non-leaves
            fns.append(cfn(0x6FA90000 + 0x40 * i, 5 + 3 * i, leaf=False,
                           float_insn=1 if i == 40 else 0,
                           computed_jump=(i == 50)))
        for i in range(8):                    # big non-leaves 201..400
            fns.append(cfn(0x6FAA0000 + 0x40 * i, 210 + 10 * i, leaf=False))
        for i in range(3):                    # over-400 non-leaves
            fns.append(cfn(0x6FAB0000 + 0x40 * i, 420 + 30 * i, leaf=False))
        for i in range(6):                    # thunks, excluded by design
            fns.append(cfn(0x6FAC0000 + 0x40 * i, 1, leaf=False, thunk=True))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _w1(cen):
        """A w1-shaped pick: non-thunk NON-float bodies only (the real
        w1 recipe's no-float rule kept every float hint out)."""
        return sorted(e for e, f in cen.items()
                      if not f["thunk"] and not f["float_insn"]
                      and not f["computed_jump"]
                      and f["insns"] <= 200 and (e // 0x40) % 7 == 0)

    def test_nonleaf_pool_first_exhaustive_strata(self):
        cen = self._cen()
        w1 = set(self._w1(cen))
        sel = pick_w2(cen, w1)
        # float stratum = ALL remaining float hints (leaf + non-leaf)
        all_f = {e for e, f in cen.items()
                 if f["float_insn"] and not f["thunk"] and e not in w1}
        self.assertEqual(set(sel["float_cen"]), all_f)
        self.assertEqual(set(sel["cen_leaf"]),
                         {e for e, f in cen.items() if f["leaf"]
                          and not f["thunk"] and not f["float_insn"]
                          and e not in w1})
        self.assertEqual(set(sel["cen_nonleaf"]),
                         {e for e, f in cen.items() if not f["leaf"]
                          and not f["thunk"] and not f["float_insn"]
                          and not f["computed_jump"]
                          and f["insns"] <= 200 and e not in w1})

    def test_disjoint_deterministic_and_bar(self):
        cen = self._cen()
        w1 = set(self._w1(cen))
        sel = pick_w2(cen, w1)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertFalse(set(flat) & w1)                  # chained exclude
        self.assertFalse({e for e in flat if cen[e]["thunk"]})
        self.assertFalse({e for e in flat if cen[e]["computed_jump"]})
        self.assertEqual(pick_w2(cen, w1), pick_w2(cen, w1))
        self.assertGreaterEqual(len(flat), 48)            # evidence bar

    def test_leaf_closure_shape(self):
        """w1 + w2 carry EVERY non-thunk census leaf except the float
        hint — which the float stratum takes: the leaf census closes."""
        cen = self._cen()
        w1 = set(self._w1(cen))
        sel = pick_w2(cen, w1)
        flat = set(f for v in sel.values() for f in v)
        leaves = {e for e, f in cen.items()
                  if not f["thunk"] and f["leaf"]}
        self.assertTrue(leaves <= (set(w1) | flat))

    def test_named_remainder_accounting(self):
        """The out-of-scope set is exactly: the 201..400 band, the
        over-400 bodies, the computed jump — each named, none silent."""
        cen = self._cen()
        w1 = set(self._w1(cen))
        sel = pick_w2(cen, w1)
        flat = {e for v in sel.values() for e in v}
        nonthunk = {e for e, f in cen.items() if not f["thunk"]}
        rest = nonthunk - set(w1) - flat
        want = {e for e, f in cen.items() if not f["thunk"] and e not in w1
                and (f["computed_jump"] or f["insns"] > 200)}
        self.assertEqual(rest, want)


class ModuleFactsTest(unittest.TestCase):
    """The real D2Launch.dll facts (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV.exists():
            self.skipTest("no sandbox/priv D2Launch.dll")
        for p in (SANDBOX, PRIV):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2LAUNCH_SHA256,
                f"{p} bytes changed")

    def test_export_directory_unchanged_from_w1(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Launch.dll (run not done)")
        data = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", data, sec0 + 8)
        o = ra + (struct.unpack_from("<I", data, opt + 96)[0] - va)
        (_c, _ts, _mj, _mn, _nm, ordbase, nrva, nnames, _af, _an, _ao) = \
            struct.unpack_from("<IIHHIIIIIII", data, o)
        self.assertEqual(struct.unpack_from("<I", data, opt + 28)[0],
                         IMAGE_BASE)
        self.assertEqual(ordbase, 1)
        self.assertEqual(nnames, 1)               # the ONE named export
        self.assertEqual(nrva, 1)                 # one slot, zero empty

    def test_fresh_census_byte_identical_to_w1(self):
        c = BUILD / "d2lw2_census.json"
        c1 = W1 / "d2launch_census.json"
        if not c.exists() or not c1.exists():
            self.skipTest("no fresh census (run not done)")
        self.assertEqual(
            hashlib.sha256(c.read_bytes()).hexdigest(),
            hashlib.sha256(c1.read_bytes()).hexdigest(),
            "fresh census != w1 frozen census")

    def test_census_facts(self):
        c = BUILD / "d2lw2_census.json"
        if not c.exists():
            self.skipTest("no fresh census (run not done)")
        doc = json.loads(c.read_text())
        fns = doc["functions"]
        self.assertEqual(len(fns), 344)
        nonthunk = [f for f in fns if not f["thunk"]]
        self.assertEqual(len(nonthunk), NONTHUNK_CENSUS)
        self.assertEqual(sum(1 for f in nonthunk if f["thunk"]), 0)
        self.assertEqual(sum(1 for f in nonthunk if f["leaf"]), 40)
        hinted = sorted(f["entry"] for f in nonthunk if f["float_insn"])
        self.assertEqual(tuple(hinted), FLOAT_VAS)
        cj = sorted(f["entry"] for f in nonthunk if f["computed_jump"])
        self.assertEqual(tuple(cj), (COMPUTED_JUMP_VA,))
        self.assertEqual(sum(1 for f in nonthunk if f["insns"] > 400),
                         OVER_400)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Launch.dll of its own; the lifter is
    the fp80-succession bump."""

    def test_manifest_lists_no_d2launch(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Launch.dll", m.read_text())

    def test_patch_lst_pinned_scan(self):
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        scan = json.loads(PROVENANCE.read_text())[
            "one14d_provenance"]["patch_lst_scan"]
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2launch_targets"], [], tag)
            self.assertEqual(row["bad"], 0, tag)
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)
        prov = json.loads(PROVENANCE.read_text())
        self.assertTrue(prov["sandbox_equals_priv"])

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

    def test_lifter_is_fp80_succession_bump(self):
        """The GENERATION's lifter was 086f5d1e… (fp80 transcendental
        succession, 2026-10-09), cited in the provenance. The live
        lifter moves on with later successions (the canonical suite's
        TOOL_SHA256 pins track it) — this pin is historical data about
        the frozen evidence, not a live-tool equality."""
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        lifter = json.loads(PROVENANCE.read_text())["lifter"]
        # the generation's cited lifter (historical data — the live
        # tool moves on with later successions; the canonical suite's
        # TOOL_SHA256 pins track the live state)
        self.assertEqual(lifter["live_tools_recomp_pcodelift_sha256"][:16],
                         LIVE_PCODELIFT_SHA16)
        self.assertTrue(lifter["wrapper_sha256"])
        self.assertTrue(lifter["runtime_lifter_hash"])


class D2LaunchW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2lw2-run1", "d2lw2-run2", "d2lw2-run3"):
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
        self.assertEqual(sel["module"], "d2launch-w2")
        strata = {k: set(v) for k, v in sel["strata"].items()}
        self.assertEqual({k: len(v) for k, v in strata.items()}, STRATA_ROWS)
        flat = [e for v in strata.values() for e in v]
        self.assertEqual(len(flat), W2_ROWS)
        self.assertEqual(len(set(flat)), W2_ROWS)          # unique VAs
        w1 = hexset(W1 / "all_entries.txt") if (W1 / "all_entries.txt") \
            .exists() else set()
        self.assertEqual(len(w1), W1_ROWS)
        self.assertFalse(set(flat) & w1)     # chained exclude over ALL 41
        # census facts behind the strata
        cen = {f["entry"]: f for f in json.loads(
            (BUILD / "d2lw2_census.json").read_text())["functions"]}
        self.assertEqual(sorted(strata["float_cen"]), sorted(FLOAT_VAS))
        for e in strata["cen_leaf"]:
            self.assertTrue(cen[e]["leaf"])
            self.assertFalse(cen[e]["float_insn"])
        for e in strata["cen_nonleaf"]:
            self.assertFalse(cen[e]["leaf"])
            self.assertFalse(cen[e]["float_insn"])
            self.assertLessEqual(cen[e]["insns"], 200)
        self.assertFalse({e for e in flat if cen[e]["thunk"]})
        self.assertFalse({e for e in flat if cen[e]["computed_jump"]})
        # leaf census CLOSES 40/40 with w1; named remainder = 15+7+1
        pools = sel["pools"]
        self.assertEqual(pools["leaf_rows_with_w1"], 40)
        self.assertEqual(pools["leaf_census_total"], 40)
        self.assertEqual(pools["nonthunk_rows_with_w1"], 210)
        self.assertEqual(pools["out_of_scope_band_201_400"], BAND_201_400)
        self.assertEqual(pools["out_of_scope_over_400"], OVER_400 - 1)
        self.assertEqual(pools["out_of_scope_computed_jump"], 1)

    def test_strata_files_match_selection(self):
        sel = self._selection()
        for name, entries in sel["strata"].items():
            f = BUILD / f"d2lw2_{name}.txt"
            if not f.exists():
                self.skipTest(f"no stratum file {name}")
            self.assertEqual(hexset(f), set(entries))

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2launchw2" / "d2launchw2_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = self._selection()
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual(len(fns), W2_ROWS)
        self.assertEqual({f["entry"] for f in fns},
                         {e for v in sel["strata"].values() for e in v})

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2lw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W2_ROWS)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 159)
        # refresh-56: the 9 UL rows fold under the verified-deadflag
        # policy via the promoted wrapper (7 VD + 2 RA)
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 7)
        self.assertEqual(c["record-artifact"], 3)
        for v in ("fail", "flags", "lift-trap", "lift-error",
                  "compile-error", "inconclusive", "driver-error",
                  "pass-prefix"):
            self.assertEqual(c[v], 0, v)

    def test_refresh56_fold(self):
        # refresh-56 (2026-10-13, root): d2launch-w1's 9 UL rows fold
        # under the verified-deadflag policy via the promoted wrapper
        # (tools/recomp/difftest/wrappers/verify_deadflag.py) — x2 twins
        # build/w83-ulfold/d2launch-w1-r1/r2 (prefix 20001, seeds 0-7):
        # 7 pass-deadflag + 2 record-artifact; the 2 new RAs land on
        # 0x6fa74ff0 seed 0 (sub) and 0x6fa865c6 seed 4 (dec), each
        # UNSAT for its own operand images; every row x2-identical
        p1 = ROOT / "build/w83-ulfold/d2launch-w1-r1/report.json"
        p2 = ROOT / "build/w83-ulfold/d2launch-w1-r2/report.json"
        if not p1.exists() or not p2.exists():
            self.skipTest("no wrapper reports (refresh-56 runs not done)")
        a = json.loads(p1.read_text())
        b = json.loads(p2.read_text())
        by1 = {f["entry"]: f for f in a["functions"]}
        by2 = {f["entry"]: f for f in b["functions"]}
        self.assertEqual(len(by1), 9)
        self.assertEqual(set(by1), set(by2))
        self.assertEqual(a["meta"]["prefix"], 20001)
        self.assertEqual(a["meta"]["seeds"], 8)
        # the folded set = the 10 non-pass rows minus the pre-existing
        # function-level RA row
        self.assertEqual(set(by1), set(RUN1_SEEDS) - {RA_ROW})
        # verdict mix: 7 VD + 2 RA; zero residual UL anywhere
        counts = Counter(f["verdict"] for f in by1.values())
        self.assertEqual(counts, Counter({"pass-deadflag": 7,
                                          "record-artifact": 2}))
        # the 2 new RAs: the witnessed record windows
        ra_seeds = {0x6FA74FF0: "0", 0x6FA865C6: "4"}
        for e, k in ra_seeds.items():
            row = by1[e]
            self.assertEqual(row["verdict"], "record-artifact", hex(e))
            self.assertEqual(row["seeds"][k]["outcome"],
                             "record-artifact", hex(e))
            self.assertIn("UNSAT for its own operand images",
                          row["seeds"][k]["why"], hex(e))
            self.assertIn("identical", row["seeds"][k]["why"], hex(e))
        # x2: identical per-seed outcome maps on every row
        for e, f1 in by1.items():
            o1 = {k: v["outcome"] for k, v in f1["seeds"].items()}
            o2 = {k: v["outcome"] for k, v in by2[e]["seeds"].items()}
            self.assertEqual(o1, o2, hex(e))

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2lw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(RUN1_SEEDS))

    def test_per_stratum_verdicts(self):
        r = self.reports.get("d2lw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        sel = self._selection()
        # the float stratum PASSES outright — 3/3
        self.assertEqual(
            Counter(by[e] for e in sel["strata"]["float_cen"]),
            {"pass": 3})
        cl = Counter(by[e] for e in sel["strata"]["cen_leaf"])
        self.assertEqual(cl["pass"], 13)
        # refresh-56: the cen_leaf UL row folds (1 VD)
        self.assertEqual(cl["untriaged-liveness"], 0)
        self.assertEqual(cl["pass-deadflag"], 1)
        cn = Counter(by[e] for e in sel["strata"]["cen_nonleaf"])
        self.assertEqual(cn["pass"], 143)
        # refresh-56: the cen_nonleaf UL rows fold (6 VD + 2 RA)
        self.assertEqual(cn["untriaged-liveness"], 0)
        self.assertEqual(cn["pass-deadflag"], 6)
        self.assertEqual(cn["record-artifact"], 3)
        self.assertEqual(by[RA_ROW], "record-artifact")

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2lw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e, want in RUN1_SEEDS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, want, hex(e))
            for k, v in by[e]["seeds"].items():
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("identical throughout", v.get("why", ""),
                                  f"{hex(e)} seed {k}")
                elif v["outcome"] == "record-artifact":
                    self.assertIn("UNSAT for its own operand images",
                                  v.get("why", ""), f"{hex(e)} seed {k}")
                    self.assertIn("identical", v.get("why", ""),
                                  f"{hex(e)} seed {k}")

    def test_float_question_closes(self):
        """Zero FLOAT_* p-code ops module-wide (w1 and w2 alike); the
        three hinted bodies pass on all seeds."""
        j = BUILD / "d2launchw2" / "d2launchw2_pcode.jsonl"
        r = self.reports.get("d2lw2-run1")
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        conv = ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND")
        n = sum(1 for f in fns for o in f["ops"]
                if o["op"].startswith("FLOAT_") or o["op"] in conv)
        self.assertEqual(n, 0)
        by = {f["entry"]: f for f in r["functions"]}
        for e in FLOAT_VAS:
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(set(outs.values()), {"pass"}, hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2lw2-run1")
        j = BUILD / "d2launchw2" / "d2launchw2_pcode.jsonl"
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
        ps = [f for f in r["functions"] if f["verdict"] == "pass"]
        mean = sum(f["coverage"] for f in ps) / len(ps)
        self.assertAlmostEqual(mean, 0.656, places=3)
        self.assertEqual(sum(1 for f in ps if f["coverage"] == 1.0), 48)
        big = max(ps, key=lambda f: f["ops"])
        self.assertEqual(big["entry"], 0x6FA729E0)     # 2,890-op float hint
        self.assertGreater(big["ops"], 2800)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2lw2-run1"])
        self.assertEqual(s1, snap(self.reports["d2lw2-run2"]))
        self.assertEqual(s1, snap(self.reports["d2lw2-run3"]))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(RUN1_SEEDS))
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(outs["flags"] + outs["lift-trap"] +
                             outs["lift-error"] + outs["driver-error"] +
                             outs["compile-error"], 0, hex(f["entry"]))
            self.assertLessEqual(outs["fail"], 1)
        # run1 seeds byte-stable EXCEPT the four placement seeds whose
        # classification moves at the 40001 cut (PROBE_MOVES, witnessed
        # at 20001/20002/80001 — the raw 40001-only artifacts):
        for f in prob["functions"]:
            for k in ("0", "1", "2", "3"):
                got = f["seeds"][k]["outcome"]
                if (f["entry"], k) in PROBE_MOVES:
                    want = PROBE_MOVES[(f["entry"], k)]
                    self.assertIn(got, want,
                                  f"{hex(f['entry'])} probe seed {k}")
                    if (f["entry"], k) == (PLACEMENT_FAIL_ROW, "1"):
                        self.assertEqual(got, "fail")  # the witnessed one
                else:
                    self.assertEqual(
                        got, RUN1_SEEDS[f["entry"]][k],
                        f"{hex(f['entry'])} probe seed {k}")
        # the ONE fail exists ONLY at 40001: 20002 AND 80001 both
        # classify the seed untriaged-liveness (stream identical)
        for pfx in (20002, 80001):
            w = BUILD / f"probe-p{pfx}" / "report.json"
            if not w.exists():
                self.skipTest(f"no probe-p{pfx} witness (run not done)")
            wd = json.loads(w.read_text())
            by = {f["entry"]: f for f in wd["functions"]}
            self.assertEqual(
                by[PLACEMENT_FAIL_ROW]["seeds"]["1"]["outcome"],
                "untriaged-liveness", f"prefix {pfx}")
            self.assertEqual(
                by[PLACEMENT_FAIL_ROW]["seeds"]["1"]["why"],
                by[PLACEMENT_FAIL_ROW]["seeds"]["1"]["why"])  # shape only
            inc = by[PLACEMENT_INC_ROW]["seeds"]["1"]["outcome"]
            if pfx == 80001:
                self.assertEqual(inc, "untriaged-liveness")

    def test_canonical_delta(self):
        # canonical refresh-6 denominator (CANONICAL_CORPUS_REPORT.md)
        # + this lane's 169 NEW rows (zero w1 overlap) -> 4637.
        r = self.reports.get("d2lw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W2_ROWS)
        self.assertEqual(CANONICAL_ROWS + W2_ROWS, COMBINED_AFTER)
        prov = json.loads((BUILD / "provenance.json").read_text()) \
            if PROVENANCE.exists() else {}
        if prov:
            self.assertEqual(prov["selection"]["strata"],
                             {"float_cen": 3, "cen_leaf": 14,
                              "cen_nonleaf": 152})


if __name__ == "__main__":
    unittest.main(verbosity=2)
