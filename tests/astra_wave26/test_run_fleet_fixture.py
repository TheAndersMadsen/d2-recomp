#!/usr/bin/env python3
"""Synthetic-fixture tests for tools/run_fleet_fixture.py.

Planning and command construction are verified against authored throwaway
fixtures in unique per-run temporary directories under the ignored build/
tree, never against the live published inputs: the runner module is
imported read-only and every executor lane uses an authored spec passed
explicitly, so the published allowlist and inputs are never mutated.
Verifies the explicit allowlist (six published regressions plus the
opt-in dispatch-negative-remove expected-fail control, which the default
run set excludes), the cine-frame-copy / cine-frame-session specs as
verbatim copies of their published ready link sets, exact compile argv
per sanitizer mode (nice prefix, published flag order, control variant
flags between includes and sources, snapshot-relative sources, binary
outside source/), unique output directories, frozen-input snapshot
hashing and drift detection, dependency-missing vs source-missing vs
test-failure vs cleanly-labelled-EXPECTED_FAIL classification (a control
that exits 0 or misses the published marker is a FAIL, never a pass),
bounded timeouts, and the main entrypoint's results.json shape plus exit
codes. The executor checks compile authored one-liner C fixtures with the
real toolchain when available and skip otherwise; no published fixture,
Makefile target, canonical build or game byte is used.

Run: python3 tests/astra_wave26/test_run_fleet_fixture.py
"""
from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
TOOL = REPO / "tools" / "run_fleet_fixture.py"

_spec = importlib.util.spec_from_file_location("run_fleet_fixture", TOOL)
rff = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rff)

CC = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")

GOOD_MAIN = "int main(void) { return 0; }\n"
BAD_MAIN = "int main(void) { return 1; }\n"


def authored_spec(test: str, sources: list[str]) -> dict:
    """A minimal spec shaped like the published ones but fully authored."""
    return {
        "test": test,
        "sources": sources,
        "header_dirs": [],
        "header_files": [],
        "includes": [],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-omit-frame-pointer"],
        "link": [],
        "pkg_config": None,
        "run_timeout": 60,
    }


def binary_of(argv: list[str]) -> str:
    return argv[argv.index("-o") + 1]


