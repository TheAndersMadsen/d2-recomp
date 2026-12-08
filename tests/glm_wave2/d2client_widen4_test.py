#!/usr/bin/env python3
"""d2client_widen4_test.py — machinery tests for the D2Client widen round 4
lane (docs/fleet/D2CLIENT_WIDEN4.md): the largest clean slice of the
remainder — BOTH d2client-widen3 NEXT strata in one frozen selection —
135 NEW rows disjoint from every landed D2Client family (w1 + widen2 +
widen3 + the canonical gated sweep):

  * the FLOAT strata (the only untried clean D2Client strata; the
    d2common-w2 recipe): 7 leaf-float + 23 non-leaf-float census bodies,
    lifted via a private lifter wrapper that picks x87="fp80-standalone"
    exactly for float-op functions (DIFFTEST_FLOAT.md) and keeps the
    binary64 default everywhere else;
  * deep-band round 2: 88 no-float non-leaf census bodies at the
    400-insn bound (the widen3 shape, ~1.4k clean bodies remain).

Authored synthetic fixtures only (no game bytes, no Ghidra, no compilation
— the corpus run is the explicit opt-in documented in D2CLIENT_WIDEN4.md).
Covers:

  * the widen4 recipe on synthetic census data via scale.select_candidates:
    24 leaf slots (7 reserved float) + 88 non-leaf + 23 non-leaf-float
    shapes, the 400-insn bound, computed-jump/thunk exclusion, chained-
    exclude disjointness from a landed set, determinism;
  * the REAL export-directory facts re-checked on this lane's reflink
    sandbox (sha256 == priv, base 0x6fad0000, ordinals 10001-10004 all
    code-bearing, "QueryInterface") when present;
  * 1.14d provenance: no D2Client.dll in the 1.14d MANIFEST, zero
    patch.lst targets (live rescan when the pack is present);
  * the lifter wrapper: regenerated from the tracked gameexe-float
    template, byte-identical to the proven d2common-w2 artifact;
  * the corpus artifacts under build/glm2-d2client-widen4/ (SKIP-not-fail
    when absent): selection shapes + disjointness from ALL landed
    D2Client rows (64 w1 + 64 widen2 + 112 widen3 + 6 gated, gated read
    from the canonical report), prepared jsonl == selection, verdict
    table 126/8/1 at `--prefix 20001` (`--seed-base 0` pinned), zero-
    DIVERGED invariant + all nine non-pass rows classified with frozen
    per-seed pins, the float strata 30/30 VERIFIED, probe evidence
    (doubled-budget UL->RA upgrade with the exact UNSAT OF witness;
    landed-policy x8 stability), op coverage 51/51 inside VERIFIED rows
    (all 12 float-class ops verified), rerun stability x2 (verdicts AND
    per-seed outcomes), and the delta arithmetic vs the canonical corpus
    (6099 + 135 = 6234).

    python3 tests/glm_wave2/d2client_widen4_test.py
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

BUILD = ROOT / "build/glm2-d2client-widen4"
W1 = ROOT / "build/glm2-d2client-difftest"
W2 = ROOT / "build/glm2-d2client-widen2"
W3 = ROOT / "build/glm2-d2client-widen3"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4
LEAF_COUNT = 24
LEAF_FLOAT = 7
NONLEAF_COUNT = 88
NONLEAF_FLOAT = 23
ENTRIES = LEAF_COUNT + NONLEAF_COUNT + NONLEAF_FLOAT      # 135
MAX_INSNS = 400          # the deep band bound (leaves stay <= 200)
# canonical corpus BEFORE this lane (tests/glm_wave2/
# canonical_corpus_report_test.py CANONICAL_TOTALS, refresh-37 generation):
CANONICAL = {"rows": 6099, "VERIFIED-IDENTICAL": 5813,
             "VERIFIED-DEADFLAG": 70, "ORACLE-REPLEAK": 8,
             "UNTRIAGED-LIVENESS": 174, "RECORD-ARTIFACT": 31,
             "DIVERGED": 0, "INCONCLUSIVE": 3, "UNSUPPORTED-OPS": 0}
# the landed run1 verdict table (d2l4-run, seeds 0-3, --prefix 20001):
# 126 pass + 8 UL + 1 RA, zero DIVERGED — see D2CLIENT_WIDEN4.md.
VERIFIED = 126
# every non-pass row, with its frozen run1 per-seed outcomes (seeds 0-3)
NONPASS = {
    0x6FAE72E0: {"verdict": "record-artifact",
                 "seeds": {"0": "pass", "1": "pass",
                           "2": "record-artifact", "3": "pass"}},
    0x6FADC0A0: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "pass",
                           "2": "pass", "3": "pass"}},
    0x6FB63B70: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "untriaged-liveness",
                           "2": "untriaged-liveness",
                           "3": "untriaged-liveness"}},
    0x6FB5B7D0: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "pass", "1": "pass",
                           "2": "untriaged-liveness",
                           "3": "untriaged-liveness"}},
    0x6FB84050: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "inconclusive",
                           "2": "inconclusive",
                           "3": "untriaged-liveness"}},
    0x6FB0DF20: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "pass",
                           "2": "pass", "3": "pass"}},
    0x6FBA1D50: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "pass", "1": "untriaged-liveness",
                           "2": "untriaged-liveness",
                           "3": "untriaged-liveness"}},
    0x6FB09430: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "pass",
                           "2": "untriaged-liveness",
                           "3": "untriaged-liveness"}},
    0x6FADC890: {"verdict": "untriaged-liveness",
                 "seeds": {"0": "untriaged-liveness", "1": "pass",
                           "2": "untriaged-liveness", "3": "pass"}},
}
# the doubled-budget probe (x8 @40001): 0x6fadc0a0 UPGRADES to a PROVEN
# RECORD-ARTIFACT on seeds 0 and 5 — the lifted flag record after
# 0x6fadc0b5 (sub) is UNSAT for its own operand images (OF: image
# requires 0, record claims 1; FLAG_POLICY.md) — the other six seeds pass
PROBE_RA_UPGRADE = 0x6FADC0A0
PROBE_PFX40001 = {"0": "record-artifact", "1": "pass", "2": "pass",
                  "3": "pass", "4": "pass", "5": "record-artifact",
                  "6": "pass", "7": "pass"}
PROBE_WITNESS = (
    "lifted flag record after 0x6fadc0b5 (sub) is UNSAT for its own "
    "operand images: OF: image requires 0, record claims 1; the "
    "pc/register/write/call stream is identical on both sides, so the "
    "divergence is a stale dead-write image, not lifted semantics "
    "(docs/fleet/FLAG_POLICY.md)")
FLOAT_CLASS_OPS = 12     # distinct float-class ops in this slice's p-code
PACK = Path("/data/d2-recomp-priv/pack")
PATCH_EXES = [
    PACK / "Diablo.II.v1.14d.Patch" / "D2Patch_114d.exe",
    PACK / "Diablo.II.Lord.Of.Destruction.v1.14d.Patch" / "LODPatch_114d.exe",
]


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


def landed_entries() -> set[int]:
    """EVERY landed D2Client row: w1 + widen2 + widen3 + the gated sweep."""
    ex = hexset(W1 / "all_entries.txt") | hexset(W2 / "all_entries.txt")
    if (W3 / "all_entries.txt").exists():
        ex |= hexset(W3 / "all_entries.txt")
    gated = json.loads((W2 / "gated-probe" / "report.json").read_text())
    return ex | {f["entry"] for f in gated["functions"]}


def widen4(cen: dict, exclude: set[int]):
    """The widen4 recipe: scale.select_candidates with a 24-leaf base
    (7 reserved float slots) + 88 non-leaf + 23 non-leaf-float reserves,
    <= 400 insns (deep band round 2), chained exclude."""
    return scale.select_candidates(cen, LEAF_COUNT, MAX_INSNS,
                                   False, LEAF_FLOAT, exclude,
                                   NONLEAF_COUNT, NONLEAF_FLOAT)


class SelectionRecipeTest(unittest.TestCase):
    """The widen4 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(40):                       # leaves 4..121 insns
            fns.append(cfn(0x6FAD1000 + 0x20 * i, 4 + 3 * i))
        for i in range(10):                       # LEAF-float bodies
            fns.append(cfn(0x6FAD9000 + 0x20 * i, 10 + i, float_insn=2))
        for i in range(80):                       # non-leaves 6..200
            fns.append(cfn(0x6FB10000 + 0x20 * i, 6 + 2 * i, leaf=False))
        for i in range(40):                       # DEEP band 201..400
            fns.append(cfn(0x6FB40000 + 0x20 * i, 201 + 4 * i, leaf=False))
        for i in range(30):                       # NON-LEAF-float bodies
            fns.append(cfn(0x6FB60000 + 0x20 * i, 30 + i, leaf=False,
                           float_insn=3))
        fns.append(cfn(0x6FB30000, 50, leaf=False,
                       computed_jump=True))       # must stay out
        fns.append(cfn(0x6FB30020, 401, leaf=False))  # over the bound
        fns.append(cfn(0x6FB30040, 50, leaf=False, float_insn=1,
                       computed_jump=True))       # nl-float w/ comp jump: out
        fns.append(cfn(0x6FB30060, 50, thunk=True, leaf=False,
                       float_insn=1))             # thunks stay out
        return {"functions": fns}                 # the census export shape

    def test_shapes_bounds_and_exclusion(self):
        cen = self._cen()
        landed = {0x6FAD1000 + 0x20 * i for i in (0, 1)}
        sel = widen4(cen, landed)
        by = {f["entry"]: f for f in cen["functions"]}
        leaves = [e for e in sel["entries"] if by[e]["leaf"]]
        nonleaves = [e for e in sel["entries"] if not by[e]["leaf"]]
        leaf_float = [e for e in leaves if by[e]["float_insn"]]
        nl_float = [e for e in nonleaves if by[e]["float_insn"]]
        nl_plain = [e for e in nonleaves if not by[e]["float_insn"]]
        self.assertEqual(len(sel["entries"]), ENTRIES)
        self.assertEqual(len(leaf_float), LEAF_FLOAT)
        self.assertEqual(len(leaves), LEAF_COUNT)     # 17 control + 7 float
        self.assertEqual(len(nl_plain), NONLEAF_COUNT)
        self.assertEqual(len(nl_float), NONLEAF_FLOAT)
        deep = [e for e in nl_plain if by[e]["insns"] >= 201]
        self.assertTrue(deep, "the 400-insn bound must admit deep bodies")
        for e in sel["entries"]:
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertLessEqual(f["insns"], MAX_INSNS)
            if not f["leaf"]:
                self.assertFalse(f["computed_jump"])
            if f["leaf"]:
                self.assertLessEqual(f["insns"], 200)   # census leaf rule
        # the three strata are pairwise disjoint
        self.assertFalse(set(leaves) & set(nonleaves))
        self.assertFalse(set(nl_plain) & set(nl_float))
        self.assertFalse(set(sel["entries"]) & landed)
        self.assertEqual(sel["excluded"], len(landed))

    def test_deterministic(self):
        cen = self._cen()
        ex = {0x6FAD1000}
        self.assertEqual(widen4(cen, ex)["entries"],
                         widen4(cen, ex)["entries"])


