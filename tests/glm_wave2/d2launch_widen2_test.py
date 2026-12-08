#!/usr/bin/env python3
"""d2launch_widen2_test.py — machinery tests for the D2Launch family's
second widen round (docs/fleet/D2LAUNCH_WIDEN2.md — lane
glm2-d2launch-widen2, corpus `d2launch-w3`): the same-lane successor to
the landed widen1 round (d2launch-w2, 169 rows) that CLOSES the module's
non-thunk census by taking the ENTIRE named 23-body remainder — the
chained --exclude over ALL 210 landed entries (w1's 41 + w2's 169) —
with one honest exception: the computed-jump body 0x6fa71ba0 whose
BRANCHIND does NOT resolve in the p-code export (no witnessable flow),
so the module closes at 232/233 with that one body named as the gap.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2LAUNCH_WIDEN2.md). Covers:

  * the widen2 recipe on synthetic census data: the remainder beyond
    ALL landed entries partitions into band_201_400 / over_400 / cj;
    the CJ BRANCHIND-resolution gate both ways (resolved -> in,
    unresolved -> excluded AND named); determinism; the >=20-row
    evidence bar; closure arithmetic;
  * the REAL module facts (fresh census byte-identical to the frozen
    one: 344 functions / 111 thunks / 40 non-thunk leaves; the
    23-VA remainder pinned);
  * 1.14d provenance (no D2Launch.dll in the 1.14d MANIFEST; zero
    D2Launch patch.lst targets in either 1.14d installer) + the lifter
    identity: the live tools/recomp/pcodelift.py MUST be the fp80
    succession bump 086f5d1e…, cited in provenance.json;
  * the corpus artifacts under build/glm2-d2launch-widen2/ (SKIP when
    absent): selection shapes + zero landed overlap, prepared jsonl ==
    selection, the verdict table 21/1/0/0 at the frozen `--prefix
    20001` recipe, zero unexplained DIVERGED, per-stratum verdicts,
    the UL row's zero-trace-divergence pins, jumptable recovery (every
    corpus BRANCHIND resolves; the gap body's does not), op-type
    coverage 37/37 over VERIFIED rows, rerun stability x2, the
    doubled-budget probe + 80001 witness (no fail/RA/flags at any
    cut), and the canonical delta 4637 -> 4659 at 232/233.

    python3 tests/glm_wave2/d2launch_widen2_test.py
    (corpus run recipe in D2LAUNCH_WIDEN2.md; corpus name d2launch-w3,
    the family-round convention — this file is the WIDEN2 lane's suite)
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build/glm2-d2launch-widen2"
W1 = ROOT / "build/glm2-d2launch-difftest"
W2 = ROOT / "build/glm2-d2launch-widen1"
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
W1_ROWS = 41                 # landed round 1 (export surface)
W2_ROWS = 169                # landed round 2 (widen1)
LANDED = W1_ROWS + W2_ROWS   # 210 — the chained exclude set
REMAINDER = 23               # the named remainder this lane takes
W3_ROWS = 22                 # picked: 15 band + 7 over-400
BAND_201_400 = 15
OVER_400_REM = 7
CJ_VA = 0x6FA71BA0           # the ONE named gap (BRANCHIND unresolved)
REMAINDER_VAS = (
    0x6FA71700, 0x6FA71BA0, 0x6FA734B0, 0x6FA73A90, 0x6FA75560,
    0x6FA75A80, 0x6FA76980, 0x6FA76D60, 0x6FA77BB0, 0x6FA78110,
    0x6FA78730, 0x6FA78D30, 0x6FA7B690, 0x6FA7C000, 0x6FA7CCD0,
    0x6FA7CFC0, 0x6FA7E4F0, 0x6FA84050, 0x6FA85E1F, 0x6FA86734,
    0x6FA897C7, 0x6FA89AF0, 0x6FA8AB95,
)
LIVE_PCODELIFT_SHA16 = "086f5d1eac51614b"   # fp80 transcendental succession
CENSUS_SHA256 = "f867450be370cd8aefb10432a75f4bfa5fb9ace2629f8749b39f90d23adc7c73"
# run1 (prefix 20001, seeds 0-3): the ONE non-pass row, the
# zero-trace-divergence dead-flag class (LIFTER.md §11 / FLAG_POLICY):
RUN1_SEEDS = {
    0x6FA7CFC0: {"0": "pass", "1": "pass",
                 "2": "untriaged-liveness", "3": "untriaged-liveness"},
}
CANONICAL_ROWS = 4637        # refresh-7 denominator (widen1's combined)
COMBINED_AFTER = 4659        # canonical + d2launch-w3 (zero overlap)
CLOSURE_AFTER = 232          # non-thunk census closed with the CJ gap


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


def pick_w3(cen: dict, landed: set[int], resolved: dict[int, bool]):
    """The d2launch-w3 recipe (select_d2launch_w3.py's logic on any
    census): the ENTIRE non-thunk remainder beyond ALL landed entries,
    partitioned band_201_400 / over_400 / cj; a computed-jump body
    joins ONLY when its BRANCHIND resolves (resolved[] gate), else it
    lands in cj_gap — named, never silent."""
    rem = sorted(e for e, f in cen.items()
                 if not f["thunk"] and e not in landed)
    band = [e for e in rem if 200 < cen[e]["insns"] <= 400
            and not cen[e]["computed_jump"]]
    big = [e for e in rem if cen[e]["insns"] > 400
           and not cen[e]["computed_jump"]]
    cj, gap = [], []
    for e in rem if False else (e for e in rem if cen[e]["computed_jump"]):
        (cj if resolved.get(e, False) else gap).append(e)
    return {"band_201_400": band, "over_400": big, "cj": cj,
            "cj_gap": gap}


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(6):                    # landed-shaped filler
            fns.append(cfn(0x6FA80000 + 0x40 * i, 4 + i))
        for i in range(6):                    # band remainder 201..400
            fns.append(cfn(0x6FAA0000 + 0x40 * i, 210 + 10 * i, leaf=False))
        for i in range(2):                    # over-400 remainder
            fns.append(cfn(0x6FAB0000 + 0x40 * i, 420 + 30 * i, leaf=False))
        fns.append(cfn(0x6FAC0000, 15, leaf=False, computed_jump=True))
        for i in range(4):                    # thunks, excluded by design
            fns.append(cfn(0x6FAD0000 + 0x40 * i, 1, leaf=False, thunk=True))
        return {f["entry"]: f for f in fns}

    def test_remainder_partitions_into_named_strata(self):
        cen = self._cen()
        landed = {e for e in cen if cen[e]["insns"] <= 200
                  and not cen[e]["computed_jump"] and not cen[e]["thunk"]}
        sel = pick_w3(cen, landed, resolved={0x6FAC0000: False})
        rem = sorted(e for e, f in cen.items()
                     if not f["thunk"] and e not in landed)
        flat = [e for e in sel["band_201_400"] + sel["over_400"] + sel["cj"]]
        self.assertEqual(sorted(flat) + sel["cj_gap"], rem)   # partition
        self.assertEqual(sel["band_201_400"],
                         [0x6FAA0000 + 0x40 * i for i in range(6)])
        self.assertEqual(sel["over_400"],
                         [0x6FAB0000, 0x6FAB0040])
        self.assertEqual(sel["cj_gap"], [0x6FAC0000])

    def test_cj_gate_both_ways(self):
        cen = self._cen()
        landed = {e for e in cen if cen[e]["insns"] <= 200
                  and not cen[e]["computed_jump"] and not cen[e]["thunk"]}
        inc = pick_w3(cen, landed, resolved={0x6FAC0000: True})
        self.assertEqual(inc["cj"], [0x6FAC0000])
        self.assertEqual(inc["cj_gap"], [])
        exc = pick_w3(cen, landed, resolved={0x6FAC0000: False})
        self.assertEqual(exc["cj"], [])
        self.assertEqual(exc["cj_gap"], [0x6FAC0000])     # named, not silent
        # an unresolved-but-unlisted CJ defaults to the gap (honest)
        dflt = pick_w3(cen, landed, resolved={})
        self.assertEqual(dflt["cj_gap"], [0x6FAC0000])

    def test_zero_landed_overlap_deterministic_and_bar(self):
        cen = self._cen()
        landed = {e for e in cen if cen[e]["insns"] <= 200
                  and not cen[e]["computed_jump"] and not cen[e]["thunk"]}
        sel = pick_w3(cen, landed, resolved={0x6FAC0000: False})
        flat = [e for k in ("band_201_400", "over_400", "cj")
                for e in sel[k]]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertFalse(set(flat) & landed)              # chained exclude
        self.assertFalse({e for e in flat if cen[e]["thunk"]})
        self.assertFalse({e for e in flat if cen[e]["float_insn"]})
        self.assertEqual(pick_w3(cen, landed, {}), pick_w3(cen, landed, {}))

    def test_closure_arithmetic_with_named_gap(self):
        """picked + landed + named gap == the whole non-thunk census."""
        cen = self._cen()
        landed = {e for e in cen if cen[e]["insns"] <= 200
                  and not cen[e]["computed_jump"] and not cen[e]["thunk"]}
        sel = pick_w3(cen, landed, resolved={0x6FAC0000: False})
        nonthunk = {e for e, f in cen.items() if not f["thunk"]}
        self.assertEqual(len(landed)
                         + len(sel["band_201_400"])
                         + len(sel["over_400"])
                         + len(sel["cj"])
                         + len(sel["cj_gap"]), len(nonthunk))


class ModuleFactsTest(unittest.TestCase):
    """The real D2Launch.dll facts (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV.exists():
            self.skipTest("no sandbox/priv D2Launch.dll")
        for p in (SANDBOX, PRIV):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2LAUNCH_SHA256,
                f"{p} bytes changed")

    def test_image_base_unchanged(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Launch.dll")
        import struct
        data = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        self.assertEqual(struct.unpack_from("<I", data, pe + 24 + 28)[0],
                         IMAGE_BASE)

    def test_fresh_census_byte_identical_to_frozen(self):
        c = BUILD / "d2lw3_census.json"
        if not c.exists():
            self.skipTest("no fresh census (run not done)")
        self.assertEqual(hashlib.sha256(c.read_bytes()).hexdigest(),
                         CENSUS_SHA256, "fresh census != frozen census")
        if (W1 / "d2launch_census.json").exists():
            self.assertEqual(
                hashlib.sha256((W1 / "d2launch_census.json")
                               .read_bytes()).hexdigest(), CENSUS_SHA256)

    def test_census_facts_and_remainder_pinned(self):
        c = BUILD / "d2lw3_census.json"
        if not c.exists():
            self.skipTest("no fresh census (run not done)")
        doc = json.loads(c.read_text())
        fns = doc["functions"]
        self.assertEqual(len(fns), 344)
        nonthunk = {f["entry"]: f for f in fns if not f["thunk"]}
        self.assertEqual(len(nonthunk), NONTHUNK_CENSUS)
        self.assertEqual(sum(1 for f in nonthunk.values() if f["leaf"]), 40)
        self.assertEqual(sum(1 for f in nonthunk.values()
                             if f["float_insn"]), 3)
        landed = set()
        for d in (W1, W2):
            p = d / "all_entries.txt"
            if p.exists():
                landed |= hexset(p)
        self.assertEqual(len(landed), LANDED)
        rem = sorted(e for e in nonthunk if e not in landed)
        self.assertEqual(tuple(rem), REMAINDER_VAS)
        self.assertEqual(len(rem), REMAINDER)
        band = [e for e in rem if 200 < nonthunk[e]["insns"] <= 400
                and not nonthunk[e]["computed_jump"]]
        big = [e for e in rem if nonthunk[e]["insns"] > 400
               and not nonthunk[e]["computed_jump"]]
        cj = [e for e in rem if nonthunk[e]["computed_jump"]]
        self.assertEqual((len(band), len(big), cj),
                         (BAND_201_400, OVER_400_REM, [CJ_VA]))
        self.assertEqual(len(band) + len(big) + len(cj), REMAINDER)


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
        prov = json.loads(PROVENANCE.read_text())
        scan = prov["one14d_provenance"]["patch_lst_scan"]
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2launch_targets"], [], tag)
            self.assertEqual(row["bad"], 0, tag)
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)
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


