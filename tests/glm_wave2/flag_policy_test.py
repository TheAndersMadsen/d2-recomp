#!/usr/bin/env python3
"""flag_policy_test.py — fast machinery tests for the record-time flag
self-consistency policy (docs/fleet/FLAG_POLICY.md, run.py):

  * flag_image_check: a recorded CF/PF/ZF/SF/OF image is judged against
    the record's OWN operand images (the producing instruction's x86
    semantics) -> "sat" / "unsat" / "uncovered" for a closed, conservative
    instruction set (xor/sub/cmp/test/and/or reg forms, add, shl/shr/sar
    with a decoded count);
  * flag_artifact: a traced seed pair whose observable stream (pc
    sequence, GPR pre-states, memory writes, stub calls) is IDENTICAL on
    both sides and whose only differences are flag images where the
    LIFTED record is UNSAT while the oracle record is SAT -> a record
    artifact (stale dead-write image), never a DIVERGED verdict. Any
    register/control/write/call difference, an uncovered producer, or an
    oracle record that also fails the check keeps the plain fail;
  * the run.py plumbing: RANK placement (own visible verdict, never
    folded away by passing seeds, below untriaged-liveness), the VERDICTS
    table, artifact-log.jsonl writing, the capstone operand glue
    (flag_spec) on synthetic fixture bytes, and the three widen-3
    reduction shapes (xor esi,esi / sub esp,0x14 / shl eax,imm) as
    authored record fixtures — no game bytes, no Ghidra, no compilation.

    python3 tests/glm_wave2/flag_policy_test.py

Scratch output: build/glm2-flag-policy/test/run-*/ (unique per run,
removed afterwards unless D2R_KEEP_SCRATCH is set).
"""
from __future__ import annotations

import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
try:
    import unicorn  # noqa: F401
except ImportError:
    venv = ROOT / "build/venv/bin/python"
    if venv.exists() and not os.environ.get("D2R_DIFFTEST_REEXEC"):
        os.environ["D2R_DIFFTEST_REEXEC"] = "1"
        os.execv(str(venv), [str(venv), __file__] + sys.argv[1:])
    sys.exit("flag_policy_test requires Unicorn in build/venv (see README.md)")

sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
import run  # noqa: E402
from state import FLAGS, GPRS  # noqa: E402

SCRATCH_BASE = ROOT / "build/glm2-flag-policy/test"
SCRATCH_BASE.mkdir(parents=True, exist_ok=True)

# flag tuple indices of the compared images (state.FLAGS order)
FI = {n: i for i, (n, _, _) in enumerate(FLAGS)}


def rec(pc, gprs, flags):
    """One trace record: (pc, (8 GPRs, 7 flags))."""
    assert len(gprs) == 8 and len(flags) == 7
    return (pc, (tuple(gprs), tuple(flags)))


def result(status, trace, writes=(), calls=()):
    return SimpleNamespace(status=status, status_pc=0, status_detail="",
                           regs={n: 0 for n in GPRS + ["EIP"]},
                           flags={n: 0 for n, _, _ in FLAGS},
                           dirty={}, calls=list(calls), trace=list(trace),
                           writes=list(writes), fault_addr=0)


def gpr(**kw):
    """GPR image dict (flag_image_check input)."""
    v = {n: 0 for n in GPRS}
    v.update(kw)
    return v


def gprlist(**kw):
    """GPR image list in GPRS order (trace record input)."""
    d = gpr(**kw)
    return [d[n] for n in GPRS]


def fl(**kw):
    """CF/PF/ZF/SF/DF/OF/AF image dict (flag_image_check + pair input)."""
    return dict(kw)


# authored operand specs (what run.flag_spec derives from capstone)
def spec_xor_esi():
    return ("xor", 32, ("reg", GPRS.index("ESI")), ("reg", GPRS.index("ESI")),
            None)


def spec_sub_esp_14():
    return ("sub", 32, ("reg", GPRS.index("ESP")), ("imm", 0x14), None)


def spec_shl_eax_5():
    return ("shl", 32, ("reg", GPRS.index("EAX")), None, ("imm", 5))


def spec_mov():
    return ("mov", 32, ("reg", GPRS.index("EAX")), ("imm", 7), None)