class FixturePlanningTests(unittest.TestCase):
    """Allowlist and pure compile-argv planning (no subprocesses)."""

    def setUp(self):
        parent = REPO / "build/w26-test-recipes/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="rff-plan-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.run_dir = self.root / "run"
        self.run_dir.mkdir()
        self.spec = authored_spec("tests/authored_test.c", ["lib/authored.c"])
        for name in (self.spec["test"], *self.spec["sources"]):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(GOOD_MAIN)

    def test_allowlist_is_exactly_the_published_fixtures_plus_one_control(self):
        self.assertEqual(rff.fixture_names(),
                         ["audio", "cine-frame-copy", "cine-frame-session",
                          "dispatch", "dispatch-negative-remove",
                          "initial-save", "save-boundary"])
        for name in rff.fixture_names():
            self.assertTrue((REPO / rff.FIXTURES[name]["published"]).is_file(),
                            name + ": published doc missing")

    def test_default_run_set_excludes_the_expected_fail_control(self):
        self.assertEqual(rff.default_names(),
                         ["audio", "cine-frame-copy", "cine-frame-session",
                          "dispatch", "initial-save", "save-boundary"])
        self.assertEqual(rff.is_expected_fail_control(
            "dispatch-negative-remove"), True)
        self.assertNotIn("dispatch-negative-remove", rff.default_names())
        for name in rff.default_names():
            self.assertFalse(rff.is_expected_fail_control(name), name)

    def test_cine_specs_copy_the_published_ready_link_sets_verbatim(self):
        copy = rff.FIXTURES["cine-frame-copy"]
        self.assertEqual(copy["test"],
                         "tests/astra_wave28/cine_frame_copy_test.c")
        self.assertEqual(copy["sources"],
                         ["platform/host/cine_frame_copy.c",
                          "runtime/src/address_space.c"])
        self.assertEqual(copy["header_files"],
                         ["platform/host/cine_frame_copy.h"])
        self.assertEqual(copy["includes"],
                         ["-Iruntime/include", "-Iplatform/host"])
        self.assertEqual(copy["cflags"],
                         ["-std=c11", "-Wall", "-Wextra", "-Werror",
                          "-O1", "-g"])
        self.assertIsNone(copy["pkg_config"])
        self.assertEqual(copy["link"], [])
        session = rff.FIXTURES["cine-frame-session"]
        self.assertEqual(session["test"],
                         "tests/astra_wave29/cine_frame_session_test.c")
        self.assertEqual(session["sources"],
                         ["platform/host/cine_frame_session.c",
                          "platform/host/cine_frame_copy.c",
                          "runtime/src/address_space.c"])
        self.assertEqual(session["header_files"],
                         ["platform/host/cine_frame_session.h",
                          "platform/host/cine_frame_copy.h"])
        self.assertEqual(session["includes"], copy["includes"])
        self.assertEqual(session["cflags"], copy["cflags"])
        self.assertIsNone(session["pkg_config"])

    def test_initial_save_spec_is_the_published_three_source_link_set(self):
        """Pin after the w29 build-owner duplicate-main report.

        The spec used to bundle runtime/src/d2s_test.c into the single
        link step; that file defines its own main() (it is the separate
        199-check suite binary of the w24 frozen verify run), so the lane
        failed at link time with "multiple definition of 'main'" and the
        fixture could never run. The published portable command
        (D2S_INITIAL.md reproduction) and the registered Makefile lane
        (test-d2s-initial) both link exactly d2s.c + d2s_initial.c +
        d2s_initial_test.c.
        """
        spec = rff.FIXTURES["initial-save"]
        self.assertEqual(spec["test"],
                         "tests/astra_wave24/d2s_initial_test.c")
        self.assertEqual(spec["sources"],
                         ["runtime/src/d2s.c", "runtime/src/d2s_initial.c"])
        self.assertNotIn("runtime/src/d2s_test.c", spec["sources"])
        self.assertEqual(spec["includes"], ["-Iruntime/include"])
        self.assertEqual(spec["cflags"],
                         ["-std=c11", "-O1", "-g", "-Wall", "-Wextra",
                          "-Werror"])
        self.assertEqual(spec["link"], [])
        self.assertIsNone(spec["pkg_config"])
        # Exactly the published argv tail: one -o binary, test head first,
        # the two runtime sources after it.
        argv = rff.plan_compile(run_dir=self.run_dir, spec=spec, cc="gcc",
                                sanitize=rff.SAN_PLAIN)
        self.assertEqual(argv[argv.index("-o") + 2:],
                         [spec["test"], *spec["sources"]])

    def test_no_published_spec_co_links_a_second_test_file(self):
        """Bug-class guard for the reported duplicate-main link failure.

        Test files define main(); they are link-set heads only. A sources
        list containing another *_test.c co-links a second main and can
        never link (this is exactly how initial-save broke).
        """
        for name, spec in rff.FIXTURES.items():
            for path in spec["sources"]:
                self.assertFalse(
                    Path(path).name.endswith("_test.c"),
                    "%s: %s in sources would co-link a second main"
                    % (name, path))

    def test_negative_control_spec_pins_the_published_double(self):
        spec = rff.FIXTURES["dispatch-negative-remove"]
        self.assertEqual(spec["expected"],
                         {"run_exit": 1,
                          "log_contains": "traps == (pop < 0 ? 1u : 0u)"})
        # Same test and link set as the dispatch regression...
        dispatch = rff.FIXTURES["dispatch"]
        self.assertEqual(spec["test"], dispatch["test"])
        self.assertEqual(spec["sources"], dispatch["sources"])
        self.assertEqual(spec["link"], dispatch["link"])
        # ...plus exactly the published variant flags.
        self.assertEqual(spec["variant_flags"],
                         ["-DNEGATIVE_REMOVE",
                          "-Wl,--wrap=d2r_dispatch_remove_image"])

    def test_plan_negative_control_reproduces_published_flag_position(self):
        spec = rff.FIXTURES["dispatch-negative-remove"]
        argv = rff.plan_compile(run_dir=self.run_dir, spec=spec,
                                cc="gcc", sanitize=rff.SAN_PLAIN)
        self.assertEqual(argv[:4], ["nice", "-n", "10", "gcc"])
        # Published order: cflags, includes, variant flags, -o, sources,
        # link flags last.
        self.assertEqual(
            argv[argv.index("-Iplatform/host") + 1:
                 argv.index("-o")],
            spec["variant_flags"])
        self.assertEqual(argv[argv.index("-o") + 2:],
                         [spec["test"], *spec["sources"], *spec["link"]])

    def test_published_specs_are_self_consistent(self):
        for name, spec in rff.FIXTURES.items():
            self.assertTrue(spec["test"].startswith("tests/"), name)
            self.assertTrue(spec["sources"], name + ": no link set")
            self.assertTrue(spec["includes"], name + ": no include path")
            self.assertTrue(spec["sanitizer_cflags"], name)
            self.assertGreater(spec["run_timeout"], 0, name)
            for key in ("sources", "header_files"):
                for path in spec[key]:
                    self.assertFalse(Path(path).is_absolute(), name)

    def test_plan_plain_matches_published_flag_order(self):
        argv = rff.plan_compile(run_dir=self.run_dir, spec=self.spec,
                                cc="gcc", sanitize=rff.SAN_PLAIN)
        self.assertEqual(argv[:4], ["nice", "-n", "10", "gcc"])
        self.assertEqual(argv[4:9], self.spec["cflags"])
        self.assertEqual(binary_of(argv),
                         str(self.run_dir / "bin-gcc-plain"))
        # Sources stay snapshot-relative: the compile runs inside
        # run_dir/source, so the frozen copies are used, never live files.
        self.assertEqual(argv[argv.index("-o") + 2:],
                         [self.spec["test"], *self.spec["sources"]])
        for path in (self.spec["test"], *self.spec["sources"]):
            self.assertFalse(Path(path).is_absolute())
        self.assertNotIn("-fsanitize=address,undefined", argv)

    def test_plan_sanitizer_inserts_sanitizer_cflags(self):
        argv = rff.plan_compile(run_dir=self.run_dir, spec=self.spec,
                                cc="clang", sanitize=rff.SAN_ASAN_UBSAN)
        self.assertEqual(argv[:4], ["nice", "-n", "10", "clang"])
        self.assertEqual(argv[4:9], self.spec["cflags"])
        self.assertEqual(
            argv[9:11], self.spec["sanitizer_cflags"],
            "sanitizer flags must follow cflags, before includes")
        self.assertTrue(binary_of(argv).endswith("bin-clang-asan-ubsan"))

    def test_plan_without_nice_drops_only_the_prefix(self):
        argv = rff.plan_compile(run_dir=self.run_dir, spec=self.spec,
                                cc="cc", sanitize=rff.SAN_PLAIN,
                                use_nice=False)
        self.assertEqual(argv[0], "cc")

    def test_plan_appends_pkg_config_flags_and_link_flags(self):
        spec = authored_spec("t.c", [])
        spec["link"] = ["-pthread"]
        argv = rff.plan_compile(
            run_dir=self.run_dir, spec=spec, cc="gcc",
            sanitize=rff.SAN_PLAIN, use_nice=False,
            sdl3_cflags=["-I/opt/sdl3/include"],
            sdl3_libs=["-L/opt/sdl3/lib", "-lSDL3"])
        self.assertEqual(argv[-3:], ["-pthread", "-L/opt/sdl3/lib",
                                     "-lSDL3"])
        self.assertIn("-I/opt/sdl3/include", argv)

    def test_output_directory_is_unique_per_run(self):
        parent = self.root / "out"
        first = rff.make_run_dir(parent)
        second = rff.make_run_dir(parent)
        self.assertNotEqual(first, second)
        self.assertTrue(first.is_dir() and second.is_dir())


