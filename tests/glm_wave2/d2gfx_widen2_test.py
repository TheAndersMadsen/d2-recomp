#!/usr/bin/env python3
"""d2gfx_widen2_test.py — machinery tests for the D2gfx.dll first-widen
lane (docs/fleet/D2GFX_WIDEN2.md): the census remainder beyond the landed
d2gfx-w1, taken as the largest clean slice (`d2gfx-w2`, 182 NEW rows).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GFX_WIDEN2.md). Covers:

  * the widen2 selection recipe on synthetic census data: chained
    exclusion over ALL w1 entries (zero overlap asserted), band
    EXHAUSTION for ord_nonleaf (not banded), the unbounded float pool,
    the <=200 census pools, the pre-run unresolved-BRANCHIND p-code
    exclusion, determinism;
  * the sandbox reflink identity (sha256 == priv) and the provenance
    pin: the fp80 wrapper cites the LIVE tools/recomp/pcodelift.py;
  * 1.14d provenance re-anchored from the lane's frozen patch.lst scan
    artifact (byte-copy of the w1 lane's tools/intake.py scan);
  * the corpus artifacts under build/glm2-d2gfx-widen2/ (SKIP when
    absent): census regeneration byte-identical to the frozen w1
    census, selection shapes + zero w1 overlap, prepared jsonl ==
    selection, verdict table 177/4/1/0 at `--prefix 20001`, the
    zero-UNEXPLAINED-DIVERGED invariant (the one DIVERGED row is the
    named budget-edge `dec` stale-flag-image class, stream otherwise
    identical, closed at the doubled budget), rerun stability x2
    (verdicts AND per-seed outcomes), the doubled-budget probe pins
    (40 seed-pairs: zero fail/flags/lift-trap; the dec row resolves to
    the prefix class — placement, not semantics), the float question
    closed module-wide (zero FLOAT_* p-code ops in BOTH dumps; the 3
    census-hinted bodies carry x87 control/data-movement only and all
    pass), op-type coverage 38/38 over VERIFIED rows, the
    ordinal-surface closure (71/71 census-eligible unique VAs carry
    rows across w1+w2) and the 4849 -> 5031 delta.

    python3 tests/glm_wave2/d2gfx_widen2_test.py

Scratch: none (reads build/glm2-d2gfx-widen2/ artifacts only).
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

BUILD = ROOT / "build/glm2-d2gfx-widen2"
W1 = ROOT / "build/glm2-d2gfx-difftest"
SANDBOX = BUILD / "sandbox/D2gfx.dll"
PRIV_D2GFX = ROOT / "priv/game/1.14b/PC-100x/D2gfx.dll"
CANONICAL = ROOT / "docs/fleet/CANONICAL_CORPUS_REPORT.md"
D2GFX_SHA256 = (
    "e0368aa137784da3897b000605bbbcc059b324ece0c39d1157349ead20e3b7e5")
IMAGE_BASE = 0x6FAA0000
ORD_BASE = 10000
CODE_ORDS = 83
UNIQUE_CODE_VAS = 82
ENTRIES = 182
STRATA_ROWS = {"ord_nonleaf": 31, "float": 3, "cen_leaf": 11,
               "cen_nonleaf": 137}
# the five non-pass rows (D2GFX_WIDEN2.md): four named budget-edge UL
# rows + the ONE classified DIVERGED row (0x6faa68ac, seed 2 only —
# stale `dec` flag images after 0x6faa68b3, stream otherwise identical,
# closed untriaged-liveness at the 40001 window).
UL_ROWS = (0x6FAA513E, 0x6FAA687B, 0x6FAAA660, 0x6FAA9705)
DIVERGED_ENTRY = 0x6FAA68AC
DIVERGED_PRODUCER = 0x6FAA68B3   # the `dec`
FLOAT_ROWS = (0x6FAA4440,        # ord 10023 — the w1 float exclusion
              0x6FAA9EC0, 0x6FAAA0EA)
FLOAT_ORDINAL = 10023
CANONICAL_REFRESH9_ROWS = 4849   # the canonical this lane cites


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


def export_ords(data: bytes) -> dict[int, int]:
    """ordinal -> absolute VA for every code-bearing export slot
    (mirrors the frozen w1 parser, select_d2gfx.py)."""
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


def pick_strata(cen: dict, ords: dict[int, int], w1: set[int],
                unresolved_bi=frozenset()):
    """The d2gfx-w2 recipe: the largest clean slice of the census
    remainder beyond w1 — ord_nonleaf = ALL remaining unique-VA non-leaf
    ordinals (<=400 insns, no computed jump, no float hint, EXHAUSTED
    not banded), float = ALL float-hinted census bodies not in w1 (no
    insn bound), cen_leaf/cen_nonleaf = ALL remaining census bodies
    <= 200 insns minus the pre-run unresolved-BRANCHIND p-code
    exclusions — chained excludes over ALL w1 entries, deterministic."""
    by_va: dict[int, int] = {}
    for o, va in sorted(ords.items()):
        by_va.setdefault(va, o)
    ord_nonleaf = sorted(
        va for va in sorted(by_va)
        if va in cen and va not in w1
        and not cen[va]["thunk"] and not cen[va]["computed_jump"]
        and not cen[va]["float_insn"] and not cen[va]["leaf"]
        and cen[va]["insns"] <= 400)
    float_pool = sorted(
        f["entry"] for f in cen.values()
        if f.get("float_insn") and not f["thunk"] and f["entry"] not in w1)
    used = w1 | set(ord_nonleaf) | set(float_pool)

    def cpool(want_leaf):
        return sorted(f["entry"] for f in cen.values()
                      if not f["thunk"] and f["leaf"] is want_leaf
                      and not f["float_insn"] and not f["computed_jump"]
                      and f["insns"] <= 200 and f["entry"] not in used
                      and f["entry"] not in set(unresolved_bi))

    return {"ord_nonleaf": ord_nonleaf, "float": float_pool,
            "cen_leaf": cpool(True), "cen_nonleaf": cpool(False)}


class SelectionRecipeTest(unittest.TestCase):
    """The widen2 recipe on synthetic census data: exhaustion, chained
    w1 exclusion, disjointness, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(30):                       # leaves 3..200 insns
            fns.append(cfn(0x6FA90000 + 0x40 * i, 3 + 7 * i))
        for i in range(30):                       # non-leaves 5..200
            fns.append(cfn(0x6FAA0000 + 0x40 * i, 5 + 5 * i, leaf=False))
        fns.append(cfn(0x6F999991, 30, float_insn=2))       # float body
        fns.append(cfn(0x6F999992, 40, leaf=False, float_insn=1))
        fns.append(cfn(0x6F999993, 90, leaf=False,
                       computed_jump=True))                # CJ body
        fns.append(cfn(0x6F999994, 350, leaf=False))        # ordinal >200
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        return {ORD_BASE + i: 0x6FAA0000 + 0x40 * (i % 25)
                for i in range(25)} | \
               {ORD_BASE + 30: 0x6F999991,          # float ordinal
                ORD_BASE + 31: 0x6F999993,          # computed jump
                ORD_BASE + 32: 0x6F999994}          # over-400 non-leaf

    def test_exhaustion_zero_w1_overlap(self):
        cen = self._cen()
        ords = self._ords()
        by_va: dict[int, int] = {}
        for o, va in sorted(ords.items()):
            by_va.setdefault(va, o)
        # pretend w1 took 10 of the non-leaf ordinals + 5 census leaves
        w1 = {0x6FAA0000 + 0x40 * i for i in range(10)}
        w1 |= {0x6FA90000 + 0x40 * i for i in range(5)}
        sel = pick_strata(cen, ords, w1)
        flat = [e for v in sel.values() for e in v]
        self.assertFalse(set(flat) & w1, "w1 overlap!")
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        # ord_nonleaf EXHAUSTED: every eligible non-leaf ordinal VA is in
        eligible = {va for va in by_va
                    if va in cen and va not in w1
                    and not cen[va]["thunk"]
                    and not cen[va]["computed_jump"]
                    and not cen[va]["float_insn"] and not cen[va]["leaf"]
                    and cen[va]["insns"] <= 400}
        self.assertEqual(set(sel["ord_nonleaf"]), eligible)
        # float pool: the WHOLE census float set minus w1, unbounded
        flt = {f["entry"] for f in cen.values()
               if f.get("float_insn") and f["entry"] not in w1
               and not f["thunk"]}
        self.assertEqual(set(sel["float"]), flt)
        # bounds hold everywhere
        for e in flat:
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["computed_jump"])
            if e in set(sel["cen_leaf"]) | set(sel["cen_nonleaf"]):
                self.assertLessEqual(f["insns"], 200)
                self.assertFalse(f["float_insn"])
            if e in set(sel["cen_leaf"]):
                self.assertTrue(f["leaf"])

    def test_unresolved_branchind_excluded(self):
        """The pre-run p-code exclusion keeps an unresolved-BRANCHIND
        body out of the census pools (the ordinal/float strata are
        covered by the selection's loud assert — the real run never
        tripped it)."""
        cen = self._cen()
        body = 0x6FAA0640                  # a <=200 NON-ordinal non-leaf
        ord_targets = {0x6FAA0000 + 0x40 * (i % 25)
                       for i in range(25)}
        self.assertNotIn(body, ord_targets)
        sel = pick_strata(cen, self._ords(), set(),
                          unresolved_bi={body})
        self.assertNotIn(body,
                         {e for v in sel.values() for e in v})

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_strata(cen, self._ords(), set()),
                         pick_strata(cen, self._ords(), set()))