def pair(producer, n, diff_at, sat_flags, artifact_flags, gprs_pre,
         gprs_post):
    """A traced seed pair: `n` records; the producing instruction sits
    before diff_at (record diff_at carries its flag result and its GPR
    writes). The oracle record carries the SAT image, the lifted record
    the artifact image; everything else agrees byte for byte."""
    ot, ct = [], []
    for i in range(n):
        pg = list(gprs_pre) if i < diff_at else list(gprs_post)
        ofl, cfl = [0] * 7, [0] * 7
        if i == diff_at:
            for name, val in sat_flags.items():
                ofl[FI[name]] = val
            for name, val in artifact_flags.items():
                cfl[FI[name]] = val
        pc = producer + 1 if i == diff_at else 0x1000 + i
        ot.append(rec(pc, pg, ofl))
        ct.append(rec(pc, pg, cfl))
    return result("limit", ot), result("limit", ct)


class FlagImageCheckTest(unittest.TestCase):
    """The pure satisfiability checker (closed conservative class set)."""

    def test_xor_self_zero_forcing_image(self):
        # xor esi,esi forces the zero-result image regardless of the record
        pre, post = gpr(ESI=0x1234), gpr(ESI=0)
        v, why = run.flag_image_check("xor", 32, ("reg", 6), ("reg", 6),
                                      None, pre, post,
                                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0))
        self.assertEqual(v, "sat", why)
        for claimed in ({"CF": 1}, {"PF": 0}, {"ZF": 0}, {"SF": 1},
                        {"OF": 1}):
            v, why = run.flag_image_check("xor", 32, ("reg", 6), ("reg", 6),
                                          None, pre, post,
                                          fl(**{"CF": 0, "PF": 1, "ZF": 1,
                                                "SF": 0, "OF": 0, **claimed}))
            self.assertEqual((v, claimed), ("unsat", claimed), why)

    def test_sub_imm_image_is_unique(self):
        pre, post = gpr(ESP=0x1000), gpr(ESP=0xFEC)
        want = fl(CF=0, PF=0, ZF=0, SF=0, OF=0)      # 0xFEC: PF(0xEC)=0
        v, why = run.flag_image_check("sub", 32, ("reg", 4), ("imm", 0x14),
                                      None, pre, post, want)
        self.assertEqual(v, "sat", why)
        v, why = run.flag_image_check("sub", 32, ("reg", 4), ("imm", 0x14),
                                      None, pre, post, fl(ZF=1))
        self.assertEqual(v, "unsat", why)            # result 0xFEC != 0
        # the astra shape: pre == 0x14 -> ZF=1 is SAT, but CF/OF must be 0
        pre, post = gpr(ESP=0x14), gpr(ESP=0)
        v, why = run.flag_image_check("sub", 32, ("reg", 4), ("imm", 0x14),
                                      None, pre, post,
                                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0))
        self.assertEqual(v, "sat", why)
        for claimed in ({"CF": 1}, {"OF": 1}):
            v, why = run.flag_image_check("sub", 32, ("reg", 4),
                                          ("imm", 0x14), None, pre, post,
                                          fl(**{"CF": 0, "PF": 1, "ZF": 1,
                                                "SF": 0, "OF": 0, **claimed}))
            self.assertEqual((v, claimed), ("unsat", claimed), why)

    def _page(self, dword: int) -> dict:
        """One mapped page at 0x1000 whose first dword is `dword`."""
        page = bytearray(0x1000)
        page[0:4] = dword.to_bytes(4, "little")
        return {0x1000: bytes(page)}

    def test_mem_sub_imm_image(self):
        # sub dword [ebp+8], 0x14 with the operand pinned in the page
        # snapshot: mem = 0x200 -> 0x1EC: CF=0, PF(0xEC)=0, ZF/SF/OF=0
        pre, post = gpr(EBP=0x0FF8), gpr(EBP=0x0FF8)
        pages = self._page(0x200)
        v, why = run.flag_image_check(
            "sub", 32, ("mem", GPRS.index("EBP"), 8), ("imm", 0x14),
            None, pre, post, fl(CF=0, PF=0, ZF=0, SF=0, OF=0),
            pages=pages)
        self.assertEqual(v, "sat", why)
        # a stale CF=1 claim is UNSAT (0x200 >= 0x14 borrows nothing)
        v, why = run.flag_image_check(
            "sub", 32, ("mem", GPRS.index("EBP"), 8), ("imm", 0x14),
            None, pre, post, fl(CF=1), pages=pages)
        self.assertEqual(v, "unsat", why)

    def test_mem_add_imm_image(self):
        # add dword [ebp+0xc], 2 with mem = 0xFFFFFFFF: result 1
        # (wrapped) -> CF=1 (carry out), OF=0 (negative + positive
        # cannot signed-overflow), PF(1)=0 (odd parity), ZF=0, SF=0
        pre, post = gpr(EBP=0x0FF4), gpr(EBP=0x0FF4)
        pages = self._page(0xFFFFFFFF)
        v, why = run.flag_image_check(
            "add", 32, ("mem", GPRS.index("EBP"), 0xC), ("imm", 2),
            None, pre, post, fl(CF=1, PF=0, ZF=0, SF=0, OF=0),
            pages=pages)
        self.assertEqual(v, "sat", why)
        # the OF=1 claim is UNSAT: (-1 + 2) cannot signed-overflow
        v, why = run.flag_image_check(
            "add", 32, ("mem", GPRS.index("EBP"), 0xC), ("imm", 2),
            None, pre, post, fl(OF=1), pages=pages)
        self.assertEqual(v, "unsat", why)

    def test_reg_dst_mem_src_sub_image(self):
        # the widen5 0x6fb86e4b class: sub ecx, [esp+0x2c] — the operand
        # value from the page snapshot, the result witnessing in ecx
        # mem = 0x14, ecx_pre = 0x214 -> res = 0x200: CF=0, PF(0)=1,
        # ZF/SF/OF=0
        pre, post = gpr(ECX=0x214, ESP=0x0FD4), gpr(ECX=0x200,
                                                    ESP=0x0FD4)
        pages = self._page(0x14)
        v, why = run.flag_image_check(
            "sub", 32, ("reg", GPRS.index("ECX")),
            ("mem", GPRS.index("ESP"), 0x2C), None, pre, post,
            fl(CF=0, PF=1, ZF=0, SF=0, OF=0), pages=pages)
        self.assertEqual(v, "sat", why)
        # the lifted PF=1 claim when the true parity is even: UNSAT
        v, why = run.flag_image_check(
            "sub", 32, ("reg", GPRS.index("ECX")),
            ("mem", GPRS.index("ESP"), 0x2C), None, pre, post,
            fl(PF=0), pages=pages)
        self.assertEqual(v, "unsat", why)

    def test_reg_dst_mem_src_sub_result_mismatch_uncovered(self):
        pre, post = gpr(ECX=0x214, ESP=0x0FD4), gpr(ECX=0x9999,
                                                    ESP=0x0FD4)
        v, why = run.flag_image_check(
            "sub", 32, ("reg", GPRS.index("ECX")),
            ("mem", GPRS.index("ESP"), 0x2C), None, pre, post,
            fl(CF=0), pages=self._page(0x14))
        self.assertEqual(v, "uncovered", why)

    def test_mem_operand_uncovered_without_pages(self):
        # the policy is inert, never wrong: no page snapshot -> no claim
        v, why = run.flag_image_check(
            "sub", 32, ("mem", GPRS.index("EBP"), 8), ("imm", 0x14),
            None, gpr(EBP=0x0FF8), gpr(EBP=0x0FF8), fl(CF=1))
        self.assertEqual(v, "uncovered", why)

    def test_mem_operand_uncovered_page_unmapped(self):
        v, why = run.flag_image_check(
            "sub", 32, ("mem", GPRS.index("EBP"), 8), ("imm", 0x14),
            None, gpr(EBP=0x0FF8), gpr(EBP=0x0FF8), fl(CF=1),
            pages={0x7000: b"\x00" * 0x1000})
        self.assertEqual(v, "uncovered", why)

    def test_mem_cmp_imm_image_regression(self):
        # the refresh-49 class: cmp [ebp+0xc], 0 with mem = 5 -> ZF=0,
        # CF=0 (5 >= 0), SF=0, OF=0, PF(5)=1 (even parity); the stale
        # ZF=1 claim is UNSAT
        pre, post = gpr(EBP=0x0FF4), gpr(EBP=0x0FF4)
        pages = self._page(5)
        v, why = run.flag_image_check(
            "cmp", 32, ("mem", GPRS.index("EBP"), 0xC), ("imm", 0),
            None, pre, post, fl(CF=0, PF=1, ZF=0, SF=0, OF=0),
            pages=pages)
        self.assertEqual(v, "sat", why)
        v, why = run.flag_image_check(
            "cmp", 32, ("mem", GPRS.index("EBP"), 0xC), ("imm", 0),
            None, pre, post, fl(ZF=1), pages=pages)
        self.assertEqual(v, "unsat", why)

    def test_sub_result_mismatch_is_uncovered(self):
        # a record pair that does not witness the sub result: no claim
        v, why = run.flag_image_check("sub", 32, ("reg", 4), ("imm", 0x14),
                                      None, gpr(ESP=0x1000), gpr(ESP=0x9999),
                                      fl())
        self.assertEqual(v, "uncovered", why)

    def test_shl_image_pure_in_result(self):
        # PF/ZF/SF are pure functions of the recorded result; CF is the
        # last bit shifted out; OF is only defined for count == 1
        pre, post = gpr(EAX=0x40000001), gpr(EAX=0x20)
        want = fl(CF=0, PF=0, ZF=0, SF=0)            # CF=bit27(pre); PF(0x20)=0
        v, why = run.flag_image_check("shl", 32, ("reg", 0), None,
                                      ("imm", 5), pre, post, want)
        self.assertEqual(v, "sat", why)
        v, why = run.flag_image_check("shl", 32, ("reg", 0), None,
                                      ("imm", 5), pre, post,
                                      fl(CF=0, PF=1, ZF=1, SF=0))
        self.assertEqual(v, "unsat", why)
        # count 0 leaves flags unchanged: uncovered; cl counts read ECX
        v, _ = run.flag_image_check("shl", 32, ("reg", 0), None,
                                    ("imm", 0), pre, post, want)
        self.assertEqual(v, "uncovered")
        v, _ = run.flag_image_check("shl", 32, ("reg", 0), None,
                                    ("cl", None), gpr(ECX=32), post, want)
        self.assertEqual(v, "uncovered")             # 32 & 31 == 0
        v, why = run.flag_image_check("shl", 32, ("reg", 0), None,
                                      ("cl", None), gpr(ECX=4, EAX=0x10000002),
                                      gpr(EAX=0x20),
                                      fl(CF=1, PF=0, ZF=0, SF=0))
        self.assertEqual(v, "sat", why)              # cl 4 -> CF=bit28
        # count 1 defines OF = MSB(result) ^ CF
        pre, post = gpr(EAX=0xC0000003), gpr(EAX=0x80000006)
        v, why = run.flag_image_check("shl", 32, ("reg", 0), None,
                                      ("imm", 1), pre, post,
                                      fl(CF=1, PF=1, ZF=0, SF=1, OF=0))
        self.assertEqual(v, "sat", why)

    def test_non_flag_writer_is_uncovered(self):
        # a mov imposes no constraint: the policy is inert on it (the
        # "SAT mov" boundary — no artifact verdict can come from one)
        v, why = run.flag_image_check("mov", 32, ("reg", 0), ("imm", 7),
                                      None, gpr(), gpr(EAX=7),
                                      fl(CF=1, PF=1, ZF=1, SF=1, OF=1))
        self.assertEqual(v, "uncovered", why)


