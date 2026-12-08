#!/usr/bin/env python3
"""callee_stubs_test.py — machinery + demo tests for the callee-stubbing
capability (docs/fleet/CALLEE_STUBS.md).

Callee stubbing lets a NON-leaf function enter the differential corpus:
calls out of the body are stubbed on both sides already (seeded triples);
--stub ADDR=RET[=NAME] pins specific callees, address-keyed, to a fixed
EAX return (ECX = EDX = 0), identically in the Unicorn oracle (emu.py)
and the lifted harness (harness.c, stubs.bin "D2DP" trailer). The
verdict is then "verified modulo stubs".

Covered here:

  * run.parse_stubs: the --stub spec grammar and its rejections;
  * scale.select_candidates --nonleaf-float: reserved slots for non-leaf
    FLOAT-hinted census candidates (in no other pool), disjoint from the
    leaf picks, computed jumps excluded, --exclude honoured, clamped,
    deterministic, default behaviour unchanged;
  * the stubs.bin pinned-stub trailer (image.py dump round-trip);
  * the oracle's pinned stub semantics on a synthetic non-leaf fixture
    (pinned EAX, zeroed ECX/EDX, ring index NOT consumed by a pinned
    call, call still logged);
  * lifted-harness parity: same fixture through the real lifter + C
    harness agrees with the pinned oracle (classify pass), and a
    different pin value diverges exactly at the pinned register;
  * a run.py end-to-end demo on the same fixture: --stub makes the
    non-leaf row pass, the report records the pins and per-function
    stub-hit counts, and a bad --stub spec is a CLI error.

Fixtures are synthetic (no game bytes); outputs go to unique dirs under
build/glm2-callee-stubs/. Unicorn is required for the oracle.
"""
from __future__ import annotations

import contextlib
import io
import json
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
try:
    import unicorn  # noqa: F401
except ImportError:
    venv = ROOT / "build/venv/bin/python"
    if venv.exists() and not os.environ.get("D2R_DIFFTEST_REEXEC"):
        os.environ["D2R_DIFFTEST_REEXEC"] = "1"
        os.execv(str(venv), [str(venv), __file__] + sys.argv[1:])
    sys.exit("callee_stubs_test requires Unicorn in build/venv")

sys.path.insert(0, str(ROOT / "tools" / "recomp" / "difftest"))
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

import compare                                              # noqa: E402
import emu                                                  # noqa: E402
import image as image_mod                                   # noqa: E402
import lifted                                               # noqa: E402
import repros                                               # noqa: E402
import run                                                  # noqa: E402
import scale                                                # noqa: E402
from make_fib_pe import build_pe                            # noqa: E402
from state import Plausible, SeedState, STACK_TOP, RET_SENTINEL

BUILD = Path(os.environ.get("D2R_CALLEE_TEST_BUILD",
                            ROOT / "build" / "glm2-callee-stubs"))

# synthetic non-leaf body at 0x401000: two external calls, each result
# captured (EBX / ESI), then ret. The callees (0x500000, 0x500100) are
# outside the image: pure stub-call targets, like unresolved callees are.
FN_ENTRY = 0x401000
CALLEE_A, CALLEE_B = 0x500000, 0x500100


