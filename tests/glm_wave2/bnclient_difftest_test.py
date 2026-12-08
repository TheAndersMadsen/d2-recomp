#!/usr/bin/env python3
"""bnclient_difftest_test.py — machinery tests for the fourteenth-module
difftest lane (docs/fleet/BNCLIENT_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at Bnclient.dll (`bnclient-w1`, 54 NEW rows —
the Battle.net client module, gateway/realm-list access).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
BNCLIENT_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, the NO-FLOAT extension of the ordinal strata, strata shapes,
    disjointness, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6ff20000, ORDINAL BASE 1 — the corpus's
    first — 23 slots with zero empty, 23 named CODE exports, 23 unique
    VAs) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no Bnclient.dll and NEITHER
    1.14d patch installer's patch.lst carries a Bnclient target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-bnclient-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict table
    52/2/0/0 with `--prefix 20001`, op-type coverage 100% over VERIFIED
    rows, rerun stability x2 (verdicts AND per-seed outcomes), the
    zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap/
    record-artifact/inconclusive at the recipe budget; the 2 non-pass
    rows are the named budget-edge class) and the doubled-budget probe
    pins (one named single-seed imul->OF image event, one row in-class).

    python3 tests/glm_wave2/bnclient_difftest_test.py

Scratch: build/glm2-bnclient-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-bnclient-difftest"
SANDBOX = BUILD / "sandbox/Bnclient.dll"
PRIV_BNCLIENT = ROOT / "priv/game/1.14b/PC-100x/Bnclient.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
BNCLIENT_SHA256 = (
    "e72b6065ae0a6e72a49245e4824276036fb0c4cb542702f1b24139bee69ffcb8")
IMAGE_BASE = 0x6FF20000
ORD_BASE = 1               # the corpus's first base-1 ordinal table
EXPORT_SLOTS = 23          # zero empty
NAMED_CODE_EXPORTS = 23    # ALL slots named code (BNGatewayAccess + COM)
UNIQUE_CODE_VAS = 23       # zero aliases
ENTRIES = 54               # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 7, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the 2 non-pass rows at the recipe budget (BNCLIENT_MODULE_DIFFTEST.md):
PCZ_ROW = 0x6FF247B0       # ord 15 PickClosestZone, ord_call — seed 0 UL
STRNCPY_ROW = 0x6FF2BEB0   # static-CRT _strncpy, medium — seed 2 UL
UL_ROWS = (PCZ_ROW, STRNCPY_ROW)
IMUL_SITE = 0x6FF247DA     # probe: OF image diverges after this imul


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


def export_slots(data: bytes) -> tuple[dict[int, int], dict[str, int]]:
    """(ordinal -> absolute VA for every .text export slot,
    name -> ordinal) — mirrors build/glm2-bnclient-difftest/
    select_bnclient.py."""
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
        aord = struct.unpack_from("<I", data, o + 36)[0]
        nameords = struct.unpack_from(f"<{nnames}H", data, r2o(aord))
        ap = struct.unpack_from("<I", data, o + 32)[0]
        for i, slot in enumerate(nameords):
            nr = struct.unpack_from("<I", data, r2o(ap) + 4 * i)[0]
            off = r2o(nr)
            named[data[off:data.index(b"\0", off)].decode("latin-1")] = \
                ordbase + slot
    text = {i + ordbase: base + r for i, r in enumerate(funcs)
            if r and 0x1000 <= r < 0x13000}
    return text, named


def pick_strata(cen: dict, ords: dict[int, int],
                ord_call_n: int = 15):
    """The bnclient-w1 recipe: ALL census-leaf ordinal rows, banded
    non-leaf ordinals, then small/medium/nonleaf census strata — chained
    excludes, deterministic (select_bnclient.py's logic; the no-float
    rule extends to the ordinal rows)."""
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
    no-float-in-ordinals, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FF20000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FF2A000 + 0x40 * i, 5 + 4 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(15):
            ords[ORD_BASE + i] = 0x6FF24000 + 0x40 * i
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6FF26000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        ords = self._ords()
        for o, va in ords.items():
            if o < ORD_BASE + 100:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        # a float-hinted leaf ordinal: must NEVER be picked
        fva = 0x6FF29000
        cen[fva] = cfn(fva, 30, float_insn=4)
        ords[ORD_BASE + 200] = fva
        return cen, ords

    def test_shapes_and_disjointness(self):
        cen, ords = self._cen_with_ords()
        sel = pick_strata(cen, ords)
        self.assertGreaterEqual(len(sel["ord_leaf"]), 1)
        self.assertEqual(len(sel["ord_call"]), 15)
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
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
        self.assertNotIn(0x6FF29000, flat)

    def test_deterministic(self):
        cen, ords = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, ords),
                         pick_strata(cen, ords))


class ExportFactsTest(unittest.TestCase):
    """The real Bnclient.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_BNCLIENT.exists():
            self.skipTest("no sandbox/priv Bnclient.dll")
        import hashlib
        for p in (SANDBOX, PRIV_BNCLIENT):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), BNCLIENT_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox Bnclient.dll (run not done)")
        code, named = export_slots(SANDBOX.read_bytes())
        self.assertEqual(len(code), EXPORT_SLOTS)  # ALL slots code-bearing
        self.assertEqual(min(code), ORD_BASE)      # ordinal base 1 (first!)
        self.assertEqual(max(code),
                         ORD_BASE + EXPORT_SLOTS - 1)  # contiguous 1..23
        self.assertEqual(len(set(code.values())), UNIQUE_CODE_VAS)
        self.assertEqual(len(named), NAMED_CODE_EXPORTS)
        # every named export is a CODE ordinal inside the slot range
        self.assertEqual(sorted(named.values()),
                         list(range(ORD_BASE, ORD_BASE + EXPORT_SLOTS)))
        self.assertIn("QueryInterface", named)     # the COM entry point
        self.assertTrue(any(n.startswith("??") for n in named),
                        "C++-mangled BNGatewayAccess methods expected")
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no Bnclient.dll of its own."""

    def test_manifest_lists_no_bnclient(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("Bnclient.dll", m.read_text())

    def test_patch_lst_has_zero_bnclient_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["bnclient_targets"], [], tag)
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
                              if "bnclient" in str(l).lower()], [])
            self.assertEqual(bad, [])


class BnclientW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("bnclient1-run1", "bnclient1-run2", "bnclient1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["bnclient1_ord_leaf.txt", "bnclient1_ord_call.txt",
                  "bnclient1_small.txt", "bnclient1_medium.txt",
                  "bnclient1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[10:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            for s in strata:
                self.assertEqual(len(hexset(BUILD / s)), rows[s[10:-4]])
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "bnclient" / "bnclient_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("bnclient1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 52)
        self.assertEqual(c["untriaged-liveness"], 2)
        # ZERO non-pass rows of any other class at the recipe budget
        self.assertEqual(c["record-artifact"] + c["fail"] + c["flags"]
                         + c["lift-trap"] + c["inconclusive"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("bnclient1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO semantic-divergence verdicts anywhere; every non-pass row
        # is a named budget-edge class member
        for f in r["functions"]:
            self.assertNotIn(f["verdict"], ("fail", "flags", "lift-trap"))
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness"))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("bnclient1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # PCZ_ROW: seed 0 budget-edge dead-flag prefix, seeds 1-3 pass
        outs = {k: v["outcome"] for k, v in by[PCZ_ROW]["seeds"].items()}
        self.assertEqual(outs, {"0": "untriaged-liveness", "1": "pass",
                                "2": "pass", "3": "pass"})
        self.assertIn("dead flag", by[PCZ_ROW]["seeds"]["0"]["why"])
        # STRNCPY_ROW: seed 2 budget-edge dead-flag prefix, others pass
        outs = {k: v["outcome"] for k, v in by[STRNCPY_ROW]["seeds"].items()}
        self.assertEqual(outs, {"0": "pass", "1": "pass",
                                "2": "untriaged-liveness", "3": "pass"})
        self.assertIn("dead flag", by[STRNCPY_ROW]["seeds"]["2"]["why"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("bnclient1-run1")
        j = BUILD / "bnclient" / "bnclient_pcode.jsonl"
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

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["bnclient1-run1"])
        self.assertEqual(s1, snap(self.reports["bnclient1-run2"]))
        # the verified-deadflag fold carries in-place into run3 (the
        # canonical citation): 2 UL rows re-cite 2 VD via the promoted
        # wrapper; run1/run2 stay the frozen pre-fold generation
        s3 = snap(self.reports["bnclient1-run3"])
        moved = {e for e in s3 if s1.get(e) != s3[e]}
        self.assertEqual(moved, {0x6ff247b0, 0x6ff2beb0})
        for e in moved:
            self.assertEqual(s1[e][0], "untriaged-liveness", hex(e))
            self.assertEqual(s3[e][0], "pass-deadflag", hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s3.items() if e not in moved},
                         "x2 identity off the fold")

    def test_probe_budget_pins(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 2)
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            for v in f["seeds"].values():
                # zero seed lands on flags/lift-trap (machinery classes)
                self.assertNotIn(v["outcome"], ("flags", "lift-trap"),
                                 hex(f["entry"]))
        self.assertEqual(pairs, 16)                # 2 rows x 8 seeds
        by = {f["entry"]: f for f in prob["functions"]}
        # the named flip: PCZ seed 0 exits the budget-edge class at 2x
        # budget — a defined imul->OF image divergence after IMUL_SITE
        # (pc/register/memory stream identical; the dead-flag witness
        # cannot re-converge inside 40001 insns); seeds 1-7 pass
        pcz = by[PCZ_ROW]
        outs = {k: v["outcome"] for k, v in pcz["seeds"].items()}
        self.assertEqual(outs["0"], "fail")
        self.assertTrue(all(o == "pass"
                            for k, o in outs.items() if k != "0"))
        why = pcz["seeds"]["0"]["why"]
        self.assertIn(f"{IMUL_SITE:#x}", why)
        self.assertIn("OF", why)
        # _strncpy stays in its class: only budget-edge/pass seeds
        sc = {k: v["outcome"] for k, v in by[STRNCPY_ROW]["seeds"].items()}
        self.assertEqual(set(sc.values()),
                         {"pass", "untriaged-liveness"})
        self.assertNotIn("fail", sc.values())

    def test_combined_corpus_delta(self):
        # canonical 25-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed post-canonical fog-w1 96 and
        # d2client-widen2 64 rows = 2838 unique rows before this lane;
        # +54 -> 2892. Bnclient module corpus 0 -> 54 (52 V / 2 UL /
        # 0 RA / 0 D / 0 INC).
        r = self.reports.get("bnclient1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2678 + 96 + 64 + len(r["functions"]), 2892)


if __name__ == "__main__":
    unittest.main(verbosity=2)
