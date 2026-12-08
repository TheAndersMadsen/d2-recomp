#!/usr/bin/env python3
"""compare_fixes_test.py — the two wave-44 comparator fixes (no game bytes,
no Unicorn, no compilation; minimal authored cases):

  * divide-by-zero pairing (gameexe 0x6c8da0): the oracle's real #DE
    (exc:0) pairs with the lifted integer-division trap at the same pc —
    for BOTH producer spellings, the lifter guard's `divide-by-zero`
    (pcodelift.py) and the runtime helpers' `INT_* by zero`
    (runtime/src/cpu.c), separator-insensitive; the pairing needs the same
    pc, and any other loud trap (incl. `divide-quotient-overflow`) stays a
    lift-trap, in classify() and in prefix_check();
  * walking past benign flag-image elisions (gameexe 0x61bee0): on
    completed seeds (both sides ok/noreturn) first_divergence continues
    past flag-image-only differences — the identical pc/register/write/
    call stream witnesses the elided dead writes (LIFTER.md §11) — so
    imul's architecturally undefined SF/ZF/PF finals are excused
    (`undef_only`) even when a benign elision happened earlier in the
    trace; register/control divergences still break the walk with their
    full detail, a defined-flag final mismatch is still reported (naming
    the first elided image), and budget-cut prefixes are NOT walked past
    (they stay dead_flag_prefix's witnessed policy).

    python3 tests/glm_wave2/compare_fixes_test.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import compare  # noqa: E402
from state import FLAGS, GPRS  # noqa: E402


def result(status="ok", pc=0):
    return SimpleNamespace(status=status, status_pc=pc, status_detail="",
                           regs={name: 0 for name in GPRS + ["EIP"]},
                           flags={name: 0 for name, _, _ in FLAGS},
                           dirty={}, calls=[], trace=[], writes=[],
                           fault_addr=0)


def snap(r):
    return tuple(r.regs[n] for n in GPRS), tuple(r.flags[n] for n, _, _ in FLAGS)


def flag_idx(name):
    return next(i for i, (n, _, _) in enumerate(FLAGS) if n == name)


def writer(pc, name):
    off = next(off for n, off, _ in FLAGS if n == name) if name not in GPRS \
        else 4 * GPRS.index(name)
    return {"pc": pc, "next": pc + 1, "seq": 0, "op": "COPY",
            "inputs": [], "out": [{"space": "register", "offset": off,
                                   "size": 4 if name in GPRS else 1}]}


# the gameexe FUN_0061bee0 instruction shape: entry add, imul, then two
# instructions that define no flags (facts only: addresses + mnemonics)
PCS = [0x61BEE0, 0x61BFB3, 0x61BFB8, 0x61BFB9]
MN = {0x61BEE0: "add", 0x61BFB3: "imul", 0x61BFB8: "mov", 0x61BFB9: "ret"}
# the entry add's ZF/SF images are elided dead (index 1); the imul model
# wrote SF=1 (index 2+) while the lifted side leaves the stale image
ELISION = {1: {"ZF": (0, 1), "SF": (0, 1)}}
IMUL_SF = {2: {"SF": (1, 0)}, 3: {"SF": (1, 0)}}


class DivideByZeroPairingTest(unittest.TestCase):
    """classify(): oracle #DE <-> lifted integer-division trap (0x6c8da0)."""

    def de_pair(self, detail, lpc=0x6C8DF3):
        er = result("exc:0", 0x6C8DF3)
        lr = result("trap", lpc)
        lr.status_detail = detail
        return compare.classify(er, lr)

    def test_lifter_spelling_pairs_pass(self):
        # the pcodelift guard emits the hyphenated form: previously grepped
        # as a loud trap, so the #DE pairing never fired (gameexe 0x6c8da0)
        self.assertEqual(self.de_pair("divide-by-zero"), ("pass", ""))

    def test_runtime_spellings_pair_pass(self):
        for detail in ("INT_DIV by zero", "INT_REM by zero",
                       "INT_SDIV by zero", "INT_SREM by zero"):
            self.assertEqual(self.de_pair(detail), ("pass", ""), detail)

    def test_separator_variants_pair_pass(self):
        self.assertEqual(self.de_pair("divide_by_zero"), ("pass", ""))
        self.assertEqual(self.de_pair("DIVIDE-BY-ZERO"), ("pass", ""))

    def test_pairing_requires_the_same_pc(self):
        outcome, _ = self.de_pair("divide-by-zero", lpc=0x6C8100)
        self.assertEqual(outcome, "inconclusive")

    def test_pairing_needs_a_trapped_lifted_run(self):
        er = result("exc:0", 0x6C8DF3)
        lr = result("ok", 0x6C8DF3)
        outcome, why = compare.classify(er, lr)
        self.assertEqual(outcome, "inconclusive")
        self.assertIn("#DE", why)

    def test_other_traps_stay_lift_trap(self):
        for detail in ("CALLOTHER swi-INT1-INTERRUPT", "x87 TODO",
                       "BRANCHIND without table",
                       "divide-quotient-overflow"):
            outcome, why = self.de_pair(detail)
            self.assertEqual(outcome, "lift-trap", detail)
            self.assertIn(detail, why)

    def test_prefix_check_div_zero_falls_through_to_the_prefix_comparison(self):
        # a by-zero trap on a budget seed is NOT a loud lift-trap: like
        # before the fix, it falls through to the prefix verdict (the oracle
        # prefix never reached the division); other traps stay lift-trap
        er = result("pages")
        for detail in ("divide-by-zero", "INT_DIV by zero"):
            lr = result("trap", 0x1000)
            lr.status_detail = detail
            outcome, why, _ = compare.prefix_check(er, lr, [])
            self.assertEqual(outcome, "fail", detail)
            self.assertIn("still running", why)
        for detail in ("CALLOTHER swi-INT1-INTERRUPT",
                       "divide-quotient-overflow"):
            lr = result("trap", 0x1000)
            lr.status_detail = detail
            outcome, why, _ = compare.prefix_check(er, lr, [])
            self.assertEqual(outcome, "lift-trap", detail)


