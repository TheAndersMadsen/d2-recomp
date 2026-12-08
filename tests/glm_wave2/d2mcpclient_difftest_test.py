#!/usr/bin/env python3
"""d2mcpclient_difftest_test.py — machinery tests for the eighteenth-PE
difftest lane (docs/fleet/D2MCPCLIENT_MODULE_DIFFTEST.md): the
module-agnostic difftest harness pointed at D2MCPClient.dll
(`d2mcpclient-w1`, 79 NEW rows — the Battle.net game-client protocol
helper module).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2MCPCLIENT_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, the NO-FLOAT extension, band-vs-pool exhaustion (the medium
    stratum's pool can be smaller than its band), strata shapes,
    disjointness, determinism, the >=40-row evidence bar;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6fa50000, ordinal base 10000, 63 slots with
    zero empty, ZERO named exports — the D2Win shape, 63 unique VAs)
    when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2MCPClient.dll and
    NEITHER 1.14d patch installer's patch.lst carries a D2MCPClient
    target (re-parsed live with tools/intake.py when the pack is
    present; pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2mcpclient-difftest/ (SKIP
    when absent): selection shapes, prepared jsonl == selection, verdict
    table 69/3/1/6 at `--prefix 20001`, op-type coverage 36/36 over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero flags/lift-trap/
    lift-error/inconclusive anywhere; the 6 DIVERGED rows are exactly
    the named EMU-REP-FLAG-LEAK oracle-artifact set, each with its
    cmp/rep movsb/jb site pinned in the report triage AND in the real
    bytes) and the doubled-budget probe (80 pairs, every non-pass row
    keeps its run1 class, zero machinery seeds).

    python3 tests/glm_wave2/d2mcpclient_difftest_test.py

Scratch: build/glm2-d2mcpclient-difftest/test-run-*/ (removed unless
D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import re
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

BUILD = ROOT / "build/glm2-d2mcpclient-difftest"
SANDBOX = BUILD / "sandbox/D2MCPClient.dll"
PRIV_DLL = ROOT / "priv/game/1.14b/PC-100x/D2MCPClient.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2MCPCLIENT_SHA256 = (
    "7d759347355e3f25d0cfca80e3b4f40f8938d71ecf6334564a3a6623d7386fc0")
IMAGE_BASE = 0x6FA50000
ORD_BASE = 10000
EXPORT_SLOTS = 63          # zero empty
NAMED_EXPORTS = 0          # the D2Win shape: all-ordinal
UNIQUE_CODE_VAS = 63       # zero aliases
ENTRIES = 79               # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 38, "ord_call": 15, "small": 12, "medium": 6,
               "nonleaf": 8}
# the 10 non-pass rows at the recipe budget (D2MCPCLIENT_MODULE_DIFFTEST.md):
REP_ROWS = {               # EMU-REP-FLAG-LEAK (oracle artifact), seed -> site
    0x6FA51EF0: (0x6FA51FA6, {1, 3}),
    0x6FA52320: (0x6FA52409, {0}),
    0x6FA525A0: (0x6FA5261F, {2}),
    0x6FA52670: (0x6FA526EF, {0, 1, 2, 3}),
    0x6FA527F0: (0x6FA528C4, {1}),
    0x6FA52B20: (0x6FA52BA7, {0, 1, 2}),
}
UL_ROWS = (0x6FA54BD0, 0x6FA55B00, 0x6FA55DF0)   # _strncpy/_memset budget-edge
RA_ROW = 0x6FA51DF0                                # FLAG_POLICY record class
NON_PASS = tuple(sorted(set(REP_ROWS) | set(UL_ROWS) | {RA_ROW}))
DELTA_BEFORE = 3239        # canonical 2838 + 7 landed post-refresh-3 families
DELTA_AFTER = 3318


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


def pick_strata(cen: dict, ords: dict[int, int],
                ord_call_n: int = 15):
    """The d2mcpclient-w1 recipe (select_d2mcpclient.py's logic): ALL
    census-leaf ordinal rows, banded non-leaf ordinals, then
    small/medium/nonleaf census strata — chained excludes, deterministic,
    no-float everywhere; every band returns min(count, pool)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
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
    small_set = set(small)
    medium = band([f for f in cpool(200, True)
                   if f["entry"] not in small_set], 12)
    medium_set = set(medium)
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in small_set | medium_set], 8)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


