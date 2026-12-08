#!/usr/bin/env python3
"""storm_difftest_test.py — machinery tests for the second-module difftest
lane (docs/fleet/STORM_MODULE_DIFFTEST.md): the module-agnostic difftest
harness pointed at Storm.dll (`storm-widen1`, 62 NEW rows disjoint from the
prior storm 60-smallest and stormcrypto 501-518 selections).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
STORM_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: leaf/non-leaf ordinal
    split, chained excludes, strata shapes, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: base 101, 346 code-bearing ordinals, zero named exports)
    when the sandbox copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no Storm.dll and NEITHER
    1.14d patch installer's patch.lst carries a Storm target (re-parsed
    live with tools/intake.py when the pack is present; pinned artifact
    otherwise);
  * the corpus artifacts under build/glm2-storm-module-difftest/ (SKIP
    when absent): selection disjointness, prepared jsonl == selection,
    verdict table 55/5/1/1/0 with `--prefix 20001`, op-type coverage
    100% over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
    outcomes), the zero-unexplained-DIVERGED invariant (the single
    DIVERGED row is the classified ord-492 site) and the 12-seed
    diagnosis pins (policy-proven UNSAT records at the same producer).

    python3 tests/glm_wave2/storm_difftest_test.py

Scratch: build/glm2-storm-module-difftest/test/run-*/ (removed unless
D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import shutil
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import scale  # noqa: E402

BUILD = ROOT / "build/glm2-storm-module-difftest"
SANDBOX = BUILD / "sandbox/Storm.dll"
PRIV_STORM = ROOT / "priv/game/1.14b/PC-100x/Storm.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
PRIORS = [ROOT / "build/glm2-difftest-scale/storm_entries.txt",
          ROOT / "build/glm2-difftest-recover/stormcrypto_entries.txt"]
CRYPTO_ORDS = set(range(501, 519))
STORM_SHA256 = (
                "602dcd199e9fc7e109933ca2e2fa8722"
                "e5a2a97e00eeed37b600a62b6e9f316c")
# the classified DIVERGED row (STORM_MODULE_DIFFTEST.md): ord 492, the
# stale lifted flag-record site (`shr` @ 0x6ffcd5c1); every other row must
# be pass/untriaged-liveness/record-artifact
CLASSIFIED_DIVERGED = {0x6FFCD5A0}
ORD_492_SHR = 0x6FFCD5C1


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
    (mirrors build/glm2-storm-module-difftest/select_storm.py)."""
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