class ExportFactsTest(unittest.TestCase):
    """The real D2Client.dll export directory on THIS lane's sandbox."""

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
            self.skipTest("no sandbox D2Client.dll")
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

        def r2o(rva):
            for va, vs, ra, rs in secs:
                if va <= rva < va + max(vs, rs):
                    return ra + (rva - va)
            return None

        base = struct.unpack_from("<I", d, opt + 28)[0]
        self.assertEqual(hex(base), "0x6fad0000")
        exp_rva = struct.unpack_from("<I", d, opt + 96)[0]
        o = r2o(exp_rva)
        (_c, _t, _mj, _mn, _nm, ordbase, nrva, nnames, afuncs, anames,
         _ao) = struct.unpack_from("<IIHHIIIIIII", d, o)
        funcs = struct.unpack_from(f"<{nrva}I", d, r2o(afuncs))
        ords = {i + ordbase: base + r for i, r in enumerate(funcs) if r}
        self.assertEqual(len(ords), CODE_ORDS)   # ALL slots code-bearing
        self.assertEqual(min(ords), ORD_BASE)
        self.assertEqual(max(ords), ORD_BASE + CODE_ORDS - 1)
        names = struct.unpack_from(f"<{nnames}I", d, r2o(anames))
        named = []
        for n in names:
            s = r2o(n)
            named.append(d[s:d.index(b"\0", s)].decode("latin-1"))
        self.assertEqual(named, ["QueryInterface"])


