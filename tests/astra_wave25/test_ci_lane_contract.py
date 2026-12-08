#!/usr/bin/env python3
"""CI lane contract — synthetic check of .github/workflows/ci.yml vs Makefile.

w25-ci-lanes: proves the CI wiring stays honest without running CI. The
`synthetic` job must invoke exactly the standalone aggregate lanes that no
other job covers, every make target referenced by any job must already exist
in the Makefile (or its includes), the standalone C lanes must not be
double-registered in `test:`/RUNTIME_EXTRA_TARGETS, each lane must sit in
its correct step (Python suites in "Synthetic Python suites", C lanes in
"Synthetic C lanes"), and the job must stay synthetic-only (no priv/ or
build/game references). Read-only: parses the workflow, the Makefile,
tools/check_all.sh and lane sources; writes nothing.

w28-ci-next: the wave-22/23 lanes registered by w25-build-lanes
(`test-apple-identity`, `test-async-source`, `test-seh-recovery`) are wired
into their correct steps here; the per-step placement is now contract.

Run: python3 tests/astra_wave25/test_ci_lane_contract.py
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents] if (p / "Makefile").is_file() and (p / ".github" / "workflows" / "ci.yml").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit("test_ci_lane_contract: cannot locate repo root above %s" % HERE)

WORKFLOW = ROOT / ".github" / "workflows" / "ci.yml"
MAKEFILE = ROOT / "Makefile"
HOST_MK = ROOT / "platform" / "host" / "host.mk"

# Standalone aggregate lanes this job is the ONLY CI coverage for, split by
# the step that must invoke them. The Python suites are the seven
# w18-build-registered w16-audit suites plus w23-apple-identity's
# stdlib-only validator self-test (both registered by w25-build-lanes); the
# C lanes are the w21-aggregate-registered wave-19/20 fixtures plus the
# w25-build-lanes-registered wave-22/23 fixtures (owners' exact published
# link sets).
SYNTHETIC_PYTHON_LANES = (
    "test-net",
    "test-portability",
    "test-menu-native",
    "test-save-header",
    "test-drlg-harness",
    "test-doc-links",
    "test-mapview",
    "test-apple-identity",
)
SYNTHETIC_C_LANES = (
    "test-async-preflight",
    "test-seh-activation",
    "test-async-source",
    "test-seh-recovery",
)
SYNTHETIC_LANES = SYNTHETIC_PYTHON_LANES + SYNTHETIC_C_LANES
# Sanitizer twins stay aggregate-only: the runtime-matrix job already
# sanitizes the linked cores (winshim/address_space/seh) on Linux.
SYNTHETIC_SANITIZE_TWINS = (
    "test-async-preflight-sanitize",
    "test-seh-activation-sanitize",
    "test-async-source-sanitize",
    "test-seh-recovery-sanitize",
)

# Exact owner-published link-set members of the C lanes (Makefile blocks
# "Wave-19/20 peer-requested standalone fixtures" and "Wave-22/23
# peer-requested standalone fixtures").
LANE_PREREQUISITES = (
    "tests/astra_wave19/async_preflight_test.c",
    "runtime/src/winshim.c",
    "runtime/src/address_space.c",
    "runtime/include/d2r/winshim.h",
    "runtime/include/d2r/address_space.h",
    "tests/astra_wave20/seh_activation_test.c",
    "runtime/src/seh_activation.c",
    "runtime/include/d2r/seh_activation.h",
    "tests/astra_wave22/async_source_test.c",
    "tests/astra_wave22/seh_recovery_test.c",
    "runtime/src/cpu.c",
    "runtime/include/d2r/cpu.h",
    "runtime/include/d2r/fp80.h",
)

# Source of the synthetic Python lane wired alongside the seven inherited
# suites (its recipe runs it via $(PYTHON); stdlib-only, tmpdir-only).
PYTHON_LANE_SOURCES = (
    "tests/test_apple_game_identity.py",
)

MAKE_LINE_RE = re.compile(r"\bmake\s+(.*)")
# Same cut the registration audit uses: end the target list at the first
# shell metacharacter run (redirections, pipes, separators).
SEGMENT_CUT_RE = re.compile(r"\s[0-9]*[|>&;#)]")
TARGET_TOKEN_RE = re.compile(r"^[A-Za-z0-9_][A-Za-z0-9_.+-]*$")


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def job_block(text: str, job: str) -> str:
    """Return the YAML block of one top-level job (from its `  name:` line to
    the next 2-space-indented key or dedent), without a YAML dependency."""
    lines = text.splitlines()
    start = None
    for i, line in enumerate(lines):
        if re.match(r"^  %s:\s*$" % re.escape(job), line):
            start = i
            break
    if start is None:
        raise AssertionError("workflow has no top-level job %r" % job)
    end = len(lines)
    for j in range(start + 1, len(lines)):
        line = lines[j]
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        indent = len(line) - len(line.lstrip())
        if indent <= 2:
            end = j
            break
    return "\n".join(lines[start:end])


def step_block(job_text: str, step_name: str) -> str:
    """Return one step of a job block: from its `- name: <step_name>` line to
    the next `- name:`/`- uses:` line (or end of block)."""
    lines = job_text.splitlines()
    start = None
    for i, line in enumerate(lines):
        if re.match(r"^\s*- name: %s\s*$" % re.escape(step_name), line):
            start = i
            break
    if start is None:
        raise AssertionError("job has no step %r" % step_name)
    end = len(lines)
    for j in range(start + 1, len(lines)):
        if re.match(r"^\s*- (?:name|uses):", lines[j]):
            end = j
            break
    return "\n".join(lines[start:end])


def make_targets_in(block: str) -> list[str]:
    """Whole-token make targets invoked inside a workflow block, in order."""
    targets: list[str] = []
    for line in block.splitlines():
        stripped = line.strip()
        if stripped.startswith("#"):
            continue
        found = MAKE_LINE_RE.search(stripped)
        if not found:
            continue
        # Cut before GitHub expressions first: ${{ matrix.optimization }}
        # contains a bare word that is not a make target.
        segment = found.group(1).split("${{")[0]
        segment = SEGMENT_CUT_RE.split(segment)[0]
        for token in segment.split():
            if token.startswith("-") or "=" in token or not TARGET_TOKEN_RE.match(token):
                continue
            targets.append(token)
    return targets


def defined_make_targets() -> set[str]:
    """Targets defined in the Makefile or its included host.mk: explicit
    `name:` rules plus every name listed on a .PHONY line."""
    names: set[str] = set()
    for path in (MAKEFILE, HOST_MK):
        if not path.is_file():
            continue
        for line in read(path).splitlines():
            if line.startswith(".PHONY:"):
                names.update(tok for tok in line[len(".PHONY:"):].split() if TARGET_TOKEN_RE.match(tok))
                continue
            match = re.match(r"^([^\s#][^=]*?):", line)
            if match:
                target = match.group(1).strip()
                if "$(" not in target and target and TARGET_TOKEN_RE.match(target):
                    names.add(target)
    return names


def recipe_block(text: str, target: str) -> str:
    """The recipe/body block of a column-0 `target:` rule (until the next
    column-0 non-empty line)."""
    lines = text.splitlines()
    start = None
    for i, line in enumerate(lines):
        if re.match(r"^%s:\s*$" % re.escape(target), line):
            start = i
            break
    if start is None:
        return ""
    end = len(lines)
    for j in range(start + 1, len(lines)):
        if lines[j].strip() and not lines[j].startswith(("\t", " ", "#")):
            end = j
            break
    return "\n".join(lines[start + 1:end])


class WorkflowParses(unittest.TestCase):
    """Schema-level checks: the workflow is well-formed and the expected jobs
    and steps exist (full YAML parse when PyYAML is available)."""

    def setUp(self) -> None:
        self.text = read(WORKFLOW)

    def test_yaml_parses_when_parser_available(self) -> None:
        try:
            import yaml  # noqa: local, optional
        except ImportError:
            self.skipTest("PyYAML not installed; line-structure checks still ran")
            return
        doc = yaml.safe_load(self.text)
        self.assertIsInstance(doc, dict)
        self.assertIn("jobs", doc)
        for job in ("test", "runtime-matrix", "synthetic", "guard"):
            self.assertIn(job, doc["jobs"], "missing job %r" % job)
        steps = doc["jobs"]["synthetic"]["steps"]
        names = [s.get("name") for s in steps if isinstance(s, dict) and "name" in s]
        for expected in ("Fleet runner self-check", "Synthetic Python suites", "Synthetic C lanes"):
            self.assertIn(expected, names, "synthetic job lost step %r" % expected)

    def test_expected_jobs_and_steps_exist(self) -> None:
        for job in ("test", "runtime-matrix", "synthetic", "guard"):
            job_block(self.text, job)  # raises AssertionError if absent
        synthetic = job_block(self.text, "synthetic")
        self.assertIn("Fleet runner self-check", synthetic)
        self.assertIn("Synthetic Python suites", synthetic)
        self.assertIn("Synthetic C lanes", synthetic)


class SyntheticLaneContract(unittest.TestCase):
    """The lane coverage contract for jobs.synthetic."""

    def setUp(self) -> None:
        self.text = read(WORKFLOW)
        self.synthetic = job_block(self.text, "synthetic")
        self.invoked = make_targets_in(self.synthetic)

    def test_all_standalone_lanes_invoked(self) -> None:
        for lane in SYNTHETIC_LANES:
            self.assertIn(lane, self.invoked, "synthetic job no longer invokes %s" % lane)

    def test_each_lane_in_its_correct_step(self) -> None:
        """Python suites belong to "Synthetic Python suites", C lanes to
        "Synthetic C lanes" — and never the other way around."""
        python_step = make_targets_in(step_block(self.synthetic, "Synthetic Python suites"))
        c_step = make_targets_in(step_block(self.synthetic, "Synthetic C lanes"))
        for lane in SYNTHETIC_PYTHON_LANES:
            self.assertIn(lane, python_step, "%s missing from Synthetic Python suites" % lane)
            self.assertNotIn(lane, c_step, "%s must not run in Synthetic C lanes" % lane)
        for lane in SYNTHETIC_C_LANES:
            self.assertIn(lane, c_step, "%s missing from Synthetic C lanes" % lane)
            self.assertNotIn(lane, python_step, "%s must not run in Synthetic Python suites" % lane)

    def test_sanitize_twins_not_invoked(self) -> None:
        for twin in SYNTHETIC_SANITIZE_TWINS:
            self.assertNotIn(twin, self.invoked, "%s must stay aggregate-only" % twin)
            self.assertNotIn(twin, self.text, "%s referenced anywhere in ci.yml" % twin)

    def test_lanes_not_double_registered_in_core_aggregates(self) -> None:
        makefile = read(MAKEFILE)
        extra = re.search(r"^RUNTIME_EXTRA_TARGETS\s*:?=\s*(.*)$", makefile, re.MULTILINE)
        self.assertIsNotNone(extra, "RUNTIME_EXTRA_TARGETS definition not found")
        extra_targets = extra.group(1).split()
        test_recipe = recipe_block(makefile, "test")
        for lane in SYNTHETIC_C_LANES + ("test-apple-identity",):
            self.assertNotIn(lane, extra_targets, "%s is not a runtime lane" % lane)
            self.assertNotIn(lane, test_recipe, "%s is not a `make test` member" % lane)

    def test_synthetic_job_is_synthetic_only(self) -> None:
        for forbidden in ("priv/", "priv\\", "build/game", "build_game.py", "metadata/"):
            self.assertNotIn(forbidden, self.synthetic, "synthetic job references %r" % forbidden)

    def test_invocation_conventions_preserved(self) -> None:
        for convention in ("nice -n 10 make -k -j3", "tee build/ci/"):
            self.assertIn(convention, self.synthetic, "synthetic job lost %r" % convention)
        self.assertIn("check_all.sh --list", self.synthetic, "fleet runner self-check step lost")


class ReferencedTargetsExist(unittest.TestCase):
    """No job may reference a make target that is not available yet."""

    def test_every_ci_make_target_is_defined(self) -> None:
        text = read(WORKFLOW)
        defined = defined_make_targets()
        invoked = set()
        for job in ("test", "runtime-matrix", "synthetic", "guard"):
            invoked.update(make_targets_in(job_block(text, job)))
        self.assertTrue(invoked, "no make invocations found in ci.yml")
        missing = sorted(invoked - defined)
        self.assertEqual(missing, [], "ci.yml references undefined make targets: %s" % missing)

    def test_c_lane_sources_exist(self) -> None:
        for rel in LANE_PREREQUISITES:
            self.assertTrue((ROOT / rel).is_file(), "lane source missing: %s" % rel)

    def test_python_lane_source_exists(self) -> None:
        for rel in PYTHON_LANE_SOURCES:
            self.assertTrue((ROOT / rel).is_file(), "lane source missing: %s" % rel)

    def test_makefile_registers_c_lanes_standalone(self) -> None:
        makefile = read(MAKEFILE)
        for lane, binary in (
            ("test-async-preflight", "async_preflight_test"),
            ("test-seh-activation", "seh_activation_test"),
            ("test-async-source", "async_source_test"),
            ("test-seh-recovery", "seh_recovery_test"),
        ):
            self.assertTrue(
                re.search(r"^%s:" % re.escape(lane), makefile, re.MULTILINE),
                "%s not registered as a make target" % lane,
            )
            self.assertTrue(
                re.search(r"^\.PHONY:.*\b%s\b" % re.escape(lane), makefile, re.MULTILINE),
                "%s not declared .PHONY" % lane,
            )
            self.assertIn(binary, makefile, "lane binary %r not found" % binary)

    def test_makefile_registers_apple_identity_lane(self) -> None:
        makefile = read(MAKEFILE)
        self.assertTrue(
            re.search(r"^test-apple-identity:", makefile, re.MULTILINE),
            "test-apple-identity not registered as a make target",
        )
        self.assertTrue(
            re.search(r"^\.PHONY:.*\btest-apple-identity\b", makefile, re.MULTILINE),
            "test-apple-identity not declared .PHONY",
        )
        recipe = recipe_block(makefile, "test-apple-identity")
        self.assertIn("tests/test_apple_game_identity.py", recipe, "apple-identity lane lost its suite")
        self.assertIn("PYTHONDONTWRITEBYTECODE=1", recipe, "apple-identity lane must not write bytecode")

    def test_check_all_discovers_all_lanes(self) -> None:
        check_all = read(ROOT / "tools" / "check_all.sh")
        for lane in SYNTHETIC_C_LANES + ("test-apple-identity",):
            self.assertIn(lane, check_all, "check_all.sh does not attribute %s" % lane)


class LaneRecipesDryRun(unittest.TestCase):
    """The exact CI commands resolve to the owners' published recipes
    (dry-run only: no compile, no execution, unique scratch BUILD_DIR)."""

    def test_dry_run_lists_c_lane_binaries(self) -> None:
        import subprocess

        proc = subprocess.run(
            ["make", "-n",
             "test-async-preflight", "test-seh-activation",
             "test-async-source", "test-seh-recovery",
             "BUILD_DIR=build/ci-contract-dryrun"],
            cwd=ROOT, capture_output=True, text=True, timeout=60,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        for binary in (
            "async_preflight_test",
            "seh_activation_test",
            "async_source_test",
            "seh_recovery_test",
        ):
            self.assertIn(binary, proc.stdout)
        self.assertIn("-pthread", proc.stdout, "async-preflight link set lost -pthread")
        # The wave-22 async-source lane keeps its owner-published flags too.
        self.assertIn("-fno-strict-aliasing", proc.stdout, "async-source link set lost -fno-strict-aliasing")

    def test_dry_run_resolves_python_lane(self) -> None:
        import subprocess

        proc = subprocess.run(
            ["make", "-n", "test-apple-identity", "BUILD_DIR=build/ci-contract-dryrun"],
            cwd=ROOT, capture_output=True, text=True, timeout=60,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("tests/test_apple_game_identity.py", proc.stdout)
        self.assertIn("PYTHONDONTWRITEBYTECODE=1", proc.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