class FlagArtifactTest(unittest.TestCase):
    """The traced-pair classification (stream agreement + UNSAT lifted)."""

    def test_unsat_xor_record_is_artifact(self):
        # the widen-3 0x47f8c0 seed-0 shape: xor esi,esi, lifted record
        # CF1/PF0/ZF0/OF1 against its own ESI==0 image
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        art = run.flag_artifact(er, lr, lambda pc: spec_xor_esi())
        self.assertIsNotNone(art)
        self.assertEqual(art["mnemonic"], "xor")
        # the producer is the record BEFORE the diverging one
        self.assertEqual(art["producer"], 0x1002)
        self.assertEqual(art["index"], 3)
        self.assertIn("UNSAT", art["why"])

    def test_unsat_sub_record_is_artifact(self):
        # the widen-3 0x607480 seed-1 shape: entry prologue sub esp,0x14
        # claiming CF1/ZF1/OF1 (ZF=1 => CF=OF=0: UNSAT for ANY input)
        er, lr = pair(0x607483, 6, 2,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=1, ZF=1, SF=0, OF=1),
                      gprlist(ESP=0x14), gprlist(ESP=0))
        art = run.flag_artifact(er, lr, lambda pc: spec_sub_esp_14())
        self.assertIsNotNone(art)
        self.assertEqual(art["mnemonic"], "sub")
        self.assertIn("CF", art["why"])

    def test_shl_mutually_exclusive_records_pick_the_sat_one(self):
        # the widen-3 0x4f7850 seeds 2+6 shape: shl eax,imm; PF/ZF/SF are
        # pure in the agreed result, so exactly one record can be SAT
        er, lr = pair(0x4F786C, 7, 4,
                      fl(CF=0, PF=0, ZF=0, SF=0),
                      fl(CF=0, PF=1, ZF=1, SF=0),
                      gprlist(EAX=0x40000001), gprlist(EAX=0x20))
        art = run.flag_artifact(er, lr, lambda pc: spec_shl_eax_5())
        self.assertIsNotNone(art)
        self.assertEqual(art["mnemonic"], "shl")

    def test_sat_mov_boundary_never_reclassifies(self):
        # flag images differ after a mov (non-writer): uncovered producer,
        # the class never fires, the plain fail stands
        er, lr = pair(0x500000, 5, 2,
                      fl(), fl(CF=1, PF=1, ZF=1, SF=1, OF=1),
                      gprlist(), gprlist(EAX=7))
        self.assertIsNone(run.flag_artifact(er, lr, lambda pc: spec_mov()))

    def test_register_difference_keeps_fail(self):
        # one differing GPR anywhere in the stream: an observable
        # divergence — the artifact class must not mask it
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        pc, (g, f) = lr.trace[4]
        g = list(g)
        g[0] = 1                                     # EAX differs
        lr.trace[4] = rec(pc, g, f)
        self.assertIsNone(run.flag_artifact(er, lr,
                                            lambda pc: spec_xor_esi()))

    def test_write_or_call_difference_keeps_fail(self):
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        lr.writes.append((0x1000, 0x20000000, 4, 1))
        self.assertIsNone(run.flag_artifact(er, lr,
                                            lambda pc: spec_xor_esi()))
        er2, lr2 = pair(0x47f8c4, 5, 3,
                        fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                        fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                        gprlist(ESI=0x9A), gprlist(ESI=0))
        lr2.calls.append((0xFE000010, 0x0FFF0000, 0x401005))
        self.assertIsNone(run.flag_artifact(er2, lr2,
                                            lambda pc: spec_xor_esi()))

    def test_oracle_record_unsat_keeps_fail(self):
        # the guard against a validator bug: if the ORACLE record also
        # violates its own semantics, no artifact is claimed
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=1, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        self.assertIsNone(run.flag_artifact(er, lr,
                                            lambda pc: spec_xor_esi()))

    def test_uncovered_spec_keeps_fail(self):
        # no decoder / memory-form producer: spec None -> no claim
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=1, PF=0, ZF=0, SF=0, OF=1),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        self.assertIsNone(run.flag_artifact(er, lr, lambda pc: None))

    def test_agreeing_images_return_none(self):
        er, lr = pair(0x47f8c4, 5, 3,
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      fl(CF=0, PF=1, ZF=1, SF=0, OF=0),
                      gprlist(ESI=0x9A), gprlist(ESI=0))
        self.assertIsNone(run.flag_artifact(er, lr,
                                            lambda pc: spec_xor_esi()))

    def test_boundary_open_at_last_index_is_artifact(self):
        # the astra --prefix 20000 boundary shape (widen-1 0x4b7180 s1):
        # the diverging image sits at the LAST compared pre-state (no
        # overwrite witness — dead_flag_prefix refuses) — the record is
        # UNSAT for its own operand images, so the class still fires
        er, lr = pair(0x4B7183, 5, 4,
                      fl(CF=0, PF=0, ZF=0, SF=0, OF=0),
                      fl(CF=0, PF=1, ZF=0, SF=1, OF=1),
                      gprlist(ESP=0x1000), gprlist(ESP=0xFEC))
        art = run.flag_artifact(er, lr, lambda pc: spec_sub_esp_14())
        self.assertIsNotNone(art)
        self.assertEqual(art["index"], 4)


