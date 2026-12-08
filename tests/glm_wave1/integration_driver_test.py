#!/usr/bin/env python3
"""integration_driver_test.py — hermetic tests for the acceptance gate
tests/glm_wave1/integration_acceptance.py itself.

Every classification, exit-code, runtime-environment, dependency, timeout and
fingerprint path the gate relies on is driven here with synthetic checks,
authored C/Python snippets and a synthetic canonical sweep. Nothing reads game
bytes and nothing runs the real catalogue's tests, so the result does not
depend on concurrent makers' state.

    python3 tests/glm_wave1/integration_driver_test.py
    python3 tests/glm_wave1/integration_driver_test.py --round4-mutations

Scratch: a fresh build/integration_driver_test/run-* directory per process,
deleted on exit. Needs a C compiler with ASan/UBSan (`cc` or $CC); without one
the sanitizer cases FAIL (they are never skipped). Python stdlib only.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import shutil
import sys
import tempfile
import time
import unittest
from unittest.mock import patch
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# D2R_ACCEPTANCE_DRIVER lets a mutation run point this suite at a modified
# copy of the gate (the suite must then fail).
_spec = importlib.util.spec_from_file_location(
    "integration_acceptance",
    os.environ.get("D2R_ACCEPTANCE_DRIVER") or ROOT / "tests/glm_wave1/integration_acceptance.py")
drv = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(drv)

SCRATCH_PARENT = ROOT / "build/integration_driver_test"
SCRATCH: Path


def setUpModule():
    global SCRATCH
    SCRATCH_PARENT.mkdir(parents=True, exist_ok=True)
    SCRATCH = Path(tempfile.mkdtemp(prefix="run-", dir=SCRATCH_PARENT))
    drv.configure(SCRATCH / "out")
    drv.LOGS.mkdir(parents=True, exist_ok=True)


def tearDownModule():
    shutil.rmtree(SCRATCH, ignore_errors=True)


def check(name, fn, *, timeout=30, inputs=None, depends=(), tag="t"):
    return {"name": name, "tag": tag, "fn": fn, "timeout": timeout,
            "inputs": inputs or (lambda d: []), "depends": list(depends), "scratch": []}


def setter(status, context="stable"):
    def go(res, deadline):
        res.status = status
    return go


class Quiet:
    """Run drv.main with a frozen tree snapshot unless told otherwise."""
    def __init__(self, snapshots=None):
        self.snapshots = list(snapshots or [])

    def __enter__(self):
        self.saved = drv.area_snapshot
        seq = self.snapshots
        drv.area_snapshot = (lambda: seq.pop(0)) if seq else (lambda: {"tree": "frozen"})
        self.stdout = sys.stdout
        sys.stdout = open(os.devnull, "w")
        return self

    def __exit__(self, *exc):
        sys.stdout.close()
        sys.stdout = self.stdout
        drv.area_snapshot = self.saved


def main_with(checks, *argv, snapshots=None):
    with Quiet(snapshots):
        code = drv.main([*argv], checks=checks)
    return code, json.loads((drv.OUT / "report.json").read_text())


class NegativeControls(unittest.TestCase):
    """The gate's own --negative-control probes, one test each."""

    def test_every_control_is_classified(self):
        for fn in drv.NEG_CONTROLS:
            with self.subTest(control=fn.__name__):
                res = drv.Result(fn.__name__, "negative-control")
                fn(res, time.monotonic() + 120)
                self.assertEqual(res.status, "CONTROL-OK", res.findings)

    def test_negative_control_mode_exits_4_on_violation(self):
        checks = [check("ok", setter("CONTROL-OK")), check("bad", setter("CONTROL-VIOLATION"))]
        code, _ = main_with(checks, "--negative-control")
        self.assertEqual(code, drv.EXIT_CONTROL)
        code, _ = main_with([check("ok", setter("CONTROL-OK"))], "--negative-control")
        self.assertEqual(code, drv.EXIT_OK)

    def test_negative_control_instability_is_nonzero_at_both_scopes(self):
        target = SCRATCH / "control_input.txt"
        target.write_text("before")

        def mutate(res, deadline):
            target.write_text("after")
            res.status = "CONTROL-OK"
        code, rep = main_with([check("control", mutate, inputs=lambda d: [target])],
                              "--negative-control")
        self.assertEqual((code, rep["results"][0]["context"]), (5, "unstable"))
        code, rep = main_with([check("control", setter("CONTROL-OK"))], "--negative-control",
                              snapshots=[{"tree": "before"}, {"tree": "after"}])
        self.assertEqual((code, rep["whole_run_context_stable"]), (5, False))


