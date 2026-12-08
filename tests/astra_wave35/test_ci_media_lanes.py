#!/usr/bin/env python3
"""CI media + save/input/dispatch lane contract — source check of ci.yml.

w35-ci-media-preflight: succeeds completed w28-ci-next as CI owner. The
wave-31 media lanes registered by w34-build-media-lanes (test-cine-rate,
test-audio-async) and the SDL3 input lane (test-game-input-path) are wired
into a new top-level `media` job whose dependency preflight names the exact
pkg-config contract parsed from the Makefile (CINE_RATE_PKGS) and host.mk
(sdl3) — nothing is guessed. The accepted wave-24/26 save/input/dispatch
lanes (test-d2s-bundle, test-save-itemdb, test-d2s-initial,
test-dispatch-integration) are wired into their correct existing synthetic
steps. The three new -sanitize twins stay aggregate-only with the four
inherited ones. Every lane was run on the authoring tree before wiring;
this suite proves the wiring stays honest without running CI:

w38-frame-ci: succeeds completed w35-ci-media-preflight. The wave-36
cine-frame registrations (w36-build-frame-lanes; owners w28-cine-copy /
w29-cine-sequence) wire test-cine-frame-copy and test-cine-frame-session
into the existing "Synthetic C lanes" step: they are synthetic C11 on
authored pixels with no FFmpeg/SDL/pkg-config dependency, so the media
job's brew/preflight legs would be dead weight for them — both-runner
synthetic coverage is the correct lane. Their -sanitize twins stay
aggregate-only with the seven inherited ones. Media dependency preflight,
pkg-config lane placement, expected-fail controls and the structural
private-fixture INCOMPLETE/skip semantics are untouched.

- the media job invokes exactly the three published lanes with the fleet
  invocation conventions and a preflight derived from the Makefile,
- every save/input/dispatch lane sits in its correct step (and never the
  wrong one), is not double-registered in `test:`/RUNTIME_EXTRA_TARGETS,
- the two cine-frame lanes sit in the Synthetic C lanes step (never the
  Python step or the media job), and the new -sanitize twins appear
  nowhere in ci.yml but stay registered .PHONY and discovered by the
  fleet runner (tools/check_all.sh),
- every make target referenced by the synthetic or media job is defined
  in the Makefile or its includes (the "don't reference targets before
  available" guard, extended to the media job the prior suite doesn't
  know),
- the lane sources exist; the wired Python save lanes read no private
  tree (the one priv/ reference in test_d2s_bundle.py is its published
  structural skip),
- the prior w25 contract suite still owns exactly its 16 checks,
- the local environment contract holds: pkg-config resolves the media
  dependencies on this host (skipped, not failed, where not installed),
- `make -n` dry-runs resolve to the owners' published link sets,
  including the dependency-free cine-frame link sets (no media library
  flags anywhere in them).

Read-only: parses the workflow, the Makefile, host.mk, tools/check_all.sh
and lane sources; dry-runs write nothing (make -n, unique temp BUILD_DIR).

Run: python3 tests/astra_wave35/test_ci_media_lanes.py
"""

from __future__ import annotations

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "Makefile").is_file() and (p / ".github" / "workflows" / "ci.yml").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit("test_ci_media_lanes: cannot locate repo root above %s" % HERE)

WORKFLOW = ROOT / ".github" / "workflows" / "ci.yml"
MAKEFILE = ROOT / "Makefile"
HOST_MK = ROOT / "platform" / "host" / "host.mk"
CHECK_ALL = ROOT / "tools" / "check_all.sh"

# The media job is the ONLY CI coverage for the pkg-config lanes (FFmpeg /
# SDL3 dev libraries). Lane names are read from the Makefile registrations,
# never guessed; the contract test below fails if a name drifts.
MEDIA_LANES = ("test-cine-rate", "test-audio-async", "test-game-input-path")

# Accepted wave-24/26 save/input/dispatch lanes, split by the CI step that
# must invoke them. None is in `test:` or RUNTIME_EXTRA_TARGETS, so these
# steps are their only CI coverage (same rationale as w22/w25/w28).
SYNTHETIC_PYTHON_ADDITIONS = ("test-d2s-bundle", "test-save-itemdb")
SYNTHETIC_C_ADDITIONS = ("test-d2s-initial", "test-dispatch-integration")
SYNTHETIC_ADDITIONS = SYNTHETIC_PYTHON_ADDITIONS + SYNTHETIC_C_ADDITIONS

