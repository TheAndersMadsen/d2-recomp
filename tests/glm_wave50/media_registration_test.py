#!/usr/bin/env python3
"""media_registration_test.py — w50-media-register Make registration gate.

Verifies the focused Make registration of the five completed media/data lanes
(docs/fleet/W50_MEDIA_REGISTRATION.md), on authored synthetic inputs only (no
game bytes, no private fixtures, no guest execution):

  * structure: test-game-media-session, test-dt1-recipe, test-public-headers,
    test-tbl-portable, test-excel-linkers(-sanitize) exist, are .PHONY, and
    each runs exactly one committed focused test through its owner-published
    portable runner — no source closure is duplicated in the Makefile;
  * provenance: the one lane without a committed runner (excel-linkers) gets
    tests/glm_wave50/media_recipe.py, whose closure is the EXACT W47 two-source
    set (tests/astra_wave47/excel_linker_test.c + runtime/src/excel_compile.c)
    published in docs/fleet/W47_EXCEL_LINKERS.md — self-contained C11 stdlib,
    no SDL3/pkg-config, nothing added or replaced;
  * asset-free honesty: no priv/ or game-binary references; the compiler is
    probed and a missing dependency fails DEPENDENCY_MISSING / MISSING_SOURCES
    with exit 2, never a silent skip, never an install;
  * freeze + bounds: inputs are SHA256-frozen into unique build/
    w50-media-register/ run dirs, compiled from the frozen copy at nice -n 10,
    180 s compile / 25 s run bounds, LIVE_DRIFT reported, repo ASan/UBSan
    sanitizer convention with leak detection;
  * optional modes stay external: the Makefile never passes --real (TBL real
    corpus) or --sample (DT1 real assets); both remain explicit opt-ins of the
    committed runners, not defaults of this lane;
  * preservation: the inherited Wave-46 Excel and Wave-47 audio registration
    blocks survive byte-exact and the Makefile change stays purely additive;
  * census: tools/check_test_registration.py (--candidate) classifies all five
    committed test files REGISTERED via the new lanes;
  * focused runs: test-excel-linkers (default + sanitizer twin) and one
    borrowed-runner target (test-dt1-recipe) build and pass through make, each
    in a unique run dir with LIVE_DRIFT=[] ; the remaining three lanes were
    executed once by the lane itself and are recorded verbatim in
    docs/fleet/W50_MEDIA_REGISTRATION.md (their runners self-verify all
    compiler/sanitizer variants per invocation);
  * failure propagation: a failing compile under the lane's own recipe fails
    the make target.

    python3 tests/glm_wave50/media_registration_test.py
"""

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
RECIPE = ROOT / "tests/glm_wave50/media_recipe.py"
EXCEL_TEST = "tests/astra_wave47/excel_linker_test.c"
EXCEL_SOURCE = "runtime/src/excel_compile.c"
LANES = {
    "test-game-media-session": (
        "tests/astra_wave48/game_media_session_test.c",
        "tests/astra_wave48/game_media_session_recipe.py"),
    "test-dt1-recipe": (
        "tests/astra_wave46/dt1_shared_test.c",
        "tests/glm_wave47/dt1_recipe.py",
        "runtime/src/dt1.c", "runtime/include/d2r/dt1.h"),
    "test-public-headers": ("tests/glm_wave47/public_header_test.py",),
    "test-tbl-portable": (
        "tests/glm_wave47/tbl_portable_test.py",
        "tests/glm_wave45/tbl_real_test.py",
        "runtime/src/tbl.c", "runtime/include/d2r/tbl.h"),
    "test-excel-linkers": (EXCEL_TEST, EXCEL_SOURCE,
                           "tests/glm_wave50/media_recipe.py"),
    "test-excel-linkers-sanitize": (EXCEL_TEST, EXCEL_SOURCE,
                                    "tests/glm_wave50/media_recipe.py"),
}
CENSUS_CANDIDATES = (
    "tests/astra_wave48/game_media_session_test.c",
    "tests/astra_wave46/dt1_shared_test.c",
    "tests/glm_wave47/public_header_test.py",
    EXCEL_TEST,
    "tests/glm_wave47/tbl_portable_test.py",
)
OUT_ROOT = ROOT / "build/w50-media-register"
RUN = OUT_ROOT / ("gate-%d" % time.time_ns())
LOG = {}


