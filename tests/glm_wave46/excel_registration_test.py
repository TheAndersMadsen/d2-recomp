#!/usr/bin/env python3
"""excel_registration_test.py — w46-excel_register registration gate.

Verifies the focused Make registration of the completed w45-excel_compiler
lane's source-only test (docs/fleet/W46_EXCEL_REGISTRATION.md), on authored
synthetic inputs only (no game bytes, no private fixtures):

  * structure: `test-excel-compile` and `test-excel-compile-sanitize` exist,
    are .PHONY, and use the exact published two-file link set
    (tests/astra_wave45/excel_compile_test.c + runtime/src/excel_compile.c)
    with the runtime/include/d2r/excel_compile.h header dependency — no
    address_space or other runtime module;
  * asset-free default: the W46 default and sanitizer recipes invoke the
    harness's no-argument synthetic mode only — the default recipe is
    exactly the bare `$(BUILD_DIR)/excel_compile_test` and the sanitizer
    twin's run line is exactly the env-prefixed bare
    `$(BUILD_DIR)/excel_compile_test_san`; no recipe line inside the W46
    registration block wires the five-argument private TXT/reference mode.
    W51 gate repair (docs/fleet/W51_EXCEL_GATE_REPAIR.md): the old
    whole-file "every excel mention stays inside the W46 block" substring
    ban was fundamentally overbroad once later waves legitimately
    registered independent Excel work (the W50 `test-excel-linkers`
    targets, the W47/W50 comments) — it failed the frozen W50 aggregate at
    e8efe46 (9/10, test_2 red) and a comment-only Makefile reword could
    not fix that class of collision. The gate is now scoped to the W46
    block's own recipes and accepts independent later Excel targets and
    comments anywhere else in the file;
  * mutation checks: the same gate predicate, fed mutated realistic
    Makefile text, demonstrably rejects private TXT/reference args on the
    default recipe, extra args on the sanitizer run line and private-mode
    marker wiring in the W46 block — and demonstrably accepts the live
    later Excel targets/comments (no second parser: mutations reuse
    gate_violations());
  * sanitizer twin: the repo ASan/UBSan convention with leak detection and
    no suppression on run lines;
  * focused runs: the target builds and passes under the default compiler
    and, when installed, clang (skipped truthfully otherwise);
  * failure propagation: a failing test binary under the lane's own recipe
    fails the make target (private stub probe, unique per-run directory);
  * frozen inputs: SHA256 manifest of the closure written to the run dir.

Manual opt-in (not registered, needs private game files): run the built
harness with TABLE TXT REFERENCE_BIN OUTPUT_BIN per docs/fleet/EXCEL_COMPILE.md.

    python3 tests/glm_wave46/excel_registration_test.py
"""

import hashlib
import json
import os
import re
import shutil
import subprocess
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAKEFILE = ROOT / "Makefile"
SOURCES = ("runtime/src/excel_compile_test.c", "runtime/src/excel_compile.c")
HEADER = "runtime/include/d2r/excel_compile.h"
RUN_PARENT = ROOT / "build/w51-excel-gate-repair"
RUN = RUN_PARENT / ("run-%d" % time.time_ns())
LOG = {}

# The W46 registration block: from its owning comment to the start of the
# next wave's block. Everything the asset-free gate polices lives here.
LANE_START = "## Wave-46 registration"
LANE_END = "## Wave-47 registration"
# The authored no-argument invocations, byte-exact. Any argument — most
# dangerously the manual five-argument TABLE TXT REFERENCE_BIN OUTPUT_BIN
# comparison mode — must fail the gate.
DEFAULT_RUN = "\t$(BUILD_DIR)/excel_compile_test\n"
SANITIZE_RUN = ("\tASAN_OPTIONS=detect_leaks=1:halt_on_error=1 "
                "UBSAN_OPTIONS=halt_on_error=1 \\\n"
                "\t\t$(BUILD_DIR)/excel_compile_test_san\n")
PRIVATE_MODE_TOKENS = ("REFERENCE_BIN", "OUTPUT_BIN", "priv/")


def read_makefile() -> str:
    return MAKEFILE.read_text()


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
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=600)
    LOG[log_name] = {"command": " ".join(cmd), "rc": p.returncode,
                     "stdout": p.stdout, "stderr": p.stderr}
    return p


