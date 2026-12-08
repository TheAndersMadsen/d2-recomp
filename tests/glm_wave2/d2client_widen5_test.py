#!/usr/bin/env python3
"""d2client_widen5_test.py — machinery tests for the D2Client widen round 5
lane (docs/fleet/D2CLIENT_WIDEN5.md): the d2client-widen4 NEXT — BOTH
named successor strata, each DRAINED to its pool — 253 NEW rows disjoint
from every landed D2Client family (w1 + widen2 + widen3 + widen4 + the
canonical gated sweep):

  * the wider leaf band: EVERY remaining qualifying census leaf
    (non-thunk, census-leaf rule, <= 400 insns, no float hint — the
    FLOAT strata is EXHAUSTED: widen4 landed all 7 leaf-float +
    23 non-leaf-float) — 217 rows;
  * deep-band round 3: EVERY remaining no-float, no-computed-jump
    non-leaf body in the 201-400 insn band — 36 rows.

Authored synthetic fixtures only (no game bytes, no Ghidra, no compilation
— the corpus run is the explicit opt-in documented in D2CLIENT_WIDEN5.md).
Covers:

  * the widen5 recipe on synthetic census data: the leaf drain via
    scale.select_candidates (count over the pool), the deterministic
    deep-band set, the 400-insn bound, computed-jump/thunk exclusion,
    the exhausted float strata never coming back, chained-exclude
    disjointness from a landed set, determinism;
  * the REAL export-directory facts re-checked on this lane's reflink
    sandbox (sha256 == priv, base 0x6fad0000, ordinals 10001-10004 all
    code-bearing, "QueryInterface") when present;
  * 1.14d provenance: no D2Client.dll in the 1.14d MANIFEST, zero
    patch.lst targets (live rescan when the pack is present);
  * the lifter wrapper: regenerated from the tracked gameexe-float
    template, byte-identical to the proven d2common-w2 artifact;
  * the corpus artifacts under build/glm2-d2client-widen5/ (SKIP-not-fail
    when absent): selection shapes + disjointness from ALL landed
    D2Client rows (375 w1/widen2/widen3/widen4 entries + 6 gated, gated
    read from the canonical report), prepared jsonl == selection,
    verdict table 246/5/1/1 at `--prefix 20001` (`--seed-base 0`,
    `--funcs all` pinned), zero-DIVERGED invariant + all seven non-pass
    rows classified with frozen per-seed pins, float exhaustion
    (has_float 0/253, the exact 39-op integer set, all covered inside
    VERIFIED rows), probe evidence (the doubled-budget memory-form-sub
    fail with its exact divergence line + triage suspects; the landed-
    policy x8 zero-fail invariant; the persistent xor-record RA
    witness), rerun stability x2 (verdicts AND per-seed outcomes), and
    the delta arithmetic vs the canonical corpus (6294 + 253 = 6547).

    python3 tests/glm_wave2/d2client_widen5_test.py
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

BUILD = ROOT / "build/glm2-d2client-widen5"
W1 = ROOT / "build/glm2-d2client-difftest"
W2 = ROOT / "build/glm2-d2client-widen2"
W3 = ROOT / "build/glm2-d2client-widen3"
W4 = ROOT / "build/glm2-d2client-widen4"
SANDBOX = BUILD / "sandbox/D2Client.dll"
PRIV_D2CLIENT = ROOT / "priv/game/1.14b/PC-100x/D2Client.dll"
D2CLIENT_SHA256 = (
    "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a")
ORD_BASE = 10001
CODE_ORDS = 4
MAX_INSNS = 400          # the band bound (leaves and deep bodies)
DEEP_MIN = 200           # deep band = 201..400 insns
# canonical corpus BEFORE this lane (tests/glm_wave2/
# canonical_corpus_report_test.py CANONICAL_TOTALS, refresh-39 generation):
CANONICAL = {"rows": 6294, "VERIFIED-IDENTICAL": 5997,
             "VERIFIED-DEADFLAG": 70, "ORACLE-REPLEAK": 8,
             "UNTRIAGED-LIVENESS": 184, "RECORD-ARTIFACT": 32,
             "DIVERGED": 0, "INCONCLUSIVE": 3, "UNSUPPORTED-OPS": 0}
# the landed run1 verdict table (d2l5-run, seeds 0-3, --prefix 20001):
# 246 pass + 5 UL + 1 RA + 1 INC, zero DIVERGED — see D2CLIENT_WIDEN5.md.
VERIFIED = 246
# every non-pass row, with its frozen run1 per-seed outcomes (seeds 0-3)
NONPASS = {
    0x6FAD5540: {"verdict": "record-artifact",
                 "seeds": {"0": "pass", "1": "pass", "2": "pass",
                           "3": "record-artifact"}},
    # refresh-63: the 5 fold rows re-cite under the promoted wrapper
    # (w83-ulfold/d2client-widen5-r1/r2, x2) — 4 VD + 1 RA, 8 seeds
    0x6FB56920: {"verdict": "record-artifact",
                 "seeds": {"0": "pass", "1": "pass-deadflag",
                           "2": "record-artifact",
                           "3": "pass-deadflag", "4": "pass-deadflag",
                           "5": "pass-deadflag", "6": "pass",
                           "7": "pass"}},
    0x6FB22280: {"verdict": "pass-deadflag",
                 "seeds": {"0": "inconclusive", "1": "pass-deadflag",
                           "2": "pass-deadflag", "3": "pass-deadflag",
                           "4": "pass-deadflag", "5": "pass-deadflag",
                           "6": "inconclusive",
                           "7": "pass-deadflag"}},
    0x6FB86DF0: {"verdict": "pass-deadflag",
                 "seeds": {"0": "pass", "1": "pass", "2": "pass",
                           "3": "pass-deadflag", "4": "pass", "5": "pass",
                           "6": "pass", "7": "pass"}},
    0x6FB65F80: {"verdict": "pass-deadflag",
                 "seeds": {"0": "pass", "1": "inconclusive",
                           "2": "pass-deadflag", "3": "pass", "4": "pass",
                           "5": "pass-deadflag", "6": "pass",
                           "7": "pass"}},
    0x6FB9AF30: {"verdict": "pass-deadflag",
                 "seeds": {"0": "pass-deadflag", "1": "pass",
                           "2": "pass-deadflag", "3": "pass-deadflag",
                           "4": "pass-deadflag", "5": "pass-deadflag",
                           "6": "pass-deadflag",
                           "7": "pass-deadflag"}},
    0x6FB21640: {"verdict": "inconclusive",
                 "seeds": {"0": "inconclusive", "1": "inconclusive",
                           "2": "inconclusive", "3": "inconclusive"}},
}
# probes (frozen): the doubled-budget x8 @40001 fail on 0x6fb86df0 s3 —
# a MEMORY-form sub producer (uncovered by FLAG_POLICY.md, policy inert,
# the guard keeps the plain fail); and the xor-record RA witness on
# 0x6fb56920 s2, stable at BOTH prefixes
PROBE_FAIL_ENTRY = 0x6FB86DF0
PROBE_FAIL_WHY = ("prefix divergence: after 0x6fb86e4b: PF: expected 0 "
                  "got 1; SF: expected 0 got 1")
PROBE_FAIL_SUSPECTS = "fail: sub -> PF,SF [INT_AND,INT_EQUAL,INT_SLESS]"
PROBE_RA_ENTRY = 0x6FB56920
PROBE_RA_SEED = "2"
PROBE_RA_WITNESS = (
    "lifted flag record after 0x6fb56986 (xor) is UNSAT for its own "
    "operand images: PF: image requires 1, record claims 0; ZF: image "
    "requires 1, record claims 0")
INTEGER_OPS = 39         # distinct ops in this slice's p-code (zero float)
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
    """EVERY landed D2Client row: w1 + widen2 + widen3 + widen4 + gated."""
    ex = hexset(W1 / "all_entries.txt") | hexset(W2 / "all_entries.txt")
    if (W3 / "all_entries.txt").exists():
        ex |= hexset(W3 / "all_entries.txt")
    if (W4 / "all_entries.txt").exists():
        ex |= hexset(W4 / "all_entries.txt")
    gated = json.loads((W2 / "gated-probe" / "report.json").read_text())
    return ex | {f["entry"] for f in gated["functions"]}


def widen5(cen: dict, exclude: set[int]):
    """The widen5 recipe: the leaf stratum via scale.select_candidates
    with the count OVER the pool (drains it; no float slots — the float
    strata is exhausted) + the deterministic remaining deep-band set."""
    sel = scale.select_candidates(cen, 400, MAX_INSNS, False, 0,
                                  exclude, 0, 0)
    by = {f["entry"]: f for f in cen["functions"]}
    leaf = sel["entries"]
    assert all(by[e]["leaf"] for e in leaf)
    assert len(leaf) == sel["pool"]
    chosen = set(leaf) | exclude
    deep = sorted(f["entry"] for f in cen["functions"]
                  if not f["thunk"] and not f["leaf"] and not f["float_insn"]
                  and not f["computed_jump"] and f["insns"] <= MAX_INSNS
                  and f["insns"] > DEEP_MIN and f["entry"] not in chosen)
    return sel, leaf, deep


class SelectionRecipeTest(unittest.TestCase):
    """The widen5 recipe on synthetic census data."""

    @staticmethod
    def _cen():
        fns = []
        for i in range(60):                       # leaves 4..181 insns
            fns.append(cfn(0x6FAD1000 + 0x20 * i, 4 + 3 * i))
        for i in range(10):                       # FLOAT leaves: exhausted
            fns.append(cfn(0x6FAD9000 + 0x20 * i, 10 + i, float_insn=2))
        for i in range(40):                       # non-leaves 6..200
            fns.append(cfn(0x6FB10000 + 0x20 * i, 6 + 2 * i, leaf=False))
        for i in range(20):                       # DEEP band 201..400
            fns.append(cfn(0x6FB40000 + 0x20 * i, 201 + 4 * i, leaf=False))
        for i in range(6):                        # deep FLOAT: exhausted
            fns.append(cfn(0x6FB60000 + 0x20 * i, 210 + i, leaf=False,
                           float_insn=3))
        fns.append(cfn(0x6FB30000, 300, leaf=False,
                       computed_jump=True))       # must stay out
        fns.append(cfn(0x6FB30020, 401, leaf=False))  # over the bound
        fns.append(cfn(0x6FB30040, 250, leaf=False, float_insn=1,
                       computed_jump=True))       # float + comp jump: out
        fns.append(cfn(0x6FB30060, 50, thunk=True, leaf=False,
                       float_insn=1))             # thunks stay out
        return {"functions": fns}                 # the census export shape

    def test_drain_shapes_bounds_and_exclusion(self):
        cen = self._cen()
        landed = {0x6FAD1000 + 0x20 * i for i in (0, 1)}
        sel, leaf, deep = widen5(cen, landed)
        by = {f["entry"]: f for f in cen["functions"]}
        self.assertEqual(len(leaf), 58)           # 60 - 2 landed (no float)
        self.assertEqual(len(deep), 20)           # every deep body
        self.assertEqual(sel["nonleaf_picked"], 0)  # nonleaf reserve unused
        self.assertEqual(sel["entries"], leaf)    # entries == the leaf drain
        self.assertEqual(sel["float_pool"], 10)   # pool exists, untouched
        self.assertEqual(sel["nonleaf_float_pool"], 6)
        for e in leaf + deep:
            f = by[e]
            self.assertFalse(f["thunk"])
            self.assertFalse(f["float_insn"])     # exhausted strata stay out
            self.assertLessEqual(f["insns"], MAX_INSNS)
            if not f["leaf"]:
                self.assertFalse(f["computed_jump"])
                self.assertGreater(f["insns"], DEEP_MIN)
        self.assertFalse(set(leaf) & set(deep))
        self.assertFalse((set(leaf) | set(deep)) & landed)
        self.assertEqual(sel["excluded"], len(landed))

    def test_deterministic(self):
        cen = self._cen()
        ex = {0x6FAD1000}
        self.assertEqual(widen5(cen, ex), widen5(cen, ex))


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
            "gfc_w5", ROOT / "tests/glm_wave2/gameexe_float_corpus_test.py")
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        regenerated = m.write_wrapper(
            ROOT / "build/glm2-d2client-widen5/.wrapper_check.tmp")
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
            f"pcodelift_fp80_ut5_{time.time_ns()}", p)
        mod = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        float_fn = {"ops": [{"op": "FLOAT_ADD"}, {"op": "COPY"}]}
        int_fn = {"ops": [{"op": "INT_ADD"}, {"op": "STORE"}]}
        self.assertTrue(mod.is_float_fn(float_fn))
        self.assertFalse(mod.is_float_fn(int_fn))


class Widen5ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("d2l5-run", "d2l5-run2"):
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
        self.assertEqual(len(sel), 253)
        leaf = hexset(BUILD / "d2l5_leaf.txt")
        deep = hexset(BUILD / "d2l5_deep.txt")
        self.assertEqual(len(leaf), 217)
        self.assertEqual(len(deep), 36)
        groups = [leaf, deep]
        union: set[int] = set()
        for g in groups:
            self.assertFalse(union & g)
            union |= g
        self.assertEqual(union, sel)
        # disjoint from EVERY landed D2Client row (w1 + widen2 + widen3
        # + widen4 + the canonical gated sweep)
        landed = landed_entries()
        self.assertEqual(len(landed), 381)
        self.assertFalse(sel & landed)
        # and the frozen selection.json agrees
        jsel = json.loads((BUILD / "selection.json").read_text())
        self.assertEqual({int(x, 16) for x in jsel["entries"]}, sel)
        self.assertEqual(jsel["pools"]["excluded_landed"], 381)
        self.assertEqual(jsel["pools"]["float_pool"], 0)

    def test_prepared_jsonl_matches_selection(self):
        j = BUILD / "d2client" / "d2client_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l.strip()]
        self.assertEqual({f["entry"] for f in fns}, sel)

    def test_verdict_table_and_prefix_policy(self):
        r = self.reports.get("d2l5-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), 253)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        self.assertEqual(r["meta"]["seed_base"], 0)
        self.assertEqual(r["meta"]["funcs"], "all")
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(c["pass"], VERIFIED)
        # refresh-63: the 5 UL rows fold (4 VD + 1 RA)
        self.assertEqual(c["untriaged-liveness"], 0)
        self.assertEqual(c["pass-deadflag"], 4)
        self.assertEqual(c["record-artifact"], 2)
        self.assertEqual(c["inconclusive"], 1)
        # no fail/flags/lift-trap/lift-error/compile-error/driver-error/
        # pass-prefix rows at all
        for verdict in ("fail", "flags", "lift-trap", "lift-error",
                        "compile-error", "driver-error", "pass-prefix"):
            self.assertEqual(c[verdict], 0, verdict)
        # zero UNSUPPORTED-OPS: no static traps anywhere
        for f in r["functions"]:
            self.assertEqual(f["lift"].get("static_traps"), {})

    def test_zero_diverged_and_nonpass_classified(self):
        r = self.reports.get("d2l5-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual([f["entry"] for f in r["functions"]
                          if f["verdict"] == "fail"], [])
        by = {f["entry"]: f for f in r["functions"]}
        # the non-pass set is EXACTLY the seven named rows, each with its
        # frozen verdict + per-seed outcome pins
        for entry, pins in NONPASS.items():
            self.assertIn(entry, by)
            self.assertEqual(by[entry]["verdict"], pins["verdict"], hex(entry))
            outs = {k: v["outcome"] for k, v in by[entry]["seeds"].items()}
            self.assertEqual(outs, pins["seeds"], hex(entry))
        self.assertEqual({f["entry"] for f in r["functions"]
                          if f["verdict"] != "pass"}, set(NONPASS))

    def test_record_artifact_witnesses(self):
        # the two proven record-artifact seeds carry the exact UNSAT
        # flag witnesses (FLAG_POLICY.md): 0x6fad5540 s3 (sub @ entry,
        # ZF) and 0x6fb56920 s2 (xor, PF+ZF)
        r = self.reports.get("d2l5-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        w1 = by[0x6FAD5540]["seeds"]["3"]["why"]
        self.assertIn("record after 0x6fad5540 (sub) is UNSAT", w1)
        self.assertIn("ZF: image requires 0, record claims 1", w1)
        w2 = by[PROBE_RA_ENTRY]["seeds"][PROBE_RA_SEED]["why"]
        self.assertIn("record after 0x6fb56986 (xor) is UNSAT", w2)
        self.assertIn("PF: image requires 1, record claims 0", w2)
        self.assertIn("ZF: image requires 1, record claims 0", w2)
        log = BUILD / "d2l5-run" / "artifact-log.jsonl"
        entries = [json.loads(l) for l in log.read_text().splitlines()
                   if l.strip()]
        self.assertEqual(sorted((e["entry"], e["seed"]) for e in entries),
                         [(0x6FAD5540, 3), (0x6FB56920, 2)])

    def test_float_strata_exhausted_and_ops_covered(self):
        # the float strata is EXHAUSTED (widen4): zero float-class ops in
        # this slice's p-code, zero has_float rows — and the full 39-op
        # integer set is exercised INSIDE VERIFIED rows
        r = self.reports.get("d2l5-run")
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
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        uncovered = [op for op, es in sorted(ops.items())
                     if not (es & verified)]
        self.assertEqual(uncovered, [])
        by = {f["entry"]: f for f in r["functions"]}
        self.assertEqual(sum(bool(by[f["entry"]]["has_float"])
                             for f in fns), 0)

    def test_probe_landed_policy_stability_x8(self):
        # under the LANDED policy (--prefix 20001) all 56 seeds across
        # the 7 non-pass rows stay in {pass, untriaged-liveness,
        # record-artifact, inconclusive} — zero fail at any seed; both
        # RA witnesses persist (0x6fad5540 s3, 0x6fb56920 s2)
        p = BUILD / "probe-seeds8-pfx20001" / "report.json"
        if not p.exists():
            self.skipTest("no pfx20001 probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 20001)
        self.assertEqual(len(prob["functions"]), 7)
        outcomes: set[str] = set()
        ras = []
        for f in prob["functions"]:
            outcomes |= {v["outcome"] for v in f["seeds"].values()}
            for k, v in f["seeds"].items():
                if v["outcome"] == "record-artifact":
                    ras.append((f["entry"], k))
        self.assertEqual(outcomes -
                         {"pass", "untriaged-liveness", "record-artifact",
                          "inconclusive"}, set())
        self.assertEqual(sorted(ras), [(0x6FAD5540, "3"),
                                       (PROBE_RA_ENTRY, PROBE_RA_SEED)])

    def test_probe_doubled_budget_memory_form_fail(self):
        # x8 @40001 (doubled budget): 0x6fb86df0 s3 FAILS — "prefix
        # divergence: after 0x6fb86e4b: PF: expected 0 got 1; SF:
        # expected 0 got 1" — the producer is a MEMORY-form sub
        # (ecx,[esp+0x2c]), an UNCOVERED class in FLAG_POLICY.md: the
        # policy is inert, the guard keeps the plain fail; 7/8 seeds
        # pass. The xor-record RA witness on 0x6fb56920 s2 PERSISTS.
        # The same seed is §11 UL at the landed policy — the stale-image
        # window that re-converged within 20001 insns stops
        # re-converging by 40001.
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(prob["meta"]["seeds"], 8)
        self.assertEqual(prob["meta"]["prefix"], 40001)
        self.assertEqual({f["entry"] for f in prob["functions"]},
                         set(NONPASS))
        by = {f["entry"]: f for f in prob["functions"]}
        outs = {k: v["outcome"] for k, v in
                by[PROBE_FAIL_ENTRY]["seeds"].items()}
        self.assertEqual(outs,
                         {"0": "pass", "1": "pass", "2": "pass", "3": "fail",
                          "4": "pass", "5": "pass", "6": "pass",
                          "7": "pass"})
        self.assertEqual(by[PROBE_FAIL_ENTRY]["seeds"]["3"]["why"],
                         PROBE_FAIL_WHY)
        self.assertEqual(by[PROBE_FAIL_ENTRY]["verdict"], "fail")
        # the triage log names the producer class + suspect ops
        tlog = BUILD / "probe_6fb86df0_triage.log"
        if tlog.exists():
            self.assertIn(PROBE_FAIL_SUSPECTS, tlog.read_text())
        w = by[PROBE_RA_ENTRY]["seeds"][PROBE_RA_SEED]["why"]
        self.assertIn("record after 0x6fb56986 (xor) is UNSAT", w)
        # zero other fails anywhere in the probe
        for e, f in by.items():
            if e != PROBE_FAIL_ENTRY:
                self.assertNotEqual(f["verdict"], "fail", hex(e))

    def test_rerun_stable_x2(self):
        if len(self.reports) < 2:
            self.skipTest("rerun report missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["d2l5-run"])
        self.assertEqual(len(s1), 253)
        # refresh-63: the cited run carries the wrapper fold in-place;
        # run2 stays the frozen pre-fold generation
        s2 = snap(self.reports["d2l5-run2"])
        moved = {e for e in s1 if s1[e] != s2.get(e)}
        self.assertEqual(moved, {0x6FB22280, 0x6FB56920, 0x6FB65F80,
                                 0x6FB86DF0, 0x6FB9AF30})
        for e in moved:
            self.assertEqual(s2[e][0], "untriaged-liveness", hex(e))
            self.assertIn(s1[e][0], ("pass-deadflag", "record-artifact"),
                          hex(e))
        self.assertEqual({e: v for e, v in s1.items() if e not in moved},
                         {e: v for e, v in s2.items() if e not in moved},
                         "x2 identity off the fold")

    def test_combined_delta(self):
        # delta vs the canonical corpus (CANONICAL_TOTALS, refresh-39
        # generation): 6294 unique rows before; + this lane's 253 =
        # 6547 unique rows — zero overlap possible (this lane excludes
        # all 381 landed D2Client entries: 64 w1 + 64 widen2 + 112
        # widen3 + 135 widen4 + 6 gated)
        r = self.reports.get("d2l5-run")
        if r is None:
            self.skipTest("no run report (run not done)")
        self.assertEqual(len(r["functions"]), 253)
        self.assertEqual(CANONICAL["rows"], 6294)
        self.assertEqual(sum(v for k, v in CANONICAL.items()
                             if k != "rows"), CANONICAL["rows"])
        c = Counter(f["verdict"] for f in r["functions"])
        after = dict(CANONICAL)
        after["rows"] += 253
        after["VERIFIED-IDENTICAL"] += c["pass"]
        # refresh-63: the fold adds the VD column to this delta
        after["VERIFIED-DEADFLAG"] = (after.get("VERIFIED-DEADFLAG", 0)
                                      + c["pass-deadflag"])
        after["UNTRIAGED-LIVENESS"] += c["untriaged-liveness"]
        after["RECORD-ARTIFACT"] += c["record-artifact"]
        after["INCONCLUSIVE"] += c["inconclusive"]
        after["DIVERGED"] += c["fail"]
        after["UNSUPPORTED-OPS"] += c["lift-trap"]
        self.assertEqual(after["rows"], 6547)
        self.assertEqual(after["VERIFIED-IDENTICAL"], 6243)
        # refresh-63: the fold moves the 5 UL rows (4 VD + 1 RA)
        self.assertEqual(after["UNTRIAGED-LIVENESS"], 184)
        self.assertEqual(after["RECORD-ARTIFACT"], 34)
        self.assertEqual(after["INCONCLUSIVE"], 4)
        self.assertEqual(after["DIVERGED"], 0)
        self.assertEqual(sum(v for k, v in after.items()
                             if k != "rows"), after["rows"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
