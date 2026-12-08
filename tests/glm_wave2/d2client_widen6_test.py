#!/usr/bin/env python3
"""d2client_widen6_test.py — machinery tests for the D2Client widen round 6
lane (docs/fleet/D2CLIENT_WIDEN6.md): the d2client-widen5 NEXT — the
shallow non-leaf stratum, the LAST clean D2Client stratum, DRAINED to
its pool — 1,280 NEW rows disjoint from every landed D2Client family
(w1 + widen2 + widen3 + widen4 + widen5 + the canonical gated sweep):

  * every remaining census non-leaf body (non-thunk, no float hint —
    the FLOAT strata is EXHAUSTED in widen4; no computed jump) in the
    0-200 insn band — 1,280 rows via scale.select_candidates --nonleaf
    with the count OVER the pool.

Authored synthetic fixtures only (no game bytes, no Ghidra, no compilation
— the corpus run is the explicit opt-in documented in D2CLIENT_WIDEN6.md).
Covers:

  * the widen6 recipe on synthetic census data: the non-leaf drain via
    scale.select_candidates (nonleaf count over the pool), the 200-insn
    bound, computed-jump/thunk/float exclusion, chained-exclude
    disjointness from a landed set, determinism;
  * the REAL export-directory facts re-checked on this lane's reflink
    sandbox (sha256 == priv, base 0x6fad0000, ordinals 10001-10004 all
    code-bearing, "QueryInterface") when present;
  * 1.14d provenance: no D2Client.dll in the 1.14d MANIFEST, zero
    patch.lst targets (live rescan when the pack is present);
  * the lifter wrapper: regenerated from the tracked gameexe-float
    template, byte-identical to the proven d2common-w2 artifact;
  * the corpus artifacts under build/glm2-d2client-widen6/ (SKIP-not-fail
    when absent): selection shapes + disjointness from ALL landed
    D2Client rows (628 w1/widen2/widen3/widen4/widen5 entries + 6 gated,
    gated read from the canonical report), prepared jsonl == selection,
    verdict table 1249/28/2/1 at `--prefix 20001` (`--seed-base 0`,
    `--funcs all` pinned), the ONE DIVERGED row classified (a dec, an
    UNCOVERED FLAG_POLICY producer — the guard keeps the plain fail;
    stable x8 @20001; the seed re-converges §11 by 40001) + all other
    non-pass rows classified with frozen per-seed pins, RA witnesses
    with exact UNSAT flag text + artifact-log identity, float exhaustion
    (has_float 0/1280, the exact 40-op set = widen3's 39-op integer set
    + CALLOTHER, all covered inside VERIFIED rows), probe evidence
    (landed-policy x8 with the dec fail stable + the covered-sub s4
    fail named; doubled-budget x8 @40001 with the neg + memory-form-cmp
    uncovered fails frozen and the dec seed re-converged), rerun
    stability x2 (verdicts AND per-seed outcomes), and the delta
    arithmetic vs the canonical corpus (6547 + 1280 = 7827).

    python3 tests/glm_wave2/d2client_widen6_test.py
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

BUILD = ROOT / "build/glm2-d2client-widen6"
W1 = ROOT / "build/glm2-d2client-difftest"
W2 = ROOT / "build/glm2-d2client-widen2"
W3 = ROOT / "build/glm2-d2client-widen3"
W4 = ROOT / "build/glm2-d2client-widen4"
W5 = ROOT / "build/glm2-d2client-widen5"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4
MAX_INSNS = 200          # the shallow band bound
# canonical corpus BEFORE this lane (the d2client-widen5 fold: CANONICAL
# refresh-40 generation, D2CLIENT_WIDEN5.md delta table):
CANONICAL = {"rows": 6547, "VERIFIED-IDENTICAL": 6243,
             "VERIFIED-DEADFLAG": 70, "ORACLE-REPLEAK": 8,
             "UNTRIAGED-LIVENESS": 189, "RECORD-ARTIFACT": 33,
             "DIVERGED": 0, "INCONCLUSIVE": 4, "UNSUPPORTED-OPS": 0}
# the landed run1 verdict table (d2l6-run, seeds 0-3, --prefix 20001):
# 1249 pass + 28 UL + 2 RA + 1 classified fail — see D2CLIENT_WIDEN6.md.
VERIFIED = 1249
# the ONE DIVERGED row: a dec producer — an UNCOVERED class in
# FLAG_POLICY.md ("the policy is inert, never wrong"); the guard keeps
# the plain fail. Stable x8 @20001; the same seed is §11 UL @40001.
FAIL_ENTRY = 0x6FB9D08D
FAIL_SEED = "2"
FAIL_WHY = ("prefix divergence: after 0x6fb9d094: PF: expected 0 got 1; "
            "OF: expected 0 got 1")
# every non-pass row, with its frozen run1 per-seed outcomes (seeds 0-3)
NONPASS = {
    0x6FAD24D0: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FAD25B0: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FAD2670: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FAD7EF0: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass", "2": "pass",
                                        "3": "pass"}),
    0x6FAD8160: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FADA100: ("untriaged-liveness", {"0": "pass",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FADBD10: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass", "2": "pass",
                                        "3": "pass"}),
    0x6FADC510: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FADC590: ("untriaged-liveness", {"0": "pass",
                                        "1": "untriaged-liveness",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FAE8E70: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FAEB0C0: ("record-artifact", {"0": "inconclusive",
                                     "1": "record-artifact",
                                     "2": "pass",
                                     "3": "inconclusive"}),
    0x6FAECAF0: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FB00890: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass", "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FB00990: ("untriaged-liveness", {"0": "pass",
                                        "1": "untriaged-liveness",
                                        "2": "pass", "3": "pass"}),
    0x6FB15C40: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FB280D0: ("record-artifact", {"0": "record-artifact",
                                     "1": "record-artifact",
                                     "2": "record-artifact",
                                     "3": "pass"}),
    0x6FB2B920: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FB30F30: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FB56F10: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass", "2": "pass",
                                        "3": "pass"}),
    0x6FB84940: ("untriaged-liveness", {"0": "pass",
                                        "1": "record-artifact",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FB84EA0: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    0x6FB84FD0: ("untriaged-liveness", {"0": "pass",
                                        "1": "untriaged-liveness",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FB996A9: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FB997A1: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FB99F76: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FB9AEA8: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "pass"}),
    0x6FB9D05C: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "untriaged-liveness",
                                        "3": "untriaged-liveness"}),
    FAIL_ENTRY: ("fail", {"0": "pass", "1": "pass", "2": "fail",
                          "3": "pass"}),
    0x6FB9F2C1: ("untriaged-liveness", {"0": "pass", "1": "pass",
                                        "2": "pass",
                                        "3": "untriaged-liveness"}),
    0x6FBA181B: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "untriaged-liveness",
                                        "2": "pass", "3": "pass"}),
    0x6FBA1BBE: ("untriaged-liveness", {"0": "untriaged-liveness",
                                        "1": "pass", "2": "pass",
                                        "3": "pass"}),
}
# RA seeds of the landed run (artifact-log.jsonl; FLAG_POLICY.md):
# 0x6faeb0c0 s1 (xor @ 0x6faeb130, ZF), 0x6fb280d0 s0 (test @
# 0x6fb280f1, PF), s1+s2 (test @ 0x6fb280e9; s2 also SF), 0x6fb84940 s1
# (xor @ 0x6fb84997, CF+ZF)
RA_LOG = [(0x6FAEB0C0, "1"), (0x6FB280D0, "0"), (0x6FB280D0, "1"),
          (0x6FB280D0, "2"), (0x6FB84940, "1")]
# probes (frozen): @40001 the dec seed re-converges (§11 UL) and TWO
# UNCOVERED-producer fails surface — neg @ 0x6fb9aec1 (SF) and a
# MEMORY-form cmp [ebp+0xc],0 @ 0x6fb99f7c (CF) — both bodies §11 UL at
# the landed policy; @20001 x8 the dec fail is stable and one
# beyond-4-seeds seed (0x6fb280d0 s4) fails once on the COVERED
# sub eax,esi (record SAT -> not an artifact; @40001 that seed is UL)
PROBE_NEG_ENTRY = 0x6FB9AEA8
PROBE_NEG_WHY = "prefix divergence: after 0x6fb9aec1: SF: expected 1 got 0"
PROBE_MEMCMP_ENTRY = 0x6FB99F76
PROBE_MEMCMP_WHY = "prefix divergence: after 0x6fb99f7c: CF: expected 0 got 1"
PROBE_COVERED_SUB_ENTRY = 0x6FB280D0
PROBE_COVERED_SUB_SEED = "4"
PROBE_COVERED_SUB_WHY = \
    "prefix divergence: after 0x6fb28101: SF: expected 1 got 0"
INTEGER_OPS = 40         # distinct ops (widen3's 39 + CALLOTHER)
CALLOTHER_BODIES = {0x6FAD1220: "swi", 0x6FB9A2F0: "LOCK",
                    0x6FBA3C40: "LOCK"}
BRANCHIND_BODY = 0x6FBA2B2F   # 2 UNRESOLVED jumptables — verifies anyway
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
    """EVERY landed D2Client row:
    w1 + widen2 + widen3 + widen4 + widen5 + gated."""
    ex = hexset(W1 / "all_entries.txt") | hexset(W2 / "all_entries.txt")
    if (W3 / "all_entries.txt").exists():
        ex |= hexset(W3 / "all_entries.txt")
    if (W4 / "all_entries.txt").exists():
        ex |= hexset(W4 / "all_entries.txt")
    if (W5 / "all_entries.txt").exists():
        ex |= hexset(W5 / "all_entries.txt")
    gated = json.loads((W2 / "gated-probe" / "report.json").read_text())
    return ex | {f["entry"] for f in gated["functions"]}


def widen6(cen: dict, exclude: set[int]):
    """The widen6 recipe: the shallow non-leaf stratum via
    scale.select_candidates with the NONLEAF count OVER the pool
    (drains it; no float slots — the float strata is exhausted)."""
    return scale.select_candidates(cen, 0, MAX_INSNS, False, 0,
                                   exclude, 1280, 0)


class SelectionRecipeTest(unittest.TestCase):
    """The widen6 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 4..181 insns
            fns.append(cfn(0x6FAD1000 + 0x20 * i, 4 + 3 * i))
        for i in range(10):                       # FLOAT leaves: exhausted
            fns.append(cfn(0x6FAD9000 + 0x20 * i, 10 + i, float_insn=2))
        for i in range(40):                       # shallow non-leaves 6..86
            fns.append(cfn(0x6FB10000 + 0x20 * i, 6 + 2 * i, leaf=False))
        for i in range(20):                       # over the 200 bound
            fns.append(cfn(0x6FB40000 + 0x20 * i, 201 + 4 * i, leaf=False))
        for i in range(6):                        # shallow FLOAT nl: exhausted
            fns.append(cfn(0x6FB60000 + 0x20 * i, 210 + i, leaf=False,
                           float_insn=3))
        fns.append(cfn(0x6FB30000, 300, leaf=False,
                       computed_jump=True))       # must stay out
        fns.append(cfn(0x6FB30020, 150, leaf=False,
                       computed_jump=True))       # shallow cj: stay out
        fns.append(cfn(0x6FB30040, 250, leaf=False, float_insn=1,
                       computed_jump=True))       # float + comp jump: out
        fns.append(cfn(0x6FB30060, 50, thunk=True, leaf=False,
                       float_insn=1))             # thunks stay out
        return {"functions": fns}                 # the census export shape

    def test_drain_shapes_bounds_and_exclusion(self):
        cen = self._cen()
        landed = {0x6FB10000 + 0x20 * i for i in (0, 1)}
        sel = widen6(cen, landed)
        by = {f["entry"]: f for f in cen["functions"]}
        self.assertEqual(sel["entries"], sorted(sel["entries"]))
        shallow = sel["entries"]
        self.assertEqual(len(shallow), 38)   # 40 - 2 landed
        self.assertEqual(sel["nonleaf_picked"], 38)
        self.assertEqual(sel["entries"] == shallow, True)
        for e in shallow:
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["leaf"])
            self.assertFalse(f["float_insn"])  # exhausted strata stay out
            self.assertFalse(f["computed_jump"])
            self.assertLessEqual(f["insns"], MAX_INSNS)
        self.assertFalse(set(shallow) & landed)
        self.assertEqual(sel["excluded"], len(landed))

    def test_deterministic(self):
        cen = self._cen()
        ex = {0x6FB10000}
        self.assertEqual(widen6(cen, ex), widen6(cen, ex))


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
            "gfc_w6", ROOT / "tests/glm_wave2/gameexe_float_corpus_test.py")
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        regenerated = m.write_wrapper(
            ROOT / "build/glm2-d2client-widen6/.wrapper_check.tmp")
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
            f"pcodelift_fp80_ut6_{time.time_ns()}", p)
        mod = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        float_fn = {"ops": [{"op": "FLOAT_ADD"}, {"op": "COPY"}]}
        int_fn = {"ops": [{"op": "INT_ADD"}, {"op": "STORE"}]}
        self.assertTrue(mod.is_float_fn(float_fn))
        self.assertFalse(mod.is_float_fn(int_fn))