class ExitRule(unittest.TestCase):
    def test_all_pass_on_stable_tree_is_0(self):
        code, rep = main_with([check("a", setter("PASS")), check("b", setter("PASS"))])
        self.assertEqual((code, rep["full_selection"], rep["exit_code"]), (0, True, 0))

    def test_pending_and_skip_are_3(self):
        self.assertEqual(main_with([check("a", setter("PASS")), check("p", setter("PENDING"))])[0], 3)
        self.assertEqual(main_with([check("s", setter("SKIP"))])[0], 3)

    def test_check_that_sets_nothing_is_not_a_pass(self):
        code, rep = main_with([check("lazy", lambda res, d: None)])
        self.assertEqual((code, rep["results"][0]["status"]), (3, "PENDING"))

    def test_fail_timeout_and_driver_exception_are_1(self):
        self.assertEqual(main_with([check("f", setter("FAIL")), check("p", setter("PENDING"))])[0], 1)
        self.assertEqual(main_with([check("t", setter("TIMEOUT"))])[0], 1)

        def boom(res, d):
            res.status = "PASS"
            raise RuntimeError("driver bug")
        code, rep = main_with([check("x", boom)])
        self.assertEqual((code, rep["results"][0]["status"]), (1, "FAIL"))

    def test_input_changed_during_check_is_5(self):
        target = SCRATCH / "mut.txt"
        target.write_text("a")

        def mutate(res, d):
            target.write_text("b")
            res.status = "PASS"
        code, rep = main_with([check("m", mutate, inputs=lambda d: [target])])
        self.assertEqual((code, rep["results"][0]["context"]), (5, "unstable"))

    def test_whole_tree_changed_during_run_is_5(self):
        code, rep = main_with([check("a", setter("PASS"))], snapshots=[{"runtime": "x"}, {"runtime": "y"}])
        self.assertEqual((code, rep["whole_run_context_stable"], rep["changed_areas"]), (5, False, ["runtime"]))

    def test_fail_outranks_unstable_outranks_pending(self):
        target = SCRATCH / "mut2.txt"
        target.write_text("a")

        def mutate(res, d):
            target.write_text(str(time.time()))
            res.status = "PASS"
        unstable = check("m", mutate, inputs=lambda d: [target])
        self.assertEqual(main_with([unstable, check("p", setter("PENDING"))])[0], 5)
        self.assertEqual(main_with([unstable, check("f", setter("FAIL"))])[0], 1)

    def test_empty_or_unknown_selection_is_2(self):
        checks = [check("a", setter("PASS"))]
        with Quiet():
            self.assertEqual(drv.main(["--tag", "no_such_tag"], checks=checks), 2)
            self.assertEqual(drv.main(["--only", "nope"], checks=checks), 2)
            self.assertEqual(drv.main(["--exclude", "a"], checks=checks), 2)
            self.assertEqual(drv.main(["--exclude", "typo"], checks=checks), 2)
            # the real catalogue behaves the same
            self.assertEqual(drv.main(["--tag", "no_such_tag"]), 2)

    def test_partial_selection_is_labelled(self):
        code, rep = main_with([check("a", setter("PASS")), check("b", setter("PASS"))], "--exclude", "b")
        self.assertEqual((code, rep["full_selection"], rep["unselected"]), (0, False, ["b"]))

    def test_outdir_must_stay_in_build(self):
        with self.assertRaises(SystemExit):
            drv.configure(Path("/tmp/elsewhere"))
        drv.configure(SCRATCH / "out")


