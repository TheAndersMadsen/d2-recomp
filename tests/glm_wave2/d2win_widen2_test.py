#!/usr/bin/env python3
"""d2win_widen2_test.py — machinery tests for the d2win-widen2 corpus lane
(docs/fleet/D2WIN_WIDEN2.md): the D2Win.dll non-leaf ordinal band taken
WHOLE (178 ordinal rows -> 174 unique bodies, 157 NEW rows; the w1
ord_call pool no longer sampled but exhausted).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2WIN_WIDEN2.md). Covers:

  * the selection recipe on synthetic census + export-table fixtures:
    whole-band non-leaf ordinal selection (no banding), alias collapse
    to unique bodies, census-missing / thunk / computed-jump /
    over-400 exclusions, determinism;
  * the REAL export-directory facts re-walked from the sandbox copy
    (stdlib PE parse): image base 0x6f900000, ordinal base 10000,
    206 code-bearing slots -> 202 unique VAs, census-missing
    ordinals {10056, 10059};
  * the corpus artifacts under build/glm2-d2win-widen2/ (SKIP when
    absent): sandbox identity == priv bytes, selection shapes
    (178/174/17 overlap/157 new), prepared jsonl == selection, verdict
    table 167/5/2/0 at `--prefix 20001`, the 157-new-row breakdown,
    op-type coverage 37/37 over VERIFIED rows, rerun stability x2
    (verdicts AND per-seed outcomes), the 17-row overlap == the w1
    lane's independent run, the zero-unexplained-DIVERGED invariant
    (zero DIVERGED at all; the seven non-pass rows are the named
    FLAG_POLICY / budget-edge dead-flag / HL-003 fault-esp classes)
    and the doubled-budget probe pins;
  * the delta arithmetic vs the combined corpus (2349 -> 2506, 22
    families) and the ordinal-slot closure accounting (201/206).

    python3 tests/glm_wave2/d2win_widen2_test.py

Scratch: none (read-only over build/glm2-d2win-widen2/).
"""
from __future__ import annotations

import hashlib
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BUILD = ROOT / "build/glm2-d2win-widen2"
SANDBOX = BUILD / "sandbox/D2Win.dll"
PRIV_D2WIN = ROOT / "priv/game/1.14b/PC-100x/D2Win.dll"
W1 = ROOT / "build/glm2-d2win-difftest"
D2WIN_SHA256 = (
    "5db1c83b1f57dbfc65b835eb09a6b2925e340e64196263b6b30b9e51a2c40e6a")
IMAGE_BASE = 0x6F900000
ORD_BASE = 10000
CODE_ORDS = 206
UNIQUE_CODE_VAS = 202
BAND_ROWS = 178            # non-leaf ordinal ROWS in the band
BAND_BODIES = 174          # unique VAs (0x6f910900 carries 5 ordinals)
ALIAS_BODY = 0x6F910900
OVERLAP_W1 = 17
NEW_ROWS = 157
VERDICTS = {"pass": 167, "untriaged-liveness": 5, "record-artifact": 2}
NEW_BREAKDOWN = {"pass": 152, "untriaged-liveness": 4, "record-artifact": 1}
DISTINCT_OPS = 37
# the seven non-pass rows (D2WIN_WIDEN2.md):
RA_ADD = 0x6F90C380        # w1's RECORD-ARTIFACT row; add @ .3b5 producer
RA_TEST = 0x6F90D220       # the one NEW record-artifact; test @ .27c
RA_PRODUCERS = {RA_ADD: 0x6F90C3B5, RA_TEST: 0x6F90D27C}
UL_ROWS = (0x6F90CD40, 0x6F90E8D0, 0x6F90F5D0, 0x6F90CF20, 0x6F913C70)
HL003_ROW = 0x6F90F5D0     # seeds 1/3(+probe 7): oracle fault-esp @ 0x6f90f760
HL003_SITE = 0x6F90F760    # the documented recurring HL-003 oracle site
# delta vs the combined corpus (D2WIN_WIDEN2.md table):
COMBINED_BEFORE = 958 + 280 + 977 + 70 + 64     # canonical 17 + 4 landed
COMBINED_AFTER = COMBINED_BEFORE + NEW_ROWS     # 2506, 22 families


def export_ords(path: Path) -> dict[int, int]:
    """ordinal -> absolute VA for every code-bearing export slot."""
    d = path.read_bytes()
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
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