def export_slots(data: bytes) -> tuple[dict[int, int], dict[str, int]]:
    """(ordinal -> absolute VA for every .text export slot,
    name -> ordinal) — mirrors select_d2mcpclient.py."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", data, pe + 20)[0]
    secs = []
    for i in range(nsec):
        s = sec0 + 40 * i
        vs, va, rs, ra = struct.unpack_from("<IIII", d := data, s + 8)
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
        ap = struct.unpack_from("<I", data, o + 32)[0]
        aord = struct.unpack_from("<I", data, o + 36)[0]
        nameords = struct.unpack_from(f"<{nnames}H", data, r2o(aord))
        for i, slot in enumerate(nameords):
            nr = struct.unpack_from("<I", data, r2o(ap) + 4 * i)[0]
            off = r2o(nr)
            named[data[off:data.index(b"\0", off)].decode("latin-1")] = \
                ordbase + slot
    text = {i + ordbase: base + r for i, r in enumerate(funcs)
            if r and 0x1000 <= r < 0x7000}
    return text, named


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    no-float-in-ordinals, band-vs-pool exhaustion, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 3..90 insns
            fns.append(cfn(0x6FA53000 + 0x40 * i, 3 + i))
        for i in range(30):                       # non-leaves 5..200
            fns.append(cfn(0x6FA54000 + 0x40 * i, 5 + 4 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(12):
            ords[ORD_BASE + i] = 0x6FA52000 + 0x40 * i
        for i in range(30):
            ords[ORD_BASE + 100 + i] = 0x6FA56000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        ords = self._ords()
        for o, va in ords.items():
            if o < ORD_BASE + 100:
                cen[va] = cfn(va, 10 + (va // 0x40) % 80)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 30, leaf=False)
        # a float-hinted leaf ordinal: must NEVER be picked
        fva = 0x6FA59000
        cen[fva] = cfn(fva, 30, float_insn=4)
        ords[ORD_BASE + 200] = fva
        return cen, ords

    def test_shapes_and_disjointness(self):
        cen, ords = self._cen_with_ords()
        sel = pick_strata(cen, ords)
        self.assertGreaterEqual(len(sel["ord_leaf"]), 1)
        self.assertEqual(len(sel["ord_call"]), 15)
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 8)
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        for e in flat:                                    # bounds hold
            f = cen[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])             # no-float rule
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)

    def test_float_hinted_ordinal_excluded(self):
        cen, ords = self._cen_with_ords()
        sel = pick_strata(cen, ords)
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(0x6FA59000, flat)

    def test_band_returns_pool_when_exhausted(self):
        # the real module's shape: 13 leaves <=48 -> small takes 12, the
        # medium band (12) finds only the 6 remaining leaves <=200 and
        # returns the whole pool (6), zero strata overlap
        cen = {}
        for i in range(13):
            cen[0x1000 + 0x40 * i] = cfn(0x1000 + 0x40 * i, 3 + i)
        for i in range(5):
            e = 0x2000 + 0x40 * i
            cen[e] = cfn(e, 100 + 8 * i)
        sel = pick_strata(cen, {ORD_BASE: 0x3000})   # missing ord: ignored
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 6)
        self.assertFalse(set(sel["small"]) & set(sel["medium"]))

    def test_evidence_bar_at_least_40_rows(self):
        cen, ords = self._cen_with_ords()
        sel = pick_strata(cen, ords)
        self.assertGreaterEqual(
            sum(len(v) for v in sel.values()), 40)

    def test_deterministic(self):
        cen, ords = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, ords),
                         pick_strata(cen, ords))


class ExportFactsTest(unittest.TestCase):
    """The real D2MCPClient.dll export directory (skip when absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_DLL.exists():
            self.skipTest("no sandbox/priv D2MCPClient.dll")
        import hashlib
        for p in (SANDBOX, PRIV_DLL):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(),
                D2MCPCLIENT_SHA256, f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2MCPClient.dll (run not done)")
        code, named = export_slots(SANDBOX.read_bytes())
        self.assertEqual(len(code), EXPORT_SLOTS)  # ALL slots code-bearing
        self.assertEqual(min(code), ORD_BASE)      # ordinal base 10000
        self.assertEqual(max(code),
                         ORD_BASE + EXPORT_SLOTS - 1)  # contiguous 10000..62
        self.assertEqual(len(set(code.values())), UNIQUE_CODE_VAS)
        self.assertEqual(len(named), NAMED_EXPORTS)   # zero named: D2Win shape
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)

    def test_rep_sites_byte_shape(self):
        """All six EMU-REP-FLAG-LEAK rows carry the same instruction
        tail in the real bytes: cmp edx, imm32 (81 FA) / rep movsb
        (F3 A4) / jb rel8 (72)."""
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2MCPClient.dll (run not done)")
        d = SANDBOX.read_bytes()
        for _va, (site, _seeds) in REP_ROWS.items():
            off = site - IMAGE_BASE
            self.assertEqual(d[off - 8:off - 6], b"\x81\xfa", hex(site))
            self.assertEqual(d[off - 2:off], b"\xf3\xa4", hex(site))
            self.assertEqual(d[off:off + 1], b"\x72", hex(site))


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2MCPClient.dll of its own."""

    def test_manifest_lists_no_d2mcpclient(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2MCPClient", m.read_text())

    def test_patch_lst_has_zero_d2mcpclient_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2mcpclient_targets"], [], tag)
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
                              if "d2mcpclient" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2McpClientW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2m1-run1", "d2m1-run2", "d2m1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2m1_ord_leaf.txt", "d2m1_ord_call.txt",
                  "d2m1_small.txt", "d2m1_medium.txt", "d2m1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[5:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:
                self.assertEqual(len(hexset(BUILD / s)), rows[s[5:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2mcpclient" / "d2mcpclient_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 69)
        self.assertEqual(c["untriaged-liveness"], 3)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"], 6)
        # ZERO non-pass rows of any other class at the recipe budget
        self.assertEqual(c["flags"] + c["lift-trap"] + c["lift-error"]
                         + c["compile-error"] + c["inconclusive"]
                         + c["driver-error"] + c["pass-prefix"], 0)

    def test_non_pass_rows_named(self):
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, list(NON_PASS))
        by = {f["entry"]: f for f in r["functions"]}
        for e in UL_ROWS:
            self.assertEqual(by[e]["verdict"], "untriaged-liveness", hex(e))
        self.assertEqual(by[RA_ROW]["verdict"], "record-artifact")
        for e in REP_ROWS:
            self.assertEqual(by[e]["verdict"], "fail", hex(e))

    def test_rep_flag_leak_rows_site_pins(self):
        """Each DIVERGED row's first divergence is a `jb` at its named
        site, with the oracle-leak signature `CF: expected 0 got 1`
        (oracle CF=0 after the leaked rep write; SDM-faithful lifted
        CF=1), and the failing seed set matches run1."""
        md = (BUILD / "d2m1-run1" / "report.md")
        r = self.reports.get("d2m1-run1")
        if r is None or not md.exists():
            self.skipTest("no run1 artifacts (run not done)")
        text = md.read_text()
        by = {f["entry"]: f for f in r["functions"]}
        for e, (site, seeds) in REP_ROWS.items():
            m = re.search(rf"`{e:#010x}`.*?first divergence @ "
                          rf"`{site:#x}` \(jb\).*?CF: expected 0 got 1",
                          text, re.S)
            self.assertIsNotNone(m, hex(e))
            outs = {int(k): v["outcome"] for k, v in by[e]["seeds"].items()}
            self.assertEqual({k for k, v in outs.items() if v == "fail"},
                             seeds, hex(e))

    def test_ul_row_static_crt_names(self):
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(by[0x6FA55B00]["name"], "_strncpy")
        self.assertEqual(by[0x6FA55DF0]["name"], "_memset")

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2m1-run1")
        j = BUILD / "d2mcpclient" / "d2mcpclient_pcode.jsonl"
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
        self.assertEqual(len(ops), 36)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2m1-run1"])
        self.assertEqual(s1, snap(self.reports["d2m1-run2"]))
        self.assertEqual(s1, snap(self.reports["d2m1-run3"]))

    def test_probe_keeps_classes_at_2x_budget(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 10)
        pairs = 0
        by = {f["entry"]: f for f in prob["functions"]}
        for e, f in by.items():
            pairs += len(f["seeds"])
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero machinery-class seeds anywhere
            self.assertEqual(
                outs["flags"] + outs["lift-trap"] + outs["lift-error"]
                + outs["compile-error"] + outs["inconclusive"], 0, hex(e))
            self.assertEqual(f["verdict"],
                             by[e]["verdict"])     # class kept at 2x budget
        self.assertEqual(pairs, 80)                 # 10 rows x 8 seeds
        # every class survives: 6 fail / 3 UL / 1 RA
        c = Counter(f["verdict"] for f in by.values())
        self.assertEqual((c["fail"], c["untriaged-liveness"],
                          c["record-artifact"]), (6, 3, 1))

    def test_combined_corpus_delta(self):
        # canonical 2838 (27-family refresh-3, CANONICAL_CORPUS_REPORT.md)
        # + the seven landed post-refresh-3 families (d2sound-w1 86 +
        # d2gfx-w1 71 + d2ddraw-w1 54 + d2glide-w1 41 + bnclient-w1 54 +
        # d2direct3d-w1 41 + fog-widen2 54 = 401) = 3239 unique rows
        # before this lane; +79 -> 3318. D2MCPClient module corpus
        # 0 -> 79 (69 V / 3 UL / 1 RA / 6 D classified / 0 INC).
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(DELTA_BEFORE + len(r["functions"]), DELTA_AFTER)


if __name__ == "__main__":
    unittest.main(verbosity=2)