class Dependencies(unittest.TestCase):
    def test_selection_pulls_dependency_into_the_same_run(self):
        sel, added, err = drv.select(drv.catalog(), "py_kernel32_text_contract_check", None, None)
        self.assertEqual(err, "")
        self.assertEqual([c["name"] for c in sel], ["c_kernel32_text", "py_kernel32_text_contract_check"])
        self.assertEqual(added, ["c_kernel32_text"])

    def test_dependent_is_pending_when_dependency_does_not_pass(self):
        ran = []
        dep = check("dep", setter("FAIL"))
        user = check("user", lambda res, d: ran.append(1), depends=["dep"])
        code, rep = main_with([dep, user], "--only", "user")
        self.assertEqual(code, 1)
        self.assertEqual([r["status"] for r in rep["results"]], ["FAIL", "PENDING"])
        self.assertEqual(ran, [])

    def test_contract_check_never_consumes_a_previous_run_binary(self):
        drv.STATE["binaries"].clear()
        old = drv.LOGS / "kernel32_text"
        old.write_text("#!/bin/sh\nexit 0\n")
        old.chmod(0o755)
        res = drv.Result("py_kernel32_text_contract_check", "python")
        drv.run_python(res, drv.PY_TESTS["py_kernel32_text_contract_check"], time.monotonic() + 30)
        self.assertEqual(res.status, "PENDING", res.findings)

    def test_binary_replaced_after_its_build_is_refused(self):
        src = SCRATCH / "ok.c"
        src.write_text("int main(void) { return 0; }\n")
        res = drv.Result("b", "t")
        drv.compile_and_run(res, "dep_ok", {"srcs": [str(src)], "ld": []}, False, time.monotonic() + 60)
        self.assertEqual(res.status, "PASS", res.findings)
        (drv.LOGS / "dep_ok").write_bytes(b"tampered")
        user = drv.Result("u", "t")
        drv.run_python(user, {"argv": ["-c", "pass", "@BIN:dep_ok"]}, time.monotonic() + 30)
        self.assertEqual(user.status, "PENDING")


class RuntimeEnvAndTimeouts(unittest.TestCase):
    def test_sanitizer_env_is_pinned(self):
        env = drv.pinned_env({"ASAN_OPTIONS": "detect_leaks=0", "LSAN_OPTIONS": "suppressions=x.supp",
                              "UBSAN_OPTIONS": "halt_on_error=0", "TSAN_OPTIONS": "x",
                              "ASAN_SYMBOLIZER_PATH": "/x", "KEEP": "1"})
        self.assertEqual(env["KEEP"], "1")
        self.assertIn("detect_leaks=1", env["ASAN_OPTIONS"])
        self.assertIn("halt_on_error=1", env["ASAN_OPTIONS"])
        self.assertIn("halt_on_error=1", env["UBSAN_OPTIONS"])
        self.assertNotIn("suppressions", env["LSAN_OPTIONS"])
        self.assertNotIn("TSAN_OPTIONS", env)
        self.assertNotIn("ASAN_SYMBOLIZER_PATH", env)
        self.assertTrue(env["D2R_ADAPTER_ACCEPTANCE_OUT"].startswith(str(drv.OUT)))

    def test_sanitizer_report_fails_even_with_exit_0_on_stdout(self):
        res = drv.Result("x", "t")
        drv.apply_run(res, drv.run_cmd([sys.executable, "-c", "print('x.c:1:2: runtime error: shift')"],
                                       time.monotonic() + 30, None))
        self.assertEqual(res.status, "FAIL")

    def test_zero_unittests_is_a_failure(self):
        p = SCRATCH / "empty_test.py"
        p.write_text("import unittest\nunittest.main()\n")
        res = drv.Result("x", "t")
        drv.run_python(res, {"argv": [str(p)]}, time.monotonic() + 30)
        self.assertEqual(res.status, "FAIL", res.findings)

    def test_one_budget_covers_every_step_of_a_check(self):
        def two_steps(res, deadline):
            for _ in range(2):
                r = drv.run_cmd([sys.executable, "-c", "import time; time.sleep(0.7)"], deadline, None)
                drv.apply_run(res, r)
                if res.status != "PASS":
                    return
        t0 = time.monotonic()
        code, rep = main_with([check("budget", two_steps, timeout=1)])
        self.assertEqual((code, rep["results"][0]["status"]), (1, "TIMEOUT"))
        self.assertLess(time.monotonic() - t0, 5)

    def test_listed_timeout_is_the_enforced_timeout(self):
        seen = {}

        def record(res, deadline):
            seen["budget"] = deadline - time.monotonic()
            res.status = "PASS"
        main_with([check("rec", record, timeout=7)])
        self.assertTrue(6 < seen["budget"] <= 7, seen)

    def test_exhausted_budget_never_starts_a_step(self):
        r = drv.run_cmd([sys.executable, "-c", "pass"], time.monotonic() - 1, None)
        self.assertEqual(r.status, "TIMEOUT")