def gate_violations(make_text: str) -> list:
    """Asset-free no-argument gate over the W46 registration recipes.

    Returns human-readable violation strings; an empty list means both W46
    recipes run the authored no-argument synthetic fixture exactly and no
    W46 recipe line wires the private five-argument TXT/reference mode.
    Excel mentions outside the W46 block — later independent targets such
    as test-excel-linkers, and comments — are out of scope by design and
    are never rejected.
    """
    try:
        lane = block(make_text, LANE_START, LANE_END)
    except ValueError:
        return ["W46 registration block markers not found "
                "(%r .. %r moved)" % (LANE_START, LANE_END)]
    violations = []
    m = re.search(r"^test-excel-compile: [^\n]*\n((?:\t[^\n]*\n)+)", lane, re.M)
    if m is None:
        violations.append("test-excel-compile recipe missing")
    elif m.group(1) != DEFAULT_RUN:
        violations.append(
            "default recipe must be exactly the no-argument synthetic "
            "invocation %r (got %r)" % (DEFAULT_RUN.strip(), m.group(1).strip()))
    s = re.search(r"^test-excel-compile-sanitize: [^\n]*\n((?:\t[^\n]*\n)+)",
                  lane, re.M)
    if s is None:
        violations.append("test-excel-compile-sanitize recipe missing")
    elif SANITIZE_RUN not in s.group(1):
        violations.append(
            "sanitizer twin must run the sanitized binary with no arguments "
            "(expected run line %r)" % SANITIZE_RUN.strip())
    lane_lines = set(lane.splitlines())
    for line_no, line in enumerate(make_text.splitlines(), 1):
        if line.startswith("\t") and line in lane_lines:
            hit = next((t for t in PRIVATE_MODE_TOKENS if t in line), None)
            if hit:
                violations.append(
                    "Makefile:%d wires the private five-argument TXT/"
                    "reference mode into the W46 block (%s)" % (line_no, hit))
    return violations


