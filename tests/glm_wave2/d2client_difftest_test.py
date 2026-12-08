#!/usr/bin/env python3
"""d2client_difftest_test.py — machinery tests for the sixth-module difftest
lane (docs/fleet/D2CLIENT_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2Client.dll (`d2client-w1`, 64 NEW rows — the client-side
render/input module, first D2Client selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2CLIENT_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, strata shapes incl. the leafwide band (the module exports only
    4 slots, so census leaves carry the corpus), determinism (the
    d2common-w1 recipe minus the prior-exclusion step);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: ordinal base 10001, 4 code-bearing slots, 1 named export
    "QueryInterface", zero empty slots) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Client.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2Client target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2client-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict table
    62/2 with `--prefix 20001`, zero DIVERGED, the two named
    budget-edge rows' seed pins, op-type coverage 100% over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), the
    doubled-budget probe staying inside the classified classes, and the
    canonical+1 delta arithmetic (958 + 280 + 64 = 1302).

    python3 tests/glm_wave2/d2client_difftest_test.py

Scratch: build/glm2-d2client-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2client-difftest"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4               # 4 slots, ALL code-bearing, 1 named export
ENTRIES = 64                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 2, "ord_call": 2, "small": 12, "medium": 12,
               "leafwide": 24, "nonleaf": 12}
# the two budget-edge rows (D2CLIENT_MODULE_DIFFTEST.md): prefix-only
# dead-flag-image classes, one/both seeds each, remaining seeds complete.
UL_ROWS = {
    0x6FB9AF70: {"0": "pass", "1": "pass",
                 "2": "untriaged-liveness", "3": "pass"},
    0x6FB9E740: {"0": "untriaged-liveness", "1": "pass",
                 "2": "pass", "3": "untriaged-liveness"},
}
# canonical corpus (CANONICAL_CORPUS_REPORT.md, suite-asserted) + the
# d2common-w1 family that postdates that snapshot (280 rows, its own
# lane) = the combined denominator BEFORE this lane.
CANONICAL = {"rows": 958, "VERIFIED-IDENTICAL": 892,
             "VERIFIED-DEADFLAG": 22, "UNTRIAGED-LIVENESS": 31,
             "RECORD-ARTIFACT": 11, "DIVERGED": 1, "INCONCLUSIVE": 1,
             "UNSUPPORTED-OPS": 0}
D2COMMON_W1 = {"rows": 280, "VERIFIED-IDENTICAL": 273,
               "VERIFIED-DEADFLAG": 0, "UNTRIAGED-LIVENESS": 4,
               "RECORD-ARTIFACT": 2, "DIVERGED": 1, "INCONCLUSIVE": 0,
               "UNSUPPORTED-OPS": 0}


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
    (mirrors build/glm2-d2client-difftest/select_d2client.py)."""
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
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, nnames, afuncs, anames,
     _ao) = struct.unpack_from("<IIHHIIIIIII", d, o)
    funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
    out = {i + ordbase: base + r for i, r in enumerate(funcs) if r}
    names = struct.unpack_from(f"<{nnames}I", d, r2o(anames)) if nnames \
        else ()
    named = []
    for n in names:
        s = r2o(n)
        named.append(d[s:d.index(b"\0", s)].decode("latin-1"))
    return out, nnames, named


def pick_strata(cen: dict, ords: dict[int, int]):
    """The d2client-w1 recipe: ALL census-leaf ordinals + ALL remaining
    code-bearing ordinals (the module has 4 slots), then small/medium/
    leafwide/nonleaf census strata — chained excludes, deterministic
    (select_d2client.py's logic on any census; no priors — D2Client is
    the corpus's sixth module, first selection)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]],
                    len([f for f in rows if not f["leaf"]]))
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
    leafwide = band([f for f in cpool(400, True)
                     if f["entry"] not in set(small) | set(medium)], 24)
    used |= set(leafwide)
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in used], 12)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "leafwide": leafwide, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FAD0000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FB00000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(2):                        # two leaf ordinals
            ords[ORD_BASE + i] = 0x6FAE0000 + 0x40 * i
        for i in range(2):                        # two non-leaf ordinals
            ords[ORD_BASE + 10 + i] = 0x6FB40000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < ORD_BASE + 10:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 2)
        self.assertEqual(len(sel["ord_call"]), 2)
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["leafwide"]), 24)
        self.assertEqual(len(sel["nonleaf"]), 12)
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
            if e in set(sel["leafwide"]):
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
    """The real D2Client.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2CLIENT.exists():
            self.skipTest("no sandbox/priv D2Client.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2CLIENT):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2CLIENT_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Client.dll (run not done)")
        ords, nnames, named = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), CODE_ORDS)    # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10001
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        self.assertEqual(nnames, 1)
        self.assertEqual(named, ["QueryInterface"])
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
        self.assertEqual(hex(base), "0x6fad0000")


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Client.dll of its own."""

    def test_manifest_lists_no_d2client(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Client.dll", m.read_text())

    def test_patch_lst_has_zero_d2client_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2client_targets"], [], tag)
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
                              if "d2client" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2ClientW1ArtifactsTest(unittest.TestCase):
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
                  "d2l1_small.txt", "d2l1_medium.txt",
                  "d2l1_leafwide.txt", "d2l1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 6:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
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
        self.assertEqual(c["pass"], 62)
        self.assertEqual(c["untriaged-liveness"], 2)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_diverged_and_named_budget_edge(self):
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED rows anywhere in the corpus
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        # every non-pass row is the named budget-edge class, and its
        # per-seed outcomes match the frozen pins
        by = {f["entry"]: f for f in r["functions"]}
        for entry, pins in UL_ROWS.items():
            self.assertIn(entry, by)
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins, hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(UL_ROWS))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l1-run1")
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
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

        s1 = snap(self.reports["d2l1-run1"])
        self.assertEqual(s1, snap(self.reports["d2l1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 2 UL rows re-cite via the promoted
        # wrapper; run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["d2l1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6fb9af70, 0x6fb9e740})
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
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(UL_ROWS))
        bad = []
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            # seeds 0-3 stay in run1's classes
            for k, o in ((str(i), outs[str(i)]) for i in range(4)):
                if o != UL_ROWS[f["entry"]][k]:
                    bad.append((f["entry"], k, o))
            # NO seed (0-7) lands on a semantic-divergence class at 2x
            # budget: everything stays pass / untriaged-liveness
            if set(outs.values()) - {"pass", "untriaged-liveness"}:
                bad.append(f["entry"])
        self.assertEqual(bad, [])

    def test_all_track_delta(self):
        # delta vs the combined corpus: canonical 958 (17 families,
        # CANONICAL_CORPUS_REPORT.md) + d2common-w1 280 (postdates that
        # snapshot) + this lane's 64 = 1302 unique rows — zero overlap
        # possible (every family is a distinct module/selection)
        r = self.reports.get("d2l1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        combined = {k: CANONICAL[k] + D2COMMON_W1[k] for k in CANONICAL}
        self.assertEqual(combined["rows"], 1238)
        c = Counter(f["verdict"] for f in r["functions"])
        combined["rows"] += ENTRIES
        combined["VERIFIED-IDENTICAL"] += c["pass"]
        combined["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        combined["RECORD-ARTIFACT"] += c["record-artifact"]
        combined["DIVERGED"] += c["fail"]
        combined["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(combined["rows"], 1302)
        self.assertEqual(sum(v for k, v in combined.items() if k != "rows"),
                         combined["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