# Wave-36 cine-frame registrations (w36-build-frame-lanes), wired by
# w38-frame-ci into the Synthetic C lanes step. Dependency-free by
# construction — the owners' published link sets carry no FFmpeg/SDL/
# pkg-config flags — so they must never migrate into jobs.media.
FRAME_C_LANES = ("test-cine-frame-copy", "test-cine-frame-session")

# Their -sanitize twins stay aggregate-only, enforced by the fleet runner
# suite (tools/check_all.sh) — never invoked by CI (test-save-itemdb and
# test-d2s-bundle have no twins; the save-itemdb driver runs its own
# sanitize lane internally). The wave-36 frame twins join the inherited
# three with the owners' published sanitizer evidence, same policy.
AGGREGATE_ONLY_TWINS = (
    "test-d2s-initial-sanitize",
    "test-dispatch-integration-sanitize",
    "test-game-input-path-sanitize",
    "test-cine-frame-copy-sanitize",
    "test-cine-frame-session-sanitize",
)

# Lane sources (exact published fixtures/drivers) that must exist.
LANE_SOURCES = (
    "tests/astra_wave31/cine_rate_test.c",
    "tests/astra_wave31/audio_async_lifecycle_test.c",
    "tests/astra_wave26/game_input_path_test.c",
    "tests/astra_wave24/d2s_initial_test.c",
    "tests/astra_wave25/dispatch_integration_test.c",
    "tests/astra_wave20/save_itemdb_verify.py",
    "tests/test_d2s_bundle.py",
    "tests/astra_wave28/cine_frame_copy_test.c",
    "tests/astra_wave29/cine_frame_session_test.c",
    "platform/host/cine_frame_copy.c",
    "platform/host/cine_frame_session.c",
)

MAKE_LINE_RE = re.compile(r"\bmake\s+(.*)")
# Same cut the w25 registration audit uses: end the target list at the first
# shell metacharacter run (redirections, pipes, separators).
SEGMENT_CUT_RE = re.compile(r"\s[0-9]*[|>&;#)]")
TARGET_TOKEN_RE = re.compile(r"^[A-Za-z0-9_][A-Za-z0-9_.+-]*$")


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8")


def job_block(text: str, job: str) -> str:
    """Return the YAML block of one top-level job (from its 2-space `job:`
    line to the next 2-space-indented key or dedent), without YAML deps."""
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
    """One step of a job block: from `- name: <step_name>` to the next
    `- name:`/`- uses:` line (or end of block)."""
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


def make_targets_in(block: str) -> list:
    """Whole-token make targets invoked inside a workflow block, in order."""
    targets = []
    for line in block.splitlines():
        stripped = line.strip()
        if stripped.startswith("#"):
            continue
        found = MAKE_LINE_RE.search(stripped)
        if not found:
            continue
        segment = found.group(1).split("${{")[0]
        segment = SEGMENT_CUT_RE.split(segment)[0]
        for token in segment.split():
            if token.startswith("-") or "=" in token or not TARGET_TOKEN_RE.match(token):
                continue
            targets.append(token)
    return targets


def defined_make_targets() -> set:
    """Targets defined in the Makefile or its included host.mk: explicit
    `name:` rules plus every name on a .PHONY line."""
    names = set()
    for path in (MAKEFILE, HOST_MK):
        for line in read(path).splitlines():
            if line.startswith(".PHONY:"):
                names.update(tok for tok in line[len(".PHONY:"):].split()
                             if TARGET_TOKEN_RE.match(tok))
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


def cine_rate_pkgs() -> list:
    """The FFmpeg pkg-config contract parsed from the Makefile variable —
    the preflight in ci.yml must name exactly these, never guessed names."""
    match = re.search(r"^CINE_RATE_PKGS\s*:?=\s*(.*)$", read(MAKEFILE), re.MULTILINE)
    if not match:
        raise AssertionError("CINE_RATE_PKGS not found in Makefile")
    return match.group(1).split()