class Widen6ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l6-run", "d2l6-run2"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_landed_disjointness(self):
        f = BUILD / "all_entries.txt"
        if not f.exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), 1280)
        shallow = hexset(BUILD / "d2l6_shallow.txt")
        self.assertEqual(shallow, sel)     # the one stratum
        # disjoint from EVERY landed D2Client row (w1 + widen2 + widen3
        # + widen4 + widen5 + the canonical gated sweep)
        landed = landed_entries()
        self.assertEqual(len(landed), 634)
        self.assertFalse(sel & landed)
        # and the frozen selection.json agrees
        jsel = json.loads((BUILD / "selection.json").read_text())
        self.assertEqual({int(x, 16) for x in jsel["entries"]}, sel)
        self.assertEqual(jsel["pools"]["excluded_landed"], 634)
        self.assertEqual(jsel["pools"]["float_pool"], 0)
        self.assertEqual(jsel["pools"]["nonleaf_pool_0_200"], 1280)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l6-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), 1280)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"]["seed_base"], 0)
        self.assertEqual(r["meta"]["funcs"], "all")
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], VERIFIED)
        self.assertEqual(c["untriaged-liveness"], 28)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["fail"], 1)
        # no flags/lift-trap/lift-error/compile-error/driver-error/
        # inconclusive/pass-prefix rows at all
        for verdict in ("flags", "lift-trap", "lift-error", "compile-error",
                        "driver-error", "inconclusive", "pass-prefix"):
            self.assertEqual(c[verdict], 0, verdict)
        # zero lift-trap verdicts; the only static-trap NOTE in the slice
        # is the INT3-swi marker on VERIFIED 0x6fad1220 (an int3 under
        # the swi CALLOTHER — the harness runs it identically on both
        # sides; the body verifies x2). A report re-recorded with the
        # wave-94 lifter carries no marker at all: INT3 is lowered to the
        # runtime's d2r_interrupt (the exception is raised when the
        # instruction executes), so there is no static trap to note.
        for f in r["functions"]:
            st = f["lift"].get("static_traps") or {}
            if f["entry"] == 0x6FAD1220:
                self.assertIn(st, ({"INT3-swi": 1}, {}))
            else:
                self.assertEqual(st, {}, hex(f["entry"]))

    def test_nonpass_classified_and_fail_explained(self):
        r = self.reports.get("d2l6-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        # the non-pass set is EXACTLY the 31 named rows, each with its
        # frozen verdict + per-seed outcome pins
        for entry, (verdict, pins) in NONPASS.items():
            self.assertIn(entry, by)
            self.assertEqual(by[entry]["verdict"], verdict, hex(entry))
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins, hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS))
        # the ONE fail row is the CLASSIFIED dec producer (an UNCOVERED
        # FLAG_POLICY class): exact divergence line, exact seed
        f = by[FAIL_ENTRY]
        self.assertEqual(f["seeds"][FAIL_SEED]["why"], FAIL_WHY)
        for k, v in f["seeds"].items():
            if k != FAIL_SEED:
                self.assertEqual(v["outcome"], "pass", k)

    def test_record_artifact_witnesses(self):
        # the RA rows carry the exact UNSAT flag witnesses
        # (FLAG_POLICY.md): 0x6faeb0c0 s1 (xor @ 0x6faeb130, ZF),
        # 0x6fb280d0 s0/s1/s2 (test @ 0x6fb280f1 / 0x6fb280e9, PF [+SF]),
        # and 0x6fb84940 s1 (xor @ 0x6fb84997, CF+ZF — an RA seed of a
        # row whose verdict is UL)
        r = self.reports.get("d2l6-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        w = by[0x6FAEB0C0]["seeds"]["1"]["why"]
        self.assertIn("record after 0x6faeb130 (xor) is UNSAT", w)
        self.assertIn("ZF: image requires 1, record claims 0", w)
        w = by[0x6FB280D0]["seeds"]["0"]["why"]
        self.assertIn("record after 0x6fb280f1 (test) is UNSAT", w)
        self.assertIn("PF: image requires 1, record claims 0", w)
        w = by[0x6FB280D0]["seeds"]["2"]["why"]
        self.assertIn("record after 0x6fb280e9 (test) is UNSAT", w)
        self.assertIn("PF: image requires 1, record claims 0", w)
        self.assertIn("SF: image requires 1, record claims 0", w)
        w = by[0x6FB84940]["seeds"]["1"]["why"]
        self.assertIn("record after 0x6fb84997 (xor) is UNSAT", w)
        self.assertIn("CF: image requires 0, record claims 1", w)
        self.assertIn("ZF: image requires 1, record claims 0", w)
        log = BUILD / "d2l6-run" / "artifact-log.jsonl"
        entries = [json.loads(l) for l in log.read_text().splitlines()
                   if l.strip()]
        self.assertEqual(sorted((e["entry"], str(e["seed"]))
                                for e in entries),
                         sorted(RA_LOG))

    def test_float_strata_exhausted_and_ops_covered(self):
        # the float strata is EXHAUSTED (widen4): zero float-class ops in
        # this slice's p-code, zero has_float rows — and the full 40-op
        # set (widen3's 39-op integer set + CALLOTHER) is exercised
        # INSIDE VERIFIED rows
        r = self.reports.get("d2l6-run")
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        ops: dict[str, set[int]] = {}
        for f in fns:
            for o in f["ops"]:
                ops.setdefault(o["op"], set()).add(f["entry"])
        float_ops = {o for o in ops
                     if o.startswith("FLOAT_")
                     or o in ("INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT",
                              "TRUNC", "ROUND")}
        self.assertEqual(float_ops, set())
        self.assertEqual(len(ops), INTEGER_OPS)
        self.assertIn("CALLOTHER", ops)
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        by = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(sum(bool(by[f["entry"]]["has_float"])
                             for f in fns), 0)
        # every CALLOTHER carrier body and the unresolved-BRANCHIND body
        # verify outright (swi/LOCK handled; d2r_dispatch resolves)
        for e in CALLOTHER_BODIES:
            self.assertEqual(by[e]["verdict"], "pass", hex(e))
        self.assertEqual(by[BRANCHIND_BODY]["verdict"], "pass",
                         "unresolved BRANCHIND body must still verify")

    def test_probe_landed_policy_stability(self):
        # under the LANDED policy (--prefix 20001) x8 seeds across the 31
        # non-pass rows: the dec fail is STABLE (s2, the exact run line);
        # the only other fail is 0x6fb280d0 s4 — a beyond-4-seeds seed on
        # the COVERED sub eax,esi (record SAT -> not an artifact; at
        # 40001 that seed is §11 UL); the five run RA witnesses persist
        # (8 RA seeds across 3 bodies); everything else in {pass, UL,
        # inconclusive, pass-prefix}
        p = BUILD / "probe-seeds8-pfx20001" / "report.json"
        if not p.exists():
            self.skipTest("no pfx20001 probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 20001)
        self.assertEqual(len(prob["functions"]), 31)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS))
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[FAIL_ENTRY]["seeds"].items()}
        self.assertEqual(outs["2"], "fail")
        self.assertEqual(by[FAIL_ENTRY]["seeds"]["2"]["why"], FAIL_WHY)
        self.assertEqual(by[PROBE_COVERED_SUB_ENTRY]["seeds"]
                         [PROBE_COVERED_SUB_SEED]["why"],
                         PROBE_COVERED_SUB_WHY)
        fails = sorted((f["entry"], k) for f in prob["functions"]
                       for k, v in f["seeds"].items()
                       if v["outcome"] == "fail")
        self.assertEqual(fails, [(PROBE_COVERED_SUB_ENTRY,
                                  PROBE_COVERED_SUB_SEED),
                                 (FAIL_ENTRY, "2")])
        ras = sorted((f["entry"], k) for f in prob["functions"]
                     for k, v in f["seeds"].items()
                     if v["outcome"] == "record-artifact")
        self.assertEqual(len(ras), 8)
        for ra in RA_LOG:
            self.assertIn(ra, ras)
        others = {v["outcome"] for f in prob["functions"]
                  for k, v in f["seeds"].items()
                  if (f["entry"], k) not in fails}
        self.assertEqual(others -
                         {"pass", "untriaged-liveness", "record-artifact",
                          "inconclusive", "pass-prefix"}, set())

    def test_refresh42_unary_flag_rule_reclassification(self):
        # refresh-42 (2026-10-12, root): the unary (dec/inc/neg) flag
        # rule lands in run.py (582f3040 — CF deliberately not demanded
        # for dec/inc per SDM) and the 33-row non-pass stratum
        # re-classifies x2 (build/w82-flagfix/reclass-1/2, current
        # toolchain pcodelift 9fbe9f75, seeds 0-3, prefix 20001,
        # 18.7 s/direction): the ONE fail row 0x6fb9d08d lands the
        # flag_artifact record on seed 2 (dec @0x6fb9d094, OF/PF UNSAT
        # for its own operand images, stream identical) -> verdict
        # record-artifact; both RAs and all 28 UL hold; ZERO pass->X
        p1 = ROOT / "build/w82-flagfix/reclass-1/report.json"
        p2 = ROOT / "build/w82-flagfix/reclass-2/report.json"
        if not p1.exists() or not p2.exists():
            self.skipTest("no reclass reports (refresh-42 runs not done)")
        a = json.loads(p1.read_text())
        b = json.loads(p2.read_text())
        by1 = {f["entry"]: f for f in a["functions"]}
        by2 = {f["entry"]: f for f in b["functions"]}
        self.assertEqual(len(by1), 33)
        self.assertEqual(set(by1), set(by2))
        row = by1[FAIL_ENTRY]
        self.assertEqual(row["verdict"], "record-artifact")
        self.assertEqual({k: v["outcome"] for k, v in
                          row["seeds"].items()},
                         {"0": "pass", "1": "pass",
                          "2": "record-artifact", "3": "pass"})
        self.assertIn("dec", row["seeds"]["2"]["why"])
        self.assertIn("UNSAT", row["seeds"]["2"]["why"])
        # both prior RA rows hold their class
        self.assertEqual(by1[0x6FB280D0]["verdict"], "record-artifact")
        self.assertEqual(by1[0x6FAEB0C0]["verdict"], "record-artifact")
        # x2: identical per-seed outcome maps on every row
        for e, f1 in by1.items():
            o1 = {k: v["outcome"] for k, v in f1["seeds"].items()}
            o2 = {k: v["outcome"] for k, v in by2[e]["seeds"].items()}
            self.assertEqual(o1, o2, hex(e))
        # verdict mix: 28 UL + 3 RA + 2 pass (the 2 pass rows kept
        # their frozen pass verdicts)
        counts = Counter(f["verdict"] for f in a["functions"])
        self.assertEqual(counts, Counter({"untriaged-liveness": 28,
                                          "record-artifact": 3,
                                          "pass": 2}))

    def test_probe_doubled_budget_uncovered_fails(self):
        # x8 @40001 (doubled budget): the dec seed re-converges (§11 UL —
        # the stale-image window closes); TWO UNCOVERED-producer fails
        # surface — neg ebx @ 0x6fb9aec1 (SF expected 1 got 0) and the
        # MEMORY-form cmp [ebp+0xc],0 @ 0x6fb99f7c (CF expected 0 got 1)
        # — both bodies §11 UL at the landed policy; the widen5
        # memory-form shape again; zero other fails anywhere
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS))
        by = {f["entry"]: f for f in prob["functions"]}
        self.assertEqual(by[FAIL_ENTRY]["seeds"]["2"]["outcome"],
                         "untriaged-liveness")
        self.assertEqual(by[PROBE_NEG_ENTRY]["seeds"]["2"]["why"],
                         PROBE_NEG_WHY)
        self.assertEqual(by[PROBE_MEMCMP_ENTRY]["seeds"]["2"]["why"],
                         PROBE_MEMCMP_WHY)
        fails = sorted((f["entry"], k) for f in prob["functions"]
                       for k, v in f["seeds"].items()
                       if v["outcome"] == "fail")
        self.assertEqual(fails, [(PROBE_MEMCMP_ENTRY, "2"),
                                 (PROBE_NEG_ENTRY, "2")])

    def test_rerun_stable_x2(self):
        if len(self.reports) < 2:
            self.skipTest("rerun report missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2l6-run"])
        self.assertEqual(len(s1), 1280)
        self.assertEqual(s1, snap(self.reports["d2l6-run2"]))

    def test_combined_delta(self):
        # delta vs the canonical corpus (the d2client-widen5 fold,
        # refresh-40 generation): 6547 unique rows before; + this lane's
        # 1280 = 7827 unique rows — zero overlap possible (this lane
        # excludes all 634 landed D2Client entries: 64 w1 + 64 widen2 +
        # 112 widen3 + 135 widen4 + 253 widen5 + 6 gated)
        r = self.reports.get("d2l6-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), 1280)
        self.assertEqual(CANONICAL["rows"], 6547)
        self.assertEqual(sum(v for k, v in CANONICAL.items()
                             if k != "rows"), CANONICAL["rows"])
        c = Counter(f["verdict"] for f in r["functions"])
        after = dict(CANONICAL)
        after["rows"] += 1280
        after["VERIFIED-IDENTICAL"] += c["pass"]
        after["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        after["RECORD-ARTIFACT"] += c["record-artifact"]
        after["INCONCLUSIVE"] += c["inconclusive"]
        after["DIVERGED"] += c["fail"]
        after["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(after["rows"], 7827)
        self.assertEqual(after["VERIFIED-IDENTICAL"], 7492)
        self.assertEqual(after["UNTRIAGED-LIVENESS"], 217)
        self.assertEqual(after["RECORD-ARTIFACT"], 35)
        self.assertEqual(after["DIVERGED"], 1)
        self.assertEqual(after["INCONCLUSIVE"], 4)
        self.assertEqual(sum(v for k, v in after.items()
                             if k != "rows"), after["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
