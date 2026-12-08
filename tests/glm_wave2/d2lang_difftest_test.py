#!/usr/bin/env python3
"""d2lang_difftest_test.py — machinery tests for the sixteenth-module
difftest lane (docs/fleet/D2LANG_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at D2Lang.dll (`d2lang-w1`, 79 NEW rows — the
language/localization module whose named export surface is the game's
whole `Unicode` wide-string class; first D2Lang selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2LANG_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, strata shapes, determinism (the d2win-w1 recipe unchanged —
    D2Lang has no priors);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6fc40000, ordinal base 10000, 61 slots ALL
    code-bearing, 61 unique code VAs — zero intra-table aliases, 47
    named exports ALL `Unicode`-class mangled symbols) when the sandbox
    copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Lang.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Lang target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise) — a 1.14d install runs the base-install 1.14b bytes;
  * the corpus artifacts under build/glm2-d2lang-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 76/1/1/1 with `--prefix 20001` (zero UNEXPLAINED DIVERGED —
    the one fail row is the named budget-edge placement artifact),
    op-type coverage 100% over VERIFIED rows, rerun stability x2
    (default AND verified-deadflag policy), the doubled-budget probe
    pins (zero fail seeds under BOTH policies) and the 3239 -> 3318
    combined-corpus delta.

    python3 tests/glm_wave2/d2lang_difftest_test.py

Scratch: none (reads the frozen run tree only).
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

BUILD = ROOT / "build/glm2-d2lang-difftest"
SANDBOX = BUILD / "sandbox/D2Lang.dll"
PRIV_DLL = ROOT / "priv/game/1.14b/PC-100x/D2Lang.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2LANG_SHA256 = (
    "d4fd2f9625bbaf746203ef98c5876c82802b0de861dc1ebdba4e887ad04c843c")
IMAGE_BASE = 0x6FC40000
ORD_BASE = 10000
CODE_ORDS = 61            # ALL export slots code-bearing, zero aliases
UNIQUE_CODE_VAS = 61
NAMED_EXPORTS = 47        # every name is a mangled `Unicode`-class symbol
ENTRIES = 79              # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 32, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the three non-pass rows (D2LANG_MODULE_DIFFTEST.md):
FAIL_ROW = 0x6FC44D40     # _strncpy, medium — seed-3 PF image born at the
                          # 20001-insn budget boundary; witnessed
                          # pass-deadflag at the doubled 40001 window
UL_ROW = 0x6FC47EE0       # _memset, small — seed-1 24-insn dead-flag prefix
RECORD_ROW = 0x6FC49CF0   # census leaf, medium — seed-3 proven-UNSAT cmp
RECORD_PRODUCER = 0x6FC49CF1   # the cmp whose lifted record proves UNSAT
PROBE_RA_PRODUCER = 0x6FC44D5D  # shr — _strncpy's 8-seed UNSAT producer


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


def export_dir(data: bytes) -> dict:
    """Stdlib PE walk of the export directory: slots, names, base."""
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
    (_c, _ts, _mj, _mn, _nm, ordb, nrva, nn, afuncs, _an, _ao) = \
        struct.unpack_from("<IIHHIIIIIII", data, o)
    funcs = struct.unpack_from(f"<{nrva}I", data, r2o(afuncs))
    names = []
    if nn:
        anames = struct.unpack_from(
            f"<{nn}I", data, r2o(struct.unpack_from("<I", data, o + 32)[0]))
        for nr in anames:
            p = r2o(nr)
            names.append(data[p:data.index(b"\x00", p)].decode("latin-1"))
    return {"image_base": base, "ord_base": ordb, "slots": nrva,
            "nonzero": sum(1 for r in funcs if r),
            "unique_vas": len(set(funcs)), "names": names}


def pick_strata(cen: dict, ords: dict[int, int],
                ord_call_n: int = 15):
    """The d2lang-w1 recipe: ALL census-leaf ordinals, banded non-leaf
    ordinals, then small/medium/nonleaf census strata — chained excludes,
    deterministic (select_d2lang.py's logic on any census; no priors —
    D2Lang is the corpus's sixteenth module, first selection)."""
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
            fns.append(cfn(0x6FC40000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FC70000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(15):
            ords[ORD_BASE + i] = 0x6FC60000 + 0x40 * i
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6FC90000 + 0x40 * i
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
    """The real D2Lang.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_DLL.exists():
            self.skipTest("no sandbox/priv D2Lang.dll")
        import hashlib
        for p in (SANDBOX, PRIV_DLL, BUILD / "d2lang/inputs/D2Lang.dll"):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2LANG_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Lang.dll (run not done)")
        d = SANDBOX.read_bytes()
        exp = export_dir(d)
        self.assertEqual(exp["image_base"], IMAGE_BASE)
        self.assertEqual(exp["ord_base"], ORD_BASE)
        self.assertEqual(exp["slots"], CODE_ORDS)  # ALL slots code-bearing
        self.assertEqual(exp["nonzero"], CODE_ORDS)
        self.assertEqual(exp["unique_vas"], UNIQUE_CODE_VAS)  # zero aliases
        self.assertEqual(len(exp["names"]), NAMED_EXPORTS)
        # the entire named surface is the game's Unicode wide-string class
        self.assertTrue(all("Unicode" in n for n in exp["names"]),
                        sorted(exp["names"])[:3])

    def test_census_missing_ordinals_are_data_not_code(self):
        """Ords 10019/10020 point into .rdata (no Ghidra function) — the
        storm ord-561 class the census-backed filter excludes."""
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Lang.dll (run not done)")
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        secs = []
        for i in range(nsec):
            s = sec0 + 40 * i
            vs, va, rs, ra = struct.unpack_from("<IIII", d, s + 8)
            secs.append((va, vs, ra, rs))

        def rva_of_slot(idx):
            o = None
            for va, vs, ra, rs in secs:
                if va <= 0x1000 < va + max(vs, rs):
                    o = ra + (0x1000 - va)
            exp_rva = struct.unpack_from("<I", d, opt + 96)[0]
            for va, vs, ra, rs in secs:
                if va <= exp_rva < va + max(vs, rs):
                    o = ra + (exp_rva - va)
            afuncs = struct.unpack_from("<I", d, o + 28)[0]
            for va, vs, ra, rs in secs:
                if va <= afuncs < va + max(vs, rs):
                    fo = ra + (afuncs - va)
            return struct.unpack_from("<I", d, fo + 4 * idx)[0]

        text_end = max(va + max(vs, rs) for va, vs, ra, rs in secs
                       if va == 0x1000)
        for idx in (19, 20):
            rva = rva_of_slot(idx)
            self.assertGreaterEqual(rva, text_end)   # outside .text
            self.assertLess(rva, 0x13000)            # inside .rdata


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Lang.dll of its own."""

    def test_manifest_lists_no_d2lang(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Lang.dll", m.read_text())

    def test_patch_lst_has_zero_d2lang_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2lang_targets"], [], tag)
            self.assertEqual(row["bad"], 0, tag)
        self.assertEqual(scan["classic_114d"]["lines"], 1153)
        self.assertEqual(scan["lod_114d"]["lines"], 215)

    def test_patch_lst_live_rescan_matches(self):
        if not all(e.exists() for e in PATCH_EXES):
            self.skipTest("1.14d pack not present")
        sys.path.insert(0, str(ROOT / "tools"))
        import intake
        for exe in PATCH_EXES:
            lines, bad, _h, _p = intake.read_patch_archive(str(exe),
                                                           exe.name)
            hits = [ln for ln in lines if "d2lang" in ln[1].lower()]
            self.assertEqual(hits, [], exe.name)
            self.assertEqual(bad, [], exe.name)


class D2LangW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l1-run1", "d2l1-run2", "d2l1-run3",
                  "d2l1-ver1", "d2l1-ver2"):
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
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2lang" / "d2lang_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 76)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["record-artifact"], 0)   # fold: UL wins at 2.8
        self.assertEqual(c["fail"], 1)              # the named FAIL_ROW
        self.assertEqual(c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        """The ONE fail-verdict row is the named budget-edge placement
        artifact (D2LANG_MODULE_DIFFTEST.md): its PF image difference is
        born at the 20001-insn boundary and the SAME seed witnesses
        pass-deadflag at the doubled window; zero flags/lift-trap."""
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        for f in r["functions"]:
            self.assertEqual(f["verdict"] in ("flags", "lift-trap"), False)
            if f["verdict"] == "fail":
                self.assertEqual(f["entry"], FAIL_ROW)
                self.assertIn("PF", f["seeds"]["3"]["why"])
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted((FAIL_ROW, UL_ROW, RECORD_ROW)))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # FAIL_ROW: seed 3 fail, seeds 0/2 witnessed dead-flag prefix, 1 pass
        outs = {k: v["outcome"] for k, v in by[FAIL_ROW]["seeds"].items()}
        self.assertEqual(outs["3"], "fail")
        self.assertEqual(outs["0"], "untriaged-liveness")
        self.assertEqual(outs["2"], "untriaged-liveness")
        self.assertEqual(outs["1"], "pass")
        # UL_ROW (_memset): seed 1 prefix dead-flag, its window is 24 insns
        outs = {k: v["outcome"] for k, v in by[UL_ROW]["seeds"].items()}
        self.assertEqual(outs["1"], "untriaged-liveness")
        self.assertEqual(sum(1 for v in outs.values() if v == "pass"), 3)
        self.assertIn("24 instructions", by[UL_ROW]["seeds"]["1"]["why"])
        # RECORD_ROW: seed 3 proven-UNSAT cmp record, seeds 0-2 prefix
        outs = {k: v["outcome"] for k, v in by[RECORD_ROW]["seeds"].items()}
        self.assertEqual(outs["3"], "record-artifact")
        self.assertEqual(
            sum(1 for v in outs.values() if v == "untriaged-liveness"), 3)
        self.assertIn(f"{RECORD_PRODUCER:#x}", by[RECORD_ROW]["seeds"]["3"]["why"])
        self.assertIn("UNSAT", by[RECORD_ROW]["seeds"]["3"]["why"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l1-run1")
        j = BUILD / "d2lang" / "d2lang_pcode.jsonl"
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

    def test_rerun_stable_x2_default_and_verified(self):
        if len(self.reports) < 5:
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
        v1 = snap(self.reports["d2l1-ver1"])
        self.assertEqual(v1, snap(self.reports["d2l1-ver2"]))
        # the verified policy upgrades exactly the witnessed seeds:
        # _memset seed 1 and RECORD_ROW seeds 0-2 -> pass-deadflag; the
        # FAIL_ROW is budget-bound and stays put at 20001 under both.
        byv = {f["entry"]: f for f in self.reports["d2l1-ver1"]["functions"]}
        outs = {k: v["outcome"] for k, v in byv[UL_ROW]["seeds"].items()}
        self.assertEqual(outs["1"], "pass-deadflag")
        outs = {k: v["outcome"] for k, v in byv[RECORD_ROW]["seeds"].items()}
        self.assertEqual([outs[str(i)] for i in range(4)],
                         ["pass-deadflag", "pass-deadflag",
                          "pass-deadflag", "record-artifact"])

    def test_probe_budget_stability(self):
        p = BUILD / "d2l1-probe-all8" / "report.json"
        pv = BUILD / "d2l1-probe-all8-ver" / "report.json"
        if not p.exists() or not pv.exists():
            self.skipTest("no probe reports (run not done)")
        for doc in (json.loads(p.read_text()), json.loads(pv.read_text())):
            self.assertEqual(len(doc["functions"]), 3)
            for f in doc["functions"]:
                outs = Counter(v["outcome"] for v in f["seeds"].values())
                # zero seed lands on a semantic-divergence class at 2x
                self.assertEqual(outs["fail"] + outs["flags"] +
                                 outs["lift-trap"], 0, hex(f["entry"]))
        # every record-artifact seed names the row's SAME producer
        prob = json.loads(p.read_text())
        by = {f["entry"]: f for f in prob["functions"]}
        for v in by[RECORD_ROW]["seeds"].values():
            if v["outcome"] == "record-artifact":
                self.assertIn(f"{RECORD_PRODUCER:#x}", v["why"])
        for v in by[FAIL_ROW]["seeds"].values():
            if v["outcome"] == "record-artifact":
                self.assertIn(f"{PROBE_RA_PRODUCER:#x}", v["why"])
        # verified probe: FAIL_ROW's former fail seeds witness pass-deadflag
        byv = {f["entry"]: f for f in json.loads(pv.read_text())["functions"]}
        outs = {k: v["outcome"] for k, v in byv[FAIL_ROW]["seeds"].items()}
        self.assertEqual(outs["0"], "pass-deadflag")
        self.assertEqual(outs["3"], "pass-deadflag")

    def test_combined_corpus_delta(self):
        # canonical 27-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the seven landed post-canonical families (d2gfx 71,
        # d2glide 41, d2sound 86, d2direct3d 41, fog-widen2 54, bnclient
        # 54, d2ddraw 54 = 401) = 3239 unique rows before this lane;
        # +79 -> 3318 over 35 families / 18 PEs. d2launch-w1 (41 rows)
        # is NOT folded: lane partial at write time (doc+test only).
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2838 + 401 + len(r["functions"]), 3318)


if __name__ == "__main__":
    unittest.main(verbosity=2)