class WorkflowParses(unittest.TestCase):
    """Schema-level checks: the workflow is well-formed and the new media
    job exists beside the inherited ones."""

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
        for job in ("test", "runtime-matrix", "synthetic", "media", "guard"):
            self.assertIn(job, doc["jobs"], "missing job %r" % job)
        steps = doc["jobs"]["media"]["steps"]
        names = [s.get("name") for s in steps if isinstance(s, dict) and "name" in s]
        for expected in ("Install media SDK dependencies",
                         "Media dependency preflight",
                         "Media lanes (cine-rate, audio-async, game-input-path)"):
            self.assertIn(expected, names, "media job lost step %r" % expected)

    def test_expected_jobs_and_steps_exist(self) -> None:
        for job in ("test", "runtime-matrix", "synthetic", "media", "guard"):
            job_block(self.text, job)  # raises AssertionError if absent
        media = job_block(self.text, "media")
        self.assertIn("Install media SDK dependencies", media)
        self.assertIn("Media dependency preflight", media)
        self.assertIn("Media lanes (cine-rate, audio-async, game-input-path)", media)


class MediaJobContract(unittest.TestCase):
    """The lane coverage contract for jobs.media."""

    def setUp(self) -> None:
        self.text = read(WORKFLOW)
        self.media = job_block(self.text, "media")
        self.lane_step = step_block(self.media, "Media lanes (cine-rate, audio-async, game-input-path)")
        self.preflight = step_block(self.media, "Media dependency preflight")

    def test_media_job_pins_macos_runner(self) -> None:
        self.assertRegex(self.media, r"(?m)^\s+runs-on: macos-latest\s*$",
                         "media job must pin the one runner family with both "
                         "Homebrew sdl3 and ffmpeg formulae")

    def test_media_step_invokes_exactly_the_published_lanes(self) -> None:
        invoked = make_targets_in(self.lane_step)
        self.assertEqual(sorted(invoked), sorted(MEDIA_LANES),
                         "media lane step must invoke exactly the registered "
                         "media lanes, nothing else")

    def test_media_invocation_conventions_preserved(self) -> None:
        for convention in ("nice -n 10 make -k -j3", "tee build/ci/"):
            self.assertIn(convention, self.lane_step, "media step lost %r" % convention)

    def test_preflight_names_the_makefile_pkg_config_contract(self) -> None:
        """The preflight is derived from Makefile CINE_RATE_PKGS + host.mk
        sdl3 — a package rename must fail here, not as a guessed name."""
        for pkg in cine_rate_pkgs():
            self.assertIn(pkg, self.preflight,
                          "preflight lost FFmpeg package %r from CINE_RATE_PKGS" % pkg)
        host_text = read(HOST_MK)
        self.assertIn("sdl3", host_text, "host.mk no longer references sdl3")
        self.assertIn("sdl3", self.preflight,
                      "preflight lost the host.mk sdl3 dependency")

    def test_brew_step_installs_both_media_dependencies(self) -> None:
        brew = step_block(self.media, "Install media SDK dependencies")
        for token in ("ffmpeg", "sdl3"):
            self.assertIn(token, brew, "brew step lost %r" % token)

    def test_media_lanes_not_in_synthetic_job(self) -> None:
        synthetic = job_block(self.text, "synthetic")
        for lane in MEDIA_LANES:
            self.assertNotIn(lane, make_targets_in(synthetic),
                             "%s belongs to jobs.media (pkg-config lanes), "
                             "not jobs.synthetic" % lane)


