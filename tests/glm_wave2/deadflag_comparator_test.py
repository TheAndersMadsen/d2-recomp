#!/usr/bin/env python3
"""deadflag_comparator_test.py — the dead-flag comparator rule (wave-44
bench #29, difftest-lane succession to difftest-recover): authored-fixture
property tests, stdlib only (no game bytes, no Unicorn, no compilation):

  * THE SAFETY PROPERTY — the "verified" dead-flag policy
    (compare.prefix_check(..., deadflag="verified")) must never mask a real
    divergence: a genuine ALU-result difference (registers differ), a
    control difference, a mid-interval image rewrite, a write/call
    difference, or an interval opening at the last compared pre-state is a
    plain `fail` under BOTH policies; only a witnessed liveness-elided
    dead-flag interval (identical pc stream / GPR pre-states / writes /
    calls, constant images, re-convergence or predating the last index)
    upgrades — and only from `untriaged-liveness` to `pass-deadflag`;
  * the default policy is byte-for-byte today's behavior
    (`untriaged-liveness` — difftest_recover_test.py's pins keep holding);
  * the rule is FROZEN AS DATA: DEADFLAG_POLICIES, the RANK placement
    (pass < pass-deadflag < record-artifact, so rows mixing pass and
    pass-deadflag seeds stay visible as VERIFIED-DEADFLAG under run.py's
    max-RANK fold) and dead_flag_data()'s exact flag-image byte offsets
    (state.py FLAGS), interval indices and constant images — not prose;
  * scale.py renders the VERIFIED-DEADFLAG category and never merges it
    into the other verified columns;
  * the real-run evidence under build/glm2-deadflag-comparator-rule/
    (checked when present, SKIP-not-fail when absent): default policy ==
    the frozen round-5/6 verdicts byte-for-byte; verified policy upgrades
    exactly the 11 cumulative budget-edge rows (7 round-5 + 4 round-6)
    to pass-deadflag on a frozen live-state witness, leaves every other
    row's per-seed outcomes untouched, and is rerun-stable x2.

    python3 tests/glm_wave2/deadflag_comparator_test.py

Scratch output: build/glm2-deadflag-comparator/test/run-*/ (unique per
run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import inspect
import json
import shutil
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import compare  # noqa: E402
import scale  # noqa: E402
from state import FLAGS, GPRS  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-deadflag-comparator/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)


def result(status="limit", pc=0):
    return SimpleNamespace(status=status, status_pc=pc, status_detail="",
                           regs={name: 0 for name in GPRS + ["EIP"]},
                           flags={name: 0 for name, _, _ in FLAGS},
                           dirty={}, calls=[], trace=[], writes=[],
                           fault_addr=0)


def snap(r):
    return tuple(r.regs[n] for n in GPRS), tuple(r.flags[n] for n, _, _ in FLAGS)


def flag_idx(name):
    return next(i for i, (n, _, _) in enumerate(FLAGS) if n == name)


def mk_pair(flag_diffs: dict[str, set[int]], images=(1, 0), n=5,
            reg_diffs: dict[int, dict[str, int]] | None = None,
            pc_bumps: dict[int, int] | None = None,
            image_flips: dict[int, tuple[int, int]] | None = None,
            er_status="pages", lr_status="limit"):
    """Authored budget-cut pair: `flag_diffs` names the flags whose trace
    images differ at the given indices (oracle gets images[0], lifted
    images[1], constant while differing); `reg_diffs` injects GPR
    differences {index: {REG: value}} (a genuine result difference);
    `pc_bumps` injects control differences (LIFTED pc diverges at that
    index); `image_flips` rewrites BOTH sides' images at an index
    {index: (oracle, lifted)} — a mid-interval rewrite when the flag is
    inside its differing interval."""
    original, candidate = result(er_status), result(lr_status)
    gprs0, flags0 = snap(original)
    ot, ct = [], []
    for i in range(n):
        og, of_ = list(gprs0), list(flags0)
        cg, cf = list(gprs0), list(flags0)
        for name, idxs in flag_diffs.items():
            if i in idxs:
                of_[flag_idx(name)], cf[flag_idx(name)] = images
        if i in (image_flips or {}):
            for name, (e, l) in image_flips[i].items():
                of_[flag_idx(name)] = e
                cf[flag_idx(name)] = l
        for reg, v in (reg_diffs or {}).get(i, {}).items():
            cg[GPRS.index(reg)] = v
        epc = 0x1000 + i
        cpc = 0x1000 + i + (pc_bumps or {}).get(i, 0)
        ot.append((epc, (tuple(og), tuple(of_))))
        ct.append((cpc, (tuple(cg), tuple(cf))))
    original.trace, candidate.trace = ot, ct
    return original, candidate


def verdicts(pair, ops=()):
    """(default-policy outcome, verified-policy outcome) for one pair."""
    er, lr = pair
    return (compare.prefix_check(er, lr, list(ops))[0],
            compare.prefix_check(er, lr, list(ops), deadflag="verified")[0])


class PolicyDataTest(unittest.TestCase):
    """The rule frozen as data: policies, default, rank, category."""

    def test_policy_enum_and_default_are_data(self):
        self.assertEqual(compare.DEADFLAG_POLICIES, ("untriaged", "verified"))
        self.assertEqual(inspect.signature(
            compare.prefix_check).parameters["deadflag"].default,
            "untriaged")

    def test_unknown_policy_raises(self):
        er, lr = mk_pair({"PF": {1, 2}})
        with self.assertRaisesRegex(ValueError, "untriaged\\|verified"):
            compare.prefix_check(er, lr, [], deadflag="merge")

    def test_rank_places_pass_deadflag_between_pass_and_record_artifact(self):
        # FLAG_POLICY visibility principle (RANK note): a classified outcome
        # stays visible as its own count, never folded away by passing
        # seeds — run.py folds a row to its max-RANK seed outcome, so
        # pass-deadflag must outrank pass (rows mixing pass + pass-deadflag
        # seeds report VERIFIED-DEADFLAG, not a plain pass) while staying
        # below record-artifact (2.5, NOT verified) and untriaged-liveness.
        self.assertEqual(compare.RANK["pass-deadflag"], 2.25)
        self.assertGreater(compare.RANK["pass-deadflag"],
                           compare.RANK["pass"])
        # run.py folds a row to its max-RANK seed outcome over
        # dict(compare.RANK, **{"record-artifact": 2.5}):
        self.assertLess(compare.RANK["pass-deadflag"], 2.5)
        self.assertLess(compare.RANK["pass-deadflag"],
                        compare.RANK["untriaged-liveness"])
        self.assertLess(compare.RANK["pass-deadflag"], compare.RANK["fail"])
        self.assertGreater(compare.RANK["pass-deadflag"],
                           compare.RANK["pass-prefix"])

    def test_category_is_its_own_verified_column(self):
        self.assertEqual(scale.CATEGORY["pass-deadflag"], "VERIFIED-DEADFLAG")
        self.assertEqual(scale.CATEGORY["untriaged-liveness"],
                         "UNTRIAGED-LIVENESS")
        self.assertEqual(scale.CATEGORY["pass"], "VERIFIED-IDENTICAL")
        self.assertEqual(scale.CATEGORY["pass-prefix"], "VERIFIED-PREFIX")


class UpgradeTest(unittest.TestCase):
    """Only the witnessed dead-flag class upgrades; the default policy is
    byte-for-byte the historical `untriaged-liveness` behavior."""

    def test_dead_interval_upgrades_only_under_verified_policy(self):
        # classic elided cmp/test write: opens after the first instruction,
        # constant, re-converges at index 3
        er, lr = mk_pair({"PF": {1, 2}})
        default = compare.prefix_check(er, lr, [])
        self.assertEqual(default[0], "untriaged-liveness")
        self.assertIn("dead flag writes", default[1])
        up = compare.prefix_check(er, lr, [], deadflag="verified")
        self.assertEqual(up[0], "pass-deadflag", up[1])
        self.assertIn("PF", up[1])
        self.assertIn("treated as identical", up[1])
        self.assertIn("DEADFLAG_COMPARATOR", up[1])
        self.assertIsNotNone(up[2].get("deadflag"))

    def test_chkstk_shape_open_to_the_end_upgrades(self):
        # dsetup __chkstk shape: the images go stale early and never
        # re-converge inside the budget cut, but predate the last index
        er, lr = mk_pair({"SF": {1, 2, 3, 4}})
        self.assertEqual(verdicts((er, lr)),
                         ("untriaged-liveness", "pass-deadflag"))

    def test_staggered_multi_flag_intervals_upgrade_with_data(self):
        er, lr = mk_pair({"CF": {1, 2, 3}, "ZF": {2, 3, 4},
                          }, images=(1, 0), n=6)
        oc, why, tri = compare.prefix_check(er, lr, [], deadflag="verified")
        self.assertEqual(oc, "pass-deadflag", why)
        data = tri["deadflag"]
        self.assertEqual(data["prefix_insns"], 6)
        self.assertEqual(data["first_index"], 1)
        self.assertEqual(data["writes"], 0)
        self.assertEqual(data["calls"], 0)
        self.assertEqual(data["flags"], [
            {"flag": "CF", "image_offset": 0x200, "bit": 0,
             "first_index": 1, "last_index": 3,
             "oracle_image": 1, "lifted_image": 0},
            {"flag": "ZF", "image_offset": 0x206, "bit": 6,
             "first_index": 2, "last_index": 4,
             "oracle_image": 1, "lifted_image": 0},
        ])


class SafetyPropertyTest(unittest.TestCase):
    """THE SAFETY PROPERTY: the verified policy must never mask a real
    divergence — every non-witnessed shape stays a plain `fail` under BOTH
    policies (a genuine ALU-result difference is DIVERGED, always)."""

    def test_genuine_alu_result_difference_stays_fail(self):
        # the lifted TU computed a different result: EAX differs AND the
        # architecturally DEFINED ZF image differs with it, from index 1
        er, lr = mk_pair({"ZF": {1, 2, 3, 4}},
                         reg_diffs={i: {"EAX": 1} for i in (1, 2, 3, 4)})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))

    def test_register_only_difference_stays_fail(self):
        er, lr = mk_pair({}, reg_diffs={2: {"EBX": 7}})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))

    def test_control_difference_stays_fail(self):
        er, lr = mk_pair({"PF": {1, 2}}, pc_bumps={3: 0x10})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))

    def test_midinterval_image_rewrite_stays_fail(self):
        # the image CHANGES mid-interval (both sides rewrite it with
        # different values): not one constant elided write
        er, lr = mk_pair({"PF": {1, 2, 3}},
                         image_flips={3: {"PF": (0, 1)}})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))

    def test_interval_opening_at_last_index_stays_fail(self):
        # no overwrite witness for the last claimed instruction's output
        er, lr = mk_pair({"OF": {4}})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))

    def test_write_or_call_difference_stays_fail(self):
        # equal log LENGTHS with differing bytes: the witness refuses
        er, lr = mk_pair({"PF": {1, 2}})
        er.writes = [(0x1000, 0x20000, 4, 7)]
        lr.writes = [(0x1000, 0x20000, 4, 8)]
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))
        self.assertFalse(compare.dead_flag_prefix(er, lr)[0])
        # a call-log difference: same
        er2, lr2 = mk_pair({"PF": {1, 2}})
        er2.calls = [(0x500000, 0x1000, 0x2000)]
        lr2.calls = [(0x500000, 0x1000, 0x2001)]
        self.assertEqual(verdicts((er2, lr2)), ("fail", "fail"))
        self.assertFalse(compare.dead_flag_prefix(er2, lr2)[0])
        # unequal log LENGTHS never even reach the verdict: inconclusive
        er3, lr3 = mk_pair({"PF": {1, 2}})
        er3.writes = [(0x1000, 0x20000, 4, 7)]
        self.assertEqual(verdicts((er3, lr3)),
                         ("inconclusive", "inconclusive"))

    def test_seed_image_difference_is_never_an_upgrade(self):
        # a difference at trace index 0 is the SEED image (the harness did
        # not reproduce the seeded state) — a harness defect, reported as
        # "diverges before the first instruction", never reclassified
        er, lr = mk_pair({"CF": {0, 1}})
        self.assertEqual(verdicts((er, lr)), ("fail", "fail"))
        # the guard datum behind the policy: the witness alone would accept
        # the constant index-0 interval, dead_flag_data names it index 0
        self.assertTrue(compare.dead_flag_prefix(er, lr)[0])
        self.assertEqual(compare.dead_flag_data(er, lr)["first_index"], 0)

    def test_af_only_difference_is_pass_prefix_under_both(self):
        # AF is never compared (SLEIGH does not model it): full agreement
        er, lr = mk_pair({}, n=4)
        j = flag_idx("AF")
        for i in (1, 2):
            pc, (gprs, flags) = lr.trace[i]
            flags = list(flags)
            flags[j] = 1
            lr.trace[i] = (pc, (gprs, tuple(flags)))
        self.assertEqual(verdicts((er, lr)), ("pass-prefix", "pass-prefix"))

    def test_full_agreement_stays_pass_prefix_under_both(self):
        er, lr = mk_pair({})
        self.assertEqual(verdicts((er, lr)), ("pass-prefix", "pass-prefix"))


class DeadFlagDataShapeTest(unittest.TestCase):
    """dead_flag_data: the witness as exact data (byte offsets from
    state.py FLAGS, interval indices, constant images)."""

    def test_exact_data_schema(self):
        # OF differs at index 1 only (re-converges at 2); SF differs over
        # {2, 3}; both constant while differing — data sorted by flag index
        er, lr = mk_pair({"SF": {2, 3}, "OF": {1}}, images=(0, 1), n=5)
        self.assertTrue(compare.dead_flag_prefix(er, lr)[0])
        data = compare.dead_flag_data(er, lr)
        self.assertEqual(data, {
            "prefix_insns": 5, "first_index": 1, "writes": 0, "calls": 0,
            "flags": [
                {"flag": "SF", "image_offset": 0x207, "bit": 7,
                 "first_index": 2, "last_index": 3,
                 "oracle_image": 0, "lifted_image": 1},
                {"flag": "OF", "image_offset": 0x20B, "bit": 11,
                 "first_index": 1, "last_index": 1,
                 "oracle_image": 0, "lifted_image": 1},
            ]})

    def test_counts_reflect_the_pair_logs(self):
        er, lr = mk_pair({"PF": {1, 2}})
        er.writes = [(0x1000, 0x20000, 4, 7)] * 3
        lr.writes = list(er.writes)
        er.calls = lr.calls = [(0x500000, 0x1000, 0x2000)]
        # (writes equal => the witness holds; call log identical too)
        data = compare.dead_flag_data(er, lr)
        self.assertEqual((data["writes"], data["calls"]), (3, 1))


class ScaleReportTest(unittest.TestCase):
    """scale.py report: VERIFIED-DEADFLAG is its own column, notes carry
    the witness, and the other categories are untouched."""

    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    def report(self, verdict, seed_outcome):
        return {"entry": 0x401000, "name": "FUN_00401000", "group": "leaf",
                "size": 16, "ops": 8, "coverage": 0.9, "verdict": verdict,
                "seeds": {"0": {"outcome": seed_outcome,
                                "why": "prefix agrees for 20001 instructions "
                                       "except the CF/OF/PF/SF/ZF images the "
                                       "lifted TU elides as dead flag writes"}}}

    def test_verified_deadflag_is_its_own_column(self):
        doc = {"meta": {"inputs": {}}, "functions": [
            self.report("pass-deadflag", "pass-deadflag"),
            self.report("untriaged-liveness", "untriaged-liveness"),
            self.report("pass", "pass"),
        ]}
        rp = self.dir / "report.json"
        rp.write_text(json.dumps(doc))
        md = self.dir / "corpus.md"
        self.assertEqual(scale.main(["report", f"mod={rp}", "--md",
                                     str(md)]), 0)
        text = md.read_text()
        self.assertIn("| mod | 1 | 1 | 1 | 3 |", text)
        self.assertIn("VERIFIED-DEADFLAG", text)
        self.assertIn("UNTRIAGED-LIVENESS", text)
        self.assertIn("pass-deadflag | VERIFIED-DEADFLAG", text)
        self.assertIn("dead-flag images treated as identical (witnessed "
                      "elision: CF/OF/PF/SF/ZF)", text)
        self.assertIn("untriaged-liveness | UNTRIAGED-LIVENESS", text)
        self.assertIn("liveness-elided dead flag writes (CF/OF/PF/SF/ZF)",
                      text)


class RunEvidenceTest(unittest.TestCase):
    """The real-run evidence (build/glm2-deadflag-comparator-rule/, SKIP
    when pruned): the default policy reproduces the frozen round-5/6
    verdicts byte-for-byte, the verified policy upgrades exactly the 11
    cumulative budget-edge rows to pass-deadflag (witnessed live-state
    equality frozen as data), every other row is unchanged, and the
    verified rerun is stable x2."""

    LANE = ROOT / "build/glm2-deadflag-comparator-rule"
    R5 = [0x00410C40, 0x0042BE10, 0x0042C6A0, 0x005452C0,
          0x006072F0, 0x00607680, 0x006B1E30]
    R6 = [0x0042B660, 0x004BE0B0, 0x00607E20, 0x006B1DC0]
    FROZEN = {"r5": ROOT / "build/glm2-difftest-round5/widen5-run2-fallback"
                     "/report.json",
              "r6": ROOT / "build/glm2-difftest-round6/widen6-run2-fallback"
                     "/report.json"}
    RUNS = {"r5": ["run-r5-def-1", "run-r5-verified-1", "run-r5-verified-2"],
            "r6": ["run-r6-def-1", "run-r6-verified-1", "run-r6-verified-2"]}

    def setUp(self):
        for rnd, runs in self.RUNS.items():
            paths = [self.FROZEN[rnd]] + [self.LANE / r / "report.json"
                                          for r in runs]
            if not all(p.exists() for p in paths):
                self.skipTest("lane evidence pruned from build/ (rerun the "
                              "documented recipe to regenerate)")

    @staticmethod
    def rows(path):
        return {f["entry"]: f
                for f in json.loads(path.read_text(encoding="utf-8"))
                ["functions"]}

    @staticmethod
    def perseed(row):
        return {s: v["outcome"]
                for s, v in sorted((row.get("seeds") or {}).items())}

    def test_default_policy_reproduces_the_frozen_verdicts(self):
        for rnd in self.RUNS:
            frozen = self.rows(self.FROZEN[rnd])
            dfl = self.rows(self.LANE / self.RUNS[rnd][0] / "report.json")
            self.assertEqual(set(frozen), set(dfl))
            for e, f in frozen.items():
                self.assertEqual(f["verdict"], dfl[e]["verdict"],
                                 f"{rnd} {e:#010x}")
                self.assertEqual(self.perseed(f), self.perseed(dfl[e]),
                                 f"{rnd} {e:#010x} seeds")

    def test_verified_policy_upgrades_exactly_the_edge_rows(self):
        for rnd, edge in (("r5", self.R5), ("r6", self.R6)):
            frozen = self.rows(self.FROZEN[rnd])
            v1 = self.rows(self.LANE / self.RUNS[rnd][1] / "report.json")
            for e, f in frozen.items():
                if e in edge:
                    self.assertEqual(f["verdict"], "untriaged-liveness")
                    self.assertEqual(v1[e]["verdict"], "pass-deadflag",
                                     f"{rnd} {e:#010x}")
                    self.assertIn("pass-deadflag", self.perseed(v1[e]).values())
                    self.assertIn("treated as identical",
                                  next(v["why"] for k, v in
                                       v1[e]["seeds"].items()
                                       if v["outcome"] == "pass-deadflag"))
                else:
                    self.assertEqual(f["verdict"], "pass")
                    self.assertEqual(v1[e]["verdict"], "pass")
                    self.assertEqual(self.perseed(f), self.perseed(v1[e]),
                                     f"{rnd} {e:#010x} seeds must not move")

    def test_verified_rerun_stable_x2(self):
        for rnd in self.RUNS:
            a = self.rows(self.LANE / self.RUNS[rnd][1] / "report.json")
            b = self.rows(self.LANE / self.RUNS[rnd][2] / "report.json")
            for e, ra in a.items():
                self.assertEqual(ra["verdict"], b[e]["verdict"])
                self.assertEqual(self.perseed(ra), self.perseed(b[e]))

    def test_witness_data_frozen_and_valid(self):
        for rnd, edge in (("r5", self.R5), ("r6", self.R6)):
            p1 = self.LANE / self.RUNS[rnd][1] / "witness_data.jsonl"
            p2 = self.LANE / self.RUNS[rnd][2] / "witness_data.jsonl"
            if not (p1.exists() and p2.exists()):
                self.skipTest("witness jsonl pruned")
            key = lambda r: json.dumps(r, sort_keys=True)  # noqa: E731
            wit1 = sorted(map(key, (json.loads(l) for l in
                                    p1.read_text(encoding="utf-8")
                                    .splitlines())))
            wit2 = sorted(map(key, (json.loads(l) for l in
                                    p2.read_text(encoding="utf-8")
                                    .splitlines())))
            self.assertEqual(wit1, wit2, "witness data must be stable x2")
            wit = [json.loads(x) for x in wit1]
            self.assertEqual({r["trace_pc0"] for r in wit}, set(edge))
            for r in wit:
                d = r["deadflag"]
                # a first_index of 0 would be a SEED-image difference —
                # never an instruction's elided write; never upgraded
                self.assertGreater(d["first_index"], 0, r["trace_pc0"])
                self.assertGreater(d["prefix_insns"], 0)
                for f in d["flags"]:
                    self.assertIn(f["flag"], ("CF", "PF", "ZF", "SF", "OF"))
                    self.assertNotEqual(f["oracle_image"], f["lifted_image"])
                    self.assertLessEqual(f["first_index"], f["last_index"])


if __name__ == "__main__":
    unittest.main()