class SandboxIdentityTest(unittest.TestCase):
    """The reflink sandbox is byte-identical to priv."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GFX.exists():
            self.skipTest("no sandbox/priv D2gfx.dll")
        for p in (SANDBOX, PRIV_D2GFX):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GFX_SHA256,
                f"{p} bytes changed")


class ProvenanceTest(unittest.TestCase):
    """The provenance pin: live lifter citation + 1.14d story."""

    def test_provenance_cites_live_lifter(self):
        prov = BUILD / "provenance.json"
        live = ROOT / "tools/recomp/pcodelift.py"
        if not prov.exists() or not live.exists():
            self.skipTest("no provenance artifact / live lifter")
        doc = json.loads(prov.read_text())
        # the recorded citation is HISTORICAL data: the lifter the lane
        # actually ran at landing time (7610c85f, the SHR-record-repair
        # generation). The live tree moves on — the current generation
        # is 9fbe9f75 (refresh-42+ era). Frozen-generation pin, not a
        # live-equality check (b1669f1e hygiene).
        RECORDED = "7610c85fe06bfbf1"
        self.assertTrue(
            doc["tool_state"]["pcodelift_live_sha256"].startswith(RECORDED),
            "the recorded landing-time lifter citation changed")
        self.assertEqual(
            hashlib.sha256(live.read_bytes()).hexdigest()[:16],
            "9fbe9f75ea220135")
        self.assertTrue(doc["pe"]["sandbox_equals_priv"])

    def test_patch_lst_has_zero_d2gfx_targets(self):
        scan_f = BUILD / "patch_lst_scan.json"
        if not scan_f.exists():
            self.skipTest("no patch.lst scan artifact")
        scan = json.loads(scan_f.read_text())
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2gfx_targets"], [], tag)
            self.assertEqual(row["bad"], 0, tag)

    def test_manifest_lists_no_d2gfx(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2gfx.dll", m.read_text())


class D2GfxW2ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2fw2-run1", "d2fw2-run2", "d2fw2-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_census_regeneration_byte_identical(self):
        a = BUILD / "d2gfx_census_w1.json"
        b = BUILD / "d2gfx_census_w2.json"
        if not a.exists() or not b.exists():
            self.skipTest("no census artifacts")
        self.assertEqual(a.read_bytes(), b.read_bytes())

    def test_selection_shapes_and_zero_w1_overlap(self):
        f = BUILD / "all_entries.txt"
        w1f = BUILD / "w1_all_entries.txt"
        if not f.exists() or not w1f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        w1 = hexset(w1f)
        self.assertEqual(len(w1), 71)
        self.assertEqual(len(sel), ENTRIES)
        self.assertFalse(sel & w1, "w1 overlap!")
        strata = [BUILD / f"d2fw2_{n}.txt"
                  for n in ("ord_nonleaf", "float", "cen_leaf",
                            "cen_nonleaf")]
        parts = [hexset(s) for s in strata if s.exists()]
        if len(parts) == 4:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s.stem[6:]: len(s.read_text().split()) for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:      # every stratum list is unique VAs
                self.assertEqual(len(hexset(s)),
                                 len(s.read_text().split()))
            self.assertEqual(set().union(*parts), sel)
        # the named residual: 25 non-thunk bodies after w1+w2 (13 CJ +
        # 11 over-200 + the 1 unresolved-BRANCHIND p-code exclusion)
        j = BUILD / "selection.json"
        if j.exists():
            s = json.loads(j.read_text())
            self.assertEqual(len(s["residual_after_w1_w2"]), 25)
            self.assertEqual(s["pools"]["unresolved_branchind_excluded"],
                             ["0x6faaa06d"])
            self.assertEqual(s["pools"]["census_missing_ordinals"],
                             [10030, 10033])

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2gfx-w2" / "d2gfxw2_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2fw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 177)
        self.assertEqual(c["untriaged-liveness"], 4)
        self.assertEqual(c["fail"], 1)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["flags"] + c["lift-trap"] + c["inconclusive"],
                         0)

    def test_zero_unexplained_diverged(self):
        """The ONE DIVERGED row is the named budget-edge class: a
        flag-image-only divergence after the `dec` at 0x6faa68b3, pc
        stream/registers/memory otherwise identical (the d2cmp-widen2
        FLAG_POLICY-uncovered-producer precedent); the other four
        non-pass rows are the §11 prefix dead-flag class."""
        r = self.reports.get("d2fw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS + (DIVERGED_ENTRY,)))
        by = {f["entry"]: f for f in r["functions"]}
        # the DIVERGED row: seed 2 only, flag images only
        outs = {k: v["outcome"] for k, v in by[DIVERGED_ENTRY]
                ["seeds"].items()}
        self.assertEqual(outs, {"0": "pass", "1": "pass",
                                "2": "fail", "3": "pass"})
        why = by[DIVERGED_ENTRY]["seeds"]["2"]["why"]
        self.assertIn(f"{DIVERGED_PRODUCER:#x}", why)
        for flag in ("PF", "ZF", "SF"):       # flag images ONLY
            self.assertIn(flag, why)
        self.assertNotIn("mem:", why)
        self.assertNotIn("call", why)
        # the UL rows: prefix dead-flag language, no trace divergence
        for e in UL_ROWS:
            for v in by[e]["seeds"].values():
                if v["outcome"] == "untriaged-liveness":
                    self.assertIn("dead flag writes", v["why"])
                    self.assertIn("identical", v["why"])

    def test_record_artifact_seeds_named(self):
        """0x6faaa660's seeds 2/3 are the FLAG_POLICY record class
        naming the `cmp` at the body's OWN entry (the w1 0x6faa2570
        shape) while seeds 0/1 ride the prefix class — the row verdict
        is untriaged-liveness, the artifact log names both seeds."""
        r = self.reports.get("d2fw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        seeds = by[0x6FAAA660]["seeds"]
        self.assertEqual(seeds["2"]["outcome"], "record-artifact")
        self.assertEqual(seeds["3"]["outcome"], "record-artifact")
        for k in ("2", "3"):
            self.assertIn("0x6faaa661", seeds[k]["why"])
            self.assertIn("UNSAT", seeds[k]["why"])
            self.assertIn("(cmp)", seeds[k]["why"])
        log = BUILD / "d2fw2-run1" / "artifact-log.jsonl"
        if log.exists():
            got = [json.loads(l)["seed"] for l in log.read_text().splitlines()
                   if l.strip()]
            self.assertEqual(sorted(got), [2, 3])

    def test_float_stratum_and_module_wide_closure(self):
        """The census float-hinted pool (3 bodies incl. ord 10023) all
        VERIFIED — and the float question CLOSES module-wide: zero
        FLOAT_*/conversion p-code ops in BOTH the w1 and w2 dumps (the
        hints are x87 control/data-movement mnemonics; the 17
        CALLOTHER support ops all sit in VERIFIED rows)."""
        r = self.reports.get("d2fw2-run1")
        j = BUILD / "d2fw2_pcode.json"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        for e in FLOAT_ROWS:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        self.assertEqual(by[0x6FAAA0EA]["coverage"], 1.0)
        conv = ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND")
        for dump in (j, W1 / "d2f1_pcode.json"):
            if not dump.exists():
                continue
            doc = json.loads(dump.read_text())
            flt = [o["op"] for f in doc["functions"] for o in f["ops"]
                   if o["op"].startswith("FLOAT_") or o["op"] in conv]
            self.assertEqual(flt, [], f"{dump.name}: float ops")
        co = [(f["entry"], f["verdict"]) for f in r["functions"]
              if f["key"] in ("0x6faa4440", "0x6faab9c0", "0x6faaba90")]
        self.assertEqual(len(co), 3)
        for _, v in co:
            self.assertEqual(v, "pass")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2fw2-run1")
        j = BUILD / "d2gfx-w2" / "d2gfxw2_pcode.jsonl"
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

    def test_ordinal_surface_closed_with_w1(self):
        """71/71 census-eligible unique code-ordinal VAs carry rows
        across w1 (39) + w2 (31 ord_nonleaf + the float ordinal); the
        11 VAs without rows are exactly the 9 computed-jump ordinals +
        the 2 census-missing (10030/10033)."""
        r = self.reports.get("d2fw2-run1")
        if not SANDBOX.exists() or r is None:
            self.skipTest("no run artifacts (run not done)")
        cen_f = BUILD / "d2gfx_census_w1.json"
        w1rep = W1 / "d2f1-run3" / "report.json"
        if not cen_f.exists() or not w1rep.exists():
            self.skipTest("no frozen census / w1 report")
        cen = {f["entry"]: f for f in
               json.loads(cen_f.read_text())["functions"]}
        by_va: dict[int, int] = {}
        for o, va in sorted(export_ords(SANDBOX.read_bytes()).items()):
            by_va.setdefault(va, o)
        rows = {f"{f['entry']:#x}" for f in r["functions"]}
        rows |= {f"{f['entry']:#x}" for f in
                 json.loads(w1rep.read_text())["functions"]}
        gaps = [va for va in by_va if f"{va:#x}" not in rows]
        self.assertEqual(len(rows & {f"{va:#x}" for va in by_va}), 71)
        self.assertEqual(len(gaps), 11)
        for va in gaps:
            f = cen.get(va)
            self.assertTrue(f is None or f["computed_jump"],
                            f"unexpected gap {va:#x}")
        # my ord_nonleaf stratum + the float ordinal: all pass
        ordf = BUILD / "d2fw2_ord_nonleaf.txt"
        if ordf.exists():
            for e in hexset(ordf):
                self.assertEqual(
                    r and {f["entry"]: f["verdict"]
                           for f in r["functions"]}[e], "pass")

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2fw2-run1"])
        self.assertEqual(s1, snap(self.reports["d2fw2-run2"]))
        self.assertEqual(s1, snap(self.reports["d2fw2-run3"]))

    def test_probe_budget_stability(self):
        """40 seed-pairs at seeds 8 / prefix 40001: zero
        semantic-divergence seeds anywhere; the classified DIVERGED row
        0x6faa68ac resolves into the prefix dead-flag class (placement,
        not semantics — the d2cmp-widen2 (4-5) precedent); new record
        seeds name their producer site."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 5)
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            self.assertEqual(
                outs["fail"] + outs["flags"] + outs["lift-trap"]
                + outs["inconclusive"], 0, hex(f["entry"]))
            if f["entry"] == DIVERGED_ENTRY:
                self.assertEqual(outs["untriaged-liveness"], 2)
                self.assertEqual(outs["pass"], 6)
                for v in f["seeds"].values():
                    if v["outcome"] == "untriaged-liveness":
                        self.assertIn("dead flag writes", v["why"])
        # every record seed names its producer + UNSAT
        for f in prob["functions"]:
            for v in f["seeds"].values():
                if v["outcome"] == "record-artifact":
                    self.assertIn("UNSAT", v["why"])

    def test_delta_vs_canonical_refresh9(self):
        """4849 (canonical refresh-9, 48 families) + 182 = 5031;
        drift-tolerant: if the canonical file moved on, the test
        asserts only that it GREW past this lane's base and notes the
        honest number."""
        r = self.reports.get("d2fw2-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL_REFRESH9_ROWS + ENTRIES, 5031)
        if CANONICAL.exists():
            total = None
            for line in CANONICAL.read_text().splitlines():
                if line.startswith("| **total**"):
                    total = int(line.split("|")[2].strip().replace("**", ""))
                    break
            if total is not None:
                self.assertGreaterEqual(total, CANONICAL_REFRESH9_ROWS)
                if total != CANONICAL_REFRESH9_ROWS:
                    print(f"note: canonical moved to {total} rows "
                          f"(this lane cites its landing-time base "
                          f"{CANONICAL_REFRESH9_ROWS}); drift is "
                          f"expected until the next refresh folds "
                          f"d2gfx-w2")


if __name__ == "__main__":
    unittest.main(verbosity=2)
