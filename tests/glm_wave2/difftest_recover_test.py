#!/usr/bin/env python3
"""difftest_recover_test.py — fast machinery tests for the wave-44
difftest-recover increments (no game bytes, no Unicorn, no compilation;
the corpus runs are explicit opt-in commands documented in
docs/reversing/DIFFTEST_SCALE.md):

  * compare.py UNTRIAGED-LIVENESS policy: a budget-bound traced prefix
    whose ONLY differences are arithmetic-flag pre-state images the lifted
    TU elides as dead (LIFTER.md §11, HL-003/w13) classifies as
    `untriaged-liveness` — an interval must be constant on both sides
    while it differs, must re-converge (or predate the last compared
    pre-state), and pc stream / registers / writes / calls must agree
    everywhere; any register, control, write or call difference, a
    mid-interval rewrite, or an interval that OPENS at the last compared
    pre-state stays a plain `fail` (the boundary-witness rule pinned by
    tools/recomp/difftest/test_difftest.py);
  * scale.py: verdict -> category mapping (own UNTRIAGED-LIVENESS count,
    never merged into VERIFIED-IDENTICAL) and the per-function
    `jumptables` passthrough from a filtered export_pcode.py whole-document
    JSON into the harness JSONL (the lifter's BRANCHIND target recovery).

    python3 tests/glm_wave2/difftest_recover_test.py

Scratch output: build/glm2-difftest-recover/test/run-*/ (ignored; unique
per run, removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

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

SCRATCH_BASE = ROOT / "build/glm2-difftest-recover/test"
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


class LivenessRuleTest(unittest.TestCase):
    """compare.py dead-flag-prefix policy (HL-003/w13 family)."""

    def mk_pair(self, diffs, flag="PF", value=(1, 0), n=5):
        """diffs: trace indices where the flag images differ (oracle gets
        value[0], lifted value[1]); constant on both sides while differing."""
        original, candidate = result("pages"), result("limit")
        gprs0, flags0 = snap(original)
        j = flag_idx(flag)
        ot, ct = [], []
        for i in range(n):
            og, of_ = list(gprs0), list(flags0)
            cg, cf = list(gprs0), list(flags0)
            if i in diffs:
                of_[j], cf[j] = value
            pc = 0x1000 + i
            ot.append((pc, (tuple(og), tuple(of_))))
            ct.append((pc, (tuple(cg), tuple(cf))))
        original.trace, candidate.trace = ot, ct
        return original, candidate

    def test_dead_interval_classifies_untriaged_liveness(self):
        # interval opens after the first instruction, stays constant,
        # re-converges at index 3: the classic elided cmp/test writes
        original, candidate = self.mk_pair({1, 2})
        outcome, why, tri = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "untriaged-liveness", why)
        self.assertIn("PF", why)
        self.assertIn("dead flag writes", why)
        self.assertIsNotNone(tri.get("pc"))

    def test_chkstk_shape_open_at_end_classifies(self):
        # interval opens early, never re-converges inside the budget cut —
        # but predates the last compared pre-state (dsetup __chkstk: the
        # dead SF/ZF/PF/OF images stay stale for the whole probe loop)
        original, candidate = self.mk_pair({1, 2, 3, 4})
        outcome, why, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "untriaged-liveness", why)

    def test_interval_opening_at_last_index_stays_fail(self):
        # no overwrite witness for the last claimed instruction's output
        original, candidate = self.mk_pair({4})
        outcome, why, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "fail", why)
        self.assertIn("prefix divergence", why)

    def test_register_difference_stays_fail(self):
        original, candidate = self.mk_pair({1, 2})
        pc, (gprs, flags) = candidate.trace[2]
        gprs = list(gprs)
        gprs[0] = 1                                  # EAX differs
        candidate.trace[2] = (pc, (tuple(gprs), tuple(flags)))
        outcome, _, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "fail")

    def test_control_difference_stays_fail(self):
        original, candidate = self.mk_pair({1, 2})
        pc, (gprs, flags) = candidate.trace[2]
        candidate.trace[2] = (pc + 1, (gprs, flags))  # diverged pc
        outcome, _, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "fail")

    def test_midinterval_rewrite_stays_fail(self):
        # both sides rewrite the still-differing flag mid-interval with
        # different values: the image is no longer a constant elided write
        original, candidate = self.mk_pair({1, 2, 3})
        j = flag_idx("PF")
        for res, bit in ((original, 0), (candidate, 1)):
            pc, (gprs, flags) = res.trace[3]
            flags = list(flags)
            flags[j] = bit
            res.trace[3] = (pc, (gprs, tuple(flags)))
        outcome, _, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "fail")

    def test_write_or_call_difference_stays_fail(self):
        original, candidate = self.mk_pair({1, 2})
        original.writes = [(0x1000, 0x20000, 4, 7)]
        self.assertFalse(compare.dead_flag_prefix(original, candidate)[0])
        original.writes = []
        original.calls = [(0x500000, 0x1000, 0x2000)]
        self.assertFalse(compare.dead_flag_prefix(original, candidate)[0])

    def test_pc_stream_difference_stays_fail(self):
        original, candidate = self.mk_pair({1, 2})
        pc, (gprs, flags) = candidate.trace[3]
        candidate.trace[3] = (pc + 0x10, (gprs, flags))
        self.assertFalse(compare.dead_flag_prefix(original, candidate)[0])

    def test_af_only_never_classifies(self):
        # AF is never compared (SLEIGH does not model it): a prefix whose
        # only difference is AF is pass-prefix, not liveness
        original, candidate = self.mk_pair(set())
        j = flag_idx("AF")
        for i in (1, 2):
            pc, (gprs, flags) = candidate.trace[i]
            flags = list(flags)
            flags[j] = 1
            candidate.trace[i] = (pc, (gprs, tuple(flags)))
        outcome, why, _ = compare.prefix_check(original, candidate, [])
        self.assertEqual(outcome, "pass-prefix", why)

    def test_rank_and_category_keep_it_separate(self):
        # worse than pass/pass-prefix, better than lift-trap/fail; the
        # corpus category is its own and never merged into VERIFIED-*
        self.assertGreater(compare.RANK["untriaged-liveness"],
                           compare.RANK["pass"])
        self.assertGreater(compare.RANK["untriaged-liveness"],
                           compare.RANK["pass-prefix"])
        self.assertLess(compare.RANK["untriaged-liveness"],
                        compare.RANK["lift-trap"])
        self.assertLess(compare.RANK["untriaged-liveness"],
                        compare.RANK["fail"])
        self.assertEqual(scale.CATEGORY["untriaged-liveness"],
                         "UNTRIAGED-LIVENESS")


class ReportCategoryTest(unittest.TestCase):
    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    def test_untriaged_liveness_is_its_own_column(self):
        doc = {"meta": {"inputs": {}}, "functions": [
            {"entry": 0x401000, "name": "FUN_00401000", "group": "leaf",
             "size": 16, "ops": 8, "coverage": 0.9, "verdict": "pass",
             "seeds": {}},
            {"entry": 0x407e50, "name": "__chkstk", "group": "leaf",
             "size": 61, "ops": 135, "coverage": 0.68,
             "verdict": "untriaged-liveness",
             "seeds": {"0": {"outcome": "untriaged-liveness",
                             "why": "prefix agrees for 2562 instructions "
                                    "except the PF/ZF images the lifted TU "
                                    "elides as dead flag writes"}}},
        ]}
        rp = self.dir / "report.json"
        rp.write_text(json.dumps(doc))
        md = self.dir / "corpus.md"
        rc = scale.main(["report", f"mod={rp}", "--md", str(md)])
        self.assertEqual(rc, 0)
        text = md.read_text()
        self.assertIn("| mod | 1 | 1 | 2 |", text)
        self.assertIn("UNTRIAGED-LIVENESS", text)
        self.assertNotIn("DIVERGED", text)
        self.assertIn("untriaged-liveness | UNTRIAGED-LIVENESS", text)
        # the row note names the elided images
        self.assertIn("liveness-elided dead flag writes (PF/ZF)", text)


class JumptablesPassthroughTest(unittest.TestCase):
    """A filtered export_pcode.py whole-document JSON with per-function
    jumptables must survive scale.py prepare into the harness JSONL and be
    recovered by the lifter's module loader."""

    def setUp(self):
        self.dir = SCRATCH_BASE / f"run-{id(self)}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def tearDown(self):
        if not __import__("os").environ.get("D2R_KEEP_SCRATCH"):
            shutil.rmtree(self.dir, ignore_errors=True)

    @staticmethod
    def synth_doc():
        def vn(space, off, size):
            return {"space": space, "offset": off, "size": size}
        # dispatcher: BRANCHIND through ECX with a resolved 2-target table
        disp_ops = [
            {"pc": 0x401020, "next": 0x401024, "seq": 0, "op": "BRANCHIND",
             "inputs": [vn("register", 8, 4)], "out": []},
        ]
        return {
            "binary": "SYNTH.dll", "language_id": "x86:LE:32:default",
            "compiler_spec": "windows", "image_base": 0x400000,
            "function_count": 1, "op_count": 1,
            "functions": [
                {"name": "FUN_00401020", "entry": 0x401020, "size": 4,
                 "op_count": 1, "ops": disp_ops,
                 "jumptables": [{"pc": 0x401020,
                                 "targets": [0x401100, 0x401200],
                                 "resolved": True}]},
            ],
        }

    def test_prepare_carries_jumptables_into_jsonl(self):
        from difftest_scale_test import build_pe
        pe_bytes, _ = build_pe([], base=0x400000)
        pe_path = self.dir / "SYNTH.dll"
        pe_path.write_bytes(pe_bytes)
        pj = self.dir / "synth_pcode.json"
        pj.write_text(json.dumps(self.synth_doc()))
        out = self.dir / "out"
        rc = scale.main(["prepare", "--name", "synth", "--pe", str(pe_path),
                         "--pcode-json", str(pj), "--out", str(out)])
        self.assertEqual(rc, 0)
        rec = json.loads((out / "synth_pcode.jsonl").read_text())
        self.assertEqual(rec["jumptables"],
                         [{"pc": 0x401020,
                           "targets": [0x401100, 0x401200],
                           "resolved": True}])
        # the lifter's loaders recover the BRANCHIND targets from the
        # per-function record (module-level jumptables are only populated
        # from doc-level records; FuncLifter unions the function's own)
        import pcodelift
        mod = pcodelift._load_module(str(out / "synth_pcode.jsonl"))
        self.assertEqual(mod.jumptables, {})
        func = mod.functions[0x401020]
        jt = {}
        pcodelift._normalize_jumptables(func, jt)
        self.assertEqual(jt, {0x401020: [0x401100, 0x401200]})


if __name__ == "__main__":
    unittest.main()
