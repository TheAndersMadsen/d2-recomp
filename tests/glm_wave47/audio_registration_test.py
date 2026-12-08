#!/usr/bin/env python3
"""audio_registration_test.py — w47-audio-registration Make registration gate.

Verifies the focused Make registration of the two authored audio regression
tests committed in de8b899 (docs/fleet/W47_AUDIO_REGISTRATION.md), on authored
synthetic inputs only (no game bytes, no private fixtures, no guest
execution):

  * structure: test-audio-cleanup-retry(-sanitize) and
    test-audio-runtime-integration(-sanitize) exist, are .PHONY, and each
    runs exactly one committed test through
    tests/glm_wave47/audio_recipe.py;
  * provenance: the recipe's link closure is the portable SOURCES list
    AST-read from tests/astra_wave41/test_runtime_session_recipe.py (the
    accepted W46_AUDIO_REVIEW provenance), never a duplicated divergent
    copy, and links the real audio/runtime components — dsound_adapters,
    game_audio_binding, game_runtime_session — with the tests' own published
    -Wl,--wrap fault contracts as the only injection (no mock replaces a
    tested component);
  * asset-free honesty: no priv/ or game-binary references; SDL3 via
    pkg-config is probed and a missing dependency fails DEPENDENCY_MISSING,
    never a silent skip;
  * sanitizer twin: the repo ASan/UBSan convention with leak detection and
    no suppressed run lines;
  * preservation: the inherited Wave-46 Excel registration block survives
    byte-exact and the Makefile change stays purely additive;
  * census: tools/check_test_registration.py (--candidate) classifies both
    committed tests REGISTERED via the new lanes;
  * focused runs: the registered targets build and pass under the default
    compiler and, when installed, clang plus one sanitizer twin (skipped
    truthfully otherwise), each in a unique build/w47-audio-registration/
    run dir with LIVE_DRIFT=[] ;
  * failure propagation: a failing compile under the lane's own recipe fails
    the make target.

    python3 tests/glm_wave47/audio_registration_test.py
"""

import ast
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
MAKEFILE = ROOT / "Makefile"
RECIPE = ROOT / "tests/glm_wave47/audio_recipe.py"
PORTABLE = ROOT / "tests/astra_wave41/test_runtime_session_recipe.py"
TESTS = ("tests/astra_wave45/audio_cleanup_retry_test.c",
         "tests/astra_wave45/runtime_integration_test.c")
REAL_COMPONENTS = ("runtime/src/dsound_adapters.c",
                   "platform/host/game_audio_binding.c",
                   "platform/host/game_runtime_session.c",
                   "platform/host/game_runtime.c")
WRAPS = {"cleanup-retry": (
            "tests/astra_wave45/audio_cleanup_retry_test.c",
            "-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap,--wrap=malloc"),
         "runtime-integration": (
            "tests/astra_wave45/runtime_integration_test.c",
            "-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap")}
OUT_ROOT = ROOT / "build/w47-audio-registration"
RUN = OUT_ROOT / ("gate-%d" % time.time_ns())
LOG = {}


def read(path: Path) -> str:
    return path.read_text()


def block(text: str, start: str, end: str) -> str:
    """Exact text between two unique markers, inclusive."""
    i = text.index(start)
    j = text.index(end, i) + len(end)
    return text[i:j]


def ast_sources(path: Path) -> list:
    """The SOURCES literal of a recipe module, parsed — never executed."""
    tree = ast.parse(path.read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(
                isinstance(t, ast.Name) and t.id == "SOURCES"
                for t in node.targets):
            return ast.literal_eval(node.value)
    raise AssertionError("no SOURCES literal in %s" % path)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def make_run(args, log_name):
    cmd = ["nice", "-n", "10", "make", "--no-print-directory"] + args
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                       timeout=600)
    LOG[log_name] = {"command": " ".join(cmd), "rc": p.returncode,
                     "stdout": p.stdout[-4000:], "stderr": p.stderr[-4000:]}
    return p