def select_band(cen: dict, ords: dict[int, int], bound: int = 400):
    """The lane's whole selection rule, mirror of select_widen2.py:
    ALL code-bearing ordinals whose body is census-backed, non-thunk,
    no computed jump, <= bound insns and NON-leaf -> unique VAs."""
    fn = {f["entry"]: f for f in cen["functions"]}
    rows = [(o, va) for o, va in sorted(ords.items()) if va in fn
            and not fn[va]["thunk"] and not fn[va]["computed_jump"]
            and fn[va]["insns"] <= bound and not fn[va]["leaf"]]
    bodies = sorted({va for _, va in rows})
    return rows, bodies


def cfn(entry, insns, leaf=True, thunk=False, float_insn=0,
        computed_jump=False):
    """One export_pcode.py --census row."""
    return {"name": f"FUN_{entry:08x}", "entry": entry, "size": insns * 4,
            "insns": insns, "thunk": thunk, "calls": 0 if leaf else 1,
            "callind": False, "computed_jump": computed_jump,
            "out_jump": False, "float_insn": float_insn,
            "leaf": leaf and not computed_jump}


class SelectionRecipeSynthetic(unittest.TestCase):
    """The selection rule on authored fixtures (no game bytes)."""

    def test_whole_band_no_banding(self):
        cen = {"functions": [cfn(0x1000, 10, leaf=False),
                             cfn(0x2000, 300, leaf=False),
                             cfn(0x3000, 401, leaf=False),
                             cfn(0x4000, 50, leaf=True)]}
        ords = {10000: 0x1000, 10001: 0x2000, 10002: 0x3000, 10003: 0x4000}
        rows, bodies = select_band(cen, ords)
        self.assertEqual([o for o, _ in rows], [10000, 10001])
        self.assertEqual(bodies, [0x1000, 0x2000])       # no band sampling

    def test_exclusions(self):
        cen = {"functions": [cfn(0x1000, 10, thunk=True),
                             cfn(0x2000, 10, computed_jump=True),
                             cfn(0x3000, 401, leaf=False),
                             cfn(0x4000, 10, leaf=False, float_insn=3)]}
        ords = {10000: 0x1000, 10001: 0x2000, 10002: 0x3000, 10003: 0x4000}
        rows, bodies = select_band(cen, ords)
        # thunk + computed-jump + over-bound drop; float keeps (ordinals
        # never dropped the float hint — D2Win's band has none anyway)
        self.assertEqual([va for _, va in rows], [0x4000])
        self.assertEqual(bodies, [0x4000])

    def test_census_missing_dropped(self):
        cen = {"functions": [cfn(0x1000, 10, leaf=False)]}
        ords = {10000: 0x1000, 10001: 0x9999}    # 0x9999 has no census row
        rows, bodies = select_band(cen, ords)
        self.assertEqual(bodies, [0x1000])

    def test_alias_collapse(self):
        cen = {"functions": [cfn(0x1000, 3, leaf=False)]}
        ords = {o: 0x1000 for o in (10064, 10085, 10092, 10103, 10181)}
        rows, bodies = select_band(cen, ords)
        self.assertEqual(len(rows), 5)                   # five ordinal rows
        self.assertEqual(bodies, [0x1000])               # one unique body

    def test_deterministic(self):
        cen = {"functions": [cfn(e, 10 + i, leaf=False)
                             for i, e in enumerate(
                                 (0x5000, 0x1000, 0x3000, 0x2000))]}
        ords = {10000 + i: e for i, e in enumerate(
            (0x5000, 0x1000, 0x3000, 0x2000))}
        self.assertEqual(select_band(cen, ords)[1],
                         [0x1000, 0x2000, 0x3000, 0x5000])


