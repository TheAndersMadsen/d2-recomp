#!/usr/bin/env python3
"""d2net_difftest_test.py — machinery tests for the eleventh-module difftest
lane (docs/fleet/D2NET_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Net.dll (`d2net-w1`, 63 NEW rows — the network/
protocol module, first D2Net selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2NET_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data incl. the documented
    w1 adaptation (empty census-leaf ordinal pool -> ord_call takes the
    FULL eligible non-leaf pool, ord_leaf stays empty);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6fc30000, ordinal base 10000, 37 slots of
    which 36 code-bearing + ONE empty (ord 10009), zero named exports,
    36 unique code VAs, zero aliases) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Net.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Net target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2net-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 60/3/0/0 with `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero DIVERGED at all; the
    three non-pass rows are the named budget-edge class) and the
    doubled-budget probe pins.

    python3 tests/glm_wave2/d2net_difftest_test.py

Scratch: build/glm2-d2net-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2net-difftest"
SANDBOX = BUILD / "sandbox/D2Net.dll"
PRIV_D2NET = ROOT / "priv/game/1.14b/PC-100x/D2Net.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2NET_SHA256 = (
    "b2bf278c4f13d457aee701795ebdf3abe5668e8476399c598d272a1fd4028eb2")
IMAGE_BASE = 0x6FC30000
ORD_BASE = 10000
SLOTS = 37
CODE_ORDS = 36             # ALL slots code-bearing except ord 10009 (empty)
UNIQUE_CODE_VAS = 36       # zero aliases
ENTRIES = 63               # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 0, "ord_call": 35, "small": 12, "medium": 8,
               "nonleaf": 8}
# the three non-pass rows (D2NET_MODULE_DIFFTEST.md) — ALL the
# UNTRIAGED-LIVENESS budget-edge class; zero record-artifacts, zero fail
UL_ROWS = (0x6FC34940,     # small — 2562-insn prefix dead-flag class
           0x6FC35870,     # _strncpy, medium — the recurring static-CRT row
           0x6FC35B60)     # _memset, small — the recurring static-CRT row
PROBE_RA_PRODUCER = 0x6FC34941   # cmp; probe seed 4 flips UL -> RA at it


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
    (mirrors build/glm2-d2net-difftest/select_d2net.py)."""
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