def nonleaf_fixture():
    """(pe_bytes, pcode_fn_doc, x86 code) for the synthetic non-leaf body.

    After the PINNED call the body captures EAX->EBX, ECX->EBP, EDX->EDI
    (so the pinned stub's EAX=RET, ECX=EDX=0 contract is observable);
    after the unpinned call it captures EAX->ESI."""
    EBP = {"space": "register", "offset": 20, "size": 4}
    EDI = {"space": "register", "offset": 28, "size": 4}
    code = bytes.fromhex("e8") + struct.pack("<i", CALLEE_A - 0x401005)
    code += bytes.fromhex("89c389cd89d7")       # mov ebx,eax; mov ebp,ecx; mov edi,edx
    code += bytes.fromhex("e8") + struct.pack("<i", CALLEE_B - 0x401010)
    code += bytes.fromhex("89c6")                       # mov esi, eax
    code += bytes.fromhex("c3")                         # ret
    fn = repros.Fn(FN_ENTRY)

    def call(pc, nxt, target):
        # `call rel32` p-code like the Ghidra export: push next, then CALL
        fn.insn(pc, nxt,
                ("INT_SUB", [repros.r("ESP"), repros.c(4)],
                 repros.r("ESP")),
                ("STORE", [repros.SP, repros.r("ESP"),
                           repros.c(nxt, 4)], None),
                ("CALL", [repros.ram(target)], None))

    call(0x401000, 0x401005, CALLEE_A)
    fn.insn(0x401005, 0x401007, ("COPY", [repros.r("EAX")],
                                 repros.r("EBX")))
    fn.insn(0x401007, 0x401009, ("COPY", [repros.r("ECX")], EBP))
    fn.insn(0x401009, 0x40100b, ("COPY", [repros.r("EDX")], EDI))
    call(0x40100b, 0x401010, CALLEE_B)
    fn.insn(0x401010, 0x401012, ("COPY", [repros.r("EAX")],
                                 repros.r("ESI")))
    fn.ret(0x401012)
    return build_pe(code), fn


def cfn(entry: int, insns: int, leaf: bool = True, thunk: bool = False,
        float_insn: int = 0, computed_jump: bool = False) -> dict:
    return {"name": f"FUN_{entry:08x}", "entry": entry, "insns": insns,
            "thunk": thunk, "leaf": leaf, "float_insn": float_insn,
            "computed_jump": computed_jump}


def census(*fns: dict) -> dict:
    return {"binary": "synthetic", "image_base": 0x400000,
            "function_count": len(fns), "thunk_count": 0,
            "functions": list(fns)}