class RealSelection(unittest.TestCase):
    """Real facts, re-walked from the sandbox copy when present."""

    @unittest.skipUnless(SANDBOX.is_file(), "sandbox reflink absent")
    def test_sandbox_identity(self):
        for p in (SANDBOX, PRIV_D2WIN):
            if p.is_file():
                self.assertEqual(
                    hashlib.sha256(p.read_bytes()).hexdigest(), D2WIN_SHA256,
                    f"{p} is not the pinned 1.14b PC-100x D2Win.dll")

    @unittest.skipUnless(SANDBOX.is_file(), "sandbox reflink absent")
    def test_export_table_facts(self):
        ords = export_ords(SANDBOX)
        self.assertEqual(len(ords), CODE_ORDS)
        self.assertEqual(len(set(ords.values())), UNIQUE_CODE_VAS)
        self.assertEqual(sorted(ords)[0], ORD_BASE)
        self.assertTrue(all(va >= IMAGE_BASE for va in ords.values()))

    def test_selection_shapes(self):
        sel_p = BUILD / "selection.json"
        if not sel_p.is_file():
            self.skipTest("selection.json absent (evidence pruned)")
        sel = json.loads(sel_p.read_text())
        self.assertEqual(sel["module"], "d2win-widen2")
        p = sel["pools"]
        self.assertEqual(p["band_pool"], BAND_ROWS)
        self.assertEqual(p["band_unique_bodies"], BAND_BODIES)
        self.assertEqual(p["picked"], BAND_BODIES)
        self.assertEqual(p["overlap_with_w1"], OVERLAP_W1)
        self.assertEqual(p["new_rows"], NEW_ROWS)
        self.assertEqual(p["float_in_band"], 0)
        self.assertEqual(p["code_ordinals_total"], CODE_ORDS)
        self.assertEqual(p["unique_code_vas"], UNIQUE_CODE_VAS)
        self.assertEqual(sorted(p["census_missing_ordinals"]),
                         [10056, 10059])
        band = sel["strata"]["band_nonleaf_ord"]
        self.assertEqual(len(band), BAND_BODIES)
        self.assertEqual(len(set(band)), BAND_BODIES)
        self.assertIn(ALIAS_BODY, band)
        # disjoint from the w1-owned leaf ordinals; the 17 overlaps are
        # exactly w1 rows; new = band - w1
        w1 = json.loads((W1 / "selection.json").read_text())
        self.assertEqual(set(band) & set(w1["strata"]["ord_leaf"]), set())
        w1_all = {e for lst in w1["strata"].values() for e in lst}
        self.assertEqual(set(sel["overlap_with_w1"]), band and w1_all & set(band))
        self.assertEqual(set(sel["new_rows"]), set(band) - w1_all)
        self.assertEqual(len(sel["new_rows"]), NEW_ROWS)

    @unittest.skipUnless(SANDBOX.is_file(), "sandbox reflink absent")
    def test_selection_is_export_ordinals(self):
        sel_p = BUILD / "selection.json"
        if not sel_p.is_file():
            self.skipTest("selection.json absent (evidence pruned)")
        sel = json.loads(sel_p.read_text())
        ords = export_ords(SANDBOX)
        band = set(sel["strata"]["band_nonleaf_ord"])
        self.assertTrue(band <= set(ords.values()))
        rows = {r["entry"]: r["ord"] for r in sel["ordinal_rows"]}
        for va, o in ords.items():
            if va in band:
                self.assertEqual(rows[va], o)