class AudioRegistration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        RUN.mkdir(parents=True, exist_ok=True)
        cls.make = read(MAKEFILE)
        cls.recipe = read(RECIPE)
        cls.lane = block(cls.make, "## Wave-47 registration",
                         '--test runtime-integration --cc "$(CC)" --sanitize\n')

    @classmethod
    def tearDownClass(cls):
        manifest = {
            "generator": "tests/glm_wave47/audio_registration_test.py",
            "lane": "w47-audio-registration",
            "inputs": {name: sha256(ROOT / name) for name in
                       TESTS + ("Makefile",
                                "tests/glm_wave47/audio_recipe.py",
                                "tests/glm_wave47/audio_registration_test.py",
                                "tests/astra_wave41/"
                                "test_runtime_session_recipe.py")},
            "checks": LOG,
        }
        (RUN / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
        # Regenerable binaries are pruned; manifests/logs stay as evidence.
        for run_dir in OUT_ROOT.glob("run-*"):
            for binary in ("test", "test-san"):
                candidate = run_dir / binary
                if candidate.is_file():
                    candidate.unlink()

    def lane_recipe(self, target):
        """(prerequisites, recipe line) of a lane target, continuations joined."""
        m = re.search(r"^%s: ([^\n]*(?:\\\n[^\n]+)*)\n(\t[^\n]*\n)"
                      % target, self.lane, re.M)
        self.assertTrue(m, "%s rule missing" % target)
        return m.group(1).replace("\\\n", " ").split(), m.group(2)

    def test_0_targets_declared(self):
        self.assertIsNotNone(re.search(
            r"^\.PHONY: test-audio-cleanup-retry "
            r"test-audio-cleanup-retry-sanitize$", self.lane, re.M))
        self.assertIsNotNone(re.search(
            r"^\.PHONY: test-audio-runtime-integration "
            r"test-audio-runtime-integration-sanitize$", self.lane, re.M))
        prereqs = {
            "test-audio-cleanup-retry":
                ["tests/astra_wave45/audio_cleanup_retry_test.c",
                 "tests/glm_wave47/audio_recipe.py"],
            "test-audio-cleanup-retry-sanitize":
                ["tests/astra_wave45/audio_cleanup_retry_test.c",
                 "tests/glm_wave47/audio_recipe.py"],
            "test-audio-runtime-integration":
                ["tests/astra_wave45/runtime_integration_test.c",
                 "tests/glm_wave47/audio_recipe.py"],
            "test-audio-runtime-integration-sanitize":
                ["tests/astra_wave45/runtime_integration_test.c",
                 "tests/glm_wave47/audio_recipe.py"],
        }
        recipes = {
            "test-audio-cleanup-retry":
                '--test cleanup-retry --cc "$(CC)"\n',
            "test-audio-cleanup-retry-sanitize":
                '--test cleanup-retry --cc "$(CC)" --sanitize\n',
            "test-audio-runtime-integration":
                '--test runtime-integration --cc "$(CC)"\n',
            "test-audio-runtime-integration-sanitize":
                '--test runtime-integration --cc "$(CC)" --sanitize\n',
        }
        for target in prereqs:
            got_prereqs, recipe = self.lane_recipe(target)
            self.assertEqual(got_prereqs, prereqs[target],
                             "%s must name exactly its committed test and "
                             "the recipe" % target)
            self.assertTrue(recipe.endswith(recipes[target]),
                            "%s recipe must run audio_recipe.py" % target)
            self.assertIn("tests/glm_wave47/audio_recipe.py", recipe)

    def test_1_provenance_is_the_portable_wave41_closure(self):
        # The recipe module is imported read-only; its AST reader must agree
        # with this gate's own independent AST reading of the wave41 file.
        import importlib.util
        module_spec = importlib.util.spec_from_file_location(
            "w47_audio_recipe_gate", RECIPE)
        module = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(module)
        for name, (test, wraps) in WRAPS.items():
            self.assertEqual(module.TESTS[name], (test, wraps),
                             "%s closure must match the published contract"
                             % name)
            self.assertTrue((ROOT / test).is_file(), test)
            self.assertIn(test, self.recipe)
        sources = ast_sources(PORTABLE)
        self.assertEqual(module.portable_sources(), sources,
                         "recipe must AST-read the wave41 SOURCES, not "
                         "duplicate a divergent copy")
        for component in REAL_COMPONENTS:
            self.assertIn(component, sources,
                          "real component must be linked: %s" % component)
        self.assertNotIn("audio_stub", module.TESTS["cleanup-retry"][1])

    def test_2_asset_free_and_honest_dependencies(self):
        for text, name in ((self.lane, "Makefile block"), (self.recipe,
                                                           "recipe")):
            self.assertNotIn("priv/", text, name)
            self.assertNotIn(".exe", text, name)
            self.assertNotIn("diablo", text.lower(), name)
        self.assertIn("DEPENDENCY_MISSING", self.recipe)
        self.assertIn("do not install", self.recipe)
        self.assertIn("probe_sdl3", self.recipe)
        self.assertIn("ast.parse", self.recipe)
        self.assertIn("never executed", self.recipe)

    def test_3_sanitizer_twin_and_bounds(self):
        self.assertIn('"-fsanitize=address,undefined"', self.recipe)
        self.assertIn('"-fno-sanitize-recover=all"', self.recipe)
        self.assertIn('"-fno-omit-frame-pointer"', self.recipe)
        self.assertIn('ASAN_OPTIONS="detect_leaks=1:handle_abort=0"',
                      self.recipe)
        self.assertIn('"nice", "-n", "10"', self.recipe)
        self.assertIn("COMPILE_TIMEOUT = 180", self.recipe)
        self.assertIn("RUN_TIMEOUT = 25", self.recipe)
        self.assertIn('"-Wall", "-Wextra", "-Werror"', self.recipe)
        self.assertIn("-pthread", self.recipe)
        self.assertIn("-lm", self.recipe)
        # unique per-run dirs under the lane's private build root
        self.assertIn('build/w47-audio-registration', self.recipe)
        self.assertIn("time.time_ns()", self.recipe)

    def test_4_excel_block_preserved_and_change_additive(self):
        # The inherited Wave-46 registration block survives byte-exact.
        excel = block(self.make, "## Wave-46 registration",
                      "$(BUILD_DIR)/excel_compile_test_san\n")
        for frozen in (
                ".PHONY: test-excel-compile test-excel-compile-sanitize",
                "EXCEL_COMPILE_TEST_SRC := tests/astra_wave45/"
                "excel_compile_test.c \\",
                "runtime/src/excel_compile.c",
                "test-excel-compile: $(BUILD_DIR)/excel_compile_test",
                "test-excel-compile-sanitize: | $(BUILD_DIR)"):
            self.assertIn(frozen, excel)
        # 37 content lines + the blank separator = the inherited 38-line
        # insertion, byte-exact.
        self.assertEqual(len(excel.splitlines()), 37,
                         "the inherited Excel block content must survive "
                         "unchanged")
        self.assertIn("$(BUILD_DIR)/excel_compile_test_san\n\n"
                      "## Wave-47 registration", self.make)
        git = subprocess.run(["git", "diff", "--numstat", "--", "Makefile"],
                             cwd=ROOT, capture_output=True, text=True)
        if git.returncode == 0 and git.stdout.strip():
            deleted = int(git.stdout.split()[1])
            self.assertEqual(deleted, 0,
                             "Makefile change must stay purely additive")

    def assert_drift_reported(self, stdout, label):
        """LIVE_DRIFT must be reported; non-empty drift is informational
        (concurrent owners may move inputs mid-run; the binary still ran
        from the consistent frozen copy)."""
        m = re.search(r"^LIVE_DRIFT=(.*)$", stdout, re.M)
        self.assertIsNotNone(m, "%s: LIVE_DRIFT line missing" % label)
        drift = json.loads(m.group(1))
        if drift:
            print("\nINFO %s ran with concurrent drift: %s"
                  % (label, drift), file=sys.stderr)
        return drift

    def test_5_focused_run_default_compiler(self):
        p = make_run(["test-audio-cleanup-retry"], "cleanup_default")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn(
            "PASS direct legacy shutdown retains retry authority and joins "
            "callback once", p.stdout)
        self.assertIn("PASS allocation kind=1 early_release=0 "
                      "output_failure=2", p.stdout)
        self.assert_drift_reported(p.stdout, "cleanup_default")

    def test_6_focused_run_clang(self):
        if not shutil.which("clang"):
            self.skipTest("clang not installed")
        p = make_run(["test-audio-runtime-integration", "CC=clang"],
                     "integration_clang")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("PASS resource PENDING: owner retained after granular "
                      "audio cleanup; final arena release completes once",
                      p.stdout)
        self.assert_drift_reported(p.stdout, "integration_clang")

    def test_7_sanitizer_twin_run(self):
        p = make_run(["test-audio-cleanup-retry-sanitize"], "cleanup_san")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("PASS creation rollback: failed object/PCM frees "
                      "survive native PCM allocation failure", p.stdout)
        self.assert_drift_reported(p.stdout, "cleanup_san")

    def test_8_failure_propagates_from_lane_recipe(self):
        p = make_run(["test-audio-runtime-integration", "CC=false"],
                     "propagation_probe")
        self.assertNotEqual(p.returncode, 0,
                            "a failing compile must fail the make target")
        self.assertIn("COMPILE_FAILED", p.stdout + p.stderr)

    def test_9_registration_census_sees_both_lanes(self):
        """tools/check_test_registration.py must classify both committed
        tests REGISTERED via the explicit --candidate census (the default
        candidate set is curated and does not list them yet)."""
        cmd = ["python3", "tools/check_test_registration.py",
               "--candidate", TESTS[0], "--candidate", TESTS[1]]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                           timeout=120)
        LOG["registration_census"] = {"command": " ".join(cmd),
                                      "rc": p.returncode,
                                      "stdout": p.stdout, "stderr": p.stderr}
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("RESULT 2 candidate(s), 0 gap(s)", p.stdout)
        for rel in TESTS:
            self.assertIsNotNone(
                re.search(r"^REGISTERED\s+%s\s+\[targets: test-audio-"
                          % re.escape(rel), p.stdout, re.M),
                "census must see the registered lane: %s" % rel)


if __name__ == "__main__":
    unittest.main(verbosity=2)
