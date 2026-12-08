#!/usr/bin/env python3
"""Synthetic oracle/harness guards; all fixtures and outputs stay in build/."""
from __future__ import annotations

import contextlib
import copy
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
try:
    import unicorn  # noqa: F401
except ImportError:
    venv = ROOT / "build/venv/bin/python"
    if venv.exists() and not os.environ.get("D2R_DIFFTEST_REEXEC"):
        os.environ["D2R_DIFFTEST_REEXEC"] = "1"
        os.execv(str(venv), [str(venv), __file__] + sys.argv[1:])
    sys.exit("test_difftest requires Unicorn in build/venv (see README.md)")

sys.path.insert(0, str(HERE.parent))
import compare
import emu
import index
import lifted
import paths
import repros
import run
from make_fib_pe import build_pe
from state import FLAGS, GPRS, Plausible, SeedState, STACK_TOP, RET_SENTINEL


def result(status="ok", pc=0):
    return SimpleNamespace(status=status, status_pc=pc, status_detail="",
                           regs={name: 0 for name in GPRS + ["EIP"]},
                           flags={name: 0 for name, _, _ in FLAGS},
                           dirty={}, calls=[], trace=[], writes=[], fault_addr=0)


def snap(r):
    return tuple(r.regs[n] for n in GPRS), tuple(r.flags[n] for n, _, _ in FLAGS)


def writer(pc, name):
    off = next(off for n, off, _ in FLAGS if n == name) if name not in GPRS else 4 * GPRS.index(name)
    return {"pc": pc, "next": pc + 1, "seq": 0, "op": "COPY",
            "inputs": [], "out": [{"space": "register", "offset": off,
                                      "size": 4 if name in GPRS else 1}]}


