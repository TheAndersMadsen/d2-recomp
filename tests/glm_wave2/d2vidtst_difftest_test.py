#!/usr/bin/env python3
"""d2vidtst_difftest_test.py — machinery tests for the sixteenth-module
difftest lane (docs/fleet/D2VIDTST_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at the video-test module (`d2vidtst-w1`, 44 NEW
rows). Provenance headline: NO D2VidTst.dll exists in any shipping tree —
the video-test module is the base-install 1.14b **D2VidTst.exe** (EXE,
image base 0x400000, NO export directory at all: the family's first
zero-ordinal module), and a 1.14d install runs those unpatched base bytes.

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2VIDTST_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data in the ZERO-ORDINAL
    mode: both ordinal strata empty by construction, strata shapes,
    determinism — including the sizing note (nonleaf raised 16 -> 20;
    a zero-ordinal module clears the >=40-row bar on census strata
    alone: 0 + 0 + 12 + 12 + 20 = 44);
  * the REAL PE facts (stdlib PE walk vs the recorded selection) when
    the sandbox copy is present: EXE (DLL bit CLEAR), image base
    0x400000, entrypoint 0x406c4e, export RVA 0 (zero slots, zero
    named), the 7-DLL import set Storm/Fog/DDRAW/USER32/GDI32/KERNEL32/
    ADVAPI32;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2VidTst anything and
    NEITHER 1.14d patch installer's patch.lst carries a vidtst target
    (re-parsed live with tools/intake.py when the pack is present;
    pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2vidtst-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 41/3/0 at `--prefix 20001`, zero-unexplained-DIVERGED
    invariant (zero fail/flags/lift-trap at all), the three named
    non-pass rows' seed pins (the static-CRT _strncpy/_memset pair —
    budget-edge fifth module wide — plus FUN_0040e15a's UNSAT `sub`
    record seed), op-type coverage 39/39 over VERIFIED rows, rerun
    stability x2 (verdicts AND per-seed outcomes);
  * the doubled-budget probe pins incl. the honest budget-edge finding:
    _strncpy seed 2 exits its class at prefix 40001 (a PF-image
    divergence right after 0x406b76) while FUN_0040e15a seed 2 flips to
    the inconclusive prefix-boundary class; probe deterministic x2.

    python3 tests/glm_wave2/d2vidtst_difftest_test.py

Scratch: none (reads build/glm2-d2vidtst-difftest/ evidence only).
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

BUILD = ROOT / "build/glm2-d2vidtst-difftest"
SANDBOX = BUILD / "sandbox/D2VidTst.exe"
PRIV_D2VIDTST = ROOT / "priv/game/1.14b/PC-100x/D2VidTst.exe"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2VIDTST_SHA256 = (
    "4143fef1a244eee82edc90052bc7aba26bfbab29832e39456132af19d332274f")
IMAGE_BASE = 0x400000
ENTRYPOINT = 0x406C4E
CODE_ORDS = 0               # NO export directory at all (EXE)
ENTRIES = 44                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 0, "ord_call": 0, "small": 12, "medium": 12,
               "nonleaf": 20}
IMPORT_DLLS = ["Storm.dll", "Fog.dll", "DDRAW.dll", "USER32.dll",
               "GDI32.dll", "KERNEL32.dll", "ADVAPI32.dll"]
# the three non-pass rows (D2VIDTST_MODULE_DIFFTEST.md) — all budget-edge
# UNTRIAGED-LIVENESS at the pinned budget (no trace divergence; zero
# DIVERGED anywhere); the static-CRT pair hits budget-edge FIFTH-module wide
UL_ROWS = (0x406B50,        # _strncpy (medium) — s2, full 20001-insn prefix
           0x40A890,        # _memset (medium) — s0 24-insn / s1 37-insn
           0x40E15A)        # FUN_0040e15a (nonleaf) — s1 RA seed, s2 UL
# probe (prefix 40001, 8 seeds): per-row outcome shapes
PROBE_SHAPES = {
    0x406B50: {"pass": 6, "fail": 1, "untriaged-liveness": 1},
    0x40A890: {"pass": 4, "untriaged-liveness": 4},
    0x40E15A: {"pass": 5, "record-artifact": 1, "inconclusive": 2},
}
STRNCPY_DIVERGENCE_SITE = 0x406B76     # insn-level PF flip site (seed 2)
CANONICAL_ROWS = 3760                  # refresh-4 (landed, 40 fam / 21 PEs)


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


def pick_strata(cen: dict, ords: dict[int, int]):
    """The d2vidtst-w1 recipe: ZERO-ORDINAL mode — both ordinal strata
    empty by construction (the module has no export directory), then
    small/medium census strata and the RAISED nonleaf stratum (20) —
    deterministic (select_d2vidtst.py's logic on any census; no priors —
    D2VidTst is the corpus's sixteenth module, first selection)."""
    ord_set: set[int] = set()

    def cpool(bound, want_leaf):
        return [f for f in cen.values()
                if not f["thunk"] and f["leaf"] is want_leaf
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= bound and f["entry"] not in ord_set]

    small = band(cpool(48, True), 12)
    used = set(small)
    medium = band([f for f in cpool(200, True)
                   if f["entry"] not in used], 12)
    used |= set(medium)
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in used], 20)
    return {"ord_leaf": sorted(ords), "ord_call": [], "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The zero-ordinal recipe on synthetic census data: shapes,
    disjointness, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 3..90 insns
            fns.append(cfn(0x401000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x403000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    def test_shapes_and_disjointness(self):
        cen = self._cen()
        sel = pick_strata(cen, {})                # zero exports
        self.assertEqual(len(sel["ord_leaf"]), 0)   # no export directory
        self.assertEqual(len(sel["ord_call"]), 0)   # by construction
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 20)   # the sizing note
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertGreaterEqual(len(flat), 40)            # the lane bar
        self.assertEqual(len(flat), 0 + 0 + 12 + 12 + 20)
        for e in flat:                                    # bounds hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 200)
            if e in set(sel["small"]):
                self.assertLessEqual(f["insns"], 48)
                self.assertTrue(f["leaf"])
            if e in set(sel["nonleaf"]):
                self.assertFalse(f["leaf"])

    def test_empty_ordinals_degenerate_cleanly(self):
        cen = self._cen()
        sel = pick_strata(cen, {})
        self.assertEqual([sel[k] for k in ("ord_leaf", "ord_call")],
                         [[], []])

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_strata(cen, {}), pick_strata(cen, {}))


class PeFactsTest(unittest.TestCase):
    """The real D2VidTst.exe PE facts (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2VIDTST.exists():
            self.skipTest("no sandbox/priv D2VidTst.exe")
        import hashlib
        for p in (SANDBOX, PRIV_D2VIDTST):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2VIDTST_SHA256,
                f"{p} bytes changed")

    def _walk(self, data: bytes):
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

        return pe, opt, r2o

    def test_exe_shape_zero_exports(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2VidTst.exe (run not done)")
        data = SANDBOX.read_bytes()
        pe, opt, r2o = self._walk(data)
        # characteristics: DLL bit CLEAR — this is an EXE, not a DLL
        chars = struct.unpack_from("<H", data, pe + 22)[0]
        self.assertEqual(chars & 0x2000, 0)
        self.assertEqual(
            struct.unpack_from("<I", data, opt + 28)[0], IMAGE_BASE)
        self.assertEqual(
            IMAGE_BASE + struct.unpack_from("<I", data, opt + 16)[0],
            ENTRYPOINT)
        # export RVA 0: no export directory, zero slots, zero named
        self.assertEqual(struct.unpack_from("<I", data, opt + 96)[0], 0)
        # the import set is the recorded 7-DLL list
        imp_rva = struct.unpack_from("<I", data, opt + 104)[0]
        dlls = []
        imp = r2o(imp_rva)
        while True:
            row = struct.unpack_from("<IIIII", data, imp)
            if row[3] == 0:
                break
            e = r2o(row[3])
            dlls.append(data[e:data.index(b"\0", e)].decode())
            imp += 20
        self.assertEqual(dlls, IMPORT_DLLS)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2VidTst anything of its own."""

    def test_manifest_lists_no_d2vidtst(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("vidtst", m.read_text().lower())

    def test_no_d2vidtst_dll_in_either_tree(self):
        for tree in ("priv/game/1.14b", "priv/game/1.14d"):
            hits = [p.name for p in ROOT.joinpath(tree).rglob("*vidtst*")]
            for name in hits:
                self.assertEqual(name, "D2VidTst.exe", tree)

    def test_patch_lst_has_zero_vidtst_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["vidtst_targets"], [], tag)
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
                              if "vidtst" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2VidTstW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2v1-run1", "d2v1-run2", "d2v1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2v1_ord_leaf.txt", "d2v1_ord_call.txt",
                  "d2v1_small.txt", "d2v1_medium.txt",
                  "d2v1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(rows["ord_leaf"], 0)   # the zero-ordinal mode
            self.assertEqual(rows["ord_call"], 0)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2vidtst" / "d2vidtst_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2v1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 41)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 0)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2v1-run1")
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
        r = self.reports.get("d2v1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # the static-CRT pair is the budget-edge class, named per module
        names = {f["entry"]: f["name"] for f in r["functions"]}
        self.assertEqual(names[0x406B50], "_strncpy")
        self.assertEqual(names[0x40A890], "_memset")
        # each UL row: no fail seed at the pinned budget
        for e in UL_ROWS:
            outs = {k: v["outcome"]
                    for k, v in by[e]["seeds"].items()}
            self.assertNotIn("fail", outs.values())
        # _strncpy 0x406b50: only seed 2 (full-prefix UL), rest pass
        outs = {k: v["outcome"] for k, v in by[0x406B50]["seeds"].items()}
        self.assertEqual(sorted(k for k, v in outs.items()
                                if v != "pass"), ["2"])
        self.assertIn("20001 instructions",
                      by[0x406B50]["seeds"]["2"]["why"])
        # _memset 0x40a890: seeds 0/1 (24/37-insn windows), seeds 2/3 pass
        outs = {k: v["outcome"] for k, v in by[0x40A890]["seeds"].items()}
        self.assertEqual(sorted(k for k, v in outs.items()
                                if v != "pass"), ["0", "1"])
        self.assertIn("24 instructions",
                      by[0x40A890]["seeds"]["0"]["why"])
        self.assertIn("37 instructions",
                      by[0x40A890]["seeds"]["1"]["why"])
        # FUN_0040e15a: seed 1 is the UNSAT-record seed (its own `sub`
        # record after 0x40e15d), seed 2 UL, seeds 0/3 pass
        outs = {k: v["outcome"] for k, v in by[0x40E15A]["seeds"].items()}
        self.assertEqual(outs["1"], "record-artifact")
        self.assertEqual(outs["2"], "untriaged-liveness")
        self.assertEqual(outs["0"], "pass")
        self.assertEqual(outs["3"], "pass")
        self.assertIn("0x0040e15d", by[0x40E15A]["seeds"]["1"]["why"])

    def test_static_crt_verified_bodies(self):
        r = self.reports.get("d2v1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["name"]: f["verdict"] for f in r["functions"]}
        for crt in ("_strcmp", "_strlen", "__abnormal_termination",
                    "__aulldiv", "__aullrem"):
            self.assertEqual(by[crt], "pass", crt)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2v1-run1")
        j = BUILD / "d2vidtst" / "d2vidtst_pcode.jsonl"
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
        s1 = snap(self.reports["d2v1-run1"])
        self.assertEqual(s1, snap(self.reports["d2v1-run2"]))
        # refresh-69: run3 (the canonical citation) carries the wrapper
        # fold in-place — the 3 UL rows re-cite 1 VD + 2 RA via the
        # promoted wrapper (w83-ulfold/d2vidtst-w1-r1/r2, x2); run1/2
        # stay the frozen pre-fold generation
        s3 = snap(self.reports["d2v1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x406b50, 0x40a890, 0x40e15a})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s3[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))

    def test_probe_budget_stability_and_honest_flip(self):
        """Doubled-budget probe: zero flags/lift-trap anywhere; the one
        verdict-class exit is the NAMED _strncpy budget-edge finding
        (UL -> fail at prefix 40001, a PF-image divergence right after
        0x406b76) plus FUN_0040e15a seed 2's prefix-boundary
        inconclusive flip; the probe is deterministic across two fresh
        runs."""
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), len(UL_ROWS))
        r1 = {f["entry"]: f for f in
              self.reports["d2v1-run1"]["functions"]}
        by = {f["entry"]: f for f in prob["functions"]}
        for e, shape in PROBE_SHAPES.items():
            outs = Counter(v["outcome"] for v in by[e]["seeds"].values())
            self.assertEqual(dict(outs), shape, hex(e))
            # zero seeds land on flags/lift-trap at 2x budget
            self.assertEqual(outs["flags"] + outs["lift-trap"], 0, hex(e))
        # the honest flip: _strncpy seed 2 exits its class with a PF
        # divergence right after the pinned site
        flip = by[0x406B50]["seeds"]["2"]
        self.assertEqual(flip["outcome"], "fail")
        self.assertIn("PF", flip["why"])
        self.assertIn(f"{STRNCPY_DIVERGENCE_SITE:#010x}", flip["why"])
        # ...while the pinned 20001 budget has that same seed in-class
        self.assertEqual(
            r1[0x406B50]["seeds"]["2"]["outcome"], "untriaged-liveness")
        # FUN_0040e15a seed 2's flip is the inconclusive prefix-boundary
        # class (unequal write/call log lengths), not a divergence claim
        inc = by[0x40E15A]["seeds"]["2"]
        self.assertEqual(inc["outcome"], "inconclusive")
        # run1's seeds 0-3 keep their outcomes inside the probe except
        # the TWO documented flips; everything else is prefix-stable:
        stable = {0x406B50: ["0", "1", "3"],     # seed 2 = the named flip
                  0x40A890: ["0", "1", "2", "3"],
                  0x40E15A: ["0", "1", "3"]}     # seed 2 = INC boundary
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
        # canonical 40-family denominator (CANONICAL_CORPUS_REPORT.md,
        # refresh-4, landed) = 3760 unique rows before this lane;
        # +44 -> 3804. Post-refresh same-PE widenings landed/landing in
        # parallel are NOT folded (a canonical refresh lane's job).
        r = self.reports.get("d2v1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL_ROWS + len(r["functions"]), 3804)


if __name__ == "__main__":
    unittest.main(verbosity=2)