class FixtureExecutorTests(unittest.TestCase):
    """Freeze, compile and run authored one-liner fixtures for real."""

    def setUp(self):
        if CC is None:
            self.skipTest("no C compiler on PATH")
        parent = REPO / "build/w26-test-recipes/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="rff-exec-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def author(self, test_body: str, **overrides) -> dict:
        test = "tests/authored_test.c"
        path = self.root / test
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(test_body)
        spec = authored_spec(test, [])
        spec.update(overrides)
        return spec

    def run_lane(self, spec: dict, cc: str | None = None,
                 sanitize: str = rff.SAN_PLAIN) -> dict:
        run_dir = rff.make_run_dir(self.root / "runs")
        return rff.run_fixture(self.root, run_dir, "authored",
                               cc or CC, sanitize, spec=spec)

    def test_passing_authored_fixture_reports_pass_with_hashes(self):
        spec = self.author(GOOD_MAIN)
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.PASS, row)
        run_dir = Path(row["log"]).parent
        hashes = json.loads((run_dir / "inputs-sha256.json").read_text())
        self.assertIn(spec["test"], hashes)
        self.assertEqual(row["drift"], [])
        self.assertEqual(row["exit"], 0)

    def test_failing_authored_fixture_is_fail_not_dependency_missing(self):
        spec = self.author(BAD_MAIN)
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "run")
        self.assertEqual(row["exit"], 1)

    def test_compile_error_is_fail_with_compile_stage(self):
        spec = self.author("int main(void) { return oops; }\n")
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "compile")

    def test_missing_sources_classified_separately_from_dependencies(self):
        spec = self.author(GOOD_MAIN, sources=["lib/never_authored.c"])
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.MISSING_SOURCES)
        self.assertIn("never_authored.c", row["reason"])
        self.assertNotIn("compile_command", row)

    def test_absent_compiler_is_dependency_missing_without_subprocess(self):
        spec = self.author(GOOD_MAIN)
        row = self.run_lane(spec, cc="definitely-not-a-compiler-xyz")
        self.assertEqual(row["status"], rff.DEP_MISSING)
        self.assertIn("definitely-not-a-compiler-xyz", row["reason"])

    def test_snapshot_freeze_detects_only_real_drift(self):
        spec = self.author(GOOD_MAIN)
        run_dir = rff.make_run_dir(self.root / "runs")
        hashes = rff.freeze_inputs(self.root, run_dir, spec)
        self.assertEqual(rff.input_drift(self.root, hashes), [])
        # Rewriting identical bytes must NOT count as drift: hash-based,
        # not mtime-based.
        (self.root / spec["test"]).write_text(GOOD_MAIN)
        self.assertEqual(rff.input_drift(self.root, hashes), [])
        # A real byte change must be reported, with the changed path.
        (self.root / spec["test"]).write_text(
            "int main(void) { return 0; } /* changed */\n")
        self.assertEqual(rff.input_drift(self.root, hashes),
                         [spec["test"]])

    def test_run_timeout_is_bounded_and_reported(self):
        body = ("#include <unistd.h>\n"
                "int main(void) { for (;;) pause(); }\n")
        spec = self.author(body, run_timeout=1)
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "run-timeout")
        self.assertEqual(row["exit"], 124)

    def test_sanitizer_env_applied_only_in_sanitizer_mode(self):
        spec = self.author(GOOD_MAIN)
        plain = self.run_lane(spec, sanitize=rff.SAN_PLAIN)
        self.assertEqual(plain["status"], rff.PASS)
        self.assertNotIn("ASAN_OPTIONS", plain["run_command"])
        # asan-ubsan mode itself is exercised by the real-lane check on the
        # published fixtures; here we only assert the plain lane stays clean.

    def test_expected_fail_control_tripping_as_published_is_labelled(self):
        body = ("#include <stdio.h>\n"
                "int main(void) {\n"
                "    fprintf(stderr, \"FAIL line 99: traps == (pop < 0 ? "
                "1u : 0u)\\n\");\n"
                "    return 1;\n"
                "}\n")
        spec = self.author(body)
        spec["expected"] = {"run_exit": 1,
                            "log_contains": "traps == (pop < 0 ? 1u : 0u)"}
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.EXPECTED_FAIL, row)
        self.assertEqual(row["exit"], 1)
        self.assertNotEqual(row["status"], rff.PASS)
        self.assertNotIn("stage", row)
        self.assertIn("as published", row["expected"])

    def test_expected_fail_control_that_passes_is_a_real_failure(self):
        spec = self.author(GOOD_MAIN)          # exits 0: control did NOT trip
        spec["expected"] = {"run_exit": 1,
                            "log_contains": "traps == (pop < 0 ? 1u : 0u)"}
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "control-passed")
        self.assertIn("exited 0", row["reason"])

    def test_expected_fail_with_wrong_exit_code_is_a_real_failure(self):
        spec = self.author("int main(void) { return 2; }\n")
        spec["expected"] = {"run_exit": 1,
                            "log_contains": "traps == (pop < 0 ? 1u : 0u)"}
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "run")

    def test_expected_fail_requires_the_published_log_marker(self):
        spec = self.author(BAD_MAIN)           # exit 1 but wrong output
        spec["expected"] = {"run_exit": 1,
                            "log_contains": "traps == (pop < 0 ? 1u : 0u)"}
        row = self.run_lane(spec)
        self.assertEqual(row["status"], rff.FAIL)
        self.assertEqual(row["stage"], "run")


