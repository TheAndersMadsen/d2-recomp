#!/usr/bin/env python3
"""d2cmp_difftest_test.py — machinery tests for the ninth-module difftest
lane (docs/fleet/D2CMP_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at D2CMP.dll (`d2cmp-w1`, 67 NEW rows — the animation/
CEngine module, first D2CMP selection in the corpus).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2CMP_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf
    ordinal split with VA-dedupe (D2CMP has a 3-way aliased export —
    ords 10103/10104/10106 -> 0x6fe1ef50), strata shapes, disjointness,
    determinism (the d2win-w1 recipe minus the prior-exclusion step,
    plus the no-float rule extended to the ordinal strata);
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: ordinal base 10000, 107 slots ALL code-bearing, 105
    unique VAs, zero named exports, zero empty slots) when the sandbox
    copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2CMP.dll and NEITHER
    1.14d patch installer's patch.lst carries a D2CMP target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-d2cmp-difftest/ (SKIP when
    absent): selection shapes, prepared jsonl == selection, verdict
    table 57/6/4/0 with `--prefix 20001`, zero DIVERGED, all ten
    non-pass rows named with seed pins, record-artifact producer pins,
    op-type coverage 100% over VERIFIED rows, rerun stability x2
    (verdicts AND per-seed outcomes), the doubled-budget probe staying
    inside the classified classes with stable producer sites, and the
    canonical+1 delta arithmetic (2349 + 67 = 2416).

    python3 tests/glm_wave2/d2cmp_difftest_test.py

Scratch: build/glm2-d2cmp-difftest/test-run-*/ (removed unless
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

BUILD = ROOT / "build/glm2-d2cmp-difftest"
SANDBOX = BUILD / "sandbox/D2CMP.dll"
PRIV_D2CMP = ROOT / "priv/game/1.14b/PC-100x/D2CMP.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2CMP_SHA256 = (
    "08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765")
ORD_BASE = 10000
CODE_SLOTS = 107             # ALL code-bearing, zero named exports
CODE_UNIQUE = 105            # one 3-way alias: 10103/10104/10106
ENTRIES = 67
STRATA_ROWS = {"ord_leaf": 20, "ord_call": 15, "small": 12, "medium": 12,
               "nonleaf": 8}
STRATA_PASS = {"ord_leaf": 18, "ord_call": 12, "small": 12, "medium": 8,
               "nonleaf": 7}
DISTINCT_OPS = 39
# the ten non-pass rows (D2CMP_MODULE_DIFFTEST.md): per-seed outcomes,
# frozen from run1. All are the two classified budget-edge classes;
# zero DIVERGED anywhere.
NONPASS_SEEDS = {
    0x6FE16D50: {"0": "pass", "1": "record-artifact",
                 "2": "untriaged-liveness", "3": "untriaged-liveness"},
    0x6FE194C0: {"0": "untriaged-liveness", "1": "untriaged-liveness",
                 "2": "pass", "3": "untriaged-liveness"},
    0x6FE1B120: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6FE1B1A0: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "record-artifact"},
    0x6FE1EA00: {"0": "pass", "1": "record-artifact", "2": "pass",
                 "3": "pass"},
    0x6FE1F650: {"0": "pass", "1": "record-artifact", "2": "pass",
                 "3": "pass"},
    0x6FE1FA70: {"0": "untriaged-liveness", "1": "pass", "2": "pass",
                 "3": "pass"},
    0x6FE208F0: {"0": "pass", "1": "record-artifact", "2": "record-artifact",
                 "3": "pass"},
    0x6FE20ADB: {"0": "record-artifact", "1": "record-artifact",
                 "2": "pass", "3": "pass"},
    0x6FE27580: {"0": "pass", "1": "pass", "2": "untriaged-liveness",
                 "3": "pass"},
}
# record-artifact producer pins (run1 artifact-log): every RA seed's
# lifted flag record is UNSAT for its own operand images at the SAME
# producer site (FLAG_POLICY.md class) — site + mnemonic are stable.
RA_PRODUCERS = {
    0x6FE1EA00: (0x6FE1EA50, "xor"),
    0x6FE1F650: (0x6FE1F650, "sub"),
    0x6FE208F0: (0x6FE208F0, "sub"),
    0x6FE20ADB: (0x6FE20ADE, "sub"),
}
RA_MIXED = {                  # RA seeds inside UL-verdict rows (run1)
    0x6FE16D50: (0x6FE16D50, "sub"),
    0x6FE1B1A0: (0x6FE1B1A7, "xor"),
}
# canonical corpus (CANONICAL_CORPUS_REPORT.md, refreshed 21-family
# table, suite-asserted) = the combined denominator BEFORE this lane.
CANONICAL = {"rows": 2349, "VERIFIED-IDENTICAL": 2257,
             "VERIFIED-DEADFLAG": 22, "UNTRIAGED-LIVENESS": 51,
             "RECORD-ARTIFACT": 16, "DIVERGED": 2, "INCONCLUSIVE": 1,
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


def export_ords(data: bytes) -> tuple[dict[int, int], int, list[str]]:
    """ordinal -> absolute VA for every code-bearing export slot, plus
    the named-export facts (mirrors build/glm2-d2cmp-difftest/
    select_d2cmp.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    d = data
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
    """The d2cmp-w1 recipe: VA-deduped code ordinals (lowest ordinal
    wins), ALL census-leaf ordinals + 15 banded non-leaf ordinals
    (<= 400 insns, no computed jump, no float hint), then small/medium/
    nonleaf census strata — chained excludes, deterministic
    (select_d2cmp.py's logic on any census; no priors — D2CMP is the
    corpus's ninth module, first selection)."""
    by_va: dict[int, int] = {}
    for o, va in sorted(ords.items()):
        by_va.setdefault(va, o)
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for va, o in by_va.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]], 15)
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
    determinism, VA-dedupe."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FE10000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FE14000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        ords = {}
        for i in range(3):                        # leaf ordinals
            ords[ORD_BASE + i] = 0x6FE12000 + 0x40 * i
        ords[ORD_BASE + 3] = 0x6FE12000           # 3-way aliased leaf
        ords[ORD_BASE + 5] = 0x6FE12000
        for i in range(20):                       # non-leaf ordinals
            ords[ORD_BASE + 10 + i] = 0x6FE15000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < ORD_BASE + 10:
                cen[va] = cfn(va, 10 + (va % 0x40) // 4)
            else:
                cen[va] = cfn(va, 10 + (va % 0x40) // 4, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        self.assertEqual(len(sel["ord_leaf"]), 3)  # 5 rows, 2 aliased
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
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], 400)
            if e in set(sel["small"]):
                self.assertLessEqual(f["insns"], 48)
                self.assertTrue(f["leaf"])
            if e in set(sel["nonleaf"]):
                self.assertFalse(f["leaf"])
                self.assertLessEqual(f["insns"], 200)

    def test_all_ordinals_are_export_entries(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        for e in set(sel["ord_leaf"]) | set(sel["ord_call"]):
            self.assertIn(e, set(self._ords().values()))

    def test_dedup_keeps_lowest_ordinal(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords())
        # the aliased VA 0x6fe12000 is picked exactly once
        self.assertEqual(sum(1 for e in sel["ord_leaf"]
                             if e == 0x6FE12000), 1)

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords()),
                         pick_strata(cen, self._ords()))