def pick_strata(cen: dict, ords: dict[int, int], prior: set[int],
                ord_leaf_n: int = 15, ord_call_n: int = 15):
    """The storm-widen1 recipe: leaf ordinals wholesale, banded non-leaf
    ordinals, then small/medium/nonleaf census strata — chained excludes,
    deterministic (select_storm.py's logic on any census)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if o not in CRYPTO_ORDS and va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and cen[va]["insns"] <= 400 and va not in prior),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    ord_call = band([f for f in rows if not f["leaf"]], ord_call_n)
    used = set(ord_leaf) | set(ord_call)

    def cpool(bound, want_leaf):
        return [f for f in cen.values()
                if not f["thunk"] and f["leaf"] is want_leaf
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= bound and f["entry"] not in prior
                and f["entry"] not in used]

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
    determinism, exclude chaining."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(80):                       # leaves 3..90 insns
            fns.append(cfn(0x6FFB0000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FFD0000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords():
        # a synthetic export map over a DEDICATED block: 15 leaf entries
        # (all wholesale, like the real ord_leaf stratum) + 40 non-leaf
        ords = {}
        for i in range(15):
            ords[101 + i] = 0x6FFC0000 + 0x40 * i
        for i in range(40):
            ords[201 + i] = 0x6FFC8000 + 0x40 * i
        return ords

    def _cen_with_ords(self):
        cen = self._cen()
        for o, va in self._ords().items():
            if o < 200:
                cen[va] = cfn(va, 10 + (va // 0x40) % 100)
            else:
                cen[va] = cfn(va, 10 + (va // 0x40) % 40, leaf=False)
        return cen

    def test_shapes_and_disjointness(self):
        cen = self._cen_with_ords()
        sel = pick_strata(cen, self._ords(), set())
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
            if e in set(sel["small"]):
                self.assertLessEqual(f["insns"], 48)
                self.assertTrue(f["leaf"])
            if e in set(sel["nonleaf"]):
                self.assertFalse(f["leaf"])
                self.assertFalse(f["computed_jump"])

    def test_priors_never_return(self):
        cen = self._cen_with_ords()
        ords = self._ords()
        prior = set(list(ords.values())[:20])     # pretend some are priors
        sel = pick_strata(cen, ords, prior)
        flat = {e for v in sel.values() for e in v}
        self.assertFalse(flat & prior)

    def test_deterministic(self):
        cen = self._cen_with_ords()
        self.assertEqual(pick_strata(cen, self._ords(), set()),
                         pick_strata(cen, self._ords(), set()))


class ExportFactsTest(unittest.TestCase):
    """The real Storm.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        for p in (SANDBOX, PRIV_STORM):
            if not p.exists():
                self.skipTest(f"{p.name} not present")
        import hashlib
        for p in (SANDBOX, PRIV_STORM):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), STORM_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox Storm.dll (run not done)")
        ords = export_ords(SANDBOX.read_bytes())
        self.assertEqual(len(ords), 346)          # code-bearing ordinals
        self.assertEqual(min(ords), 101)          # ordinal base 101
        self.assertEqual(max(ords), 647)
        # the verified stormcrypto block 501-518 is fully code-bearing
        self.assertTrue(set(range(501, 519)) <= set(ords))
        # zero named exports: NumberOfNames field is 0
        d = SANDBOX.read_bytes()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        opt = pe + 24
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        sec0 = opt + struct.unpack_from("<H", d, pe + 20)[0]
        vs, va, rs, ra = struct.unpack_from("<IIII", d, sec0 + 8)
        o = ra + (struct.unpack_from("<I", d, opt + 96)[0] - va)
        nnames = struct.unpack_from("<I", d, o + 24)[0]
        self.assertEqual(nnames, 0)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no Storm.dll of its own."""

    def test_manifest_lists_no_storm(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("Storm.dll", m.read_text())

    def test_patch_lst_has_zero_storm_targets(self):
        if PROVENANCE.exists():
            scan = json.loads(PROVENANCE.read_text())[
                "one14d_provenance"]["patch_lst_scan"]
        else:
            self.skipTest("no provenance artifact")
            return
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["storm_targets"], [], tag)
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
                              if "storm" in str(l).lower()], [])
            self.assertEqual(bad, [])


class StormWiden1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("stormw1-run1", "stormw1-run2", "stormw1-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_disjoint_from_priors(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        prior: set[int] = set()
        for p in PRIORS:
            if p.exists():
                prior |= hexset(p)
        sel = hexset(f)
        self.assertEqual(len(sel), 62)
        self.assertFalse(sel & prior)
        self.assertEqual(len(sel | prior), 62 + len(prior))
        strata = ["stormw1_ord_leaf.txt", "stormw1_ord_call.txt",
                  "stormw1_small.txt", "stormw1_medium.txt",
                  "stormw1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            self.assertEqual(set().union(*parts), sel)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "storm-widen1" / "storm-widen1_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("stormw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), 62)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 55)
        self.assertEqual(c["untriaged-liveness"], 5)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"], 1)
        self.assertEqual(c["flags"] + c["lift-trap"], 0)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("stormw1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        fails = [f["entry"] for f in r["functions"] if f["verdict"] == "fail"]
        self.assertEqual(sorted(fails), sorted(CLASSIFIED_DIVERGED))
        row = next(f for f in r["functions"]
                   if f["entry"] in CLASSIFIED_DIVERGED)
        self.assertEqual(row["triage"]["pc"], ORD_492_SHR)
        self.assertEqual(row["triage"]["what"], ["PF", "SF"])

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("stormw1-run1")
        j = BUILD / "storm-widen1" / "storm-widen1_pcode.jsonl"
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

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")
        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["stormw1-run1"])
        self.assertEqual(s1, snap(self.reports["stormw1-run2"]))
        self.assertEqual(s1, snap(self.reports["stormw1-run3"]))

    def test_twelve_seed_diagnosis_pins(self):
        p = BUILD / "diag-ords-12seed" / "report.json"
        if not p.exists():
            self.skipTest("no 12-seed diagnosis (run not done)")
        d = json.loads(p.read_text())
        by = {f["entry"]: f for f in d["functions"]}
        r492 = by[0x6FFCD5A0]
        self.assertEqual(len(r492["seeds"]), 12)
        outs = {k: v["outcome"] for k, v in r492["seeds"].items()}
        # the policy-proven UNSAT record seeds and the clean completions
        self.assertEqual([k for k, v in outs.items()
                          if v == "record-artifact"], ["1", "4"])
        self.assertEqual(sum(1 for v in outs.values()
                             if v in ("pass", "pass-prefix")), 6)
        for k, v in r492["seeds"].items():
            if v["outcome"] == "fail":
                self.assertIn("after 0x6ffcd5c1", v["why"],
                              f"seed {k} fail moved off the site")
        r494 = by[0x6FFCD600]
        self.assertEqual(r494["verdict"], "record-artifact")

    def test_storm_corpus_delta(self):
        # storm module corpus: 20 (storm) + 18 (stormcrypto) + 62 (this
        # lane) = 100 rows; the Game.exe corpus stays at 530
        priors = []
        for p in (ROOT / "build/glm2-difftest-recover/storm-recover-run1/report.json",
                  ROOT / "build/glm2-difftest-recover/stormcrypto-run1/report.json"):
            if p.exists():
                priors.append(json.loads(p.read_text()))
        r = self.reports.get("stormw1-run1")
        if len(priors) < 2 or r is None:
            self.skipTest("prior storm reports missing")
        total = sum(len(d["functions"]) for d in priors) \
            + len(r["functions"])
        self.assertEqual(total, 100)
        from collections import Counter
        c = Counter()
        for d in priors:
            c.update(f["verdict"] for f in d["functions"])
        c.update(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 93)
        self.assertEqual(c["fail"], 1)          # the classified ord-492 row
        w5 = (ROOT / "build/glm2-difftest-round5"
              / "widen5-run2-fallback" / "report.json")
        if w5.exists():
            self.assertEqual(
                len(json.loads(w5.read_text())["functions"]), 96)


if __name__ == "__main__":
    unittest.main(verbosity=2)