class Fingerprints(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cat = {c["name"]: c for c in drv.catalog()}

    def files(self, name):
        c = self.cat[name]
        return {p.resolve() for p in drv.expand(c["inputs"](time.monotonic() + 60))}

    def test_c_check_hashes_resolved_headers(self):
        f = self.files("c_glm_boot_import")
        self.assertIn((ROOT / "runtime/include/d2r/kernel32_boot_adapters.h").resolve(), f)
        self.assertIn((ROOT / "runtime/src/kernel32_boot_adapters.c").resolve(), f)

    def test_generated_contracts_hash_generator_and_catalogue(self):
        f = self.files("c_user32_adapter_asan")
        self.assertIn((ROOT / "tools/recomp/build_game.py").resolve(), f)
        self.assertIn((ROOT / "metadata/win32-import-contracts.json").resolve(), f)

    def test_auditor_selftest_hashes_fixtures_and_runtime(self):
        f = self.files("auditor_selftest")
        fx = ROOT / "tests/claude_wave4/adapter_acceptance_fixtures"
        self.assertIn((fx / "bad_unknown_conv/lane_misc.c").resolve(), f)
        self.assertIn((fx / "harness/acceptance_harness.c").resolve(), f)
        self.assertIn((ROOT / "runtime/src/dispatch.c").resolve(), f)

    def test_python_checks_hash_the_code_they_test(self):
        f = self.files("py_glm_abi_contract_test")
        self.assertIn((ROOT / "tools/recomp/import_contracts.py").resolve(), f)
        self.assertIn((ROOT / "metadata/win32-import-contracts.json").resolve(), f)
        self.assertIn((ROOT / "tests/glm_wave1/abi_contract_test.py").resolve(), f)

    def test_real_viewer_dependencies_change_both_fingerprints_and_exit(self):
        # Actual authored files, copied privately; never mutate shared inputs.
        root = Path(tempfile.mkdtemp(dir=SCRATCH))
        rels = ["tests/claude_wave4/menu_native_archive_test.py", "tools/mpq.py", "tools/celview.py"]
        for rel in rels:
            dst = root / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / rel, dst)
        with patch.object(drv, "ROOT", root):
            for rel in rels[1:]:
                with self.subTest(dependency=rel):
                    c = next(c for c in drv.catalog() if c["name"] == "py_menu_native_archive_hermetic")
                    target = root / rel
                    self.assertIn(target, drv.expand(c["inputs"](time.monotonic() + 30)))
                    before = drv.area_snapshot()

                    def mutate(res, deadline):
                        target.write_text(target.read_text() + "\n# regression mutation\n")
                        res.status = "PASS"
                    c["fn"] = mutate
                    # Real main/area_snapshot, only viewer body is synthetic.
                    with patch("sys.stdout"):
                        code = drv.main([], checks=[c])
                    rep = json.loads((drv.OUT / "report.json").read_text())
                    self.assertNotEqual(before, drv.area_snapshot())
                    self.assertEqual((code, rep["results"][0]["context"],
                                      rep["whole_run_context_stable"]), (5, "unstable", False))

    def test_python_provenance_fails_closed_and_scan_is_bounded(self):
        root = Path(tempfile.mkdtemp(dir=SCRATCH))
        script = root / "tools/test.py"
        script.parent.mkdir()
        # A giant-looking vendor tree is never visited; its invalid Python
        # would fail parsing if this were a recursive tools/ scan.
        vendor = root / "tools/vendor"
        vendor.mkdir()
        (vendor / "bad.py").write_text("this is not valid Python !!!")
        with patch.object(drv, "ROOT", root):
            script.write_text("import json\n")
            self.assertEqual(drv.python_dependencies(script, time.monotonic() + 5), [script])
            for text in ("import missing_dependency\n", "from . import missing\n",
                         "import importlib\nimportlib.import_module('missing')\n",
                         "from importlib import import_module as load\nload('missing')\n",
                         "exec('import missing')\n"):
                script.write_text(text)
                with self.subTest(source=text), self.assertRaises(ValueError):
                    drv.python_dependencies(script, time.monotonic() + 5)
            script.write_text("#" + "x" * (2 * 1024 * 1024))
            with self.assertRaises(ValueError):
                drv.python_dependencies(script, time.monotonic() + 5)

    def test_directory_envelopes_refuse_vendor_without_reading_it(self):
        root = Path(tempfile.mkdtemp(dir=SCRATCH))
        vendor = root / "vendor"
        vendor.mkdir()
        (vendor / "payload").write_text("not an acceptance input")
        with self.assertRaisesRegex(ValueError, "unreviewed source subtree"):
            drv.fingerprint([root])

    def test_incomplete_python_provenance_prevents_check_execution(self):
        script = SCRATCH / "unresolved.py"
        script.write_text("import unrecorded_external_dependency\n")
        ran = []
        c = check("unresolved", lambda r, d: ran.append(True),
                  inputs=lambda d: drv.python_dependencies(script, d))
        code, rep = main_with([c])
        self.assertEqual((code, ran, rep["results"][0]["status"]), (1, [], "FAIL"))
        self.assertIn("incomplete Python provenance", " ".join(rep["results"][0]["findings"]))

    def test_python_transitive_imports_and_package_initializers(self):
        root = Path(tempfile.mkdtemp(dir=SCRATCH))
        files = {"tools/start.py": "from pkg import child\n",
                 "tools/pkg/__init__.py": "import json\n",
                 "tools/pkg/child.py": "from .. import leaf\n",
                 "tools/leaf.py": "import struct\n"}
        for rel, content in files.items():
            path = root / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content)
        with patch.object(drv, "ROOT", root):
            got = drv.python_dependencies(root / "tools/start.py", time.monotonic() + 5)
        self.assertEqual(set(got), {root / rel for rel in files})

    def test_audit_lanes_match_the_auditor(self):
        sys.path.insert(0, str(ROOT / "tools/recomp"))
        try:
            import test_adapter_contracts as tac
        finally:
            sys.path.pop(0)
        self.assertEqual(list(tac.LANES), drv.AUDIT_LANES)
        self.assertIn("kernel32_boot", tac.INVENTORY)