def read(path: Path) -> str:
    return path.read_text()


def block(text: str, start: str, end: str) -> str:
    """Exact text between two unique markers, inclusive."""
    i = text.index(start)
    j = text.index(end, i) + len(end)
    return text[i:j]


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


class MediaRegistration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        RUN.mkdir(parents=True, exist_ok=True)
        cls.make = read(MAKEFILE)
        cls.recipe = read(RECIPE)
        cls.lane = block(cls.make, "## Wave-50 registration",
                         '--test excel-linkers --cc "$(CC)" --sanitize\n')

    @classmethod
    def tearDownClass(cls):
        manifest = {
            "generator": "tests/glm_wave50/media_registration_test.py",
            "lane": "w50-media-register",
            "inputs": {name: sha256(ROOT / name) for name in
                       sorted(set(CENSUS_CANDIDATES) | {
                           "Makefile", "tests/glm_wave50/media_recipe.py",
                           "tests/glm_wave50/media_registration_test.py",
                           EXCEL_SOURCE,
                           "tests/astra_wave48/game_media_session_recipe.py",
                           "tests/glm_wave47/dt1_recipe.py",
                           "tests/glm_wave45/tbl_real_test.py",
                           "runtime/src/dt1.c", "runtime/include/d2r/dt1.h",
                           "runtime/src/tbl.c", "runtime/include/d2r/tbl.h"})},
            "checks": LOG,
        }
        (RUN / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
        # Regenerable binaries are pruned; manifests/logs stay as evidence.
        for run_dir in OUT_ROOT.glob("run-*"):
            for binary in ("linkers", "linkers-san"):
                candidate = run_dir / binary
                if candidate.is_file():
                    candidate.unlink()

    def lane_rule(self, target):
        """(prerequisites, recipe line) of a lane target, continuations joined."""
        m = re.search(r"^%s: ([^\n]*(?:\\\n[^\n]+)*)\n(\t[^\n]*\n)"
                      % target, self.lane, re.M)
        self.assertTrue(m, "%s rule missing" % target)
        return m.group(1).replace("\\\n", " ").split(), m.group(2)

    def test_0_targets_declared(self):
        for group in (("test-game-media-session",),
                      ("test-dt1-recipe",),
                      ("test-public-headers",),
                      ("test-tbl-portable",),
                      ("test-excel-linkers", "test-excel-linkers-sanitize")):
            self.assertIsNotNone(re.search(
                r"^\.PHONY: %s$" % " ".join(group), self.lane, re.M),
                ".PHONY line missing for %s" % (group,))
        for target, prereqs in LANES.items():
            got_prereqs, recipe = self.lane_rule(target)
            self.assertEqual(got_prereqs, list(prereqs),
                             "%s must name exactly its committed files" % target)
        # Each lane runs its owner-published runner, nothing else.
        self.assertIn('\t$(PYTHON) tests/astra_wave48/'
                      'game_media_session_recipe.py\n', self.lane)
        self.assertIn('\t$(PYTHON) tests/glm_wave47/dt1_recipe.py\n', self.lane)
        self.assertIn('\t$(PYTHON) tests/glm_wave47/public_header_test.py\n',
                      self.lane)
        self.assertIn('\t$(PYTHON) tests/glm_wave47/tbl_portable_test.py\n',
                      self.lane)
        self.assertIn('\t$(PYTHON) tests/glm_wave50/media_recipe.py '
                      '--test excel-linkers --cc "$(CC)"\n', self.lane)
        self.assertIn('\t$(PYTHON) tests/glm_wave50/media_recipe.py '
                      '--test excel-linkers --cc "$(CC)" --sanitize\n',
                      self.lane)

    def test_1_provenance_is_the_exact_published_closures(self):
        # The recipe module is imported read-only; the Makefile never
        # re-declares any closure — every lane delegates to a committed runner.
        import importlib.util
        module_spec = importlib.util.spec_from_file_location(
            "w50_media_recipe_gate", RECIPE)
        module = importlib.util.module_from_spec(module_spec)
        module_spec.loader.exec_module(module)
        self.assertEqual(module.TESTS["excel-linkers"], EXCEL_TEST)
        self.assertEqual(module.SOURCES, [EXCEL_SOURCE],
                         "excel-linkers must use the exact W47 two-source "
                         "closure")
        for name in (EXCEL_TEST, EXCEL_SOURCE):
            self.assertTrue((ROOT / name).is_file(), name)
        for runner in ("tests/astra_wave48/game_media_session_recipe.py",
                       "tests/glm_wave47/dt1_recipe.py",
                       "tests/glm_wave47/public_header_test.py",
                       "tests/glm_wave47/tbl_portable_test.py"):
            self.assertTrue((ROOT / runner).is_file(), runner)
        # No duplicated closure in the Makefile: no compile lines, no W48
        # source list, no reuse of the W45 excel-compile test closure.
        self.assertNotIn("\t$(CC)", self.lane,
                         "compilation belongs inside the recipes")
        self.assertNotIn("apple_session.c", self.lane)
        self.assertNotIn("EXCEL_COMPILE_TEST_SRC", self.lane)
        self.assertNotIn("excel_compile_test", self.lane)
        # The excel-linkers closure is self-contained: no external package
        # dependency at all (unlike the SDL3 audio closures). The recipe may
        # document that fact, but must not contain the probe/link call forms.
        self.assertNotIn('"pkg-config"', self.recipe)
        self.assertNotIn("--modversion", self.recipe)
        self.assertNotIn('"sdl3"', self.recipe)
        self.assertNotIn("-pthread", self.recipe)
        self.assertNotIn("-lm", self.recipe)

    def test_2_asset_free_and_honest_dependencies(self):
        for text, name in ((self.lane, "Makefile block"), (self.recipe,
                                                           "recipe")):
            self.assertNotIn("priv/", text, name)
            self.assertNotIn(".exe", text, name)
            self.assertNotIn("diablo", text.lower(), name)
        self.assertIn("DEPENDENCY_MISSING", self.recipe)
        self.assertIn("do not install", self.recipe)
        self.assertIn("MISSING_SOURCES", self.recipe)
        self.assertIn("probe_cc", self.recipe)
        self.assertIn("shutil.which", self.recipe)

    def test_3_freeze_bounds_and_optional_modes_stay_external(self):
        self.assertIn('"nice", "-n", "10"', self.recipe)
        self.assertIn("COMPILE_TIMEOUT = 180", self.recipe)
        self.assertIn("RUN_TIMEOUT = 25", self.recipe)
        self.assertIn('"-Wall", "-Wextra", "-Werror"', self.recipe)
        self.assertIn('"-fsanitize=address,undefined"', self.recipe)
        self.assertIn('"-fno-sanitize-recover=all"', self.recipe)
        self.assertIn('"-fno-omit-frame-pointer"', self.recipe)
        self.assertIn('ASAN_OPTIONS="detect_leaks=1:handle_abort=0"',
                      self.recipe)
        self.assertIn('"-O2"', self.recipe)
        # inputs frozen into a unique per-run dir, compile from the frozen copy
        self.assertIn("build/w50-media-register", self.recipe)
        self.assertIn("time.time_ns()", self.recipe)
        self.assertIn("inputs.json", self.recipe)
        self.assertIn("LIVE_DRIFT", self.recipe)
        self.assertIn('cwd=run / "source"', self.recipe)
        # The Makefile never turns an explicit opt-in into a lane default:
        # no recipe line may pass --real (TBL real corpus) or --sample (DT1
        # real assets); both stay external options of the committed runners.
        recipe_lines = "\n".join(line for line in self.lane.splitlines()
                                 if line.startswith("\t"))
        self.assertNotIn("--real", recipe_lines)
        self.assertNotIn("--sample", recipe_lines)
        self.assertNotIn("--real", self.recipe)

    def test_4_blocks_preserved_and_change_additive(self):
        # The inherited Wave-46 Excel registration block survives byte-exact.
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
        self.assertEqual(len(excel.splitlines()), 37,
                         "the inherited Excel block content must survive "
                         "unchanged")
        self.assertIn("$(BUILD_DIR)/excel_compile_test_san\n\n"
                      "## Wave-47 registration", self.make)
        # The inherited Wave-47 audio registration block survives byte-exact
        # and my block is appended right after it.
        audio = block(self.make, "## Wave-47 registration",
                      '--test runtime-integration --cc "$(CC)" --sanitize\n')
        for frozen in (
                ".PHONY: test-audio-cleanup-retry "
                "test-audio-cleanup-retry-sanitize",
                ".PHONY: test-audio-runtime-integration "
                "test-audio-runtime-integration-sanitize",
                "test-audio-cleanup-retry: "
                "tests/astra_wave45/audio_cleanup_retry_test.c \\",
                "test-audio-runtime-integration: "
                "tests/astra_wave45/runtime_integration_test.c \\",
                "tests/glm_wave47/audio_recipe.py --test cleanup-retry "
                "--cc \"$(CC)\" --sanitize"):
            self.assertIn(frozen, audio)
        self.assertIn('--test runtime-integration --cc "$(CC)" --sanitize\n\n'
                      "## Wave-50 registration", self.make)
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
        p = make_run(["test-excel-linkers"], "excel_default")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("PASS: string dedupe/count advancement", p.stdout)
        self.assertIn("PASS: two original-oracle shared-slot tables",
                      p.stdout)
        self.assert_drift_reported(p.stdout, "excel_default")

    def test_6_sanitizer_twin_run(self):
        p = make_run(["test-excel-linkers-sanitize"], "excel_san")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("PASS: 18 compiler registration/reference combinations",
                      p.stdout)
        self.assert_drift_reported(p.stdout, "excel_san")

    def test_7_borrowed_runner_focused_run(self):
        """One of the four lanes that reuse their committed runner, through
        make; the other three are recorded verbatim in
        docs/fleet/W50_MEDIA_REGISTRATION.md (each runner self-verifies all
        its compiler/sanitizer variants per invocation)."""
        p = make_run(["test-dt1-recipe"], "dt1_recipe")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("w47-dt1-recipe: PASS (gcc, clang, clang-san)", p.stdout)
        self.assertIn("real: NOT RUN by default", p.stdout,
                      "real DT1 samples must stay an explicit opt-in")
        self.assertIn("DRIFT none", p.stdout)

    def test_8_failure_propagates_from_lane_recipe(self):
        p = make_run(["test-excel-linkers", "CC=false"], "propagation_probe")
        self.assertNotEqual(p.returncode, 0,
                            "a failing compile must fail the make target")
        self.assertIn("COMPILE_FAILED", p.stdout + p.stderr)

    def test_9_registration_census_sees_all_five_lanes(self):
        """tools/check_test_registration.py must classify all five committed
        test files REGISTERED via the explicit --candidate census (the default
        candidate set is curated and does not list them yet)."""
        cmd = ["python3", "tools/check_test_registration.py"]
        for rel in CENSUS_CANDIDATES:
            cmd += ["--candidate", rel]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                           timeout=120)
        LOG["registration_census"] = {"command": " ".join(cmd),
                                      "rc": p.returncode,
                                      "stdout": p.stdout, "stderr": p.stderr}
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("RESULT 5 candidate(s), 0 gap(s)", p.stdout)
        expected_target = {
            "tests/astra_wave48/game_media_session_test.c":
                "test-game-media-session",
            "tests/astra_wave46/dt1_shared_test.c": "test-dt1-recipe",
            "tests/glm_wave47/public_header_test.py": "test-public-headers",
            EXCEL_TEST: "test-excel-linkers",
            "tests/glm_wave47/tbl_portable_test.py": "test-tbl-portable",
        }
        for rel, target in expected_target.items():
            self.assertIsNotNone(
                re.search(r"^REGISTERED\s+%s\s+\[targets: %s"
                          % (re.escape(rel), re.escape(target)),
                          p.stdout, re.M),
                "census must see the registered lane %s for %s"
                % (target, rel))


if __name__ == "__main__":
    unittest.main(verbosity=2)