class DifftestTests(unittest.TestCase):
    def setUp(self):
        parent = ROOT / "build/test-difftest"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="synthetic-", dir=parent)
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

    def fixture(self):
        pe = self.root / "synthetic.exe"
        pe.write_bytes(build_pe(b"\xb8\x07\x00\x00\x00\xc3"))
        fn = repros.Fn(0x401000).insn(0x401000, 0x401005,
                                   ("COPY", [repros.c(7)], repros.r("EAX")))
        fn.ret(0x401005)
        pcode = self.root / "synthetic.jsonl"
        pcode.write_text(json.dumps(fn.doc()) + "\n")
        meta = self.root / "synthetic_meta.json"
        meta.write_text('{"imports": []}\n')
        return pcode, meta, pe

    def quiet(self, action):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            value = action()
        return value, out.getvalue(), err.getvalue()

    def test_cli_synthetic_original_vs_lifted_and_report_provenance(self):
        pcode, meta, pe = self.fixture()
        out = self.root / "output"
        args = ["--pcode", str(pcode), "--meta", str(meta), "--pe", str(pe),
                "--workdir", str(out), "--funcs", "all", "--seeds", "2",
                "--jobs", "1"]
        rc, stdout, stderr = self.quiet(lambda: run.main(args))
        self.assertEqual(rc, 0, stdout + stderr)
        report = json.loads((out / "report.json").read_text())
        self.assertEqual(report["functions"][0]["verdict"], "pass")
        self.assertEqual(len(report["functions"][0]["seeds"]), 2)
        self.assertTrue(report["meta"]["inputs_stable"])
        self.assertEqual(report["meta"]["inputs"]["pcode"]["path"], str(pcode))
        self.assertEqual(len(report["meta"]["input_sha256"]["pcode"]), 64)

    def test_cli_reports_wrong_lifted_value_and_returns_nonzero(self):
        pcode, meta, pe = self.fixture()
        pcode.write_text(pcode.read_text().replace('"offset": 7,', '"offset": 8,', 1))
        out = self.root / "negative"
        rc, stdout, stderr = self.quiet(lambda: run.main([
            "--pcode", str(pcode), "--meta", str(meta), "--pe", str(pe),
            "--workdir", str(out), "--funcs", "all", "--seeds", "1", "--jobs", "1"]))
        self.assertEqual(rc, 1, stdout + stderr)
        report = json.loads((out / "report.json").read_text())
        self.assertEqual(report["functions"][0]["verdict"], "fail")
        self.assertIn("EAX", report["functions"][0]["first"])

    def test_cache_invalidates_same_size_same_path_and_restored_mtime(self):
        pcode, _, pe = self.fixture()
        cache = self.root / "index.json"
        first, _, _ = self.quiet(lambda: index.load(str(pcode), str(pe), str(cache)))
        old = pcode.stat()
        pcode.write_text(pcode.read_text().replace('"offset": 7,', '"offset": 8,', 1))
        self.assertEqual(pcode.stat().st_size, old.st_size)
        os.utime(pcode, ns=(old.st_atime_ns, old.st_mtime_ns))
        second, _, _ = self.quiet(lambda: index.load(str(pcode), str(pe), str(cache)))
        self.assertNotEqual(first["jsonl_sha256"], second["jsonl_sha256"])
        self.assertNotEqual(first["sources"], second["sources"])
        doc = index.read_function(second["jsonl"], second["functions"][str(0x401000)])
        self.assertEqual(doc["ops"][0]["inputs"][0]["offset"], 8)
        with patch.object(index, "build", side_effect=AssertionError("cache was not reused")):
            index.load(str(pcode), str(pe), str(cache))

    def test_cache_invalidates_changed_pe_and_repointed_export(self):
        pcode, _, pe = self.fixture()
        cache = self.root / "index.json"
        link = self.root / "export.jsonl"
        link.symlink_to(pcode)
        first, _, _ = self.quiet(lambda: index.load(str(link), str(pe), str(cache)))
        other = self.root / "other.jsonl"
        other.write_text(pcode.read_text())
        link.unlink()
        link.symlink_to(other)
        second, _, _ = self.quiet(lambda: index.load(str(link), str(pe), str(cache)))
        self.assertNotEqual(first["sources"]["pcode"], second["sources"]["pcode"])
        pe.write_bytes(build_pe(b"\xb8\x08\x00\x00\x00\xc3"))
        third, _, _ = self.quiet(lambda: index.load(str(link), str(pe), str(cache)))
        self.assertNotEqual(second["pe_sha256"], third["pe_sha256"])

    def test_cli_rejects_output_traversal_priv_external_and_directory_symlinks(self):
        permitted = self.root / "build"
        permitted.mkdir()
        outside = self.root / "outside"
        outside.mkdir()
        link = permitted / "redirect"
        link.symlink_to(outside, target_is_directory=True)
        with patch.object(run, "ROOT", self.root), patch.object(paths, "ROOT", self.root):
            for out in (self.root / "tools", self.root / "priv", permitted / "../outside",
                        Path("/tmp/difftest-unapproved"), link):
                with self.subTest(out=out):
                    with self.assertRaises(SystemExit) as stopped:
                        _, _, err = self.quiet(lambda: run.main(["--workdir", str(out)]))
                    self.assertEqual(stopped.exception.code, 2)
            self.assertEqual(paths.destination(permitted / "safe"), permitted / "safe")
        self.assertEqual(list(outside.iterdir()), [])

    def test_writers_reject_individual_file_and_subdirectory_symlinks(self):
        sentinel = self.root / "sentinel"
        sentinel.write_text("unchanged")
        with patch.object(paths, "ROOT", self.root):
            out = self.root / "build/output"
            out.mkdir(parents=True)
            for name, action in (
                    ("report.md", lambda: run.write_reports([], SimpleNamespace(workdir=out), {})),
                    ("lifted.c", lambda: lifted.compile_function("derived", out, [], "-O1")),
                    ("harness", lambda: lifted.compile_function("derived", out, [], "-O1")),
                    ("cases.bin", lambda: lifted.write_cases(out / "cases.bin", 0, [], 1, [])),
                    ("cpu_dt.o", lambda: lifted.build_runtime(out, "-O1"))):
                with self.subTest(name=name):
                    link = out / name
                    link.symlink_to(sentinel)
                    with self.assertRaisesRegex(ValueError, "ignored build/"):
                        action()
                    link.unlink()
                    self.assertEqual(sentinel.read_text(), "unchanged")
            (out / "fn").symlink_to(self.root / "outside", target_is_directory=True)
            with self.assertRaisesRegex(ValueError, "ignored build/"):
                paths.destination(out / "fn/entry/lifted.c")

    def test_index_cli_rejects_unignored_cache_before_reading_game_inputs(self):
        command = [sys.executable, str(HERE / "index.py"), "--cache", str(ROOT / "tools/unapproved-index.json"),
                   "--pcode", str(self.root / "missing.jsonl")]
        completed = subprocess.run(command, capture_output=True, text=True, timeout=10)
        self.assertNotEqual(completed.returncode, 0)
        self.assertIn("ignored build/", completed.stderr)

    def harness_output(self):
        return ("SEED 0\nSTATUS ok 00000000\nREGS " + " ".join(["00000000"] * 9)
                + "\nFLAGS 0 0 0 0 0 0 0\nSTEPS 1\nEND\n")

    def test_nonzero_harness_and_timeout_never_accept_completed_seed(self):
        output = self.harness_output()
        for response in (subprocess.CompletedProcess([], 9, output, "synthetic failure"),
                         subprocess.TimeoutExpired("harness", 1, output=output)):
            with self.subTest(response=response):
                kwargs = {"side_effect": response} if isinstance(response, Exception) else {"return_value": response}
                with patch.object(lifted.subprocess, "run", **kwargs):
                    got, err = lifted.run_harness(Path("unused"), "unused", "unused", Path("unused"), 1)
                self.assertEqual(got, {})
                self.assertIn("failed rc=", err)

    def test_incomplete_harness_output_never_passes(self):
        for output in ("SEED 0\nSTATUS ok 0\nEND\n", self.harness_output().replace("FLAGS 0 0 0 0 0 0 0\n", ""),
                       self.harness_output().replace("END\n", "")):
            with patch.object(lifted.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, output, "")):
                got, _ = lifted.run_harness(Path("unused"), "unused", "unused", Path("unused"), 1)
            self.assertNotEqual(compare.classify(result(), got.get(0))[0], "pass")

    def test_missing_or_incomplete_oracle_never_passes(self):
        self.assertEqual(compare.classify(None, result())[0], "inconclusive")
        broken = result()
        broken.regs = {}
        self.assertEqual(compare.classify(broken, broken)[0], "inconclusive")
        for status in ("uc:1", "fault-esp", "limit", "pages"):
            self.assertEqual(compare.classify(result(status), result(status))[0], "inconclusive")

    def test_return_state_stop_status_and_noreturn_target_are_compared(self):
        original, lifted_result = result(), result()
        for change in (lambda r: r.regs.update(EIP=1), lambda r: r.regs.update(ESP=4),
                       lambda r: setattr(r, "status", "limit"), lambda r: r.calls.append((1, 2, 3)),
                       lambda r: r.dirty.update({0x10000: 7})):
            candidate = copy.deepcopy(lifted_result)
            change(candidate)
            self.assertEqual(compare.classify(original, candidate)[0], "fail")
        self.assertEqual(compare.classify(result("noreturn", 1), result("noreturn", 2))[0], "fail")

    def test_trace_upgrade_cannot_hide_a_stop_difference(self):
        for candidate in (result("limit"), result("noreturn", 2)):
            original = result() if candidate.status == "limit" else result("noreturn", 1)
            original.trace = [(0x1000, snap(original))]
            candidate.trace = [(0x1000, snap(candidate))]
            self.assertFalse(compare.first_divergence(original, candidate, [])["undef_only"])

    def test_exception_pairing_checks_vector_and_location(self):
        original, candidate = result("exc:3", 0x1001), result("trap", 0x1000)
        candidate.status_detail = "CALLOTHER swi-INT3-INTERRUPT"
        self.assertEqual(compare.classify(original, candidate)[0], "pass")
        candidate.status_detail = "CALLOTHER swi-INT6-INTERRUPT"
        self.assertNotEqual(compare.classify(original, candidate)[0], "pass")
        candidate.status_pc = 0x2000
        self.assertNotEqual(compare.classify(original, candidate)[0], "pass")
        # the runtime's exception report (d2r_interrupt) pairs the same way
        candidate.status_pc = 0x1000
        candidate.status_detail = ("INT 03h raises EXCEPTION_BREAKPOINT "
                                   "(code 80000003) at 00001000: this "
                                   "runtime has no SEH delivery")
        self.assertEqual(compare.classify(original, candidate)[0], "pass")
        candidate.status_detail = candidate.status_detail.replace(
            "INT 03h", "INT 06h")
        self.assertNotEqual(compare.classify(original, candidate)[0], "pass")
        candidate.status_detail = candidate.status_detail.replace(
            "INT 06h", "INT 03h")
        candidate.status_pc = 0x2000
        self.assertNotEqual(compare.classify(original, candidate)[0], "pass")

    def test_undefined_mul_flags_are_masked_but_defined_carry_is_compared(self):
        original, candidate = result(), result()
        initial = snap(original)
        candidate.flags["ZF"] = 1
        original.trace = [(0x1000, initial), (0x1001, snap(original))]
        candidate.trace = [(0x1000, initial), (0x1001, snap(candidate))]
        mn = lambda pc: "mul" if pc == 0x1000 else "ret"
        self.assertTrue(compare.first_divergence(original, candidate, [], mn)["undef_only"])
        candidate.flags["CF"] = 1
        candidate.trace[-1] = (0x1001, snap(candidate))
        self.assertFalse(compare.first_divergence(original, candidate, [], mn)["undef_only"])

    def test_later_defined_write_ends_undefined_flag_mask_including_last_instruction(self):
        original, candidate = result(), result()
        initial = snap(original)
        candidate.flags["ZF"] = 1
        original.trace = [(0x1000, initial), (0x1001, snap(original))]
        candidate.trace = [(0x1000, initial), (0x1001, snap(candidate))]
        ops = [writer(0x1001, "ZF")]
        mn = lambda pc: "mul" if pc == 0x1000 else "test"
        self.assertFalse(compare.first_divergence(original, candidate, ops, mn)["undef_only"])

    def test_zero_bsf_only_masks_its_destination_and_later_write_ends_mask(self):
        original, candidate = result(), result()
        original.flags["ZF"] = candidate.flags["ZF"] = 1
        initial = snap(original)
        candidate.regs["EAX"] = 1
        original.trace = [(0x1000, initial), (0x1001, snap(original))]
        candidate.trace = [(0x1000, initial), (0x1001, snap(candidate))]
        ops = [writer(0x1000, "EAX")]
        mn = lambda pc: "bsf" if pc == 0x1000 else "nop"
        self.assertTrue(compare.first_divergence(original, candidate, ops, mn)["undef_only"])
        ops.append(writer(0x1001, "EAX"))
        self.assertFalse(compare.first_divergence(original, candidate, ops, mn)["undef_only"])
        ops.pop()
        candidate.regs["EBX"] = 1
        candidate.trace[-1] = (0x1001, snap(candidate))
        self.assertFalse(compare.first_divergence(original, candidate, ops, mn)["undef_only"])
        # A 16-bit BSF may leave AX undefined, but cannot corrupt EAX's
        # unchanged upper half. Mask only the written destination bits.
        candidate.regs["EBX"] = 0
        ops[0]["out"][0]["size"] = 2
        candidate.trace[-1] = (0x1001, snap(candidate))
        self.assertTrue(compare.first_divergence(original, candidate, ops, mn)["undef_only"])
        candidate.regs["EAX"] |= 0x10000
        candidate.trace[-1] = (0x1001, snap(candidate))
        self.assertFalse(compare.first_divergence(original, candidate, ops, mn)["undef_only"])

    def test_count_dependent_shift_flags_never_mask_defined_count_one_overflow(self):
        for name in compare.SHIFT_ROTATE:
            self.assertEqual(compare.undefined_flags(compare.Mnemonic(name, 1), (0,) * 8), set())
            self.assertIn("OF", compare.undefined_flags(compare.Mnemonic(name, 2), (0,) * 8))
            self.assertEqual(compare.undefined_flags(compare.Mnemonic(name, 0), (0,) * 8), set())
            self.assertEqual(compare.undefined_flags(name, (0,) * 8), set())
        self.assertEqual(compare.undefined_flags(compare.Mnemonic("shld", 2), (0,) * 8), {"OF"})
        self.assertIn("CF", compare.undefined_flags(compare.Mnemonic("shl", 8, 8), (0,) * 8))
        regs = (0, 2) + (0,) * 6
        self.assertEqual(compare.undefined_flags(compare.Mnemonic("rol", "cl"), regs), {"OF"})

    def test_af_is_explicitly_not_compared(self):
        candidate = result()
        candidate.flags["AF"] = 1
        self.assertEqual(compare.classify(result(), candidate)[0], "pass")

    def test_empty_prefix_never_passes(self):
        original, candidate = result("limit"), result("limit")
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "inconclusive")

    def test_prefix_never_accepts_early_return_or_unequal_call_and_write_logs(self):
        original, candidate = result("limit"), result("limit")
        trace = [(0x1000, snap(original)), (0x1001, snap(original))]
        original.trace = candidate.trace = trace
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "pass-prefix")
        candidate.status = "ok"
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "fail")
        candidate.status = "limit"
        original.calls = [(0x500000, STACK_TOP, RET_SENTINEL)]
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "inconclusive")
        original.calls = []
        original.writes = [(0x1000, 0x10000, 1, 7)]
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "inconclusive")
        original.trace = candidate.trace = [(0x1000, snap(original))]
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "inconclusive")

    def test_prefix_checks_successor_of_last_claimed_instruction(self):
        original, candidate = result("limit"), result("limit")
        initial = snap(original)
        original.trace = [(0x1000, initial), (0x1001, initial)]
        candidate.trace = list(original.trace)
        self.assertEqual(compare.prefix_check(original, candidate, [])[0], "pass-prefix")
        for change in ("register", "flag", "control"):
            with self.subTest(change=change):
                changed = copy.deepcopy(candidate)
                pc, (gprs, flags) = changed.trace[-1]
                gprs, flags = list(gprs), list(flags)
                if change == "register":
                    gprs[0] = 1
                elif change == "flag":
                    flags[0] = 1
                else:
                    pc += 1
                changed.trace[-1] = (pc, (tuple(gprs), tuple(flags)))
                outcome, why, tri = compare.prefix_check(original, changed, [])
                self.assertEqual(outcome, "fail", why)
                self.assertEqual(tri["pc"], 0x1000)

    def test_prefix_successor_keeps_undefined_masks_and_ignores_unexecuted_ops(self):
        original, candidate = result("limit"), result("limit")
        initial = snap(original)
        candidate.flags["ZF"] = 1
        original.trace = [(0x1000, initial), (0x1001, initial)]
        candidate.trace = [(0x1000, initial), (0x1001, snap(candidate))]
        # MUL leaves ZF undefined. A defined write at the successor must
        # not retroactively make its PRE-state ZF defined.
        ops = [writer(0x1001, "ZF")]
        mn = lambda pc: "mul" if pc == 0x1000 else "test"
        self.assertEqual(compare.prefix_check(original, candidate, ops, mn)[0], "pass-prefix")
        candidate.flags["CF"] = 1
        candidate.trace[-1] = (0x1001, snap(candidate))
        self.assertEqual(compare.prefix_check(original, candidate, ops, mn)[0], "fail")

    def test_stub_doubles_pop_ret_imm_and_use_deterministic_caller_saved_values(self):
        # Synthetic tail jump to an external callee. The oracle executes
        # only this jump, then the callee double pops ret + 8 and returns.
        image = SimpleNamespace(segments=[(0x400000, bytearray(4096))], imports={},
                                ret_n={0x500000: 8})
        image.segments[0][1][0:5] = b"\xe9\xfb\xff\x0f\x00"
        image.read = lambda pc, n: bytes(image.segments[0][1][pc - 0x400000:pc - 0x400000 + n]) if 0x400000 <= pc < 0x401000 else b""
        fn = repros.Fn(0x400000).insn(0x400000, 0x400005,
                                     ("BRANCH", [repros.ram(0x500000)], None))
        oracle = emu.Oracle(image, {"entry": fn.entry}, fn.ops)
        st = SeedState(fn.entry, 3, Plausible(0x400000, 0x401000))
        got = oracle.run(st)
        self.assertEqual(got.status, "ok")
        self.assertEqual(got.calls, [(0x500000, STACK_TOP, RET_SENTINEL)])
        self.assertEqual(got.regs["ESP"], STACK_TOP + 12)
        self.assertEqual(tuple(got.regs[n] for n in ("EAX", "ECX", "EDX")), st.stub_vals[0])
        self.assertEqual(got.regs["EBX"], st.regs["EBX"])
        self.assertEqual(got.regs["EIP"], RET_SENTINEL)
        from image import Image
        image_bin, stubs_bin = self.root / "image.bin", self.root / "stubs.bin"
        Image.dump(image, str(image_bin), str(stubs_bin))
        objs = lifted.build_runtime(self.root / "obj", "-O1")
        text, _ = lifted.lift(fn.doc(), set(), code_reader=image.read)
        ok, err, exe = lifted.compile_function(text, self.root / "fn", objs, "-O1")
        self.assertTrue(ok, err)
        cases = self.root / "cases.bin"
        lifted.write_cases(cases, fn.entry, oracle.pcs, 100, [(st, got.pages, False)])
        actual, err = lifted.run_harness(exe, str(image_bin), str(stubs_bin), cases, 10)
        self.assertEqual(err, "")
        self.assertEqual(compare.classify(got, actual.get(st.seed)), ("pass", ""))


    def test_repleak_witness_positive_and_every_rejection(self):
        """The EMU-REP-FLAG-LEAK witness (compare.repleak_witness):
        accepts exactly the cmp edx,0xffff / rep movsb / jb tail with
        the oracle's CF=1 -> CF=0 leak across only-rep pre-states and a
        CF=1 lifted jb; rejects every weakened variant."""
        CMP, REP, JB = 0x6fa52401, 0x6fa52407, 0x6fa52409
        image = {JB - 8: compare.REPLEAK_TAIL}

        def img_read(va, n):
            return image.get(va, b"\x00" * n)

        tri = {"mnemonic": "jb", "pc": JB}

        def ent(pc, edx=1, cf=0):
            g = [0] * 8
            g[2] = edx
            f = [0] * 7
            f[0] = cf
            return (pc, (tuple(g), tuple(f)))

        def oracle(cf_at_jb, edx=1, stray=False):
            t = [ent(0x6fa523f0, edx=edx), ent(CMP, edx=edx),
                 ent(CMP + 6, edx=edx, cf=1)]
            t += [ent(REP)] * 3
            if stray:
                t.append(ent(REP + 0x10))
            t.append(ent(JB, edx=edx, cf=cf_at_jb))
            return t

        lifted = [ent(JB, cf=1)]
        ok, data, why = compare.repleak_witness(oracle(0), lifted, tri,
                                                img_read)
        self.assertTrue(ok)
        self.assertEqual(data["tail_pc"], JB)
        self.assertEqual(data["cmp_pc"], CMP)
        self.assertEqual(data["rep_pc"], REP)
        self.assertEqual(data["edx"], 1)
        self.assertEqual(data["cf_after_cmp"], 1)
        self.assertEqual(data["cf_at_jb_oracle"], 0)
        self.assertEqual(data["cf_at_jb_lifted"], 1)
        self.assertEqual(data["trace_indexes"]["rep_iterations"], 1,
                         "_collapse keeps one pre-state per REP run")
        self.assertIn("flag-preserving", why)
        # rejections
        self.assertFalse(compare.repleak_witness(
            oracle(1), lifted, tri, img_read)[0])          # no leak
        self.assertFalse(compare.repleak_witness(
            oracle(0, edx=0xFFFF), lifted, tri, img_read)[0])  # edx too big
        self.assertFalse(compare.repleak_witness(
            oracle(0, stray=True), lifted, tri, img_read)[0])  # non-rep gap
        self.assertFalse(compare.repleak_witness(
            oracle(0), [ent(JB, cf=0)], tri, img_read)[0])  # lifted CF=0
        self.assertFalse(compare.repleak_witness(
            oracle(0), lifted, {"mnemonic": "jae", "pc": JB},
            img_read)[0])                                   # wrong mnemonic
        bad = dict(image)
        bad[JB - 8] = b"\x81\xfa\xff\xff\x00\x00\xf3\xa5\x72"
        self.assertFalse(compare.repleak_witness(
            oracle(0), lifted, tri, lambda va, n: bad.get(va, b"\x00" * n))[0])
        self.assertFalse(compare.repleak_witness(
            oracle(0), lifted, {"mnemonic": "jb", "pc": JB + 1},
            img_read)[0])                                   # unaligned tail


if __name__ == "__main__":
    unittest.main()