class FlagSpecTest(unittest.TestCase):
    """The capstone glue (synthetic fixture bytes; skips without it)."""

    def setUp(self):
        try:
            import capstone  # noqa: F401
        except ImportError:
            self.skipTest("capstone not installed")
        self.old_image = run.G.get("image")
        self.addCleanup(self.restore)

    def restore(self):
        if self.old_image is not None:
            run.G["image"] = self.old_image
        else:
            run.G.pop("image", None)

    def test_flag_spec_decodes_covered_forms(self):
        class FakeImage:
            # authored fixtures: sub esp,0x14 / xor esi,esi / shl eax,1 /
            # and dl,8 (8-bit dst) / shl eax,cl / sub [eax],2 (memory dst)
            code = {
                0x401000: bytes.fromhex("83ec14"),
                0x402000: bytes.fromhex("31f6"),
                0x403000: bytes.fromhex("d1e0"),
                0x404000: bytes.fromhex("80e208"),   # and dl,8: 8-bit dst
                0x405000: bytes.fromhex("d3e0"),
                0x406000: bytes.fromhex("830002"),
            }

            def read(self, va, n):
                base = va & ~0xFFF
                return self.code.get(base, b"\x90" * n)[va - base:][:n]

        run.G["image"] = FakeImage()
        self.assertEqual(run.flag_spec(0x401000),
                         ("sub", 32, ("reg", 4), ("imm", 0x14), None))
        self.assertEqual(run.flag_spec(0x402000),
                         ("xor", 32, ("reg", 6), ("reg", 6), None))
        # shift-by-1: capstone still reports the implicit count operand
        self.assertEqual(run.flag_spec(0x403000),
                         ("shl", 32, ("reg", 0), ("imm", 1), ("imm", 1)))
        # sub-register destinations are not covered; memory destinations
        # decode (refresh-49) and flag_image_check judges them with the
        # page snapshot
        self.assertIsNone(run.flag_spec(0x404000))
        self.assertEqual(run.flag_spec(0x406000),
                         ("add", 32, ("mem", 0, 0), ("imm", 2), None))
        # the cl count form is recognized (capstone reports cl as src)
        self.assertEqual(run.flag_spec(0x405000),
                         ("shl", 32, ("reg", 0), ("cl", None), ("cl", None)))