class Provenance114dTest(unittest.TestCase):
    """A 1.14d install ships no D2Client.dll of its own (w1 finding)."""

    def test_manifest_lists_no_d2client(self):
        m = ROOT / "priv/game/1.14d/MANIFEST.txt"
        if not m.exists():
            self.skipTest("no 1.14d manifest")
        self.assertNotIn("D2Client.dll", m.read_text())

    def test_patch_lst_live_rescan_zero_d2client_targets(self):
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


class LifterWrapperTest(unittest.TestCase):
    """The private fp80 lifter wrapper (the d2common-w2 recipe)."""

    def test_wrapper_matches_tracked_template(self):
        p = BUILD / "pcodelift_fp80.py"
        if not p.exists():
            self.skipTest("no lifter wrapper (run not done)")
        import importlib.util
        spec = importlib.util.spec_from_file_location(
            "gfc_w4", ROOT / "tests/glm_wave2/gameexe_float_corpus_test.py")
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        regenerated = m.write_wrapper(
            ROOT / "build/glm2-d2client-widen4/.wrapper_check.tmp")
        try:
            self.assertEqual(p.read_text(), regenerated.read_text())
        finally:
            regenerated.unlink(missing_ok=True)
        # and it is byte-identical to the proven d2common-w2 artifact
        proven = ROOT / "build/glm2-d2common-widen2/pcodelift_fp80.py"
        if proven.exists():
            self.assertEqual(p.read_text(), proven.read_text())

    def test_wrapper_mode_selection(self):
        p = BUILD / "pcodelift_fp80.py"
        if not p.exists():
            self.skipTest("no lifter wrapper (run not done)")
        import importlib.util
        import os
        import time
        os.environ["D2R_PCODELIFT_REAL"] = str(
            ROOT / "tools/recomp/pcodelift.py")
        spec = importlib.util.spec_from_file_location(
            f"pcodelift_fp80_ut4_{time.time_ns()}", p)
        mod = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        float_fn = {"ops": [{"op": "FLOAT_ADD"}, {"op": "COPY"}]}
        int_fn = {"ops": [{"op": "INT_ADD"}, {"op": "STORE"}]}
        self.assertTrue(mod.is_float_fn(float_fn))
        self.assertFalse(mod.is_float_fn(int_fn))