class ExportFactsTest(unittest.TestCase):
    """The real D2CMP.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2CMP.exists():
            self.skipTest("no sandbox/priv D2CMP.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2CMP):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2CMP_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2CMP.dll (run not done)")
        ords, nnames, named = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), CODE_SLOTS)   # ALL slots code-bearing
        self.assertEqual(len(set(ords.values())), CODE_UNIQUE)
        self.assertEqual(min(ords), ORD_BASE)     # ordinal base 10000
        self.assertEqual(max(ords), ORD_BASE + CODE_SLOTS - 1)
        self.assertEqual(nnames, 0)               # zero named exports
        self.assertEqual(named, [])
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
        self.assertEqual(hex(base), "0x6fe10000")
        # the 3-way alias: ords 10103/10104/10106 -> one VA
        vals = [ords[10103], ords[10104], ords[10106]]
        self.assertEqual(len(set(vals)), 1)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2CMP.dll of its own."""

    def test_manifest_lists_no_d2cmp(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2CMP.dll", m.read_text())

    def test_patch_lst_has_zero_d2cmp_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2cmp_targets"], [], tag)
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
                              if "d2cmp" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2CmpW1ArtifactsTest(unittest.TestCase):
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
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2cmp" / "d2cmp_pcode.jsonl"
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
        self.assertEqual(c["pass"], 57)
        self.assertEqual(c["untriaged-liveness"], 6)
        self.assertEqual(c["record-artifact"], 4)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)

    def test_per_stratum_pass_counts(self):
        r = self.reports.get("d2m1-run1")
        sel = BUILD / "selection.json"
        if r is None or not sel.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        strata = json.loads(sel.read_text())["strata"]
        got = {s: sum(1 for e in es if by[e]["verdict"] == "pass")
               for s, es in strata.items()}
        self.assertEqual(got, STRATA_PASS)

    def test_zero_diverged_and_named_nonpass_rows(self):
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED rows anywhere in the corpus
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        # every non-pass row is a named classified row, and its
        # per-seed outcomes match the frozen pins
        by = {f["entry"]: f for f in r["functions"]}
        for entry, pins in NONPASS_SEEDS.items():
            self.assertIn(entry, by)
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins, hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS_SEEDS))

    def test_record_artifact_producer_pins(self):
        log = BUILD / "d2m1-run1" / "artifact-log.jsonl"
        r = self.reports.get("d2m1-run1")
        if not log.exists() or r is None:
            self.skipTest("no artifact log (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        seen: dict[int, dict[str, set]] = {}
        for l in log.read_text().splitlines():
            d = json.loads(l)
            e = d["entry"]
            seen.setdefault(e, {}).setdefault(
                (d["producer"], d["mnemonic"]), set()).add(str(d["seed"]))
        for e, (prod, mn) in RA_PRODUCERS.items():
            self.assertIn((prod, mn), seen.get(e, {}), hex(e))
            # the RA seed set matches the row's per-seed pins
            self.assertEqual(seen[e][(prod, mn)],
                             {k for k, v in by[e]["seeds"].items()
                              if v["outcome"] == "record-artifact"},
                             hex(e))
        for e, (prod, mn) in RA_MIXED.items():
            self.assertIn((prod, mn), seen.get(e, {}), hex(e))

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2m1-run1")
        j = BUILD / "d2cmp" / "d2cmp_pcode.jsonl"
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
        self.assertEqual(len(ops), DISTINCT_OPS)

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

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        log = BUILD / "probe-seeds8" / "artifact-log.jsonl"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS_SEEDS))
        bad = []
        producers: dict[int, set] = {}
        for f in prob["functions"]:
            outs = {k: v["outcome"] for k, v in f["seeds"].items()}
            self.assertEqual(len(outs), 8)
            # NO seed (0-7) lands on a semantic-divergence class at 2x
            # budget: everything stays pass / untriaged-liveness /
            # record-artifact
            if set(outs.values()) - {"pass", "untriaged-liveness",
                                     "record-artifact"}:
                bad.append(f["entry"])
        if log.exists():
            for l in log.read_text().splitlines():
                d = json.loads(l)
                producers.setdefault(d["entry"], set()).add(
                    (d["producer"], d["mnemonic"]))
        for e, (prod, mn) in RA_PRODUCERS.items():
            # rows RA-verdict in run1 keep the SAME producer site for
            # every probe RA seed (site identity is budget-stable)
            if producers.get(e) and (prod, mn) not in producers[e]:
                bad.append(e)
        self.assertEqual(bad, [])

    def test_all_track_delta(self):
        # delta vs the combined corpus: the refreshed canonical table
        # (21 families, CANONICAL_CORPUS_REPORT.md) + this lane's 67 =
        # 2416 unique rows — zero overlap possible (every family is a
        # distinct module/selection; D2CMP is the corpus's 8th PE)
        r = self.reports.get("d2m1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        combined = {k: CANONICAL[k] for k in CANONICAL}
        self.assertEqual(combined["rows"], 2349)
        c = Counter(f["verdict"] for f in r["functions"])
        combined["rows"] += ENTRIES
        combined["VERIFIED-IDENTICAL"] += c["pass"]
        combined["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        combined["RECORD-ARTIFACT"] += c["record-artifact"]
        combined["DIVERGED"] += c["fail"]
        combined["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(combined["rows"], 2416)
        self.assertEqual(sum(v for k, v in combined.items() if k != "rows"),
                         combined["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
