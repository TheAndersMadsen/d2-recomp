#!/usr/bin/env python3
"""fog_difftest_test.py — machinery tests for the thirteenth-module difftest
lane (docs/fleet/FOG_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at Fog.dll (`fog-w1`, 96 NEW rows — Blizzard's utility
layer, file/registry/mpq-adjacent helpers).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
FOG_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, the d2cmp/d2net NO-FLOAT extension of the ordinal strata, the
    ord_leaf alias dedupe (rows -> unique VAs), strata shapes,
    determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6ff60000, ordinal base 10000, 237 slots with
    zero empty, 228 code-bearing + 9 named DATA exports ords
    10228-10236, 211 unique code VAs) when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no Fog.dll and NEITHER
    1.14d patch installer's patch.lst carries a Fog target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-fog-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 83/11/1/1 with `--prefix 20001`, op-type coverage 100% over
    VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
    the zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap;
    the 13 non-pass rows are the named budget-edge / FLAG_POLICY /
    HL-003 classes) and the doubled-budget probe pins.

    python3 tests/glm_wave2/fog_difftest_test.py

Scratch: build/glm2-fog-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-fog-difftest"
SANDBOX = BUILD / "sandbox/Fog.dll"
PRIV_FOG = ROOT / "priv/game/1.14b/PC-100x/Fog.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
FOG_SHA256 = (
    "896f09a25a4fdcc36b99cf56991feb2c897cbd8d0351a49b8bac2fbd5f3a1b1a")
IMAGE_BASE = 0x6FF60000
ORD_BASE = 10000
EXPORT_SLOTS = 237         # zero empty
CODE_ORDS = 228            # ords 10000..10227, contiguous
NAMED_DATA_ORDS = 9        # ords 10228..10236, .rdata globals
UNIQUE_CODE_VAS = 211      # 17 surplus ordinal rows are aliases
ENTRIES = 96               # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 49, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
# the 13 non-pass rows (FOG_MODULE_DIFFTEST.md):
RECORD_ROW = 0x6FF62B60    # ord 10149, ord_call — FLAG_POLICY record class
RECORD_PRODUCER = 0x6FF62B60   # the sub AT its own entry (record index 1)
INC_ROW = 0x6FF6D130       # ord 10052, ord_call — HL-003 fault-esp, all seeds
PROBE_FLIP_ROW = 0x6FF71880    # ord 10189: UL in run1, RA class at 8 seeds
UL_ROWS = (0x6FF61E90,     # ord 10123, ord_leaf
           0x6FF61F40,     # ord 10124, ord_leaf
           0x6FF61FD0,     # ord 10125, ord_leaf
           0x6FF6B6A0,     # ord 10222, ord_leaf
           0x6FF6B750,     # ord 10223, ord_leaf
           0x6FF6C3A0,     # ord 10062, ord_leaf
           0x6FF6FC40,     # ord 10205, ord_leaf
           0x6FF70990,     # nonleaf
           0x6FF71880,     # ord 10189, ord_leaf (RA class at 8 seeds)
           0x6FF72EC0,     # _strncpy, medium — static-CRT budget-edge
           0x6FF79BF0)     # _memset, small — static-CRT budget-edge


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
    name -> ordinal) — mirrors build/glm2-fog-difftest/select_fog.py."""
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
            if r and 0x1000 <= r < 0x1E000}
    return text, named