def pick_strata(cen: dict, ords: dict[int, int]) -> dict[str, list[int]]:
    """The d2net-w1 recipe: ord_leaf = ALL census-leaf ordinals (EMPTY
    here), ord_call = the FULL eligible non-leaf pool (the <=15 band of
    the d2win-w1 recipe widened — the documented adaptation), then
    small/medium/nonleaf census strata with chained excludes,
    deterministic (select_d2net.py's logic on any census)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    on_pool = [f for f in rows if not f["leaf"]]
    ord_call = band(on_pool, len(on_pool))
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
    determinism, the empty-leaf-ordinal adaptation."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(30):                       # leaves 3..90 insns
            fns.append(cfn(0x6FC50000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FC58000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # EVERY ordinal points at a NON-leaf body (the real D2Net shape:
        # zero census-leaf ordinals)
        return {ORD_BASE + i: 0x6FC58000 + 0x40 * i for i in range(20)}

    def test_empty_ord_leaf_and_full_ord_call(self):
        cen = self._cen()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(sel["ord_leaf"], [])     # zero leaf ordinals
        self.assertEqual(len(sel["ord_call"]), 20)  # FULL pool, not <=15
        self.assertEqual(set(sel["ord_call"]),
                         set(self._ords().values()))

    def test_shapes_and_disjointness(self):
        cen = self._cen()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["small"]), 12)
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

    def test_leaf_ordinals_still_take_ord_leaf(self):
        # control: when leaf ordinals DO exist the recipe keeps them in
        # ord_leaf (the standard d2win-w1 behavior is intact)
        cen = self._cen()
        ords = dict(self._ords())
        leaf_va = 0x6FC50080                        # a census leaf
        ords[ORD_BASE + 900] = leaf_va
        sel = pick_strata(cen, ords)
        self.assertEqual(sel["ord_leaf"], [leaf_va])
        self.assertNotIn(leaf_va, sel["ord_call"])

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Net.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2NET.exists():
            self.skipTest("no sandbox/priv D2Net.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2NET):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2NET_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Net.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), CODE_ORDS)    # 36 code-bearing slots
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(len(set(ords.values())), UNIQUE_CODE_VAS)
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", d, sec0 + 8)
        o = ra + (struct.unpack_from("<I", d, opt + 96)[0] - va)
        (_c, _ts, _mj, _mn, _nm, ordbase, nrva,
         nnames, afuncs, _an, _ao) = struct.unpack_from(
            "<IIHHIIIIIII", d, o)
        self.assertEqual(nnames, 0)               # zero named exports
        self.assertEqual(ordbase, ORD_BASE)
        self.assertEqual(nrva, SLOTS)             # 37 slots total
        funcs = struct.unpack_from(f"<{SLOTS}I", d, afuncs - va + ra)
        empties = [i + ORD_BASE for i, r in enumerate(funcs) if not r]
        self.assertEqual(empties, [10009])        # the ONE empty slot
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Net.dll of its own."""

    def test_manifest_lists_no_d2net(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Net.dll", m.read_text())

    def test_patch_lst_has_zero_d2net_targets(self):
        scan_f = BUILD / "patch_lst_scan.json"
        prov_f = PROVENANCE
        if scan_f.exists():
            scan = {k: {"lines": v["lines"], "bad": v["bad"],
                        "d2net_targets": v["d2net_targets"]}
                    for k, v in json.loads(scan_f.read_text()).items()}
        elif prov_f.exists():
            scan = json.loads(
                prov_f.read_text())["one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2net_targets"], [], tag)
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
                              if "d2net" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2NetW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2n1-run1", "d2n1-run2", "d2n1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2n1_ord_leaf.txt", "d2n1_ord_call.txt",
                  "d2n1_small.txt", "d2n1_medium.txt", "d2n1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)
            # ord_call covers the ENTIRE eligible export surface: every
            # non-thunk, <=400-insn code-bearing ordinal
            ords = export_ords(SANDBOX.read_bytes())
            cen = {fn["entry"]: fn for fn in json.loads(
                (BUILD / "d2net_census.json").read_text())["functions"]}
            eligible = {va for va in ords.values()
                        if va in cen and not cen[va]["thunk"]
                        and not cen[va]["computed_jump"]
                        and cen[va]["insns"] <= 400}
            self.assertTrue(eligible <= sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2net" / "d2net_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2n1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 60)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2n1-run1")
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
        r = self.reports.get("d2n1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # 0x6fc34940: seed 0 passes, seeds 1-3 prefix dead-flag
        outs = {k: v["outcome"] for k, v in by[0x6FC34940]["seeds"].items()}
        self.assertEqual(outs["0"], "pass")
        for k in ("1", "2", "3"):
            self.assertEqual(outs[k], "untriaged-liveness")
        # _strncpy: seeds 0/3 pass, seeds 1/2 prefix dead-flag
        outs = {k: v["outcome"] for k, v in by[0x6FC35870]["seeds"].items()}
        self.assertEqual(outs["0"], "pass")
        self.assertEqual(outs["3"], "pass")
        for k in ("1", "2"):
            self.assertEqual(outs[k], "untriaged-liveness")
        # _memset: seeds 0/3 pass, seeds 1/2 prefix dead-flag, and its
        # prefix is the tiny 24-instruction window (named in doc)
        row = by[0x6FC35B60]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs["0"], "pass")
        self.assertEqual(outs["3"], "pass")
        for k in ("1", "2"):
            self.assertEqual(outs[k], "untriaged-liveness")
            self.assertIn("24 instructions", row["seeds"][k]["why"])
        for e in UL_ROWS:                    # no fail seed anywhere
            self.assertNotIn("fail",
                             {v["outcome"] for v in by[e]["seeds"].values()})

    def test_ordinal_surface_fully_verified(self):
        # the headline fact: ALL 35 eligible export ordinals verified
        r = self.reports.get("d2n1-run1")
        f = BUILD / "d2n1_ord_call.txt"
        if r is None or not f.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {fn["entry"]: fn for fn in r["functions"]}
        for e in hexset(f):
            self.assertEqual(by[e]["verdict"], "pass", hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2n1-run1")
        j = BUILD / "d2net" / "d2net_pcode.jsonl"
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

    def test_unresolved_branchind_row_verified(self):
        # ord 10001 carries the module's ONE Ghidra-unresolved indirect
        # branch — it verified 4/4 anyway (named in the doc)
        r = self.reports.get("d2n1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        outs = {k: v["outcome"] for k, v in by[0x6FC31240]["seeds"].items()}
        self.assertEqual(set(outs.values()), {"pass"})

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2n1-run1"])
        self.assertEqual(s1, snap(self.reports["d2n1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 3 UL rows re-cite via the promoted
        # wrapper; run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["d2n1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6fc34940, 0x6fc35870, 0x6fc35b60})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 3)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero seed lands on a semantic-divergence class at 2x budget
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            self.assertEqual(outs["record-artifact"] +
                             outs["untriaged-liveness"] + outs["pass"],
                             8, hex(f["entry"]))
        # the single UL->RA drift seed names the SAME cmp producer
        by = {f["entry"]: f for f in prob["functions"]}
        for v in by[0x6FC34940]["seeds"].values():
            if v["outcome"] == "record-artifact":
                self.assertIn(f"{PROBE_RA_PRODUCER:#x}", v["why"])

    def test_combined_corpus_delta(self):
        # canonical 21-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed d2cmp-w1 family = 2416 unique rows before
        # this lane; +63 -> 2479. D2Net module corpus 0 -> 63 (60 V /
        # 3 UL / 0 RA / 0 D).
        r = self.reports.get("d2n1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2349 + 67 + len(r["functions"]), 2479)


if __name__ == "__main__":
    unittest.main(verbosity=2)