class Coverage(unittest.TestCase):
    def test_every_glm_test_is_run_or_pending(self):
        names = {c["name"] for c in drv.catalog()}
        known = {s for spec in drv.C_TESTS.values() for s in spec["srcs"]}
        known |= {spec["argv"][0] for spec in drv.PY_TESTS.values()}
        for p in sorted((ROOT / "tests/glm_wave1").glob("*")):
            rel = p.relative_to(ROOT).as_posix()
            if p.suffix not in (".c", ".py") or rel in drv.GLM_NOT_TESTS:
                continue
            with self.subTest(test=rel):
                self.assertTrue(rel in known or f"pending_{p.stem}" in names
                                or f"uncatalogued_{p.stem}" in names)

    def test_unknown_glm_test_becomes_a_pending_check(self):
        """Drop a catalogued GLM test from the tables: it must reappear as a
        PENDING `uncatalogued_*` check, never vanish from the run."""
        saved = drv.C_TESTS.pop("glm_winshim_layout")
        try:
            cat = {c["name"]: c for c in drv.catalog()}
        finally:
            drv.C_TESTS["glm_winshim_layout"] = saved
        self.assertNotIn("c_glm_winshim_layout", cat)
        c = cat["uncatalogued_winshim_layout_test"]
        res = drv.Result(c["name"], c["tag"])
        c["fn"](res, time.monotonic() + 1)
        self.assertEqual(res.status, "PENDING")

    def test_audit_requires_every_lane_and_boot_rows(self):
        saved = drv.run_cmd
        outdir = drv.OUT / "audit"
        outdir.mkdir(parents=True, exist_ok=True)
        drv.run_cmd = lambda *a, **k: drv.Run("PASS", 0, "", "", 0.0)
        try:
            def run(lanes, boot_rows):
                rep = {"lanes": {ln: {"status": "PASS"} for ln in lanes}, "findings": [],
                       "registrations": [{"lane": "kernel32_boot"}] * boot_rows, "summary": {}}
                (outdir / "report.json").write_text(json.dumps(rep))
                res = drv.Result("audit_strict", "audit")
                drv.audit_strict(res, time.monotonic() + 30)
                return res.status
            lanes = drv.AUDIT_LANES
            self.assertEqual(run(lanes, 14), "PASS")
            self.assertEqual(run([ln for ln in lanes if ln != "kernel32_boot"], 0), "FAIL")
            self.assertEqual(run(lanes, 13), "FAIL")
            (outdir / "report.json").unlink()
            res = drv.Result("audit_strict", "audit")
            drv.audit_strict(res, time.monotonic() + 30)
            self.assertEqual(res.status, "FAIL")
        finally:
            drv.run_cmd = saved