class D2LaunchW3ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2lw3-run1", "d2lw3-run2", "d2lw3-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def _selection(self):
        f = BUILD / "selection.json"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        return json.loads(f.read_text())

    def test_selection_shapes_and_zero_landed_overlap(self):
        sel = self._selection()
        self.assertEqual(sel["module"], "d2launch-w3")
        strata = {k: set(v) for k, v in sel["strata"].items()}
        self.assertEqual(len(strata["band_201_400"]), BAND_201_400)
        self.assertEqual(len(strata["over_400"]), OVER_400_REM)
        self.assertEqual(strata["cj"], set())       # BRANCHIND unresolved
        self.assertEqual(strata["cj_gap"], {CJ_VA})
        flat = sorted(strata["band_201_400"] | strata["over_400"])
        self.assertEqual(len(flat), W3_ROWS)
        landed = set()
        for d in (W1, W2):
            p = d / "all_entries.txt"
            if p.exists():
                landed |= hexset(p)
        self.assertEqual(len(landed), LANDED)
        self.assertEqual(len(sel["exclude_landed"]), LANDED)
        self.assertFalse(set(flat) & landed)   # chained exclude over ALL 210
        self.assertFalse(set(flat) & strata["cj_gap"])
        pools = sel["pools"]
        self.assertEqual(pools["landed_with_w1_w2"], LANDED)
        self.assertEqual(pools["remainder_total"], REMAINDER)
        self.assertGreaterEqual(pools["picked_total"], 20)  # evidence bar
        self.assertEqual(pools["picked_total"], W3_ROWS)
        self.assertEqual(pools["cj_included"], 0)
        self.assertEqual(pools["cj_gap_named"], [CJ_VA])
        self.assertEqual(pools["closure_after_lane"], CLOSURE_AFTER)
        self.assertEqual(pools["thunks_excluded_by_design"], 111)

    def test_strata_files_match_selection(self):
        sel = self._selection()
        for name in ("band_201_400", "over_400", "cj", "cj_gap"):
            f = BUILD / f"d2lw3_{name}.txt"
            if not f.exists():
                self.skipTest(f"no stratum file {name}")
            self.assertEqual(hexset(f), set(sel["strata"][name]))

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2launchw3" / "d2launchw3_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = self._selection()
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual(len(fns), W3_ROWS)
        self.assertEqual({f["entry"] for f in fns},
                         set(sel["strata"]["band_201_400"])
                         | set(sel["strata"]["over_400"]))

    def test_gap_body_branchind_unresolved(self):
        """The named gap is exactly: the CJ body's BRANCHIND carries no
        resolved targets in the export — no witnessable flow."""
        p = BUILD / "d2lw3_pcode.json"
        if not p.exists():
            self.skipTest("no p-code export (run not done)")
        by = {f["entry"]: f
              for f in json.loads(p.read_text())["functions"]}
        self.assertIn(CJ_VA, by)
        jts = by[CJ_VA].get("jumptables") or []
        self.assertEqual(len(jts), 1)
        self.assertEqual(jts[0]["targets"], [])
        self.assertFalse(jts[0]["resolved"])
        # every corpus body's jumptables RESOLVE (the gate's other side)
        j = BUILD / "d2launchw3" / "d2launchw3_pcode.jsonl"
        if not j.exists():
            self.skipTest("no prepared jsonl (run not done)")
        n_jt = n_tgt = 0
        for l in j.read_text().splitlines():
            f = json.loads(l)
            for t in f.get("jumptables") or ():
                n_jt += 1
                self.assertTrue(t["resolved"], hex(f["entry"]))
                self.assertTrue(t["targets"], hex(f["entry"]))
                n_tgt += len(t["targets"])
        self.assertEqual(n_jt, 8)
        self.assertEqual(n_tgt, 53)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2lw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W3_ROWS)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 21)
        self.assertEqual(c["untriaged-liveness"], 1)
        for v in ("fail", "flags", "record-artifact", "lift-trap",
                  "lift-error", "compile-error", "inconclusive",
                  "driver-error", "pass-prefix"):
            self.assertEqual(c[v], 0, v)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2lw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(RUN1_SEEDS))

    def test_per_stratum_verdicts(self):
        r = self.reports.get("d2lw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        sel = self._selection()
        self.assertEqual(
            Counter(by[e] for e in sel["strata"]["band_201_400"]),
            {"pass": 14, "untriaged-liveness": 1})
        self.assertEqual(
            Counter(by[e] for e in sel["strata"]["over_400"]),
            {"pass": 7})

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2lw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e, want in RUN1_SEEDS.items():
            outs = {k: v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual(outs, want, hex(e))
            for k, v in by[e]["seeds"].items():
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("identical throug", v.get("why", ""),
                                  f"{hex(e)} seed {k}")
                    self.assertIn("LIFTER.md", v.get("why", ""),
                                  f"{hex(e)} seed {k}")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2lw3-run1")
        j = BUILD / "d2launchw3" / "d2launchw3_pcode.jsonl"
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
        # the float question stays closed: zero FLOAT_* ops anywhere
        conv = ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND")
        self.assertEqual([op for op in ops
                          if op.startswith("FLOAT_") or op in conv], [])
        ps = [f for f in r["functions"] if f["verdict"] == "pass"]
        mean = sum(f["coverage"] for f in ps) / len(ps)
        self.assertAlmostEqual(mean, 0.386, places=3)
        self.assertEqual(
            sum(1 for f in ps if f.get("seeds_returned", 0) > 0), 15)
        big = max(ps, key=lambda f: f["ops"])
        self.assertEqual(big["entry"], 0x6FA86734)   # the module's largest
        self.assertEqual(big["ops"], 5050)           # census body (906 insns)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"], v["why"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2lw3-run1"])
        self.assertEqual(s1, snap(self.reports["d2lw3-run2"]))
        # refresh-71: run3 (the cited report) carries the wrapper fold
        # in-place — 0x6fa7cfc0 (the documented budget-edge row)
        # verifies pass-deadflag (w83-ulfold/d2launch-widen2-r1/r2)
        s3 = snap(self.reports["d2lw3-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6fa7cfc0})
        self.assertEqual(s1[0x6fa7cfc0][0], "untriaged-liveness")
        self.assertEqual(s3[0x6fa7cfc0][0], "pass-deadflag")

    def test_probe_budget_stability(self):
        """At 40001 AND 80001 the non-pass row never leaves the
        zero-trace-divergence family: no fail / RA / flags / trap at
        any cut; extra seeds either pass outright or join the same UL
        class."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(RUN1_SEEDS))
        for label, path, want in (
                ("40001", BUILD / "probe-seeds8" / "report.json",
                 {"0": "pass", "1": "pass", "2": "untriaged-liveness",
                  "3": "untriaged-liveness", "4": "pass", "5": "pass",
                  "6": "untriaged-liveness", "7": "pass"}),
                ("80001", BUILD / "probe-p80001" / "report.json",
                 {"0": "pass", "1": "pass", "2": "untriaged-liveness",
                  "3": "untriaged-liveness", "4": "pass", "5": "pass",
                  "6": "untriaged-liveness", "7": "pass"})):
            if not path.exists():
                self.skipTest(f"no probe-{label} report (run not done)")
            wd = json.loads(path.read_text())
            by = {f["entry"]: f for f in wd["functions"]}
            outs = {k: v["outcome"]
                    for k, v in by[0x6FA7CFC0]["seeds"].items()}
            self.assertEqual(outs, want, f"prefix {label}")
            for k, v in by[0x6FA7CFC0]["seeds"].items():
                self.assertIn(v["outcome"], ("pass", "untriaged-liveness"),
                              f"prefix {label} seed {k}: placement move")
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("identical throug", v.get("why", ""))
        # run1's own four seeds agree with the probe's first four
        r = self.reports.get("d2lw3-run1")
        if r is not None:
            by = {f["entry"]: f for f in r["functions"]}
            for k in "0123":
                self.assertEqual(
                    by[0x6FA7CFC0]["seeds"][k]["outcome"],
                    prob["functions"][0]["seeds"][k]["outcome"],
                    f"run1 vs probe seed {k}")

    def test_canonical_delta_and_closure(self):
        # canonical refresh-7 denominator + this lane's 22 NEW rows
        # (zero landed overlap) -> 4659; closure 232/233 with the one
        # named CJ gap.
        r = self.reports.get("d2lw3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), W3_ROWS)
        self.assertEqual(CANONICAL_ROWS + W3_ROWS, COMBINED_AFTER)
        self.assertEqual(LANDED + W3_ROWS, CLOSURE_AFTER)
        self.assertEqual(CLOSURE_AFTER + 1, NONTHUNK_CENSUS)  # the CJ gap
        if PROVENANCE.exists():
            sel = json.loads(PROVENANCE.read_text())["selection"]
            self.assertEqual(sel["named_gap"]["computed_jump"], [CJ_VA])


if __name__ == "__main__":
    unittest.main(verbosity=2)