class PlumbingTest(unittest.TestCase):
    """Verdict rank, verdict table and the artifact-log.jsonl writer."""

    def test_rank_places_record_artifact(self):
        self.assertEqual(run.RANK["record-artifact"], 2.5)
        self.assertGreater(run.RANK["record-artifact"], run.RANK["pass"])
        self.assertLess(run.RANK["record-artifact"],
                        run.RANK["untriaged-liveness"])
        self.assertLess(run.RANK["record-artifact"], run.RANK["flags"])

    def test_verdicts_table_carries_the_class(self):
        self.assertIn("record-artifact", run.VERDICTS)

    def test_write_reports_emits_artifact_log(self):
        temp = tempfile.TemporaryDirectory(prefix="run-", dir=SCRATCH_BASE)
        self.addCleanup(temp.cleanup)
        wd = Path(temp.name) / "out"
        wd.mkdir(parents=True)
        args = SimpleNamespace(workdir=str(wd), seeds=4, seed_base=0,
                               insn_limit=200000, opt="-O1")
        row = {"entry": 0x47F8C0, "key": "0x0047f8c0", "name": "FUN_0047f8c0",
               "group": "leaf", "size": 12, "ops": 9, "insns": 4,
               "verdict": "record-artifact",
               "seeds": {0: {"outcome": "record-artifact", "why": "w",
                             "emu": "limit", "lifted": "limit"}},
               "coverage": 1.0, "dt": "", "noreturn_seeds": 0,
               "artifacts": {0: {"producer": 0x47F8C4, "mnemonic": "xor",
                                 "index": 3, "why": "UNSAT for its own "
                                 "operand images"}}}
        run.write_reports([row], args, {"lifter_hash": "test",
                                        "wall_secs": 0.1})
        log = wd / "artifact-log.jsonl"
        self.assertTrue(log.exists())
        lines = [json.loads(x) for x in log.read_text().splitlines()]
        self.assertEqual(len(lines), 1)
        self.assertEqual(lines[0]["entry"], 0x47F8C0)
        self.assertEqual(lines[0]["seed"], 0)
        self.assertEqual(lines[0]["mnemonic"], "xor")
        md = (wd / "report.md").read_text()
        self.assertIn("record-artifact", md)
        self.assertIn("artifact-log.jsonl", md)


if __name__ == "__main__":
    if not os.environ.get("D2R_KEEP_SCRATCH"):
        for p in SCRATCH_BASE.glob("run-*"):
            shutil.rmtree(p, ignore_errors=True)
    unittest.main(verbosity=2)