class SweepCrosscheck(unittest.TestCase):
    """A synthetic sweep with the real report shape."""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(dir=SCRATCH))
        (self.root / "src").mkdir()
        self.inputs = {"src/lift.py": b"lifter v2\n", "src/cpu.c": b"int cpu;\n"}
        for rel, data in self.inputs.items():
            (self.root / rel).write_bytes(data)
        self.sweep, self.old = self.root / "sweep", self.root / "old"
        self.sweep.mkdir()
        self.old.mkdir()
        fn = lambda e, v, s: {"entry": e, "verdict": v, "seeds": {"0": {"outcome": s}, "1": {"outcome": s}}}  # noqa: E731
        self.new_fns = [fn(1, "pass", "pass"), fn(2, "pass", "pass"), fn(3, "fail", "fail")]
        self.old_fns = [fn(1, "pass", "pass"), fn(2, "fail", "fail"), fn(3, "fail", "fail")]
        self.write()
        self.expect = {"functions": 3, "verdicts": {"pass": 2, "fail": 1}, "seeds": {"pass": 4, "fail": 2},
                       "inputs": 2, "lifter_path": "src/lift.py",
                       "lifter_sha256": hashlib.sha256(b"lifter v2\n").hexdigest(),
                       "runtime_lifter_hash": "abc", "dt013": 2, "fail_entries": {3}, "changed_vs_old": [2]}

    def write(self, new_fns=None):
        rep = {"meta": {"funcs": "all", "lifter_hash": "abc", "inputs_stable": True},
               "functions": new_fns or self.new_fns}
        (self.sweep / "report.json").write_text(json.dumps(rep))
        (self.old / "report.json").write_text(json.dumps({"meta": {}, "functions": self.old_fns}))
        lines = [f"{hashlib.sha256(d).hexdigest()}  {r}" for r, d in self.inputs.items()]
        for n in ("inputs_start.sha256", "inputs_end.sha256"):
            (self.sweep / n).write_text("2026-10-07T00:00:00Z\nHEADSHA\n" + "\n".join(lines) + "\n")
        sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()  # noqa: E731
        (self.sweep / "report_sha256.txt").write_text(
            f"{sha(self.sweep / 'report.json')}  {(self.sweep / 'report.json').relative_to(self.root)}\n"
            f"{sha(self.old / 'report.json')}  {(self.old / 'report.json').relative_to(self.root)}\n")

    def run_check(self):
        res = drv.Result("sweep", "sweep")
        drv.crosscheck_sweep(res, time.monotonic() + 60, self.sweep, self.old, self.expect, self.root)
        return res

    def test_consistent_sweep_passes(self):
        res = self.run_check()
        self.assertEqual(res.status, "PASS", res.findings)
        self.assertTrue(any("HEADSHA" in f for f in res.findings), "headers are read, not hardcoded")

    def test_inputs_are_fingerprinted(self):
        paths = drv.sweep_inputs(time.monotonic() + 5, self.sweep, self.root)
        self.assertIn(self.root / "src/cpu.c", paths)
        self.assertIn(self.root / "src/lift.py", paths)

    def test_absent_sweep_is_pending(self):
        (self.sweep / "report.json").unlink()
        self.assertEqual(self.run_check().status, "PENDING")

    def test_tampered_report_fails(self):
        (self.sweep / "report.json").write_text("{}")
        self.assertEqual(self.run_check().status, "FAIL")

    def test_changed_tree_input_makes_the_sweep_stale(self):
        (self.root / "src/cpu.c").write_bytes(b"int cpu2;\n")
        res = self.run_check()
        self.assertEqual(res.status, "PENDING")
        self.assertIn("src/cpu.c", " ".join(res.findings))

    def test_verdict_counts_are_asserted(self):
        self.expect["verdicts"] = {"pass": 3}
        self.assertEqual(self.run_check().status, "FAIL")

    def test_wrong_cited_lifter_fails(self):
        self.expect["lifter_sha256"] = "0" * 64
        self.assertEqual(self.run_check().status, "FAIL")

    def test_scope_diff_is_asserted(self):
        self.old_fns[0]["seeds"]["0"]["outcome"] = "inconclusive"
        self.write()
        self.assertEqual(self.run_check().status, "FAIL")

    def test_missing_pre_fix_sweep_is_pending(self):
        (self.old / "report.json").unlink()
        self.assertEqual(self.run_check().status, "PENDING")

    def test_missing_pre_fix_digest_fails_even_with_consistent_reports(self):
        self.assertEqual(self.run_check().status, "PASS")
        claims = self.sweep / "report_sha256.txt"
        claims.write_text(claims.read_text().splitlines()[0] + "\n")
        res = self.run_check()
        self.assertEqual(res.status, "FAIL", res.findings)
        self.assertEqual(drv.exit_code([res], True), drv.EXIT_FAIL)

    def test_tampered_pre_fix_report_digest_fails(self):
        old = self.old / "report.json"
        old.write_text(old.read_text() + "\n")  # identical JSON semantics, changed bytes
        self.assertEqual(self.run_check().status, "FAIL")


