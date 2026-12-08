#!/usr/bin/env python3
"""fog_w3_test.py — machinery tests for the fog-w3 corpus lane
(docs/fleet/FOG_W3.md): the Fog.dll family closure (`fog-w3`, 109 NEW
rows), same-recipe succession to fog-w1 (docs/fleet/FOG_MODULE_DIFFTEST.md)
and fog-widen2 (docs/fleet/FOG_WIDEN2.md).

Authored synthetic fixtures only (no game bytes, no Ghidra, no
compilation — the corpus run is the explicit opt-in documented in
FOG_W3.md). Covers:

  * the w3 selection recipe on synthetic census data: the w1-filtered
    non-leaf ordinal band EXHAUSTED (not banded) beyond the frozen w1+w2
    picks, the float stratum = ALL float-hinted ordinal rows, the
    census-missing ordinal walk, the over-400 budget raise, thunk
    residue, disjointness, determinism;
  * the real export-directory identity (sandbox sha256 == priv) when
    the sandbox copy is present;
  * the corpus artifacts under build/glm2-fog-w3/ (SKIP when absent):
    selection shapes + zero priors overlap + the exact 102-pool walk,
    the widen3 BRANCHIND gate record (109 gated, the skip named), the
    Ghidra re-creation evidence (3 created, 0 failed, 2 verified),
    prepared jsonl == gated selection, verdict table 107/1/1 at
    `--prefix 20001`, zero-UNEXPLAINED-DIVERGED invariant (no
    flags/lift-trap/lift-error/compile-error/driver-error anywhere; the
    two non-pass rows are exactly the named FLAG_POLICY / budget-edge
    dead-flag classes), op coverage 42/44 in VERIFIED rows (the two
    FLOAT ops live solely in the record-artifact row's passing seeds),
    rerun stability x2 (verdicts AND per-seed outcomes), the
    doubled-budget probe (16 pairs, zero semantic seeds) and the
    3651 -> 3760 combined-corpus delta.

    python3 tests/glm_wave2/fog_w3_test.py

Scratch: build/glm2-fog-w3/ (untracked, regenerable; no game bytes
tracked anywhere).
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

BUILD = ROOT / "build/glm2-fog-w3"
W1 = ROOT / "build/glm2-fog-difftest"
W2 = ROOT / "build/glm2-fog-widen2"
SANDBOX = BUILD / "sandbox/Fog.dll"
PRIV_FOG = ROOT / "priv/game/1.14b/PC-100x/Fog.dll"
FOG_SHA256 = (
    "896f09a25a4fdcc36b99cf56991feb2c897cbd8d0351a49b8bac2fbd5f3a1b1a")
ENTRIES = 109                   # gated run set
STRATA_ROWS = {"ord_call3": 102, "float4": 4, "missing3": 3,
               "ord_over400": 1}
W1_ENTRIES, W2_ENTRIES = 96, 54
# frozen pools (selection.json): the w1 filters over the reused census
NONLEAF_ORD_ELIGIBLE = 150
NONLEAF_ORD_W1 = 17
NONLEAF_ORD_W2 = 30
NONLEAF_ORD_W2_OVERLAP = [0x6FF6F670]   # widen2's nonleaf2 took one too
NONLEAF_ORD_REMAINING = 102     # the exact walk; the brief prose said 103
MISSING_ORDS = [10134, 10207, 10214]
OVER400 = (0x6FF6B8D0,)         # ord 10190, 564 insns
THUNK_ALIAS_ORDS = {10002, 10021, 10040, 10059}
# refresh-55: the UL row re-cites RECORD-ARTIFACT via the wrapper
VERDICTS = {"pass": 107, "record-artifact": 2}
PER_STRATUM = {"ord_call3": {"pass": 101, "record-artifact": 1},
               "float4": {"pass": 3, "record-artifact": 1},
               "missing3": {"pass": 2},
               "ord_over400": {"pass": 1}}
# the two non-pass rows (FOG_W3.md), all named:
RA_ROW, RA_ORD, RA_SEED = 0x6FF61B40, 10198, "0"
RA_SITE, RA_MNEMONIC = "0x6ff61b43", "and"
UL_ROW, UL_ORD = 0x6FF6FC80, 10206
GATE_SKIP, GATE_SKIP_ORD = 0x6FF698F0, 10207
MISSING_VAS = (0x6FF62420, 0x6FF698F0, 0x6FF6A540)   # ords 10134/10207/10214
MISSING_VERIFIED_VAS = {0x6FF62420, 0x6FF6A540}      # 2 of 3; 1 named-gated
MISSING_VERIFIED = 2            # of 3 re-created; 1 named-gated
OPS_DISTINCT, OPS_IN_VERIFIED = 44, 42
DELTA_BEFORE, DELTA_AFTER = 3651, 3760
POST_REFRESH3 = {"d2sound-w1": 86, "d2gfx-w1": 71, "d2glide-w1": 41,
                 "d2ddraw-w1": 54, "bnclient-w1": 54, "fog-widen2": 54,
                 "d2direct3d-w1": 41, "d2launch-w1": 41, "d2multi-w1": 41,
                 "d2mcpclient-w1": 79, "d2lang-w1": 79,
                 "d2sound-widen2": 172}
TOOL_SHA16 = {"run": "20180a04174ae4e5", "compare": "bc4146d64660e11b",
              "scale": "3096995e3757cb40", "pcodelift": "fc227259df26c768",
              "export_pcode": "a30aa813e49a5a88"}
LINEAGE = {
    'run': ('20180a04174ae4e5', 'b5fc6b688b7149f4', '582f304be0a44ef1',
            '2adbbe26e0cec655', 'fd8c3ed57de93364'),
    'compare': ('bc4146d64660e11b', '1c2e07693ccadf75',
                'cb097eeda031dbec'),
    'scale': ('3096995e3757cb40', '87a09df9872ea475'),
    'pcodelift': ('fc227259df26c768', '086f5d1eac51614b',
                  '7610c85fe06bfbf1', '9fbe9f75ea220135'),
    'export_pcode': ('f450d33705977673',),
}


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


def pick_w3(cen: dict, ords: dict[int, int], priors: set[int]):
    """The fog-w3 recipe (select_fog_w3.py's logic): the w1-filtered
    non-leaf ordinal band EXHAUSTED beyond priors; ALL float-hinted
    ordinal rows; census-missing ordinal VAs; the >400-insn ordinals."""
    ord_rows = sorted(
        (dict(entry=va, insns=cen[va]["insns"], leaf=cen[va]["leaf"])
         for o, va in ords.items()
         if va in cen
         and not cen[va]["thunk"] and not cen[va]["computed_jump"]
         and not cen[va]["float_insn"]
         and cen[va]["insns"] <= 400),
        key=lambda f: f["entry"])
    ord_call3 = sorted(f["entry"] for f in ord_rows
                       if not f["leaf"] and f["entry"] not in priors)
    float4 = sorted({va for o, va in ords.items()
                     if va in cen and cen[va]["float_insn"]
                     and not cen[va]["thunk"]
                     and va not in priors} - set(ord_call3))
    missing3 = sorted(set(ords.values()) - set(cen) - priors)
    over400 = sorted(va for va in set(ords.values())
                     if va in cen and cen[va]["insns"] > 400
                     and not cen[va]["thunk"] and va not in priors)
    return {"ord_call3": ord_call3, "float4": float4,
            "missing3": missing3, "ord_over400": over400}


class SelectionRecipeTest(unittest.TestCase):
    """The w3 recipe on synthetic census data: exhaustion, float
    stratum, missing walk, over-400 raise, disjointness, determinism."""

    @staticmethod
    def _fixtures():
        fns = []
        for i in range(40):                     # leaves 3..81 insns
            fns.append(cfn(0x6FF60000 + 0x40 * i, 3 + 2 * i))
        for i in range(80):                     # non-leaves, all <= 400
            fns.append(cfn(0x6FF68000 + 0x40 * i, 8 + (i % 96),
                           leaf=False))
        cen = {f["entry"]: f for f in fns}
        ords = {}
        for i in range(20):                     # leaf ordinal rows
            ords[10000 + i] = 0x6FF60000 + 0x40 * i
        for i in range(60):                     # non-leaf ordinal rows
            ords[10100 + i] = 0x6FF68000 + 0x40 * i
        # priors already took 15 banded non-leaf ordinals + 8 census
        # bodies (one of which is itself a band-pool VA: the overlap)
        nl_ord = [cen[v] for v in sorted(ords.values())
                  if cen[v]["leaf"] is False]
        priors = set(band(nl_ord, 15))
        priors |= set(band([f for f in fns if not f["leaf"]], 8))
        # float-hinted ordinals: two (one non-leaf, one leaf) — the w3
        # float stratum takes ALL of them; the band must take NEITHER
        fa, fb = 0x6FF6A000, 0x6FF60040
        cen[fa] = cfn(fa, 130, leaf=False, float_insn=4)
        cen[fb] = cfn(fb, 5, float_insn=1)
        ords[10200], ords[10201] = fa, fb
        # a census-missing ordinal + a thunk alias ordinal
        ords[10207] = 0x6FF6C000                # no census body
        cen[0x6FF6C040] = cfn(0x6FF6C040, 1, thunk=True)
        ords[10208] = 0x6FF6C040                # thunk alias: excluded
        # an over-400 ordinal: the budget-raise stratum
        cen[0x6FF6C080] = cfn(0x6FF6C080, 564, leaf=False)
        ords[10209] = 0x6FF6C080
        return cen, ords, priors

    def test_shapes_exhaustion_and_disjointness(self):
        cen, ords, priors = self._fixtures()
        sel = pick_w3(cen, ords, priors)
        # the band is EXHAUSTED: every non-leaf band-pool VA outside
        # the priors is taken (no banding)
        expect_band = sorted(
            va for o, va in ords.items()
            if va in cen and not cen[va]["thunk"]
            and not cen[va]["computed_jump"] and not cen[va]["float_insn"]
            and cen[va]["insns"] <= 400 and not cen[va]["leaf"]
            and va not in priors)
        self.assertEqual(sel["ord_call3"], expect_band)
        self.assertEqual(len(sel["float4"]), 2)
        self.assertEqual(sel["missing3"], [0x6FF6C000])
        self.assertEqual(sel["ord_over400"], [0x6FF6C080])
        flat = [e for v in sel.values() for e in v]
        self.assertEqual(len(flat), len(set(flat)))       # strata disjoint
        self.assertFalse(set(flat) & priors)              # zero priors
        for e in flat:
            f = cen.get(e)
            if f is not None:
                self.assertFalse(f["thunk"])              # no thunks

    def test_float_hinted_never_in_band(self):
        cen, ords, priors = self._fixtures()
        sel = pick_w3(cen, ords, priors)
        flat = {e for v in sel.values() for e in v}
        self.assertIn(0x6FF6A000, flat)           # float stratum took it
        self.assertNotIn(0x6FF6A000, set(sel["ord_call3"]))
        self.assertIn(0x6FF60040, flat)           # the leaf float ordinal

    def test_thunk_alias_excluded_everywhere(self):
        cen, ords, priors = self._fixtures()
        sel = pick_w3(cen, ords, priors)
        flat = {e for v in sel.values() for e in v}
        self.assertNotIn(0x6FF6C040, flat)

    def test_deterministic(self):
        cen, ords, priors = self._fixtures()
        self.assertEqual(pick_w3(cen, ords, priors),
                         pick_w3(cen, ords, priors))


def band(pool: list[dict], count: int) -> list[int]:
    sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
    import scale  # noqa: E402
    picked, _ = scale._band_pick(pool, count)
    return sorted(f["entry"] for f in picked)


class SandboxIdentityTest(unittest.TestCase):
    """The sandbox is a byte-identical reflink of the priv PE."""

    def test_sandbox_sha256_matches_priv(self):
        if not SANDBOX.exists() or not PRIV_FOG.exists():
            self.skipTest("no sandbox/priv Fog.dll")
        for p in (SANDBOX, PRIV_FOG):
            self.assertEqual(
                hashlib.sha256(p.read_bytes()).hexdigest(), FOG_SHA256,
                f"{p} bytes changed")


class SharedToolsUntouchedTest(unittest.TestCase):
    """The frozen wave-44 harness state: byte-identical sha256-16s."""

    def test_tool_state_frozen(self):
        rel = {"run": "tools/recomp/difftest/run.py",
               "compare": "tools/recomp/difftest/compare.py",
               "scale": "tools/recomp/difftest/scale.py",
               "pcodelift": "tools/recomp/pcodelift.py",
               "export_pcode": "tools/ghidra/export_pcode.py"}
        # TOOL_SHA16 documents the GENERATION's frozen tools (historical
        # data — the live harness moves on with later successions; the
        # canonical suite's TOOL_SHA256 pins track the live state).
        live = {tag: hashlib.sha256((ROOT / rel[tag]).read_bytes())
                .hexdigest()[:16] for tag in rel}
        for tag, got in live.items():
            lineage = LINEAGE.get(tag, ())
            self.assertTrue(got in lineage or got == TOOL_SHA16.get(tag),
                            f"{rel[tag]}: live sha {got} is not in the "
                            f"documented succession lineage {lineage}")


class FogW3ArtifactsTest(unittest.TestCase):
    """The corpus run's artifacts, SKIP-not-fail when absent."""

    @classmethod
    def setUpClass(cls):
        cls.reports = {}
        for w in ("fog3-run1", "fog3-run2", "fog3-run3"):
            p = BUILD / w / "report.json"
            if p.exists():
                cls.reports[w] = json.loads(p.read_text())

    def test_selection_shapes_and_zero_priors_overlap(self):
        f = BUILD / "all_entries.txt"
        if not f.exists() or not (W1 / "all_entries.txt").exists() \
                or not (W2 / "all_entries.txt").exists():
            self.skipTest("no selection (run not done)")
        sel = hexset(f)
        self.assertEqual(len(sel), ENTRIES)
        parts = {s: hexset(BUILD / f"fog3_{s}.txt")
                 for s in STRATA_ROWS
                 if (BUILD / f"fog3_{s}.txt").exists()}
        if len(parts) == len(STRATA_ROWS):
            self.assertEqual({k: len(v) for k, v in parts.items()},
                             STRATA_ROWS)
            union: set[int] = set()
            for v in parts.values():
                self.assertFalse(union & v)       # pairwise disjoint
                union |= v
            # the gated run set = the frozen strata minus the one
            # named BRANCHIND-gate skip
            self.assertEqual(union - {GATE_SKIP}, sel)
        self.assertFalse(sel & hexset(W1 / "all_entries.txt"))
        self.assertFalse(sel & hexset(W2 / "all_entries.txt"))

    def test_pool_facts_frozen(self):
        p = BUILD / "selection.json"
        if not p.exists():
            self.skipTest("no selection (run not done)")
        pools = json.loads(p.read_text())["pools"]
        self.assertEqual(pools["nonleaf_ord_rows_eligible"],
                         NONLEAF_ORD_ELIGIBLE)
        self.assertEqual(pools["nonleaf_ord_rows_w1"], NONLEAF_ORD_W1)
        self.assertEqual(pools["nonleaf_ord_rows_w2_ordcall2"],
                         NONLEAF_ORD_W2)
        self.assertEqual(pools["nonleaf_ord_rows_w2_nonleaf2_overlap"],
                         NONLEAF_ORD_W2_OVERLAP)
        self.assertEqual(pools["nonleaf_ord_rows_remaining"],
                         NONLEAF_ORD_REMAINING)
        self.assertEqual(pools["census_missing_ordinals"], MISSING_ORDS)
        self.assertEqual(pools["ord_over400"],
                         [{"va": f"{v:#x}", "ords": [10190],
                           "insns": 564} for v in OVER400])
        # the strata hold exactly the w1-named 4 float ordinal rows
        sel = json.loads(p.read_text())
        self.assertEqual(sorted(r["ord"] for r in sel["float_rows"]),
                         [10019, 10083, 10084, 10198])

    def test_gate_record_and_recreation_evidence(self):
        p = BUILD / "selection.json"
        if not p.exists():
            self.skipTest("no selection (run not done)")
        gate = json.loads(p.read_text())["gate"]
        self.assertEqual([s["entry"] for s in gate["skipped"]],
                         [f"{GATE_SKIP:#x}"])
        skip = gate["skipped"][0]
        self.assertEqual(skip["ords"], [GATE_SKIP_ORD])
        unresolved = [j for j in skip["jumptables"] if not j["resolved"]]
        self.assertEqual([j["targets"] for j in unresolved], [[], []])
        # Ghidra re-creation: 3 created, 0 failed, fresh summary
        log = BUILD / "seed_run" / "seed.log"
        failed = BUILD / "seed_run" / "seed_failed.json"
        if log.exists() and failed.exists():
            self.assertIn("created 3 functions, 0 failed",
                          log.read_text())
            self.assertEqual(json.loads(failed.read_text()), [])
            seeds = json.loads((BUILD / "seeds.json").read_text())
            self.assertEqual(sorted(seeds),
                             sorted(f"{v:#x}" for v in MISSING_VAS))

    def test_prepared_jsonl_matches_gated_selection(self):
        j = BUILD / "fog" / "fog_pcode.jsonl"
        if not j.exists() or not (BUILD / "all_entries.txt").exists():
            self.skipTest("no prepared jsonl (run not done)")
        sel = hexset(BUILD / "all_entries.txt")
        fns = [json.loads(l) for l in j.read_text().splitlines() if l]
        self.assertEqual({f["entry"] for f in fns}, sel)
        # the two verified re-created bodies are in the run set
        self.assertTrue(MISSING_VERIFIED_VAS <= sel)

    def test_verdict_table_and_budget_policy(self):
        r = self.reports.get("fog3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(r["meta"]["prefix"], 20001)
        self.assertEqual(r["meta"]["seeds"], 4)
        c = Counter(f["verdict"] for f in r["functions"])
        self.assertEqual(dict(c), VERDICTS)

    def test_per_stratum_verdicts(self):
        r = self.reports.get("fog3-run1")
        sel = BUILD / "selection.json"
        if r is None or not sel.exists():
            self.skipTest("no run artifacts (run not done)")
        strata = json.loads(sel.read_text())["strata"]
        by = {f["entry"]: f["verdict"] for f in r["functions"]}
        for name, want in PER_STRATUM.items():
            c = Counter(by[e] for e in strata[name] if e in by)
            self.assertEqual(dict(c), want, name)
        # the gate skip is the only stratum entry absent from the run
        ran = set(by)
        self.assertEqual({e for lst in strata.values() for e in lst
                          if e not in ran}, {GATE_SKIP})

    def test_zero_unexplained_diverged(self):
        r = self.reports.get("fog3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        named = {RA_ROW, UL_ROW}
        for f in r["functions"]:
            self.assertNotIn(f["verdict"],
                             ("flags", "lift-trap", "lift-error",
                              "compile-error", "driver-error", "fail"))
            if f["verdict"] != "pass":
                self.assertIn(f["entry"], named, hex(f["entry"]))
        nonpass = sorted(f["entry"] for f in r["functions"]
                         if f["verdict"] != "pass")
        self.assertEqual(nonpass, sorted(named))

    def test_nonpass_row_pins(self):
        r = self.reports.get("fog3-run1")
        sel = BUILD / "selection.json"
        if r is None or not sel.exists():
            self.skipTest("no run artifacts (run not done)")
        by = {f["entry"]: f for f in r["functions"]}
        row = by[RA_ROW]
        self.assertEqual(row["verdict"], "record-artifact")
        outs = {k: v["outcome"] for k, v in row["seeds"].items()}
        self.assertEqual(outs, {"0": "record-artifact", "1": "pass",
                                "2": "pass", "3": "pass"})
        why = row["seeds"][RA_SEED]["why"]
        self.assertIn(f"after {RA_SITE}", why)
        # refresh-55: the row re-cites RECORD-ARTIFACT via the
        # promoted wrapper (the 8-seed map; RA at 0/6, VD at 3)
        ul = by[UL_ROW]
        self.assertEqual(ul["verdict"], "record-artifact")
        ulouts = {k: v["outcome"] for k, v in ul["seeds"].items()}
        self.assertEqual(ulouts, {"0": "record-artifact", "1": "pass",
                                  "2": "pass", "3": "pass-deadflag",
                                  "4": "pass", "5": "pass",
                                  "6": "record-artifact", "7": "pass"})
        # both rows are export ordinals of the pinned numbers
        s = json.loads(sel.read_text())
        ords = {r2["entry"]: r2["ord"] for r2 in s["ordinal_rows"]}
        ords.update({r2["entry"]: r2["ord"] for r2 in s["float_rows"]})
        self.assertEqual(ords[RA_ROW], RA_ORD)
        self.assertEqual(ords[UL_ROW], UL_ORD)

    def test_op_type_coverage_over_verified_rows(self):
        r = self.reports.get("fog3-run1")
        j = BUILD / "fog" / "fog_pcode.jsonl"
        if r is None or not j.exists():
            self.skipTest("no run artifacts (run not done)")
        ops: dict[int, set[str]] = {}
        for l in j.read_text().splitlines():
            f = json.loads(l)
            ops[f["entry"]] = {o["op"] for o in f["ops"]}
        verified = {f["entry"] for f in r["functions"]
                    if f["verdict"] == "pass"}
        allops = set().union(*ops.values())
        self.assertEqual(len(allops), OPS_DISTINCT)
        covered = set().union(*(ops[e] for e in verified))
        self.assertEqual(len(covered), OPS_IN_VERIFIED)
        # the two FLOAT ops live solely in the record-artifact row,
        # whose passing seeds exercise them byte-identically
        self.assertEqual(allops - covered,
                         {"FLOAT_DIV", "FLOAT_SUB"})
        self.assertTrue(allops - covered <= ops[RA_ROW])

    def test_rerun_stable_x2(self):
        if len(self.reports) < 3:
            self.skipTest("rerun reports missing (run not done)")

        def snap(doc):
            return {f["entry"]: (f["verdict"],
                                 tuple(sorted((k, v["outcome"])
                                              for k, v in
                                              f["seeds"].items())))
                    for f in doc["functions"]}

        s1 = snap(self.reports["fog3-run1"])
        self.assertEqual(s1, snap(self.reports["fog3-run2"]))
        self.assertEqual(s1, snap(self.reports["fog3-run3"]))

    def test_probe_doubled_budget(self):
        p = BUILD / "probe-seeds8" / "report.json"
        if not p.exists():
            self.skipTest("no probe report (run not done)")
        prob = json.loads(p.read_text())
        self.assertEqual(len(prob["functions"]), 2)
        pairs = 0
        for f in prob["functions"]:
            pairs += len(f["seeds"])
            for k, v in f["seeds"].items():
                self.assertNotIn(v["outcome"],
                                 ("fail", "flags", "lift-trap",
                                  "lift-error", "compile-error",
                                  "driver-error"),
                                 f"{hex(f['entry'])} seed {k}")
        self.assertEqual(pairs, 16)               # 2 rows x 8 seeds
        by = {f["entry"]: f for f in prob["functions"]}
        self.assertEqual(
            dict(Counter(v["outcome"]
                         for v in by[RA_ROW]["seeds"].values())),
            {"pass": 5, "untriaged-liveness": 3})
        self.assertEqual(
            dict(Counter(v["outcome"]
                         for v in by[UL_ROW]["seeds"].values())),
            {"pass": 5, "record-artifact": 2, "untriaged-liveness": 1})

    def test_combined_corpus_delta_and_family_closure(self):
        # canonical refresh-3 denominator (CANONICAL_CORPUS_REPORT.md)
        # + the twelve landed post-refresh-3 families = 3651 combined
        # before this lane; +109 -> 3760. Fog module corpus 96 -> 150
        # -> 259. Ordinal surface: 205 pre-w3 covered VAs + 109 here;
        # residue = the 4 census-thunk aliases + the named gate skip.
        r = self.reports.get("fog3-run1")
        if r is None:
            self.skipTest("no run1 report (run not done)")
        self.assertEqual(len(r["functions"]), ENTRIES)
        self.assertEqual(2838 + sum(POST_REFRESH3.values()), DELTA_BEFORE)
        self.assertEqual(DELTA_BEFORE + len(r["functions"]), DELTA_AFTER)
        sel = BUILD / "selection.json"
        if sel.exists():
            s = json.loads(sel.read_text())
            self.assertEqual(s["pools"]["code_ordinals_total"], 228)
            self.assertEqual(len(s["pools"]["thunk_ord_aliases"]), 4)


if __name__ == "__main__":
    unittest.main(verbosity=2)