class SaveInputDispatchPlacement(unittest.TestCase):
    """The accepted wave-24/26 lanes sit in their correct synthetic step."""

    def setUp(self) -> None:
        self.text = read(WORKFLOW)
        self.synthetic = job_block(self.text, "synthetic")
        self.python_step = make_targets_in(
            step_block(self.synthetic, "Synthetic Python suites"))
        self.c_step = make_targets_in(
            step_block(self.synthetic, "Synthetic C lanes"))

    def test_python_lanes_in_python_step(self) -> None:
        for lane in SYNTHETIC_PYTHON_ADDITIONS:
            self.assertIn(lane, self.python_step,
                          "%s missing from Synthetic Python suites" % lane)
            self.assertNotIn(lane, self.c_step,
                             "%s must not run in Synthetic C lanes" % lane)

    def test_c_lanes_in_c_step(self) -> None:
        for lane in SYNTHETIC_C_ADDITIONS:
            self.assertIn(lane, self.c_step,
                          "%s missing from Synthetic C lanes" % lane)
            self.assertNotIn(lane, self.python_step,
                             "%s must not run in Synthetic Python suites" % lane)

    def test_new_lanes_not_double_registered_in_core_aggregates(self) -> None:
        makefile = read(MAKEFILE)
        extra = re.search(r"^RUNTIME_EXTRA_TARGETS\s*:?=\s*(.*)$", makefile, re.MULTILINE)
        self.assertIsNotNone(extra, "RUNTIME_EXTRA_TARGETS definition not found")
        extra_targets = extra.group(1).split()
        test_recipe = recipe_block(makefile, "test")
        for lane in SYNTHETIC_ADDITIONS + MEDIA_LANES:
            self.assertNotIn(lane, extra_targets, "%s is not a runtime lane" % lane)
            self.assertNotIn(lane, test_recipe, "%s is not a `make test` member" % lane)

    def test_aggregate_only_twins_absent_from_ci(self) -> None:
        for twin in AGGREGATE_ONLY_TWINS:
            self.assertNotIn(twin, self.text,
                             "%s must stay aggregate-only (fleet runner suite "
                             "enforces it); CI must not invoke it" % twin)

    def test_aggregate_only_twins_still_registered_and_discovered(self) -> None:
        """check_all.sh discovers targets by rule from the Makefile column-0
        `test-*:` rules (minus its external opt-in set), so the discovery
        proof is `check_all.sh --list`, not a literal name in its source."""
        makefile = read(MAKEFILE)
        listed = subprocess.run(
            [str(CHECK_ALL), "--list"], cwd=ROOT,
            capture_output=True, text=True, timeout=120,
        )
        self.assertEqual(listed.returncode, 0, listed.stderr)
        for twin in AGGREGATE_ONLY_TWINS:
            self.assertTrue(
                re.search(r"^\.PHONY:.*\b%s\b" % re.escape(twin), makefile, re.MULTILINE),
                "%s no longer declared .PHONY — the aggregate lost it" % twin)
            self.assertIn(twin, listed.stdout.split(),
                          "check_all.sh --list no longer discovers %s" % twin)


class FrameLanePlacement(unittest.TestCase):
    """The wave-36 cine-frame lanes sit in the Synthetic C lanes step and
    nowhere else — dependency-free lanes must never drift into the
    pkg-config media job or a core aggregate."""

    def setUp(self) -> None:
        self.text = read(WORKFLOW)
        self.synthetic = job_block(self.text, "synthetic")
        self.python_step = make_targets_in(
            step_block(self.synthetic, "Synthetic Python suites"))
        self.c_step = make_targets_in(
            step_block(self.synthetic, "Synthetic C lanes"))
        self.media = job_block(self.text, "media")

    def test_frame_lanes_in_c_step_only(self) -> None:
        for lane in FRAME_C_LANES:
            self.assertIn(lane, self.c_step,
                          "%s missing from Synthetic C lanes" % lane)
            self.assertNotIn(lane, self.python_step,
                             "%s must not run in Synthetic Python suites" % lane)
            self.assertNotIn(lane, make_targets_in(self.media),
                             "%s is dependency-free and belongs to "
                             "jobs.synthetic, not the pkg-config media job" % lane)

    def test_frame_lanes_not_double_registered_in_core_aggregates(self) -> None:
        makefile = read(MAKEFILE)
        extra = re.search(r"^RUNTIME_EXTRA_TARGETS\s*:?=\s*(.*)$", makefile, re.MULTILINE)
        self.assertIsNotNone(extra, "RUNTIME_EXTRA_TARGETS definition not found")
        extra_targets = extra.group(1).split()
        test_recipe = recipe_block(makefile, "test")
        for lane in FRAME_C_LANES:
            self.assertNotIn(lane, extra_targets, "%s is not a runtime lane" % lane)
            self.assertNotIn(lane, test_recipe, "%s is not a `make test` member" % lane)

    def test_frame_lanes_registered_standalone_in_makefile(self) -> None:
        makefile = read(MAKEFILE)
        for lane, binary in (
            ("test-cine-frame-copy", "cine_frame_copy_test"),
            ("test-cine-frame-session", "cine_frame_session_test"),
        ):
            self.assertTrue(
                re.search(r"^%s:" % re.escape(lane), makefile, re.MULTILINE),
                "%s not registered as a make target" % lane)
            self.assertTrue(
                re.search(r"^\.PHONY:.*\b%s\b" % re.escape(lane), makefile, re.MULTILINE),
                "%s not declared .PHONY" % lane)
            self.assertIn(binary, makefile, "lane binary %r not found" % binary)