class CompletedPairMixin:
    """An ok/ok pair over the FUN_0061bee0-shaped 4-instruction trace."""

    def mk(self, flag_diffs, reg_diffs=None, statuses=("ok", "ok"),
           final_flags=None, pcs=PCS):
        """flag_diffs: {trace index: {flag: (oracle, lifted)}} pre-state
        image differences; reg_diffs: {index: {gpr index: (oracle, lifted)}}."""
        er, lr = result(statuses[0]), result(statuses[1])
        g0, f0 = snap(er)
        et, lt = [], []
        for i, pc in enumerate(pcs):
            ef, lf = list(f0), list(f0)
            for name, (e, l) in (flag_diffs.get(i) or {}).items():
                ef[flag_idx(name)], lf[flag_idx(name)] = e, l
            eg, lg = list(g0), list(g0)
            for k, (e, l) in (reg_diffs or {}).get(i, {}).items():
                eg[k], lg[k] = e, l
            et.append((pc, (tuple(eg), tuple(ef))))
            lt.append((pc, (tuple(lg), tuple(lf))))
        er.trace, lr.trace = et, lt
        for name, (e, l) in (final_flags or {}).items():
            er.flags[name], lr.flags[name] = e, l
        return er, lr


class ImulUndefFlagsTest(CompletedPairMixin, unittest.TestCase):
    """gameexe 0x61bee0: imul leaves SF/ZF/PF undefined-by-architecture;
    the lifted TU also elided the entry add's dead ZF/SF writes."""

    def test_imul_sf_behind_benign_elision_is_undef_only(self):
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         final_flags={"SF": (1, 0)})
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertTrue(tri["undef_only"], tri["detail"])
        self.assertIsNone(tri["pc"])
        self.assertIn("SF", tri["masked_final"])
        # the walk passed the elided images: reported, never silently merged
        self.assertEqual(tri["elided"], ["SF", "ZF"])
        self.assertTrue(tri["masked"])
        # the classify outcome is the plain flags divergence; run.py flips
        # the seed to pass on tri["undef_only"] ("only architecturally
        # undefined results differ: ...")
        self.assertEqual(compare.classify(er, lr)[0], "flags")

    def test_imul_sf_without_elision_still_undef_only(self):
        # the pre-fix path: masking alone never needed the walk-past
        er, lr = self.mk(dict(IMUL_SF), final_flags={"SF": (1, 0)})
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertTrue(tri["undef_only"], tri["detail"])
        self.assertEqual(tri["elided"], [])

    def test_register_divergence_while_flags_elided_stays_fail(self):
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         reg_diffs={2: {0: (0, 5)}})
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])
        self.assertEqual(tri["pc"], PCS[1])
        self.assertIn("EAX", tri["detail"])

    def test_control_divergence_while_flags_elided_stays_fail(self):
        # a pc difference at an elided-image index is reported with the flag
        # images in the detail (they are NOT excused at a control break)
        er, lr = self.mk({**ELISION, **IMUL_SF})
        lr.trace[1] = (PCS[1] + 0x10, lr.trace[1][1])
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])
        self.assertEqual(tri["what"], ["control"])
        self.assertEqual(tri["pc"], PCS[0])
        self.assertIn("ZF", tri["detail"])
        self.assertIn("SF", tri["detail"])

    def test_write_divergence_while_flags_elided_stays_fail(self):
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         final_flags={"SF": (1, 0)})
        er.writes = [(PCS[1], 0x20000, 4, 7)]
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])
        self.assertIsNotNone(tri["write"])

    def test_defined_final_flag_stays_diverged_and_names_the_elision(self):
        # the final SF mismatch is NOT architecturally undefined: the last
        # instruction defines SF (p-code writer) and both sides must agree.
        # The seed stays flags/DIVERGED-FLAGS and the triage still names the
        # first elided image (pre-fix reporting quality)
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         final_flags={"SF": (1, 0)})
        ops = [writer(PCS[3], "SF")]
        mn = lambda pc: "cmp" if pc == PCS[3] else MN.get(pc, "")  # noqa: E731
        tri = compare.first_divergence(er, lr, ops, mn)
        self.assertFalse(tri["undef_only"])
        self.assertEqual(compare.classify(er, lr)[0], "flags")
        self.assertEqual(tri["pc"], PCS[0])
        self.assertEqual(tri["what"], ["ZF", "SF"])
        self.assertIn(f"after {PCS[0]:#010x}", tri["detail"])

    def test_elided_images_that_reconverge_are_fully_benign(self):
        # the entry add's images re-converge at index 2 (both sides rewrite):
        # nothing differs anywhere -> plain pass territory, no elision left
        er, lr = self.mk({1: {"ZF": (0, 1), "SF": (0, 1)}})
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertTrue(tri["undef_only"])
        self.assertEqual(tri["elided"], ["SF", "ZF"])  # witnessed, excused
        self.assertEqual(compare.classify(er, lr)[0], "pass")

    def test_budget_prefixes_are_not_walked_past(self):
        # the completed-seed gate: budget-cut pairs keep the pre-fix
        # behaviour so dead_flag_prefix stays the witnessed policy
        # (difftest_recover_test pins it; gameexe __chkstk family)
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         statuses=("pages", "limit"))
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])
        self.assertEqual(tri["pc"], PCS[0])
        self.assertEqual(tri["what"], ["ZF", "SF"])

    def test_entry_prestate_difference_is_never_walked_past(self):
        # index 0 has no producing instruction: differing initial images are
        # a harness-level mismatch, not a benign elision
        er, lr = self.mk({0: {"SF": (0, 1)}}, final_flags={"SF": (0, 1)})
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])
        self.assertEqual(tri["what"], ["entry"])


class NoreturnCompletedTest(CompletedPairMixin, unittest.TestCase):
    """ok is not the only completed stop: noreturn pairs walk past too."""

    def test_noreturn_pair_walks_past_elided_images(self):
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         statuses=("noreturn", "noreturn"),
                         final_flags={"SF": (1, 0)})
        er.status_pc = lr.status_pc = PCS[-1]
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertTrue(tri["undef_only"], tri["detail"])

    def test_mismatched_stops_are_never_walked_past(self):
        er, lr = self.mk({**ELISION, **IMUL_SF},
                         statuses=("ok", "noreturn"))
        tri = compare.first_divergence(er, lr, [], MN.get)
        self.assertFalse(tri["undef_only"])


if __name__ == "__main__":
    unittest.main()
