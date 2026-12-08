#!/usr/bin/env python3
"""d2glide_difftest_test.py — machinery tests for the fourteenth-module
difftest lane (docs/fleet/D2GLIDE_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at D2Glide.dll (`d2glide-w1`, 41 NEW rows — the
3dfx Glide passthrough renderer: a 1-ordinal D2 module shell statically
linking the Glide 3.x runtime; Ghidra FunctionID names 36 gr*/gu* bodies
in-census).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2GLIDE_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: the exhaustive
    1-ordinal mode, strata shapes, determinism — including the sizing
    note (nonleaf raised 8 -> 16; a 1-ordinal module clears the >=40-row
    bar only with the deeper census strata: 1 + 0 + 12 + 12 + 16);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6f870000, ordinal base 10000, exactly 1
    slot, code-bearing (ord 10000 -> 0x6f871000), zero named exports,
    zero aliases, census-backed) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Glide.dll and
    NEITHER 1.14d patch installer's patch.lst carries a D2Glide target
    (re-parsed live with tools/intake.py when the pack is present;
    pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2glide-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 38/3/0 at `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap
    at all) and the three named non-pass rows' seed pins;
  * the doubled-budget probe pins incl. the honest budget-edge finding:
    _strncpy seed 1 exits its class at prefix 40001 (a PF-image
    divergence right after 0x6f87d2c6, the POPCOUNT parity op) while
    the pinned 20001 budget has zero fails; probe deterministic x2.

    python3 tests/glm_wave2/d2glide_difftest_test.py

Scratch: none (reads build/glm2-d2glide-difftest/ evidence only).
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

BUILD = ROOT / "build/glm2-d2glide-difftest"
SANDBOX = BUILD / "sandbox/D2Glide.dll"
PRIV_D2GLIDE = ROOT / "priv/game/1.14b/PC-100x/D2Glide.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2GLIDE_SHA256 = (
    "042d82ffb52d6da600cee408de68d861c04d4cd132f20bcdcac6190d0b06beac")
IMAGE_BASE = 0x6F870000
ORD_BASE = 10000
CODE_ORDS = 1               # exactly 1 export slot, code-bearing
UNIQUE_CODE_VAS = 1         # zero aliases
ENTRIES = 41                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 1, "ord_call": 0, "small": 12, "medium": 12,
               "nonleaf": 16}
# the three non-pass rows (D2GLIDE_MODULE_DIFFTEST.md) — all budget-edge
# UNTRIAGED-LIVENESS (no trace divergence; zero DIVERGED anywhere):
UL_ROWS = (0x6F8771D0,      # nonleaf — s0 CF/SF/ZF prefix; s1-3 pass
           0x6F87C810,      # small (_memset) — s0 37-insn, s3 24-insn prefix
           0x6F87D2A0)      # medium (_strncpy) — s1 OF/PF/SF/ZF, s2 +CF
# probe (prefix 40001, 8 seeds): per-row outcome shapes
PROBE_SHAPES = {
    0x6F8771D0: {"pass": 7, "untriaged-liveness": 1},
    0x6F87C810: {"pass": 4, "untriaged-liveness": 4},
    0x6F87D2A0: {"pass": 5, "fail": 1, "untriaged-liveness": 2},
}
STRNCNY_DIVERGENCE_SITE = 0x6F87D2C6   # insn 15, the POPCOUNT parity op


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
    (mirrors build/glm2-d2glide-difftest/select_d2glide.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        s = sec0 + 40 * i
        vs, va, rs, ra = struct.unpack_from("<IIII", d, s + 8) \
            if False else struct.unpack_from("<IIII", data, s + 8)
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


def pick_strata(cen: dict, ords: dict[int, int]):
    """The d2glide-w1 recipe: exhaustive ordinal strata (the module's
    single census-leaf ordinal; empty ord_call), then small/medium census
    strata and the RAISED nonleaf stratum (16) — chained excludes,
    deterministic (select_d2glide.py's logic on any census; no priors —
    D2Glide is the corpus's fourteenth module, first selection)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"] and cen[va]["insns"] <= 400),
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
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in used], 16)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 3..90 insns
            fns.append(cfn(0x6F860000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6F880000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # the real shape: exactly ONE code ordinal, census-backed leaf
        return {ORD_BASE: 0x6F861000}

    def _cen_with_ords(self):
        cen = self._cen()
        cen[0x6F861000] = cfn(0x6F861000, 2)      # the 2-insn module entry
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 1)
        self.assertEqual(len(sel["ord_call"]), 0)   # exhaustive, empty
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 16)   # the sizing note
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertGreaterEqual(len(flat), 40)            # the lane bar
        self.assertEqual(len(flat), 1 + 0 + 12 + 12 + 16)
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

    def test_ordinal_entry_is_selected(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(set(sel["ord_leaf"]), set(self._ords().values()))

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2Glide.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2GLIDE.exists():
            self.skipTest("no sandbox/priv D2Glide.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2GLIDE):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2GLIDE_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Glide.dll (run not done)")
        data = SANDBOX.read_bytes()
        ords = export_ords(data)
        self.assertEqual(len(ords), CODE_ORDS)    # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        self.assertEqual(len(set(ords.values())), UNIQUE_CODE_VAS)
        # zero named exports: NumberOfNames field is 0
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", data, sec0 + 8)
        o = ra + (struct.unpack_from("<I", data, opt + 96)[0] - va)
        nnames, afuncs = struct.unpack_from("<II", data, o + 24)
        self.assertEqual(nnames, 0)
        funcs = struct.unpack_from(f"<{CODE_ORDS}I", data,
                                   afuncs - va + ra)
        self.assertEqual(sum(1 for r in funcs if r), CODE_ORDS)
        self.assertEqual(
            struct.unpack_from("<I", data, opt + 28)[0], IMAGE_BASE)
        # the single ordinal resolves to the pinned census-backed leaf
        self.assertEqual(ords[ORD_BASE], 0x6F871000)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Glide.dll of its own."""

    def test_manifest_lists_no_d2glide(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Glide.dll", m.read_text())

    def test_patch_lst_has_zero_d2glide_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2glide_targets"], [], tag)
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
                              if "glide" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2GlideW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2gl1-run1", "d2gl1-run2", "d2gl1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2gl1_ord_leaf.txt", "d2gl1_ord_call.txt",
                  "d2gl1_small.txt", "d2gl1_medium.txt",
                  "d2gl1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[6:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:      # every stratum list is unique VAs
                self.assertEqual(len(hexset(BUILD / s)), rows[s[6:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2glide" / "d2glide_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2gl1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 38)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2gl1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"], ("pass", "untriaged-liveness"))
        # and the non-pass rows are exactly the three named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2gl1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # each UL row: at least one prefix dead-flag seed, no fail seed
        for e in UL_ROWS:
            outs = {k: v["outcome"]
                    for k, v in by[e]["seeds"].items()}
            self.assertNotIn("fail", outs.values())
            self.assertTrue({"untriaged-liveness",
                             "record-artifact"} & set(outs.values()), hex(e))
        # 0x6f8771d0: only seed 0 carries the CF/SF/ZF prefix class
        outs = {k: v["outcome"] for k, v in by[0x6F8771D0]["seeds"].items()}
        self.assertEqual(outs["0"], "untriaged-liveness")
        self.assertEqual([k for k, v in outs.items() if v != "pass"],
                         ["0"])
        self.assertIn("CF/SF/ZF", by[0x6F8771D0]["seeds"]["0"]["why"])
        # _memset 0x6f87c810: seeds 0/3, the tiny 37/24-insn windows
        outs = {k: v["outcome"] for k, v in by[0x6F87C810]["seeds"].items()}
        self.assertEqual(sorted(k for k, v in outs.items()
                                if v != "pass"), ["0", "3"])
        self.assertIn("37 instructions",
                      by[0x6F87C810]["seeds"]["0"]["why"])
        self.assertIn("24 instructions",
                      by[0x6F87C810]["seeds"]["3"]["why"])
        # _strncpy 0x6f87d2a0: seeds 1/2, seed 0/3 pass
        outs = {k: v["outcome"] for k, v in by[0x6F87D2A0]["seeds"].items()}
        self.assertEqual(sorted(k for k, v in outs.items()
                                if v != "pass"), ["1", "2"])
        self.assertIn("OF/PF/SF/ZF", by[0x6F87D2A0]["seeds"]["1"]["why"])

    def test_ordinal_surface_fully_verified(self):
        """The module's COMPLETE 1-ordinal export surface passes."""
        r = self.reports.get("d2gl1-run1")
        j = BUILD / "selection.json"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        ords = json.loads(j.read_text())["ordinal_rows"]
        self.assertEqual(len(ords), CODE_ORDS)
        for row in ords:
            self.assertEqual(by[row["entry"]], "pass",
                             f"ord {row['ord']} {row['entry']:#x}")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2gl1-run1")
        j = BUILD / "d2glide" / "d2glide_pcode.jsonl"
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
        s1 = snap(self.reports["d2gl1-run1"])
        self.assertEqual(s1, snap(self.reports["d2gl1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 3 UL rows re-cite via the promoted
        # wrapper; run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["d2gl1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6f8771d0, 0x6f87c810, 0x6f87d2a0})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_budget_stability_and_honest_flip(self):
        """Doubled-budget probe: zero flags/lift-trap anywhere; the one
        seed that exits its class is the NAMED _strncpy budget-edge
        finding (UL -> fail at prefix 40001), and the probe is
        deterministic across two fresh runs."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), len(UL_ROWS))
        r1 = {f["entry"]: f for f in
              self.reports["d2gl1-run1"]["functions"]}
        by = {f["entry"]: f for f in prob["functions"]}
        for e, shape in PROBE_SHAPES.items():
            outs = Counter(v["outcome"] for v in by[e]["seeds"].values())
            self.assertEqual(dict(outs), shape, hex(e))
            # zero seeds land on flags/lift-trap at 2x budget
            self.assertEqual(outs["flags"] + outs["lift-trap"], 0, hex(e))
        # the honest flip: _strncpy seed 1 passes its class boundary
        flip = by[0x6F87D2A0]["seeds"]["1"]
        self.assertEqual(flip["outcome"], "fail")
        self.assertIn("PF", flip["why"])
        self.assertIn(f"{STRNCNY_DIVERGENCE_SITE:#x}", flip["why"])
        # ...while the pinned 20001 budget has that same seed in-class
        self.assertEqual(
            r1[0x6F87D2A0]["seeds"]["1"]["outcome"], "untriaged-liveness")
        # run1's seeds 0-3 keep their outcomes inside the probe except
        # the ONE documented flip (_strncpy seed 1, prefix-doubling
        # boundary); everything else is prefix-stable:
        stable = {0x6F8771D0: ["0", "1", "2", "3"],
                  0x6F87C810: ["0", "1", "2", "3"],
                  0x6F87D2A0: ["0", "2", "3"]}   # seed 1 = the named flip
        for e, keys in stable.items():
            for k in keys:
                self.assertEqual(
                    by[e]["seeds"][k]["outcome"],
                    r1[e]["seeds"][k]["outcome"],
                    f"{hex(e)} seed {k} changed under prefix doubling")
        # probe determinism x2 (fresh workdir, identical outcomes)
        p2 = BUILD / "probe-r2" / "report.json"
        if p2.exists():
            b2 = {f["entry"]: f for f in json.loads(
                p2.read_text())["functions"]}
            for e in PROBE_SHAPES:
                self.assertEqual(
                    {k: v["outcome"] for k, v in by[e]["seeds"].items()},
                    {k: v["outcome"] for k, v in b2[e]["seeds"].items()},
                    hex(e))

    def test_combined_corpus_delta(self):
        # canonical 25-family denominator (CANONICAL_CORPUS_REPORT.md,
        # refresh-2, landed) + landed d2client-widen2 (64) + landed
        # fog-w1 (96) = 2838 unique rows before this lane; +41 -> 2879.
        # D2Glide module corpus 0 -> 41 (38 V / 3 UL / 0 RA / 0 D); the
        # canonical-refresh-3 roll-up was in flight and is NOT folded.
        r = self.reports.get("d2gl1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2678 + 64 + 96 + len(r["functions"]), 2879)


if __name__ == "__main__":
    unittest.main(verbosity=2)
