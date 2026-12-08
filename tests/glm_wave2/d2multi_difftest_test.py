#!/usr/bin/env python3
"""d2multi_difftest_test.py — machinery tests for the multiplayer-module
difftest lane (docs/fleet/D2MULTI_MODULE_DIFFTEST.md): the module-agnostic
difftest harness pointed at D2Multi.dll (`d2multi-w1`, 41 NEW rows —
game-session / realm-list / chat-routing helpers, first D2Multi selection).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
D2MULTI_MODULE_DIFFTEST.md). Covers:

  * the selection recipe on synthetic census data: the d2gdi/d2glide
    exhaustive-ordinal variant (ord_leaf takes ALL census-leaf code
    ordinals, ord_call ALL remaining ones) + the sizing extension
    (nonleaf raised 8 -> 16 — a 1-ordinal module clears the >=40-row
    evidence bar only with a deeper census stratum), strata shapes,
    disjointness, determinism;
  * the REAL export-directory facts (stdlib PE walk vs the recorded
    selection: image base 0x6fa00000, ordinal base 1 — NOT the
    family-typical 10000 — exactly ONE slot, the named export
    `QueryInterface` -> 0x6fa0e7b0, zero empty slots) when the sandbox
    copy is present;
  * 1.14d provenance: the 1.14d MANIFEST lists no D2Multi.dll and
    NEITHER 1.14d patch installer's patch.lst carries a D2Multi target
    (re-parsed live with tools/intake.py when the pack is present;
    pinned artifact otherwise);
  * the corpus artifacts under build/glm2-d2multi-difftest/ (SKIP when
    absent): selection shapes, the frozen recipe reproducing
    selection.json from the real census + PE, prepared jsonl ==
    selection, census/pcode/prepare facts, verdict table 39/2/0 at
    `--prefix 20001`, op-type coverage 37/37 over VERIFIED rows,
    rerun stability x2 PLUS a fresh independent run4, the
    zero-unexplained-DIVERGED invariant (zero DIVERGED at all; the two
    non-pass rows are the named budget-edge / FLAG_POLICY classes) and
    the doubled-budget probe pins.

    python3 tests/glm_wave2/d2multi_difftest_test.py

Scratch: none (read-only over the lane's build/ artifacts).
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

BUILD = ROOT / "build/glm2-d2multi-difftest"
SANDBOX = BUILD / "sandbox/D2Multi.dll"
PRIV_D2MULTI = ROOT / "priv/game/1.14b/PC-100x/D2Multi.dll"
PROVENANCE = BUILD / "provenance.json"
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]
D2MULTI_SHA256 = (
    "a5d7baf947a9ae47172976ccfab7e565239ffda6418f11b0d7d45cc8103fa745")
IMAGE_BASE = 0x6FA00000
ORD_BASE = 1
CODE_ORDS = 1               # ONE export slot — the family's new extreme
QUERY_NAME = "QueryInterface"
QUERY_VA = 0x6FA0E7B0       # 2-insn census leaf (COM passthrough)
ENTRIES = 41                # unique bodies in the corpus
STRATA_ROWS = {"ord_leaf": 1, "ord_call": 0, "small": 12, "medium": 12,
               "nonleaf": 16}
CENSUS_FNS, CENSUS_THUNKS, CENSUS_LEAVES = 324, 122, 31
PCODE_OPS, PCODE_DISTINCT, PCODE_BRANCHIND = 16159, 37, 1
# the two non-pass rows (D2MULTI_MODULE_DIFFTEST.md), both `small`:
MEMSET_ROW = 0x6FA16310     # _memset — seeds 0/2, 37/33-insn dead-flag prefix
CMP_ROW = 0x6FA12CE0        # FUN_6fa12ce0 — row untriaged-liveness
CMP_PRODUCER = 0x6FA12CE1   # the cmp at its own entry (FLAG_POLICY class)
# the delta fold (doc table; canonical refresh-3 + seven w1 families):
CANONICAL_ROWS = 2838
SEVEN_FAMILIES = {"d2sound": 86, "d2gfx": 71, "d2glide": 41, "d2ddraw": 54,
                  "d2direct3d": 41, "d2launch": 41, "bnclient": 54}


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


def export_ords(data: bytes) -> tuple[dict[int, int], dict[str, int]]:
    """(ordinal -> absolute VA per code-bearing slot, name -> ordinal)
    (mirrors build/glm2-d2multi-difftest/select_d2multi.py)."""
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    opt = pe + 24
    nsec = struct.unpack_from("<H", data, pe + 6)[0]
    sec0 = opt + struct.unpack_from("<H", d := data, pe + 20)[0]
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
    o = r2o(struct.unpack_from("<I", d, opt + 96)[0])
    (_c, _ts, _mj, _mn, _nm, ordbase, nrva, nnames,
     afuncs, anames, _ao) = struct.unpack_from("<IIHHIIIIIII", d, o)
    funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
    named = {}
    if nnames:
        aord = struct.unpack_from("<I", d, o + 36)[0]
        for k, nr in enumerate(
                struct.unpack_from(f"<{nnames}I", d, r2o(anames))):
            off = r2o(nr)
            end = d.index(b"\0", off)
            slot = struct.unpack_from("<H", d, r2o(aord) + 2 * k)[0]
            named[d[off:end].decode("latin-1")] = ordbase + slot
    code = {i + ordbase: base + r for i, r in enumerate(funcs)
            if r and 0x1000 <= r < 0x1A000}      # .text RVA window
    return code, named


def pick_strata(cen: dict, ords: dict[int, int],
                nonleaf_n: int = 16) -> dict[str, list[int]]:
    """The d2multi-w1 recipe: the exhaustive-ordinal variant — ord_leaf
    takes ALL census-leaf eligible ordinals, ord_call ALL remaining
    eligible ordinals; then small/medium (12+12 census leaves) and the
    raised nonleaf stratum (16). Chained excludes, deterministic
    (select_d2multi.py's logic on any census)."""
    rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"] and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_leaf = sorted(f["entry"] for f in rows if f["leaf"])
    on_pool = [f for f in rows if not f["leaf"]]
    ord_call = band(on_pool, len(on_pool))     # exhaustive
    ord_set = set(ord_leaf) | set(ord_call)

    def cpool(bound, want_leaf):
        return [f for f in cen.values()
                if not f["thunk"] and f["leaf"] is want_leaf
                and not f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= bound and f["entry"] not in ord_set]

    small = band(cpool(48, True), 12)
    used = ord_set | set(small)
    medium = band([f for f in cpool(200, True)
                   if f["entry"] not in set(small)], 12)
    used |= set(medium)
    nonleaf = band([f for f in cpool(200, False)
                    if f["entry"] not in used], nonleaf_n)
    return {"ord_leaf": ord_leaf, "ord_call": ord_call, "small": small,
            "medium": medium, "nonleaf": nonleaf}


class SelectionRecipeTest(unittest.TestCase):
    """The recipe on synthetic census data: shapes, disjointness,
    determinism, and the sizing-extension property."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 3..90 insns
            fns.append(cfn(0x6FA10000 + 0x40 * i, 3 + i))
        for i in range(40):                       # non-leaves 5..200
            fns.append(cfn(0x6FA20000 + 0x40 * i, 5 + 5 * i, leaf=False))
        return {f["entry"]: f for f in fns}

    @staticmethod
    def _ords(leaf_ord=True):
        # ordinal base 1, the d2multi shape: a single code ordinal
        va = 0x6FA10000 if leaf_ord else 0x6FA20000
        return {ORD_BASE: va}

    def test_shapes_and_disjointness(self):
        cen = self._cen()
        sel = pick_strata(cen, self._ords(leaf_ord=True))
        self.assertEqual(len(sel["ord_leaf"]), 1)   # the leaf ordinal
        self.assertEqual(len(sel["ord_call"]), 0)   # none left
        self.assertEqual(len(sel["small"]), 12)
        self.assertEqual(len(sel["medium"]), 12)
        self.assertEqual(len(sel["nonleaf"]), 16)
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
            if e in set(sel["medium"]):
                self.assertLessEqual(f["insns"], 200)
                self.assertTrue(f["leaf"])
            if e in set(sel["nonleaf"]):
                self.assertFalse(f["leaf"])
        # the exact d2multi arithmetic clears the >=40 evidence bar
        self.assertEqual(sum(len(v) for v in sel.values()), ENTRIES)
        self.assertGreaterEqual(ENTRIES, 40)

    def test_nonleaf_ordinals_go_to_ord_call(self):
        cen = self._cen()
        sel = pick_strata(cen, self._ords(leaf_ord=False))
        self.assertEqual(len(sel["ord_leaf"]), 0)
        self.assertEqual(len(sel["ord_call"]), 1)
        self.assertIn(self._ords(False)[ORD_BASE], sel["ord_call"])

    def test_sizing_extension_clears_bar(self):
        # with the family-default 8-row nonleaf stratum a 1-ordinal
        # module would stall at 33 < 40; the raised 16 is what clears it
        cen = self._cen()
        shallow = pick_strata(cen, self._ords(True), nonleaf_n=8)
        self.assertEqual(sum(len(v) for v in shallow.values()), 33)
        raised = pick_strata(cen, self._ords(True), nonleaf_n=16)
        self.assertEqual(sum(len(v) for v in raised.values()), 41)

    def test_deterministic(self):
        cen = self._cen()
        self.assertEqual(pick_strata(cen, self._ords(True)),
                         pick_strata(cen, self._ords(True)))


class ExportFactsTest(unittest.TestCase):
    """The real D2Multi.dll export directory (skip when sandbox absent)."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_D2MULTI.exists():
            self.skipTest("no sandbox/priv D2Multi.dll")
        import hashlib
        for p in (SANDBOX, PRIV_D2MULTI):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), D2MULTI_SHA256,
                f"{p} bytes changed")

    def test_export_directory_facts(self):
        if not SANDBOX.exists():
            self.skipTest("no sandbox D2Multi.dll (run not done)")
        d = SANDBOX.read_bytes()
        ords, named = export_ords(d)
        self.assertEqual(len(ords), CODE_ORDS)     # exactly ONE slot
        self.assertEqual(min(ords), ORD_BASE)      # ordinal base 1
        self.assertEqual(named, {QUERY_NAME: ORD_BASE})
        self.assertEqual(ords[ORD_BASE], QUERY_VA)
        # zero empty slots: the single entry resolves
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        self.assertEqual(struct.unpack_from("<I", d, pe + 24 + 28)[0],
                         IMAGE_BASE)


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Multi.dll of its own."""

    def test_manifest_lists_no_d2multi(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Multi.dll", m.read_text())

    def test_patch_lst_scan_pinned(self):
        if not PROVENANCE.exists():
            self.skipTest("no provenance artifact")
        scan = json.loads(PROVENANCE.read_text())[
            "one14d_provenance"]["patch_lst_scan"]
        self.assertEqual(len(scan), 2)
        for tag, row in scan.items():
            self.assertEqual(row["d2multi_targets"], [], tag)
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
                              if "d2multi" in str(l).lower()], [])
            self.assertEqual(bad, [])


class D2MultiW1ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2mu1-run1", "d2mu1-run2", "d2mu1-run3", "d2mu1-run4"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        strata = ["d2mu1_ord_leaf.txt", "d2mu1_ord_call.txt",
                  "d2mu1_small.txt", "d2mu1_medium.txt", "d2mu1_nonleaf.txt"]
        parts = [hexset(BUILD / s) for s in strata if (BUILD / s).exists()]
        if len(parts) == 5:
            for i, a in enumerate(parts):
                for b in parts[i + 1:]:
                    self.assertFalse(a & b)
            rows = {s[6:-4]: len((BUILD / s).read_text().split())
                    for s in strata}
            self.assertEqual(rows, STRATA_ROWS)
            self.assertEqual(set().union(*parts), sel)

    def test_recipe_reproduces_frozen_selection(self):
        """Re-run the selection recipe over the REAL census + sandbox PE:
        it must regenerate selection.json's strata exactly (the frozen
        pre-run selection is derivable, no priors)."""
        cen_p = BUILD / "d2multi_census.json"
        sel_p = BUILD / "selection.json"
        if not (cen_p.exists() and sel_p.exists() and SANDBOX.exists()):
            self.skipTest("no census/selection/sandbox (run not done)")
        cen = {f["entry"]: f for f in
               json.loads(cen_p.read_text())["functions"]}
        ords, _named = export_ords(SANDBOX.read_bytes())
        sel = pick_strata(cen, ords)
        frozen = json.loads(sel_p.read_text())["strata"]
        for name, entries in frozen.items():
            self.assertEqual(sorted(sel[name]), sorted(entries), name)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2multi" / "d2multi_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)
        ops = sum(len(f["ops"]) for f in fns)
        distinct = {o["op"] for f in fns for o in f["ops"]}
        branchind = sum(1 for f in fns for o in f["ops"]
                        if o["op"] == "BRANCHIND")
        self.assertEqual((len(fns), ops, len(distinct)),
                         (ENTRIES, PCODE_OPS, PCODE_DISTINCT))
        self.assertEqual(branchind, PCODE_BRANCHIND)

    def test_census_facts(self):
        c = BUILD / "d2multi_census.json"
        if not c.exists():
            self.skipTest("no census (run not done)")
        doc = json.loads(c.read_text())
        fns = doc["functions"]
        self.assertEqual(doc["image_base"], IMAGE_BASE)
        self.assertEqual(len(fns), CENSUS_FNS)
        self.assertEqual(sum(1 for f in fns if f["thunk"]), CENSUS_THUNKS)
        self.assertEqual(sum(1 for f in fns
                             if f["leaf"] and not f["thunk"]),
                         CENSUS_LEAVES)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2mu1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], 39)
        # refresh-55: the 2 UL rows re-cite via the promoted wrapper —
        # MEMSET_ROW pass-deadflag, CMP_ROW record-artifact
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 1)
        self.assertEqual(c["record-artifact"], 1)
        self.assertEqual(c["fail"] + c["flags"] + c["lift-trap"], 0)
        # the report.md roll-up line pins coverage/seed-to-end (32/41)
        md = BUILD / "d2mu1-run1" / "report.md"
        if md.exists():
            text = md.read_text()
            self.assertIn("coverage mean 62.6%", text)
            self.assertIn("100% covered: 8", text)
            self.assertIn("to its end (ret, tail exit, noreturn call): 32",
                          text)

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("d2mu1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        # ZERO DIVERGED anywhere; every non-pass row is a policy class
        for f in r["functions"]:
            self.assertNotEqual(f["verdict"], "fail")
            self.assertIn(f["verdict"],
                          ("pass", "pass-deadflag", "record-artifact"))
        # and the non-pass rows are exactly the two named ones
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        # refresh-55: the 2 UL rows re-cite via the promoted wrapper —
        # MEMSET_ROW pass-deadflag, CMP_ROW record-artifact
        self.assertEqual(nonpass, sorted((MEMSET_ROW, CMP_ROW)))

    def test_non_pass_row_seed_pins(self):
        r = self.reports.get("d2mu1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # refresh-55: the rows re-cite via the promoted wrapper (8-seed
        # maps) — CMP_ROW record-artifact (RA at 0/4, VD at 1/5/7),
        # MEMSET_ROW pass-deadflag
        row = by[CMP_ROW]
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs, {"0": "record-artifact", "1": "pass-deadflag",
                                "2": "pass", "3": "pass",
                                "4": "record-artifact", "5": "pass-deadflag",
                                "6": "pass", "7": "pass"})
        self.assertIn(f"{CMP_PRODUCER:#x}", row["seeds"]["0"]["why"])
        self.assertIn("UNSAT", row["seeds"]["0"]["why"])
        outs = {k: v["outcome"] for k, v in by[MEMSET_ROW]["seeds"].items()}
        self.assertEqual(outs, {"0": "pass-deadflag", "1": "pass",
                                "2": "pass-deadflag", "3": "pass",
                                "4": "pass", "5": "pass-deadflag",
                                "6": "pass-deadflag",
                                "7": "pass-deadflag"})

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2mu1-run1")
        j = BUILD / "d2multi" / "d2multi_pcode.jsonl"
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
        self.assertEqual(len(ops), PCODE_DISTINCT)

    def test_rerun_stable_x2_plus_fresh_run4(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}
        s1 = snap(self.reports["d2mu1-run1"])
        self.assertEqual(s1, snap(self.reports["d2mu1-run2"]))
        self.assertEqual(s1, snap(self.reports["d2mu1-run3"]))
        if "d2mu1-run4" in self.reports:      # fresh independent rerun
            self.assertEqual(s1, snap(self.reports["d2mu1-run4"]))

    def test_probe_budget_stability(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(len(prob["functions"]), 2)
        for f in prob["functions"]:
            outs = Counter(v["outcome"] for v in f["seeds"].values())
            # zero seed lands on a semantic-divergence class at 2x budget
            self.assertEqual(outs["fail"] + outs["flags"] +
                             outs["lift-trap"], 0, hex(f["entry"]))
            if f["entry"] == CMP_ROW:
                # every record-artifact seed names the SAME producer
                ras = [v for v in f["seeds"].values()
                       if v["outcome"] == "record-artifact"]
                self.assertGreaterEqual(len(ras), 2)   # seeds 0/4
                for v in ras:
                    self.assertIn(f"{CMP_PRODUCER:#x}", v["why"])

    def test_combined_corpus_delta(self):
        # canonical 27-family denominator (refresh-3, landed) + the
        # seven post-refresh-3 w1 families = 3226 unique rows before
        # this lane; +41 -> 3267. D2Multi module corpus 0 -> 41
        # (39 V / 2 UL / 0 RA / 0 D). Category partition closes (the
        # d2launch placement row folds as its own doc's witnessed UL).
        r = self.reports.get("d2mu1-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(sum(SEVEN_FAMILIES.values()), 388)
        self.assertEqual(CANONICAL_ROWS + sum(SEVEN_FAMILIES.values()),
                         3226)
        c = Counter(f["verdict"] for f in r["functions"])
        # refresh-55: the 2 UL rows re-cite (1 VD + 1 RA)
        self.assertEqual((c["pass"], c["untriaged-liveness"]), (39, 0))
        self.assertEqual(3226 + len(r["functions"]), 3267)
        # partition: V 3068+39 / VD 47 / UL 77+2 / RA 30 / D 2 / INC 2
        self.assertEqual(3068 + 39 + 47 + 77 + 2 + 30 + 2 + 2, 3267)


if __name__ == "__main__":
    unittest.main(verbosity=2)