class CalleeStubTests(unittest.TestCase):
    def setUp(self):
        parent = BUILD
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="callee-stubs-",
                                           dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        original_cwd = Path.cwd()
        self.addCleanup(os.chdir, original_cwd)
        # run.main() pins the lifter/runtime to a snapshot in its workdir
        # (lifted.SRC, sys.modules["pcodelift"]); undo that per test
        src, mod = dict(lifted.SRC), sys.modules.get("pcodelift")
        self.addCleanup(lambda: (lifted.SRC.clear(), lifted.SRC.update(src)))
        self.addCleanup(lambda: sys.modules.__setitem__("pcodelift", mod)
                        if mod else sys.modules.pop("pcodelift", None))

    def quiet(self, action):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            value = action()
        return value, out.getvalue(), err.getvalue()

    # ---- --stub spec grammar ------------------------------------------

    def test_parse_stubs_accepts_addr_ret_name_and_decimal(self):
        pins, names = run.parse_stubs(
            ["0x500000=1=IsReady", "0x402000=0", "16=255"])
        self.assertEqual(pins, {0x500000: 1, 0x402000: 0, 16: 255})
        self.assertEqual(names, {0x500000: "IsReady"})

    def test_parse_stubs_rejects_bad_grammar_and_duplicates(self):
        for bad in ("0x500000", "=1", "0x500000=", "0x500000=1=2=3",
                    "0x500000=1e3", "0x100000000=1", "0x500000=0x100000000",
                    ""):
            with self.subTest(bad=bad):
                self.assertRaises(ValueError, run.parse_stubs, [bad])
        with self.subTest(bad="pinned twice"):
            self.assertRaises(ValueError, run.parse_stubs,
                              ["0x500000=1", "0x500000=2=second"])

    # ---- selection integration ----------------------------------------

    def test_nonleaf_float_reservation_is_disjoint_deterministic_clamped(self):
        cen = census(
            cfn(0x401000, 30, leaf=True),                    # leaf control
            cfn(0x401100, 40, leaf=True, float_insn=5),      # float leaf
            cfn(0x402000, 50, leaf=False),                   # non-leaf plain
            cfn(0x403000, 60, leaf=False, float_insn=7),     # TARGET pool
            cfn(0x403100, 61, leaf=False, float_insn=7),     # TARGET pool
            cfn(0x403200, 62, leaf=False, float_insn=7,
                computed_jump=True),                         # kept out
            cfn(0x403300, 400, leaf=False, float_insn=7),    # over the bound
            cfn(0x403400, 63, leaf=False, float_insn=7, thunk=True),
        )
        base = scale.select_candidates(cen, 2, 200)
        self.assertEqual(base["entries"], [0x401000])
        self.assertEqual(base["nonleaf_float_picked"], 0)
        sel = scale.select_candidates(cen, 2, 200, nonleaf_float_count=2)
        self.assertEqual(sel["entries"], [0x401000,
                                          0x403000, 0x403100])
        self.assertEqual(sel["nonleaf_float_picked"], 2)
        self.assertEqual(sel["nonleaf_float_pool"], 2)
        # disjointness, determinism, exclusion, clamping
        again = scale.select_candidates(cen, 2, 200, nonleaf_float_count=2)
        self.assertEqual(sel["entries"], again["entries"])
        excl = scale.select_candidates(cen, 2, 200, nonleaf_float_count=2,
                                       exclude={0x403000})
        self.assertNotIn(0x403000, excl["entries"])
        self.assertIn(0x403100, excl["entries"])
        one = scale.select_candidates(cen, 2, 200, nonleaf_float_count=9)
        self.assertEqual(one["nonleaf_float_picked"], 2)
        # the plain --nonleaf stratum still drops float hints (unchanged)
        nl = scale.select_candidates(cen, 2, 200, nonleaf_count=4)
        self.assertNotIn(0x403000, nl["entries"])
        self.assertEqual(nl["nonleaf_picked"], 1)

    # ---- stubs.bin pinned-stub trailer ---------------------------------

    def test_stub_bin_trailer_round_trips_sorted_pins(self):
        img = image_mod.Image.__new__(image_mod.Image)
        img.segments = [(0x400000, bytearray(16))]
        img.ret_n = {0x400000: 0}
        out = self.root / "stubs.bin"
        img.dump(str(self.root / "image.bin"), str(out),
                 [(CALLEE_B, 3), (CALLEE_A, 7)])
        data = out.read_bytes()
        self.assertEqual(data[:4], b"D2DS")
        n = struct.unpack_from("<I", data, 4)[0]
        self.assertEqual(n, 1)                       # ret_n table unchanged
        off = 8 + 8 * n
        self.assertEqual(data[off:off + 4], b"D2DP")
        m = struct.unpack_from("<I", data, off + 4)[0]
        self.assertEqual(m, 2)
        pairs = [struct.unpack_from("<II", data, off + 8 + 8 * i)
                 for i in range(m)]
        self.assertEqual(pairs, [(CALLEE_A, 7), (CALLEE_B, 3)])
        img.dump(str(self.root / "image.bin"), str(out))
        data = out.read_bytes()
        off = 8 + 8
        self.assertEqual(struct.unpack_from("<I", data, off + 4)[0], 0)

    # ---- oracle semantics ----------------------------------------------

    def oracle_run(self, stubs=None, cleanup=0, noreturn=False):
        """Synthetic non-leaf body (two external calls) + pinned oracle run."""
        pe, fn = nonleaf_fixture()
        first = pe.index(bytes.fromhex("e8fbef0f00"))
        code = pe[first:first + 32]
        image = type("Img", (), {})()
        image.segments = [(0x401000, bytearray(code.ljust(0x1000, b"\0")))]
        image.imports = {}
        image.ret_n = {CALLEE_A: cleanup}
        if noreturn:
            fn.ops = [op for op in fn.ops if op["pc"] == FN_ENTRY]
        image.read = lambda va, n: (
            bytes(image.segments[0][1][va - 0x401000:va - 0x401000 + n])
            if 0x401000 <= va < 0x401100 else b"")
        oracle = emu.Oracle(image, {"entry": FN_ENTRY}, fn.ops, stubs=stubs)
        st = SeedState(FN_ENTRY, 3, Plausible(0x400000, 0x401000))
        if cleanup:
            # Callee discards an argument slot; relocate the caller return.
            st.overrides[STACK_TOP + cleanup] = struct.pack("<I", RET_SENTINEL)
        return oracle, oracle.run(st), st, fn, image

    def test_pinned_stub_returns_chosen_value_without_consuming_the_ring(self):
        _oracle, plain, st, _fn, _img = self.oracle_run()
        self.assertEqual(plain.status, "ok")
        # (target, esp after the x86 push, pushed return address) — the
        # lifted side's pushed ESP + next match exactly (harness CALL log)
        self.assertEqual(plain.calls,
                         [(CALLEE_A, STACK_TOP - 4, 0x401005),
                          (CALLEE_B, STACK_TOP - 4, 0x401010)])
        self.assertEqual(plain.regs["EBX"], st.stub_vals[0][0])
        self.assertEqual(plain.regs["ESI"], st.stub_vals[1][0])
        _o1, pinned, st, _fn, _img = self.oracle_run({CALLEE_A: 0x1234})
        self.assertEqual(pinned.status, "ok")
        # the PINNED callee's contract, captured by the body:
        # EAX = RET, ECX = EDX = 0 at the pinned call
        self.assertEqual(pinned.regs["EBX"], 0x1234)
        self.assertEqual(pinned.regs["EBP"], 0)
        self.assertEqual(pinned.regs["EDI"], 0)
        # final EAX/ESI come from the second, unpinned callee
        self.assertEqual(pinned.regs["EAX"], st.stub_vals[0][0])
        # the pinned call consumed no ring index: the SECOND (unpinned)
        # call gets triple 0, not triple 1
        self.assertEqual(pinned.regs["ESI"], st.stub_vals[0][0])
        # the pinned call is still logged — the call log is part of the
        # oracle-vs-lifted comparison
        self.assertEqual(pinned.calls,
                         [(CALLEE_A, STACK_TOP - 4, 0x401005),
                          (CALLEE_B, STACK_TOP - 4, 0x401010)])
        self.assertEqual(pinned.regs["EIP"], RET_SENTINEL)

    # ---- lifted parity ---------------------------------------------------

    def lifted_run(self, fn, image, pins, oracle, oracle_result, st):
        image_bin = self.root / "image.bin"
        stubs_bin = self.root / "stubs.bin"
        image_mod.Image.dump(image, str(image_bin), str(stubs_bin), pins)
        if not hasattr(self, "objs"):
            self.objs = lifted.build_runtime(self.root / "obj", "-O1")
        objs = self.objs
        text, _info = lifted.lift(fn.doc(), set(), code_reader=image.read)
        ok, err, exe = lifted.compile_function(text, self.root / "fn", objs,
                                               "-O1")
        self.assertTrue(ok, err)
        cases = self.root / f"cases{len(pins)}.bin"
        lifted.write_cases(cases, FN_ENTRY, oracle.pcs, 100,
                           [(st, oracle_result.pages, False)], noret=oracle.noret_next)
        got, herr = lifted.run_harness(exe, str(image_bin), str(stubs_bin),
                                       cases, 60)
        self.assertEqual(herr, "")
        return got

    def test_lifted_harness_matches_the_pinned_oracle(self):
        oracle, pinned, st, fn, image = self.oracle_run({CALLEE_A: 0x1234})
        got = self.lifted_run(fn, image, [(CALLEE_A, 0x1234)], oracle,
                              pinned, st)
        lr = got.get(st.seed)
        self.assertIsNotNone(lr)
        self.assertEqual(compare.classify(pinned, lr), ("pass", ""))
        self.assertEqual(lr.calls, pinned.calls)
        self.assertEqual(lr.regs["EBX"], 0x1234)
        self.assertEqual(lr.regs["ESI"], st.stub_vals[0][0])
        # stub-value sensitivity: a different pin diverges at the pinned
        # callee's captured result — stubs are trusted inputs, and the
        # comparison still covers everything around them
        _o2, other, st2, fn, image = self.oracle_run({CALLEE_A: 0x1234})
        bad = self.lifted_run(fn, image, [(CALLEE_A, 0x4321)], _o2, other,
                              st2)
        outcome, why = compare.classify(other, bad.get(st2.seed))
        self.assertEqual(outcome, "fail")
        self.assertIn("EBX", why)

    # ---- end-to-end run.py demo -------------------------------------------

    def test_run_demo_pins_a_non_leaf_row_end_to_end(self):
        pe, fn = nonleaf_fixture()
        pcode = self.root / "synthetic.jsonl"
        pcode.write_text(json.dumps(fn.doc()) + "\n")
        meta = self.root / "synthetic_meta.json"
        meta.write_text('{"imports": []}\n')
        pe_path = self.root / "synthetic.exe"
        pe_path.write_bytes(pe)
        out = self.root / "demo"
        args = ["--pcode", str(pcode), "--meta", str(meta), "--pe",
                str(pe_path), "--workdir", str(out), "--funcs", "all",
                "--seeds", "2", "--jobs", "1", "--cache-dir", "",
                "--stub", f"{CALLEE_A:#x}=7=Answer", "--stub",
                f"{CALLEE_B:#x}=0"]
        rc, stdout, stderr = self.quiet(lambda: run.main(args))
        self.assertEqual(rc, 0, stdout + stderr)
        report = json.loads((out / "report.json").read_text())
        row = report["functions"][0]
        self.assertEqual(row["entry"], FN_ENTRY)
        self.assertEqual(row["verdict"], "pass")
        self.assertEqual(row["stub_hits"],
                         {f"{CALLEE_A:#x}": 2, f"{CALLEE_B:#x}": 2})
        self.assertEqual(report["meta"]["stubs"],
                         [{"addr": f"{CALLEE_A:#010x}", "ret": f"{7:#010x}",
                           "name": "Answer"},
                          {"addr": f"{CALLEE_B:#010x}",
                           "ret": f"{0:#010x}", "name": ""}])
        self.assertIn("pinned stub", stdout)
        # control: the same fixture WITHOUT pins also passes (the seeded
        # stub triples are the default stub policy; pins only make the
        # callee returns chosen instead of random). Stub values themselves
        # are trusted inputs — never cross-checked — which is exactly the
        # "verified modulo stubs" trust model.
        plain = self.root / "plain"
        args_plain, skip = [], False
        for a in args:                       # strip every --stub + its value
            if skip:
                skip = False
            elif a == "--stub":
                skip = True
                continue
            else:
                args_plain.append(a)
        args_plain[args_plain.index("--workdir") + 1] = str(plain)
        rc, stdout, stderr = self.quiet(lambda: run.main(args_plain))
        self.assertEqual(rc, 0, stdout + stderr)
        report = json.loads((plain / "report.json").read_text())
        self.assertEqual(report["functions"][0]["verdict"], "pass")
        self.assertNotIn("stub_hits", report["functions"][0])
        self.assertEqual(report["meta"]["stubs"], [])

    def test_run_rejects_a_bad_stub_spec_as_cli_error(self):
        pe, fn = nonleaf_fixture()
        pcode = self.root / "synthetic.jsonl"
        pcode.write_text(json.dumps(fn.doc()) + "\n")
        meta = self.root / "synthetic_meta.json"
        meta.write_text('{"imports": []}\n')
        pe_path = self.root / "synthetic.exe"
        pe_path.write_bytes(pe)
        with self.assertRaises(SystemExit) as stopped:
            self.quiet(lambda: run.main(
                ["--pcode", str(pcode), "--meta", str(meta), "--pe",
                 str(pe_path), "--workdir", str(self.root / "err"),
                 "--funcs", "all", "--seeds", "1", "--jobs", "1",
                 "--cache-dir", "", "--stub", "nonsense"]))
        self.assertEqual(stopped.exception.code, 2)

    def test_cleanup_and_noreturn_keep_priority_over_pins(self):
        for cleanup, noreturn in ((8, False), (0, True)):
            with self.subTest(cleanup=cleanup, noreturn=noreturn):
                oracle, er, st, fn, img = self.oracle_run(
                    {CALLEE_A: 0}, cleanup=cleanup, noreturn=noreturn)
                got = self.lifted_run(fn, img, [(CALLEE_A, 0)], oracle, er, st)
                self.assertEqual(compare.classify(er, got[st.seed]), ("pass", ""))
                self.assertEqual(er.status, "noreturn" if noreturn else "ok")
                if noreturn:
                    self.assertEqual(er.regs["EAX"], st.regs["EAX"])
                    self.assertEqual(len(er.calls), 1)
                else:
                    self.assertEqual(er.regs["ESP"], STACK_TOP + cleanup + 4)
                    self.assertEqual(er.calls[1][1], STACK_TOP + cleanup - 4)

    def test_pin_serialization_rejects_duplicates_and_bad_ranges(self):
        _o, _er, _st, _fn, img = self.oracle_run()
        for pins in ([(CALLEE_A, 0), (CALLEE_A, 1)],
                     [(-1, 0)], [(CALLEE_A, 1 << 32)]):
            with self.subTest(pins=pins), self.assertRaises(ValueError):
                image_mod.Image.dump(img, str(self.root / "i.bin"),
                                     str(self.root / "s.bin"), pins)

    def test_legacy_and_malformed_pin_trailers(self):
        oracle, er, st, fn, img = self.oracle_run()
        got = self.lifted_run(fn, img, [], oracle, er, st)
        self.assertEqual(compare.classify(er, got[st.seed]), ("pass", ""))
        stubfile = self.root / "stubs.bin"
        raw = stubfile.read_bytes()
        legacy = raw[:-8]  # remove empty D2DP trailer
        for trailer, valid in ((b"", True), (b"D2", False),
                               (b"D2DP", False),
                               (b"D2DP" + struct.pack("<I4I", 2,
                                CALLEE_B, 0, CALLEE_A, 0), False),
                               (b"D2DP" + struct.pack("<I4I", 2,
                                CALLEE_A, 0, CALLEE_A, 1), False)):
            with self.subTest(trailer=trailer):
                stubfile.write_bytes(legacy + trailer)
                got, err = lifted.run_harness(self.root / "fn/harness",
                    str(self.root / "image.bin"), str(stubfile),
                    self.root / "cases0.bin", 60)
                if valid:
                    self.assertEqual(err, "")
                    self.assertEqual(compare.classify(er, got[st.seed]),
                                     ("pass", ""))
                else:
                    self.assertFalse(got)
                    self.assertIn("harness failed", err)

    def test_unsupported_x87_is_a_coverage_gap_even_with_pins(self):
        oracle, _er, st, fn, img = self.oracle_run({CALLEE_A: 7})
        # Authored x87 operation after the two calls: FLD1; FSIN; RET.
        # Exact fp80 mode deliberately traps on unsupported transcendental input.
        img.segments[0][1][18:23] = bytes.fromhex("d9e8d9fec3")
        fn.ops = [op for op in fn.ops if op["pc"] != 0x401012]
        fn.insn(0x401012, 0x401014,
                ("INT2FLOAT", [repros.c(1)], repros.r("ST0")))
        fn.insn(0x401014, 0x401016,
                ("CALLOTHER", [repros.c(114), repros.r("ST0")], repros.r("ST0")))
        fn.ret(0x401016)
        oracle = emu.Oracle(img, {"entry": FN_ENTRY}, fn.ops,
                            stubs={CALLEE_A: 7})
        er = oracle.run(st)
        self.assertEqual(er.status, "ok")
        import pcodelift
        base = pcodelift.FuncLifter

        class ExactLifter(base):
            def __init__(self, *args, **kwargs):
                super().__init__(*args, **kwargs, x87="fp80-standalone")

        with patch.object(pcodelift, "FuncLifter", ExactLifter):
            got = self.lifted_run(fn, img, [(CALLEE_A, 7)], oracle, er, st)
        verdict, why = compare.classify(er, got[st.seed])
        self.assertEqual(verdict, "lift-trap", why)
        self.assertIn("fp80-unsupported-operation", why)
        self.assertEqual(scale.CATEGORY[verdict], "UNSUPPORTED-OPS")


if __name__ == "__main__":
    unittest.main()