class ExcelRegistration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        RUN.mkdir(parents=True, exist_ok=True)
        cls.make = read_makefile()
        cls.lane = block(cls.make, LANE_START, LANE_END)

    @classmethod
    def tearDownClass(cls):
        if not os.environ.get("D2R_KEEP_SCRATCH"):
            manifest = {
                "generator": "tests/glm_wave46/excel_registration_test.py",
                "lane": "w51-excel-gate-repair",
                "inputs": {name: sha256(ROOT / name) for name in
                           SOURCES + (HEADER, "Makefile",
                                      "tests/glm_wave46/excel_registration_test.py")},
                "checks": LOG,
            }
            (RUN / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
            for binary in ("excel_compile_test", "excel_compile_test_san"):
                for stale in RUN.rglob(binary + "*"):
                    stale.unlink()

    def test_0_targets_declared(self):
        self.assertIsNotNone(
            re.search(r"^\.PHONY: test-excel-compile "
                      r"test-excel-compile-sanitize$", self.make, re.M))
        self.assertIsNotNone(re.search(r"^test-excel-compile: ", self.make, re.M))
        self.assertIsNotNone(
            re.search(r"^test-excel-compile-sanitize: ", self.make, re.M))

    def test_1_exact_link_set(self):
        lines = self.lane.splitlines()
        start = next(i for i, l in enumerate(lines)
                     if l.startswith("EXCEL_COMPILE_TEST_SRC := "))
        raw = [lines[start]]
        while raw[-1].endswith("\\"):
            raw.append(lines[start + len(raw)])
        listed = " ".join(l[:-1] if l.endswith("\\") else l
                          for l in raw).split(":=", 1)[1].split()
        self.assertEqual(listed, list(SOURCES))
        for name in SOURCES:
            self.assertTrue((ROOT / name).is_file(), name)
        self.assertTrue((ROOT / HEADER).is_file(), HEADER)
        self.assertIn(
            "$(BUILD_DIR)/excel_compile_test: $(EXCEL_COMPILE_TEST_SRC) \\\n"
            "                %s | $(BUILD_DIR)" % HEADER, self.lane)
        code = "\n".join(l for l in lines if not l.startswith("##"))
        self.assertNotIn("address_space", code)

    def test_2_default_invocation_is_synthetic_and_asset_free(self):
        """W46 recipes run the authored no-argument fixture and nothing else.

        Scoped to the W46 registration block's own recipes: independent
        later Excel targets (the W50 test-excel-linkers pair) and comments
        mentioning excel elsewhere in the Makefile are legitimate and are
        not rejected. The former whole-file substring ban failed the frozen
        W50 aggregate at e8efe46 (9/10, test_2 red on Makefile:1111) and a
        comment-only reword could not repair the class of collision.
        """
        violations = gate_violations(self.make)
        self.assertEqual(violations, [], "W46 excel-compile recipes must run "
                                         "the authored no-argument synthetic "
                                         "fixture only")

    def test_3_sanitizer_twin_convention(self):
        m = re.search(r"^test-excel-compile-sanitize: [^\n]*\n((?:\t[^\n]*\n)+)",
                      self.lane, re.M)
        self.assertTrue(m, "sanitize recipe missing")
        recipe = m.group(1)
        self.assertIn("-fsanitize=address,undefined -fno-sanitize-recover=all",
                      recipe)
        self.assertIn("ASAN_OPTIONS=detect_leaks=1:halt_on_error=1", recipe)
        self.assertIn("UBSAN_OPTIONS=halt_on_error=1", recipe)
        self.assertIn("\t$(BUILD_DIR)/excel_compile_test_san\n", recipe)
        for suppressed in ("-$(BUILD_DIR)/excel_compile_test",
                           "-$(BUILD_DIR)/excel_compile_test_san",
                           "|| true"):
            self.assertNotIn(suppressed, self.lane, suppressed)

    def test_4_focused_run_default_compiler(self):
        p = make_run(["test-excel-compile",
                      "BUILD_DIR=%s" % (RUN / "build-default")], "focused_default")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("units: ", p.stdout)

    def test_5_focused_run_clang(self):
        if not shutil.which("clang"):
            self.skipTest("clang not installed")
        p = make_run(["test-excel-compile", "CC=clang",
                      "BUILD_DIR=%s" % (RUN / "build-clang")], "focused_clang")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("units: ", p.stdout)

    def test_6_failure_propagates_from_lane_recipe(self):
        probe = RUN / "probe"
        p = make_run(["test-excel-compile", "BUILD_DIR=%s" % probe], "probe_build")
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        binary = probe / "excel_compile_test"
        now = time.time()
        binary.write_text("#!/bin/sh\nexit 3\n")
        binary.chmod(0o755)
        os.utime(binary, (now + 2, now + 2))  # newer than every source
        p = make_run(["test-excel-compile", "BUILD_DIR=%s" % probe],
                     "probe_failure")
        self.assertNotEqual(p.returncode, 0, "a failing test binary must fail "
                                             "the target")
        self.assertIn("Error 3", p.stdout + p.stderr)

    def test_7_mutations_reject_private_recipe_args(self):
        """Focused mutations: the gate must bite on bad W46 recipe args.

        Each mutation applies a realistic Makefile edit to the live text and
        feeds it through the same gate_violations predicate test_2 uses (no
        second, mirrored parser); every mutation must be rejected while the
        untouched file is the clean control.
        """
        self.assertEqual(gate_violations(self.make), [], "control must be clean")
        # (a) default recipe smuggling the five-argument private mode:
        self.assertEqual(self.make.count(DEFAULT_RUN), 1)
        mutated = self.make.replace(
            DEFAULT_RUN,
            "\t$(BUILD_DIR)/excel_compile_test "
            "tests/astra_wave45/excel_table.txt "
            "priv/game/excel_reference.bin out.bin\n", 1)
        self.assertNotEqual(mutated, self.make, "mutation (a) did not apply")
        v = gate_violations(mutated)
        self.assertTrue(any("default recipe" in x for x in v),
                        "private TXT/reference args on the default recipe "
                        "must be rejected: %r" % (v,))
        # (b) sanitizer run line gaining a private reference arg:
        self.assertEqual(self.make.count(SANITIZE_RUN), 1)
        mutated = self.make.replace(
            SANITIZE_RUN,
            SANITIZE_RUN[:-1] + " priv/game/excel_reference.bin\n", 1)
        self.assertNotEqual(mutated, self.make, "mutation (b) did not apply")
        v = gate_violations(mutated)
        self.assertTrue(any("sanitizer twin" in x for x in v),
                        "a private reference arg on the sanitizer run line "
                        "must be rejected: %r" % (v,))
        # (c) extra W46 recipe line wiring the private-mode markers:
        mutated = self.make.replace(
            SANITIZE_RUN,
            SANITIZE_RUN + "\tTABLE priv/game/excel.txt REFERENCE_BIN "
                           "OUTPUT_BIN\n", 1)
        self.assertNotEqual(mutated, self.make, "mutation (c) did not apply")
        v = gate_violations(mutated)
        self.assertTrue(any("REFERENCE_BIN" in x for x in v),
                        "private-mode marker wiring in the W46 block must "
                        "be rejected: %r" % (v,))

    def test_8_later_excel_targets_and_comments_allowed(self):
        """Independent later Excel wiring must stay accepted (W51 repair).

        The committed Makefile legitimately contains the W50
        test-excel-linkers target pair and W47/W50 comments mentioning
        excel outside the W46 block — including the very comment line that
        tripped the frozen W50 aggregate. The repaired gate accepts all of
        them while keeping the W46 recipes clean.
        """
        outside = [l for l in self.make.splitlines()
                   if "excel" in l.lower()
                   and l not in set(self.lane.splitlines())]
        self.assertTrue(outside, "expected independent later excel lines "
                                 "outside the W46 block")
        self.assertTrue(any("w46-excel_register per FLEET_WAVE47" in l
                            for l in outside),
                        "the historically offending W47 comment is expected "
                        "to still mention excel outside the block")
        self.assertIn(".PHONY: test-excel-linkers test-excel-linkers-sanitize",
                      self.make)
        self.assertIn('$(PYTHON) tests/glm_wave50/media_recipe.py '
                      '--test excel-linkers --cc "$(CC)"', self.make)
        self.assertEqual(gate_violations(self.make), [],
                        "later independent excel targets/comments must not "
                        "fail the gate")


if __name__ == "__main__":
    unittest.main(verbosity=2)