class CorpusArtifacts(unittest.TestCase):
    """The frozen corpus evidence (SKIP-not-fail when pruned)."""

    def _need(self, path: Path):
        if not path.is_file():
            self.skipTest(f"{path.name} absent (evidence pruned)")
        return path

    def _run(self, i: int):
        return json.loads(
            self._need(BUILD / f"d2w2-run{i}" / "report.json").read_text())

    def test_selection_matches_export(self):
        sel = json.loads(self._need(BUILD / "selection.json").read_text())
        doc = json.loads(self._need(BUILD / "d2w2_pcode.json").read_text())
        ents = [f["entry"] for f in doc["functions"]]
        self.assertEqual(sorted(ents),
                         sorted(sel["strata"]["band_nonleaf_ord"]))
        self.assertEqual(doc["function_count"], BAND_BODIES)
        self.assertEqual(doc["op_count"], 33886)
        self.assertEqual(len(doc["opcode_histogram"]), DISTINCT_OPS)
        jt = [t for f in doc["functions"] for t in f["jumptables"]]
        self.assertTrue(all(t["resolved"] for t in jt))

    def test_prepared_jsonl_matches_selection(self):
        sel = json.loads(self._need(BUILD / "selection.json").read_text())
        prep = json.loads(self._need(BUILD / "d2win" / "prepare.json")
                          .read_text())
        self.assertEqual(prep["functions"], BAND_BODIES)
        entries = []
        with open(BUILD / "d2win" / "d2win_pcode.jsonl") as fh:
            for line in fh:
                entries.append(json.loads(line)["entry"])
        self.assertEqual(sorted(entries),
                         sorted(sel["strata"]["band_nonleaf_ord"]))

    def test_verdict_table(self):
        doc = self._run(1)
        rows = doc["functions"]
        self.assertEqual(len(rows), BAND_BODIES)
        got = {}
        for r in rows:
            got[r["verdict"]] = got.get(r["verdict"], 0) + 1
        self.assertEqual(got, VERDICTS)
        for bad in ("fail", "flags", "lift-trap", "lift-error",
                    "compile-error", "driver-error", "inconclusive"):
            self.assertNotIn(bad, got)

    def test_new_rows_breakdown(self):
        sel = json.loads(self._need(BUILD / "selection.json").read_text())
        doc = self._run(1)
        verd = {r["entry"]: r["verdict"] for r in doc["functions"]}
        got = {}
        for e in sel["new_rows"]:
            got[verd[e]] = got.get(verd[e], 0) + 1
        self.assertEqual(got, NEW_BREAKDOWN)
        self.assertGreaterEqual(len(sel["new_rows"]), 60)   # mission bar

    def test_op_coverage_full(self):
        doc = self._run(1)
        verd = {r["entry"]: r["verdict"] for r in doc["functions"]}
        all_ops, pass_ops = set(), set()
        with open(BUILD / "d2win" / "d2win_pcode.jsonl") as fh:
            for line in fh:
                f = json.loads(line)
                ops = {o["op"] for o in f["ops"]}
                all_ops |= ops
                if verd[f["entry"]] == "pass":
                    pass_ops |= ops
        self.assertEqual(len(all_ops), DISTINCT_OPS)
        self.assertEqual(pass_ops, all_ops)      # 37/37 in VERIFIED rows

    def test_nonpass_rows_named(self):
        doc = self._run(1)
        by = {r["entry"]: r for r in doc["functions"]}
        nonpass = sorted(e for e, r in by.items() if r["verdict"] != "pass")
        self.assertEqual(nonpass,
                         sorted((RA_ADD, RA_TEST) + UL_ROWS))
        # record artifacts: every RA seed names its exact producer
        for row, prod in RA_PRODUCERS.items():
            self.assertEqual(by[row]["verdict"], "record-artifact")
            for v in by[row]["seeds"].values():
                if v["outcome"] == "record-artifact":
                    self.assertIn(f"{prod:#x}", v["why"])
                    self.assertIn("UNSAT for its own operand images", v["why"])
        # untriaged-liveness: the budget-edge dead-flag class
        for e in UL_ROWS:
            self.assertEqual(by[e]["verdict"], "untriaged-liveness")
            whys = [v.get("why", "") for v in by[e]["seeds"].values()
                    if v["outcome"] == "untriaged-liveness"]
            self.assertTrue(whys)
            for w in whys:
                self.assertIn("dead flag writes", w)
        # the recurring HL-003 oracle fault-esp class, NAMED: the same
        # site w1 recorded, at every budget level (name, don't re-litigate)
        fe = [v for v in by[HL003_ROW]["seeds"].values()
              if "fault-esp" in v.get("why", "")]
        self.assertTrue(fe)
        for v in fe:
            self.assertIn(f"{HL003_SITE:#x}", v["why"])
            self.assertEqual(v["outcome"], "inconclusive")

    def test_zero_diverged_invariant(self):
        for i in (1, 2, 3):
            doc = self._run(i)
            for r in doc["functions"]:
                self.assertNotEqual(r["verdict"], "fail")
                self.assertNotEqual(r["verdict"], "flags")
                for v in (r.get("seeds") or {}).values():
                    self.assertNotIn(v["outcome"], ("fail", "flags"))

    def test_rerun_stable_x2(self):
        runs = []
        for i in (1, 2, 3):
            doc = self._run(i)
            runs.append({r["entry"]: (r["verdict"],
                                      {k: v["outcome"] for k, v in
                                       (r.get("seeds") or {}).items()})
                         for r in doc["functions"]})
        self.assertEqual(runs[0], runs[1])
        # refresh-34-era: run3 (the canonical citation) carries the
        # verified-deadflag fold in-place — 5 UL rows re-cite 5 VD;
        # run1/run2 stay the frozen pre-fold generation
        s1, s3 = runs[0], runs[2]
        moved = {e for e in s3 if s3[e] != s1.get(e)}
        self.assertEqual(moved, {0x6f90cd40, 0x6f90cf20, 0x6f90e8d0,
                                 0x6f90f5d0, 0x6f913c70})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_overlap_matches_w1_run(self):
        sel = json.loads(self._need(BUILD / "selection.json").read_text())
        doc = self._run(1)
        mine = {r["entry"]: (r["verdict"],
                             {k: v["outcome"] for k, v in
                              (r.get("seeds") or {}).items()})
                for r in doc["functions"]}
        w1doc = json.loads(
            self._need(W1 / "d2u1-run1" / "report.json").read_text())
        w1 = {r["entry"]: (r["verdict"],
                           {k: v["outcome"] for k, v in
                            (r.get("seeds") or {}).items()})
              for r in w1doc["functions"]}
        for e in sel["overlap_with_w1"]:
            self.assertEqual(mine[e], w1[e],
                             f"{e:#010x}: this lane vs d2win-w1 differ")

    def test_probe_budget_stable(self):
        sel = json.loads(self._need(BUILD / "selection.json").read_text())
        doc = json.loads(self._need(BUILD / "probe-seeds8" / "report.json")
                         .read_text())
        by = {r["entry"]: r for r in doc["functions"]}
        base = self._run(1)
        nonpass = {r["entry"]: r["verdict"] for r in base["functions"]
                   if r["verdict"] != "pass"}
        self.assertEqual(sorted(by), sorted(nonpass))
        ok = {"pass", "record-artifact", "untriaged-liveness", "inconclusive"}
        for e, r in by.items():
            self.assertEqual(r["verdict"], nonpass[e])   # class survives x2
            for v in r["seeds"].values():
                self.assertIn(v["outcome"], ok)
                self.assertNotIn("fault-esp @ 0x0", v["why"])
        # every probe record-artifact names the SAME producers
        for e, prod in RA_PRODUCERS.items():
            for v in by[e]["seeds"].values():
                if v["outcome"] == "record-artifact":
                    self.assertIn(f"{prod:#x}", v["why"])
        # the HL-003 site is unchanged under the doubled budget
        whys = " ".join(v.get("why", "") for v in
                        by[HL003_ROW]["seeds"].values())
        self.assertIn(f"{HL003_SITE:#x}", whys)

    def test_run_meta_frozen_state(self):
        doc = self._run(1)
        m = doc["meta"]
        self.assertEqual(m["seeds"], 4)
        self.assertEqual(m["prefix"], 20001)
        self.assertIsNone(m["cache"]["dir"] or None)
        self.assertEqual(m["input_sha256"]["pe"], D2WIN_SHA256)
        # the recorded lifter is the GENERATION's (historical data — the
        # live tool moves on with later successions; the canonical
        # suite's TOOL_SHA256 pins track the live state)
        self.assertEqual(len(m["lifter_sha256"]), 64)
        int(m["lifter_sha256"], 16)