class ShiftProvenance(unittest.TestCase):
    def test_default_route_has_real_closure_and_only_reference_evidence(self):
        paths = drv.python_dependencies(ROOT / drv.SHIFT_SCRIPT, time.monotonic() + 10,
                                        [drv.SHIFT_SCRIPT])
        self.assertIn(ROOT / "tools/recomp/pcodelift.py", paths)
        res = drv.Result("shift", "oracle")
        with patch.object(drv, "run_cmd", return_value=drv.Run("PASS", 0, "reference only", "", 0)) as run:
            drv.run_python(res, {"argv": [drv.SHIFT_SCRIPT]}, time.monotonic() + 5)
        self.assertEqual(run.call_args.args[0], [sys.executable, "-I", "-B", drv.SHIFT_SCRIPT])
        self.assertIn("no actual-instruction oracle evidence", " ".join(res.findings))

    def test_unbound_scanner_still_rejects_unicorn(self):
        with self.assertRaisesRegex(ValueError, "unresolved.*unicorn"):
            drv.python_dependencies(ROOT / drv.SHIFT_SCRIPT, time.monotonic() + 10)

    def test_any_argv_change_blocks_before_execution(self):
        for argv in ([drv.SHIFT_SCRIPT, "--unicorn"], [drv.SHIFT_SCRIPT, "--no-sanitize"],
                     [drv.SHIFT_SCRIPT, "--cc", "cc"], [drv.SHIFT_SCRIPT, "--uni"]):
            with self.subTest(argv=argv), patch.object(drv, "run_cmd") as run:
                with self.assertRaisesRegex(ValueError, "exact reference argv"):
                    drv.run_python(drv.Result("shift", "oracle"), {"argv": argv}, time.monotonic() + 5)
                run.assert_not_called()

    def test_source_digest_change_invalidates_route(self):
        root = Path(tempfile.mkdtemp(dir=SCRATCH))
        p = root / drv.SHIFT_SCRIPT
        p.parent.mkdir(parents=True)
        source = (ROOT / drv.SHIFT_SCRIPT).read_text()
        variants = [source + "\n# changed bytes\n",
                    source.replace('action="store_true"', 'action="store_false"'),
                    source.replace('if args.unicorn else None', 'if True else None'),
                    source.replace('    import unicorn', '    import unicorn as other')]
        with patch.object(drv, "ROOT", root):
            for text in variants:
                p.write_text(text)
                with self.assertRaisesRegex(ValueError, "digest changed"):
                    drv.python_dependencies(p, time.monotonic() + 5, [drv.SHIFT_SCRIPT])

    def test_site_proof_independent_of_digest(self):
        import ast
        source = (ROOT / drv.SHIFT_SCRIPT).read_text()
        for text in (source.replace('if args.unicorn else None', 'if True else None'),
                     source.replace('    import unicorn', '    import unicorn as other'),
                     source + '\nother = unicorn_check\n'):
            with self.subTest(text=text[-70:]), self.assertRaisesRegex(ValueError, "sites changed|binding changed"):
                drv.shift_reference_imports(ROOT / drv.SHIFT_SCRIPT, [drv.SHIFT_SCRIPT], ast.parse(text))

    def test_other_script_cannot_use_reference_policy(self):
        import ast
        with self.assertRaisesRegex(ValueError, "exact reference argv"):
            drv.shift_reference_imports(ROOT / "tools/other.py", [drv.SHIFT_SCRIPT], ast.parse("pass"))

    def test_native_inspection_missing_unsupported_and_changed_fail(self):
        manifest = {"schema": 1, "native": ["/lib/native.so"],
                    "files": {"/package/code.py": "a" * 64, "/lib/native.so": "b" * 64},
                    "environment_sha256": "c" * 64}
        def inspect(expected=None):
            return drv.inspect_oracle_identity(Path(sys.executable), time.monotonic() + 5, expected)
        with patch.object(drv, "run_cmd", return_value=drv.Run("FAIL", 1, "", "missing package", 0)):
            with self.assertRaisesRegex(ValueError, "incomplete native provenance"):
                inspect()
        with patch.object(drv, "run_cmd", return_value=drv.Run("PASS", 0, "{}", "", 0)):
            with self.assertRaisesRegex(ValueError, "incomplete native provenance manifest"):
                inspect()
        with patch.object(drv, "run_cmd", return_value=drv.Run("PASS", 0, json.dumps(manifest), "", 0)):
            self.assertEqual(inspect(manifest), manifest)
            for key in ("/package/code.py", "/lib/native.so"):
                old = {**manifest, "files": {**manifest["files"], key: "0" * 64}}
                with self.assertRaisesRegex(ValueError, "changed"):
                    inspect(old)
            with self.assertRaisesRegex(ValueError, "changed"):
                inspect({**manifest, "environment_sha256": "0" * 64})