def pick_strata(cen: dict, ords: dict[int, int],
                ord_call_n: int = 15):
    """The fog-w1 recipe: ALL census-leaf ordinal ROWS deduped to unique
    VAs, banded non-leaf ordinals, then small/medium/nonleaf census
    strata — chained excludes, deterministic (select_fog.py's logic;
    the d2cmp/d2net no-float rule extends to the ordinal rows)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted({f["entry"] for f in rows if f["leaf"]})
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
    no-float-in-ordinals, alias dedupe, determinism."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FF60000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FF6A000 + 0x40 * i, 5 + 4 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(15):
            ords[ORD_BASE + i] = 0x6FF64000 + 0x40 * i
        for i in range(40):
            ords[ORD_BASE + 100 + i] = 0x6FF66000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < ORD_BASE + 100:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        # a float-hinted leaf ordinal: must NEVER be picked
        fva = 0x6FF69000
        cen[fva] = cfn(fva, 30, float_insn=4)
        ords = self._ords()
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
        self.assertNotIn(0x6FF69000, flat)

    def test_alias_rows_dedupe_to_unique_entries(self):
        cen, ords = self._cen_with_ords()
        # export one leaf VA under two ordinals: the stratum picks it once
        va = 0x6FF64000
        ords[ORD_BASE + 300] = va
        sel = pick_strata(cen, ords)
        self.assertEqual(len(sel["ord_leaf"]),
                         len(set(sel["ord_leaf"])))

    def test_deterministic(self):
        cen, ords = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, ords),
                         pick_strata(cen, ords))


class ExportFactsTest(unittest.TestCase):
    """The real Fog.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_FOG.exists():
            self.skipTest("no sandbox/priv Fog.dll")
        import hashlib
        for p in (SANDBOX, PRIV_FOG):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), FOG_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox Fog.dll (run not done)")
        code, named = export_slots(SANDBOX.read_bytes())
        self.assertEqual(len(code), CODE_ORDS)    # ALL slots code-bearing
        self.assertEqual(min(code), ORD_BASE)     # ordinal base 10000
        self.assertEqual(max(code), ORD_BASE + CODE_ORDS - 1)  # contiguous
        self.assertEqual(len(set(code.values())), UNIQUE_CODE_VAS)
        self.assertEqual(len(named), NAMED_DATA_ORDS)
        # the named exports are DATA symbols ordinally ABOVE the code block
        self.assertEqual(sorted(named.values()),
                         list(range(ORD_BASE + CODE_ORDS,
                                    ORD_BASE + EXPORT_SLOTS)))
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        self.assertEqual(
            struct.unpack_from("<I", d, opt + 28)[0], IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no Fog.dll of its own."""

    def test_manifest_lists_no_fog(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("Fog.dll", m.read_text())

    def test_patch_lst_has_zero_fog_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["fog_targets"], [], tag)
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
                              if "fog" in str(l).lower()], [])
            self.assertEqual(bad, [])


class FogW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("fog1-run1", "fog1-run2", "fog1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["fog1_ord_leaf.txt", "fog1_ord_call.txt",
                  "fog1_small.txt", "fog1_medium.txt", "fog1_nonleaf.txt"]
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
        j = BUILD / "fog" / "fog_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("fog1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 83)
        self.assertEqual(c["untriaged-liveness"], 11)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["inconclusive"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("fog1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO semantic-divergence verdicts anywhere; every non-pass row
        # is a named policy/budget class
        for f in r["functions"]:
            self.assertNotIn(f["verdict"], ("fail", "flags", "lift-trap"))
            self.assertIn(f["verdict"],
                          ("pass", "untriaged-liveness",
                           "record-artifact", "inconclusive"))
        # and the non-pass rows are exactly the 13 named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass,
                         sorted((RECORD_ROW, INC_ROW) + UL_ROWS))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("fog1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # RECORD_ROW: seed 3 policy-proven UNSAT sub record at own entry,
        # seeds 0-2 pass
        row = by[RECORD_ROW]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs, {"0": "pass", "1": "pass",
                                "2": "pass", "3": "record-artifact"})
        self.assertIn(f"{RECORD_PRODUCER:#x}", row["seeds"]["3"]["why"])
        self.assertIn("UNSAT", row["seeds"]["3"]["why"])
        self.assertIn("sub", row["seeds"]["3"]["why"])
        # INC_ROW: the deterministic HL-003 oracle fault on every seed
        inc = by[INC_ROW]
        self.assertEqual(
            {v["outcome"] for v in inc["seeds"].values()},
            {"inconclusive"})
        self.assertTrue(all("fault-esp" in v["why"]
                            for v in inc["seeds"].values()))
        # each UL row: at least one prefix dead-flag seed, no fail seed
        for e in UL_ROWS:
            outs = {k: v["outcome"]
                    for k, v in by[e]["seeds"].items()}
            self.assertIn("untriaged-liveness", outs.values(), hex(e))
            self.assertNotIn("fail", outs.values())

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("fog1-run1")
        j = BUILD / "fog" / "fog_pcode.jsonl"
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
        self.assertEqual(len(ops), 40)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["fog1-run1"])
        self.assertEqual(s1, snap(self.reports["fog1-run2"]))
        self.assertEqual(s1, snap(self.reports["fog1-run3"]))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 13)
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            for v in f["seeds"].values():
                # zero seed lands on a semantic-divergence class at 2x budget
                self.assertNotIn(v["outcome"],
                                 ("fail", "flags", "lift-trap"),
                                 hex(f["entry"]))
        self.assertEqual(pairs, 104)              # 13 rows x 8 seeds
        # the probe flip: PROBE_FLIP_ROW's record seeds name ITS OWN entry
        by = {f["entry"]: f for f in prob["functions"]}
        row = by[PROBE_FLIP_ROW]
        ra = [v for v in row["seeds"].values()
              if v["outcome"] == "record-artifact"]
        self.assertGreaterEqual(len(ra), 7)
        for v in ra:
            self.assertIn(f"{PROBE_FLIP_ROW:#x}", v["why"])
            self.assertIn("UNSAT", v["why"])

    def test_combined_corpus_delta(self):
        # canonical 21-family denominator (CANONICAL_CORPUS_REPORT.md,
        # landed) + the landed d2cmp/d2net/d2gdi w1 families = 2521
        # unique rows before this lane; +96 -> 2617. Fog module corpus
        # 0 -> 96 (83 V / 11 UL / 1 RA / 1 INC / 0 D).
        r = self.reports.get("fog1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2349 + 67 + 63 + 42 + len(r["functions"]), 2617)


if __name__ == "__main__":
    unittest.main(verbosity=2)