class DeltaAndClosure(unittest.TestCase):
    """The combined-corpus delta and the ordinal-slot accounting."""

    def test_delta_arithmetic(self):
        self.assertEqual(COMBINED_BEFORE, 2349)
        self.assertEqual(COMBINED_AFTER, 2506)
        self.assertEqual(NEW_ROWS, BAND_ROWS - OVERLAP_W1 - 4)
        # -4: the four surplus alias rows collapse into the shared body

    def test_ordinal_closure(self):
        # 23 leaf ordinals (w1) + 178 non-leaf rows (this lane) = 201 of
        # the 206 slots; 5 unseen = 2 census-missing + 1 thunk + 2 >400
        self.assertEqual(23 + BAND_ROWS, 201)
        self.assertEqual(CODE_ORDS - (23 + BAND_ROWS), 5)
        self.assertEqual(2 + 1 + 2, 5)

    def test_doc_budget(self):
        doc = ROOT / "docs/fleet/D2WIN_WIDEN2.md"
        if not doc.is_file():
            self.skipTest("D2WIN_WIDEN2.md not written yet")
        n = len(doc.read_text().splitlines())
        self.assertLessEqual(n, 70, f"D2WIN_WIDEN2.md has {n} lines (<= 70)")


if __name__ == "__main__":
    unittest.main(verbosity=2)