def round4_mutations(round6=False):
    """Tracked controls: each repair reversal must fail a behavioral guard.

    Run selected tests in fresh interpreters, using the same frozen ROOT. No
    compile jobs are needed by these five focused controls. Require assertion
    failures (not loader/setup errors), so a broken harness cannot kill a mutant.
    """
    source = Path(drv.__file__).read_text()
    controls = [
        ("omit_python_closure", '*python_dependencies(script, d, spec["argv"]),', "*[script],",
         "Fingerprints.test_real_viewer_dependencies_change_both_fingerprints_and_exit"),
        ("omit_whole_tools_snapshot", 'areas["tools/*.py"] = fingerprint(scripts)',
         'areas["tools/*.py"] = "unwatched"',
         "Fingerprints.test_real_viewer_dependencies_change_both_fingerprints_and_exit"),
        ("negative_overrides_instability",
         'if args.negative_control and not all(r.status == "CONTROL-OK" for r in results):\n        code = EXIT_CONTROL',
         'if args.negative_control:\n        code = EXIT_OK if all(r.status == "CONTROL-OK" for r in results) else EXIT_CONTROL',
         "NegativeControls.test_negative_control_instability_is_nonzero_at_both_scopes"),
        ("missing_old_digest_allowed", 'if claims.get(old_rep.resolve()) != sha256_file(old_rep):',
         'if claims.get(old_rep.resolve()) not in (None, sha256_file(old_rep)):',
         "SweepCrosscheck.test_missing_pre_fix_digest_fails_even_with_consistent_reports"),
        ("unresolved_import_allowed",
         'raise ValueError(f"incomplete Python provenance: unresolved {module!r} in {path}")',
         'continue', "Fingerprints.test_incomplete_python_provenance_prevents_check_execution"),
    ]
    if round6:
        controls = [
            ("shift_digest_unbound", 'if sha256_file(script) != SHIFT_REFERENCE_SHA256:',
             'if False:', "ShiftProvenance.test_source_digest_change_invalidates_route"),
            ("shift_argv_unbound", 'if script != ROOT / SHIFT_SCRIPT or tuple(argv) != SHIFT_REFERENCE_ARGV:',
             'if script != ROOT / SHIFT_SCRIPT:', "ShiftProvenance.test_any_argv_change_blocks_before_execution"),
            ("shift_call_unproved", 'if len(calls) != 1 or len(refs) != 1:',
             'if False:', "ShiftProvenance.test_site_proof_independent_of_digest"),
            ("native_identity_change_ignored", 'if expected is not None and identity != expected:',
             'if False:', "ShiftProvenance.test_native_inspection_missing_unsupported_and_changed_fail"),
        ]
    for name, old, new, test in controls:
        if source.count(old) != 1:
            raise AssertionError(f"mutation anchor changed: {name}")
        mutated = source.replace(old, new).replace(
            "ROOT = Path(__file__).resolve().parents[2]", f"ROOT = Path({str(ROOT)!r})")
        path = SCRATCH / (name + ".py")
        path.write_text(mutated)
        run = drv.run_cmd([sys.executable, str(Path(__file__).resolve()), test],
                          time.monotonic() + 20, drv.LOGS / (name + ".log"),
                          env={**os.environ, "D2R_ACCEPTANCE_DRIVER": str(path),
                               "PYTHONDONTWRITEBYTECODE": "1"})
        output = run.out + run.err
        if run.rc != 1 or "FAILED (failures=" not in output or "ERROR:" in output:
            raise AssertionError(f"mutation not killed by assertions: {name}: {output}")
        print(f"CONTROL-OK {name}")


if __name__ == "__main__":
    if sys.argv[1:] in (["--round4-mutations"], ["--round6-mutations"]):
        setUpModule()
        try:
            round4_mutations(round6=sys.argv[1] == "--round6-mutations")
        finally:
            tearDownModule()
    else:
        unittest.main(verbosity=2)