class ReferencedTargetsAndSources(unittest.TestCase):
    """No job may reference a target that is not available; sources exist."""

    def test_every_media_job_make_target_is_defined(self) -> None:
        text = read(WORKFLOW)
        defined = defined_make_targets()
        invoked = set()
        for job in ("synthetic", "media"):  # the jobs this wave touched
            invoked.update(make_targets_in(job_block(text, job)))
        self.assertTrue(invoked, "no make invocations found in touched jobs")
        missing = sorted(invoked - defined)
        self.assertEqual(missing, [],
                         "ci.yml references undefined make targets: %s" % missing)

    def test_lane_sources_exist(self) -> None:
        for rel in LANE_SOURCES:
            self.assertTrue((ROOT / rel).is_file(), "lane source missing: %s" % rel)

    def test_media_lanes_registered_standalone_in_makefile(self) -> None:
        makefile = read(MAKEFILE)
        for lane, binary in (
            ("test-cine-rate", "cine_rate_test"),
            ("test-audio-async", "audio_async_lifecycle_test"),
            ("test-game-input-path", "game_input_path_test"),
            ("test-d2s-initial", "d2s_initial_test"),
            ("test-dispatch-integration", "dispatch_integration_test"),
        ):
            self.assertTrue(
                re.search(r"^%s:" % re.escape(lane), makefile, re.MULTILINE),
                "%s not registered as a make target" % lane)
            self.assertTrue(
                re.search(r"^\.PHONY:.*\b%s\b" % re.escape(lane), makefile, re.MULTILINE),
                "%s not declared .PHONY" % lane)
            self.assertIn(binary, makefile, "lane binary %r not found" % binary)

    def test_wired_python_save_lane_reads_no_private_tree(self) -> None:
        """save_itemdb_verify.py must freeze only tracked runtime/ sources —
        a `priv/` path reference would break CI runners with no private tree."""
        driver = read(ROOT / "tests/astra_wave20/save_itemdb_verify.py")
        self.assertIsNone(re.search(r"priv/", driver),
                          "save_itemdb_verify.py grew a priv/ path reference")
        self.assertIn("runtime/src", driver)
        self.assertIn("runtime/include/d2r", driver)

    def test_d2s_bundle_private_reference_is_the_published_skip(self) -> None:
        """test_d2s_bundle.py's real-bundle cases structurally SKIP without
        the private tree; the guard must stay in place."""
        driver = read(ROOT / "tests/test_d2s_bundle.py")
        self.assertIn("priv", driver, "real-bundle target path disappeared")
        self.assertRegex(driver, r"skip",
                         "structural skip guard missing from test_d2s_bundle.py")


class PriorContractPreserved(unittest.TestCase):
    """The inherited w25/w28 lane contract stays the CI honesty baseline."""

    def test_prior_suite_keeps_exactly_16_checks(self) -> None:
        prior = ROOT / "tests/astra_wave25/test_ci_lane_contract.py"
        self.assertTrue(prior.is_file(), "prior contract suite missing")
        count = len(re.findall(r"^\s+def test_", read(prior), re.MULTILINE))
        self.assertEqual(count, 16,
                         "prior CI lane contract changed size: %d checks" % count)


class LocalEnvironmentContract(unittest.TestCase):
    """The "wire only when the system dependency is installed" clause:
    pkg-config must resolve the exact media packages on this host. Skips —
    never fails — on a host without the dev libraries."""

    def test_media_packages_resolve_on_this_host(self) -> None:
        pkgs = cine_rate_pkgs() + ["sdl3"]
        missing = []
        for pkg in pkgs:
            proc = subprocess.run(["pkg-config", "--exists", pkg])
            if proc.returncode != 0:
                missing.append(pkg)
        if missing:
            self.skipTest("media dev libraries not installed here: %s" % " ".join(missing))

    def test_media_compilers_resolve_on_this_host(self) -> None:
        for cc in ("gcc", "clang"):
            if shutil.which(cc) is None:
                self.skipTest("%s not installed here" % cc)