class MainEntrypointTests(unittest.TestCase):
    """run_lanes aggregation, results.json shape and CLI allowlist."""

    def setUp(self):
        if CC is None:
            self.skipTest("no C compiler on PATH")
        parent = REPO / "build/w26-test-recipes/tests"
        parent.mkdir(parents=True, exist_ok=True)
        temp = tempfile.TemporaryDirectory(prefix="rff-main-", dir=parent)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        test = "tests/authored_test.c"
        path = self.root / test
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(GOOD_MAIN)
        bad = self.root / "tests/authored_bad.c"
        bad.write_text(BAD_MAIN)
        self.specs = {"authored": authored_spec(test, []),
                      "failing": authored_spec("tests/authored_bad.c", [])}
        self.out_parent = self.root / "agg"

    def test_run_lanes_aggregates_and_writes_results_json(self):
        failed, skipped, run_dir = rff.run_lanes(
            names=["authored"], compilers=[CC], sanitize=rff.SAN_PLAIN,
            out_parent=self.out_parent, specs=self.specs, root=self.root)
        self.assertEqual((failed, skipped), (0, 0))
        doc = json.loads((run_dir / "results.json").read_text())
        self.assertEqual(doc["results"][0]["fixture"], "authored")
        self.assertEqual(doc["results"][0]["status"], rff.PASS)

    def test_run_lanes_exit_precedence_failure_beats_missing(self):
        # "failing" runs but exits 1 (FAIL); "dep" names an absent compiler
        # (DEPENDENCY_MISSING). The aggregate must report both distinctly.
        failed, skipped, run_dir = rff.run_lanes(
            names=["failing", "dep"], compilers=[CC, "no-such-compiler-xyz"],
            sanitize=rff.SAN_PLAIN, out_parent=self.out_parent,
            specs=dict(self.specs,
                       dep=self.specs["authored"]), root=self.root)
        self.assertGreater(failed, 0)
        self.assertGreater(skipped, 0)
        statuses = {(row["fixture"], row["cc"]): row["status"]
                    for row in json.loads(
                        (run_dir / "results.json").read_text())["results"]}
        self.assertEqual(statuses["failing", CC], rff.FAIL)
        self.assertEqual(statuses["dep", "no-such-compiler-xyz"],
                         rff.DEP_MISSING)

    def test_cli_allowlist_rejects_unknown_fixture(self):
        with self.assertRaises(SystemExit) as caught:
            rff.main(["--fixture", "not-in-allowlist"])
        self.assertEqual(caught.exception.code, 2)

    def test_expected_fail_lane_is_neither_failure_nor_skip_in_aggregate(self):
        tripped = self.root / "tests/authored_tripped.c"
        tripped.write_text(
            "#include <stdio.h>\n"
            "int main(void) {\n"
            "    fprintf(stderr, \"FAIL line 99: traps == (pop < 0 ? "
            "1u : 0u)\\n\");\n"
            "    return 1;\n"
            "}\n")
        control = authored_spec("tests/authored_tripped.c", [])
        control["expected"] = {"run_exit": 1,
                               "log_contains": "traps == (pop < 0 ? 1u : 0u)"}
        failed, skipped, run_dir = rff.run_lanes(
            names=["authored", "control"], compilers=[CC],
            sanitize=rff.SAN_PLAIN, out_parent=self.out_parent,
            specs=dict(self.specs, control=control), root=self.root)
        self.assertEqual((failed, skipped), (0, 0))
        rows = json.loads((run_dir / "results.json").read_text())["results"]
        self.assertEqual(rows[0]["status"], rff.PASS)
        self.assertEqual(rows[1]["status"], rff.EXPECTED_FAIL)

    def test_list_labels_the_expected_fail_control(self):
        proc = subprocess.run(
            [sys.executable, str(TOOL), "--list"],
            capture_output=True, text=True, cwd=self.root)
        self.assertEqual(proc.returncode, 0)
        labelled = [line for line in proc.stdout.splitlines()
                    if line.startswith("dispatch-negative-remove")]
        self.assertEqual(len(labelled), 1)
        self.assertIn("EXPECTED-FAIL control", labelled[0])
        unlabelled = [line for line in proc.stdout.splitlines()
                      if line.startswith("dispatch ")]
        self.assertEqual(len(unlabelled), 1)
        self.assertNotIn("EXPECTED-FAIL", unlabelled[0])

    def test_list_prints_only_allowlisted_names_without_outputs(self):
        proc = subprocess.run(
            [sys.executable, str(TOOL), "--list"],
            capture_output=True, text=True, cwd=self.root)
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(sorted(line.split()[0]
                                for line in proc.stdout.splitlines()),
                         rff.fixture_names())
        self.assertFalse(self.out_parent.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