class Widen4ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l4-run", "d2l4-run2"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def _sel_strata(self):
        sel = json.loads((BUILD / "selection.json").read_text())
        return sel, {k: {int(x, 16) for x in v}
                     for k, v in sel["strata"].items()}

    def test_selection_shapes_and_landed_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        leaf = hexset(BUILD / "d2l4_leaf.txt")
        leaf_float = hexset(BUILD / "d2l4_leaf_float.txt")
        nonleaf = hexset(BUILD / "d2l4_nonleaf.txt")
        nonleaf_float = hexset(BUILD / "d2l4_nonleaf_float.txt")
        self.assertEqual(len(leaf), LEAF_COUNT)
        self.assertEqual(len(leaf_float), LEAF_FLOAT)
        self.assertEqual(len(nonleaf), NONLEAF_COUNT)
        self.assertEqual(len(nonleaf_float), NONLEAF_FLOAT)
        self.assertEqual(leaf_float, leaf & leaf_float)  # float ⊆ leaf
        groups = [leaf - leaf_float, leaf_float, nonleaf, nonleaf_float]
        self.assertEqual(sum(len(g) for g in groups), ENTRIES)
        union: set[int] = set()
        for g in groups:
            self.assertFalse(union & g)
            union |= g
        self.assertEqual(union, sel)
        # disjoint from EVERY landed D2Client row (w1 + widen2 + widen3
        # + the canonical gated sweep)
        self.assertFalse(sel & landed_entries())

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l4-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"]["seed_base"], 0)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], VERIFIED)
        self.assertEqual(c["untriaged-liveness"], len(NONPASS) - 1)
        self.assertEqual(c["record-artifact"], 1)
        # no fail/flags/lift-trap/lift-error/compile-error/driver-error/
        # inconclusive/pass-prefix rows at all
        for verdict in ("fail", "flags", "lift-trap", "lift-error",
                        "compile-error", "driver-error", "inconclusive",
                        "pass-prefix"):
            self.assertEqual(c[verdict], 0, verdict)
        # zero UNSUPPORTED-OPS: no static traps anywhere
        for f in r["functions"]:
            self.assertEqual(f["lift"].get("static_traps"), {})

    def test_zero_diverged_and_nonpass_classified(self):
        r = self.reports.get("d2l4-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        by = {f["entry"]: f for f in r["functions"]}
        # the non-pass set is EXACTLY the nine named rows, each with its
        # frozen verdict + per-seed outcome pins
        for entry, pins in NONPASS.items():
            self.assertIn(entry, by)
            self.assertEqual(by[entry]["verdict"], pins["verdict"], hex(entry))
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins["seeds"], hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS))

    def test_float_strata_all_verified(self):
        # the named successor stratum: ALL 30 float rows verify outright
        # (7 leaf-float + 23 non-leaf-float) — no --stub pins needed.
        # has_float pins the p-code truth: 21 of the 135 rows actually
        # contain float ops (5/7 leaf-float, 16/23 non-leaf-float; the
        # census hint is a mnemonic heuristic, the p-code decides)
        r = self.reports.get("d2l4-run")
        if r is None or not (BUILD / "selection.json").exists():
            self.skipTest("no run artifacts (run not done)")
        _, strata = self._sel_strata()
        self.assertEqual(len(strata["leaf_float"]), LEAF_FLOAT)
        self.assertEqual(len(strata["nonleaf_float"]), NONLEAF_FLOAT)
        by = {f["entry"]: f for f in r["functions"]}
        for e in strata["leaf_float"] | strata["nonleaf_float"]:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        hf_leaf = sum(by[e]["has_float"] for e in strata["leaf_float"])
        hf_nl = sum(by[e]["has_float"] for e in strata["nonleaf_float"])
        self.assertEqual((hf_leaf, hf_nl), (5, 16))
        self.assertEqual(sum(f["has_float"] for f in r["functions"]), 21)

    def test_probe_record_artifact_upgrade(self):
        # doubled budget (--seeds 8 --prefix 40001): 0x6fadc0a0's seeds 0
        # AND 5 upgrade to PROVEN RECORD-ARTIFACT — the lifted flag
        # record after 0x6fadc0b5 (sub) is UNSAT for its own operand
        # images (OF: image requires 0, record claims 1;
        # FLAG_POLICY.md); the other six seeds pass; the other 7 rows
        # stay {pass, UL}; zero fail anywhere (the mechanical UL->RA
        # upgrade widen3 PROPOSALS 3 predicted)
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS) - {0x6FAE72E0})
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[PROBE_RA_UPGRADE]["seeds"].items()}
        self.assertEqual(outs, PROBE_PFX40001)
        self.assertEqual(by[PROBE_RA_UPGRADE]["seeds"]["0"]["why"],
                         PROBE_WITNESS)
        self.assertEqual(by[PROBE_RA_UPGRADE]["seeds"]["5"]["why"],
                         PROBE_WITNESS)
        for e, f in by.items():
            self.assertNotIn(f["verdict"], ("fail", "flags"), hex(e))
            if e != PROBE_RA_UPGRADE:
                self.assertEqual(f["verdict"], "untriaged-liveness", hex(e))

    def test_probe_landed_policy_stability_x8(self):
        # under the LANDED policy (--prefix 20001) all 64 seeds across
        # the 8 UL rows stay in {pass, untriaged-liveness, inconclusive}
        # — zero fail at any seed
        p = BUILD / "probe-seeds8-pfx20001" / "report.json"
        if not p.exists():
            self.skipTest("no pfx20001 probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 20001)
        self.assertEqual(len(prob["functions"]), 8)
        outcomes: set[str] = set()
        for f in prob["functions"]:
            outcomes |= {v["outcome"] for v in f["seeds"].values()}
        self.assertEqual(outcomes -
                         {"pass", "untriaged-liveness", "inconclusive"},
                         set())

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("d2l4-run")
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
        # 51/51 distinct ops exercised inside VERIFIED rows — all 12
        # float-class ops (FLOAT_*, conversions, TRUNC, ROUND) verified
        # by this slice's float rows
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        self.assertEqual(len(ops), 51)
        float_ops = {o for o in ops
                     if o.startswith("FLOAT_")
                     or o in ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT",
                              "TRUNC", "ROUND")}
        self.assertEqual(len(float_ops), FLOAT_CLASS_OPS)

    def test_rerun_stable_x2(self):
        if len(self.reports) < 2:
            self.skipTest("rerun report missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2l4-run"])
        self.assertEqual(s1, snap(self.reports["d2l4-run2"]))

    def test_combined_delta(self):
        # delta vs the canonical corpus (CANONICAL_TOTALS, refresh-37
        # generation): 6099 unique rows before; + this lane's 135 =
        # 6234 unique rows — zero overlap possible (this lane excludes
        # all 246 landed D2Client entries: 64 w1 + 64 widen2 + 112
        # widen3 + 6 gated)
        r = self.reports.get("d2l4-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(CANONICAL["rows"], 6099)
        self.assertEqual(sum(v for k, v in CANONICAL.items()
                             if k != "rows"), CANONICAL["rows"])
        c = Counter(f["verdict"] for f in r["functions"])
        after = dict(CANONICAL)
        after["rows"] += ENTRIES
        after["VERIFIED-IDENTICAL"] += c["pass"]
        after["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        after["RECORD-ARTIFACT"] += c["record-artifact"]
        after["DIVERGED"] += c["fail"]
        after["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(after["rows"], 6234)
        self.assertEqual(after["VERIFIED-IDENTICAL"], 5939)
        self.assertEqual(after["UNTRIAGED-LIVENESS"], 182)
        self.assertEqual(after["RECORD-ARTIFACT"], 32)
        self.assertEqual(sum(v for k, v in after.items()
                             if k != "rows"), after["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