class LaneRecipesDryRun(unittest.TestCase):
    """The exact CI commands resolve to the owners' published recipes
    (dry-run only: no compile, no execution, unique temp BUILD_DIR)."""

    def setUp(self) -> None:
        self.build_dir = tempfile.mkdtemp(prefix="w35-ci-media-dryrun-")
        self.addCleanup(shutil.rmtree, self.build_dir, True)

    def dry_run(self, *targets: str) -> str:
        proc = subprocess.run(
            ["make", "-n", *targets, "BUILD_DIR=%s" % self.build_dir],
            cwd=ROOT, capture_output=True, text=True, timeout=120,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        return proc.stdout

    def test_dry_run_resolves_media_link_sets(self) -> None:
        out = self.dry_run(*MEDIA_LANES)
        for binary in ("cine_rate_test", "audio_async_lifecycle_test",
                       "game_input_path_test"):
            self.assertIn(binary, out, "media dry-run lost binary %r" % binary)
        for pkg_lib in ("-lavformat", "-lavcodec", "-lswscale",
                        "-lswresample", "-lavutil"):
            self.assertIn(pkg_lib, out, "cine-rate link set lost %s" % pkg_lib)
        self.assertIn("-lSDL3", out, "sdl3 lanes lost -lSDL3")
        for source in ("tests/astra_wave31/cine_rate_test.c",
                       "tests/astra_wave31/audio_async_lifecycle_test.c",
                       "tests/astra_wave26/game_input_path_test.c"):
            self.assertIn(source, out, "media dry-run lost source %s" % source)
        # The audio-async lane keeps its owner-published negative control:
        # the --skip-close run must exit exactly 1 printing the published
        # assertion text, inside a 15s process bound.
        self.assertIn("--skip-close", out, "audio-async lost its negative control")
        self.assertIn("atomic_load(&p->active) == 0", out,
                      "audio-async lost its published assertion text")
        self.assertIn("timeout 15s", out, "audio-async lost its process bound")

    def test_dry_run_resolves_save_dispatch_lanes(self) -> None:
        out = self.dry_run("test-d2s-initial", "test-dispatch-integration")
        for binary in ("d2s_initial_test", "dispatch_integration_test"):
            self.assertIn(binary, out, "save/dispatch dry-run lost %r" % binary)
        for source in ("tests/astra_wave24/d2s_initial_test.c",
                       "tests/astra_wave25/dispatch_integration_test.c"):
            self.assertIn(source, out, "dry-run lost source %s" % source)

    def test_dry_run_resolves_python_save_lanes(self) -> None:
        out = self.dry_run(*SYNTHETIC_PYTHON_ADDITIONS)
        self.assertIn("tests/astra_wave20/save_itemdb_verify.py", out)
        self.assertIn("tests/test_d2s_bundle.py", out)
        self.assertIn("PYTHONDONTWRITEBYTECODE=1", out,
                      "d2s-bundle lane must not write bytecode")

    def test_dry_run_resolves_frame_lanes(self) -> None:
        out = self.dry_run(*FRAME_C_LANES)
        # The owners' exact published frozen link sets (Makefile wave-36
        # block; CINE_FRAME_COPY.md / CINE_FRAME_SESSION.md).
        self.assertIn("cine_frame_copy_test", out,
                      "frame dry-run lost the copy-test binary")
        self.assertIn("cine_frame_session_test", out,
                      "frame dry-run lost the session-test binary")
        for source in ("tests/astra_wave28/cine_frame_copy_test.c",
                       "tests/astra_wave29/cine_frame_session_test.c",
                       "platform/host/cine_frame_copy.c",
                       "platform/host/cine_frame_session.c",
                       "runtime/src/address_space.c"):
            self.assertIn(source, out, "frame dry-run lost source %s" % source)
        # Dependency-free claim: the pkg-config media library flags must
        # stay out of the frame link sets (that is why these lanes run in
        # the synthetic job on both runners).
        for media_flag in ("-lavformat", "-lavcodec", "-lswscale",
                           "-lswresample", "-lavutil", "-lSDL3"):
            self.assertNotIn(media_flag, out,
                             "dependency-free frame lane grew media flag %s"
                             % media_flag)


if __name__ == "__main__":
    unittest.main(verbosity=2)
