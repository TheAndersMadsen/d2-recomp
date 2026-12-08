#!/usr/bin/env python3
"""Recipe regression for docs/fleet/PACKED_PRESENT_RECIPE.md (w42-packed-recipe).

Static, deterministic, no compiler required: the published recipe doc is
re-parsed and its two lanes are checked token-for-token against the literal
closure recorded by the accepted w41 frozen run
(build/w41-packed-presentation/run-0u5x5cwa, embedded below as authored
constants taken from the ignored w41 runner, NOT copied helper code): exact
source order, C11 flags, -pthread, the single -Wl,--wrap=d2r_mem_host_ptr
wrapper, the SDL lane's -DTEST_SDL/-ffunction-sections/-fdata-sections/
-Wl,--gc-sections shape and its $(pkg-config --cflags --libs sdl3)
substitution, unique mktemp output dirs under build/w42-packed-recipe/, the
sha256 input seal written before any compile, and the timeout-bounded runs.
Also verifies that every closure input exists in the worktree (a missing
source is a hard, named failure -- worktree state, not a silent skip), that
the authored fixture forwards __wrap_d2r_mem_host_ptr to the real
d2r_mem_host_ptr instead of stubbing it, that the optional SDL path really
compares every expected pixel and reads the PPM to EOF, that portable
commands stay portable (no make, no verify.py, no priv/; outputs only under
build/w42-packed-recipe/; lane 1 needs no pkg-config), that the missing-SDL
policy is published (DEPENDENCY_MISSING, never a failure, never a silent
skip, never an invented success), that this wave adds no duplicate fixture
(the authored w41 C suite is referenced in place), and -- when the ignored
frozen run exists -- cross-checks this doc read-only against the recorded
manifest.txt and verify.log (skips cleanly when build/ has been wiped).

The opt-in live lane (D2R_PACKED_PRESENT_RECIPE_LIVE=1) snapshots the
closure into a unique run directory, writes the sha256 seal in the same
format as the w41 manifest, labels the result WORKTREE / WORKTREE-DRIFTED
against the sealed manifest, then compiles and runs exactly one bounded GCC
plain lane. The optional SDL exact-readback lane additionally requires
D2R_PACKED_PRESENT_RECIPE_SDL=1 and applies the published dependency policy:
a missing sdl3 pkg-config module is reported as DEPENDENCY_MISSING (skipped
with that exact reason, evidenced by the probe), never failed and never
faked.

Run: python3 tests/astra_wave42/test_packed_present_recipe.py
Live: D2R_PACKED_PRESENT_RECIPE_LIVE=1 python3 tests/astra_wave42/test_packed_present_recipe.py
Live + SDL readback: D2R_PACKED_PRESENT_RECIPE_LIVE=1 D2R_PACKED_PRESENT_RECIPE_SDL=1 python3 tests/astra_wave42/test_packed_present_recipe.py
"""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DOC = REPO / "docs" / "fleet" / "PACKED_PRESENT_RECIPE.md"
FIXTURE = REPO / "tests" / "astra_wave41" / "cine_packed_present_test.c"
OUT_ROOT = REPO / "build" / "w42-packed-recipe"
SNAP = REPO / "build" / "w41-packed-presentation" / "run-0u5x5cwa"
SNAP_LOG = REPO / "build" / "w41-packed-presentation" / "verify.log"

# Literal accepted w41 closure (run-0u5x5cwa/manifest.txt; the seven plain
# sources appear in the accepted compile order, test last).
SOURCES_PLAIN = [
    "platform/host/cine_packed_present.c",
    "platform/host/cine_graphics_lock.c",
    "platform/host/cine_surface_owner.c",
    "platform/host/cine_surface_provider_bridge.c",
    "runtime/src/address_space.c",
    "runtime/src/palette.c",
    "tests/astra_wave41/cine_packed_present_test.c",
]
SOURCES_SDL = ["platform/host/sdl_video.c", "platform/host/sdl_input.c"]
SOURCES_ALL = SOURCES_PLAIN + SOURCES_SDL
FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-g", "-pthread",
         "-Iruntime/include", "-Iplatform/host",
         "-Wl,--wrap=d2r_mem_host_ptr"]
SDL_ONLY_FLAGS = ["-DTEST_SDL", "-ffunction-sections", "-fdata-sections"]
EXPECTED_PLAIN = FLAGS + SOURCES_PLAIN + ["-o", "<OUT>"]
EXPECTED_SDL = (FLAGS + SDL_ONLY_FLAGS + SOURCES_ALL
                + ["-Wl,--gc-sections", "<SDLFLAGS>", "-o", "<OUT>"])
RUN_PLAIN = ["timeout", "30s", "nice", "-n", "10", "$out/gcc-test"]
RUN_SDL = ["SDL_VIDEODRIVER=dummy", "SDL_RENDER_DRIVER=software", "timeout",
           "30s", "nice", "-n", "10", "$out/sdl-test", "$out/pixels.ppm"]
PASS_MOCK = ("PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, "
             "rejection, resize, teardown")
PASS_SDL = "PASS SDL dummy: exact 3x2 RGB readback plus adapter lifecycle checks"
SDL_BANNER = "d2r_host: render backend 'software' (video driver 'dummy')"
SEALED_ENTRY_COUNT = 73          # 9 .c + 64 .h in the accepted w41 seal
SEALED_HEADER_COUNT = 64


def doc_text() -> str:
    return DOC.read_text()


def section(text: str, start: str, stop: str | None) -> str:
    begin = text.index(start)
    end = text.index(stop, begin) if stop else len(text)
    return text[begin:end]


def fenced_blocks(text: str) -> list[list[str]]:
    """Command lines per ```sh block, with backslash continuations joined."""
    blocks = []
    for fence in re.findall(r"```sh\n(.*?)```", text, re.S):
        joined = fence.replace("\\\n", " ")
        blocks.append([line.strip() for line in joined.splitlines()
                       if line.strip()])
    return blocks


def compile_line(block: list[str]) -> str | None:
    for line in block:
        parts = line.split()
        if len(parts) >= 4 and parts[:3] == ["nice", "-n", "10"] \
                and parts[3] in ("gcc", "clang"):
            return line
    return None


def normalize_compile(line: str) -> list[str]:
    """nice -n 10 <cc> <tokens> with $out -> <OUT>, $sdlflags -> <SDLFLAGS>."""
    tokens = shlex.split(line)
    assert tokens[:3] == ["nice", "-n", "10"] and tokens[3] in ("gcc",
                                                                "clang"), tokens
    rest, out = tokens[4:], []
    for token in rest:
        if token == "-o":
            out.append("-o")
        elif out and out[-1] == "-o":
            out.append("<OUT>")
        elif token == "$sdlflags":
            out.append("<SDLFLAGS>")
        else:
            out.append(token)
    return out


def normalize_recorded(argv: list[str]) -> list[str]:
    """Recorded command tokens with the absolute -o path -> <OUT> and the
    resolved pkg-config output (-lSDL3) -> <SDLFLAGS>."""
    out = []
    for token in argv[4:]:              # drop nice -n 10 <compiler>
        if token == "-o":
            out.append("-o")
        elif out and out[-1] == "-o":
            out.append("<OUT>")
        elif token == "-lSDL3":
            out.append("<SDLFLAGS>")
        else:
            out.append(token)
    return out


def seal_lines(block: list[str]) -> list[str]:
    return [line for line in block
            if line.startswith("sha256sum ") or "xargs sha256sum" in line]


def seal_region(block: list[str]) -> str:
    """Everything between the seal group opener and the inputs.txt redirect."""
    start = next(i for i, line in enumerate(block) if "sha256sum" in line)
    end = next(i for i, line in enumerate(block) if 'inputs.txt"' in line)
    return " ".join(block[start:end + 1])


def flat(text: str) -> str:
    """Whitespace-normalized text for wrap-tolerant prose matching."""
    return " ".join(text.split())


def closure_present() -> None:
    """Meaningful missing-source failure naming the absent input."""
    for rel in SOURCES_ALL:
        if not (REPO / rel).is_file():
            raise AssertionError(
                "missing input: %s (worktree state; the published packed "
                "present recipe cannot be verified without it)" % rel)
    for inc in ("runtime/include", "platform/host"):
        if not (REPO / inc).is_dir():
            raise AssertionError("missing include dir: %s" % inc)


def header_seal_paths() -> list[str]:
    return sorted(str(p.relative_to(REPO))
                  for pattern in ("runtime/include", "platform/host")
                  for p in (REPO / pattern).rglob("*.h"))


def parse_sha256sum(text: str) -> dict[str, str]:
    entries = {}
    for line in text.splitlines():
        digest, _, path = line.partition("  ")
        if digest and path:
            entries[path] = digest
    return entries


class RecipeDocConsistencyTests(unittest.TestCase):
    """Doc lanes match the accepted w41 closure; inputs exist."""

    def setUp(self):
        self.text = doc_text()
        self.lane1 = fenced_blocks(section(
            self.text, "## Lane 1 — portable core",
            "## SDL3 dependency policy"))
        self.lane2 = fenced_blocks(section(
            self.text, "## Lane 2 — optional SDL3 exact readback",
            "## Retained w41 frozen evidence"))
        self.policy = section(self.text, "## SDL3 dependency policy",
                              "## Lane 2 — optional SDL3 exact readback")

    def test_doc_exists(self):
        self.assertTrue(DOC.is_file())

    def test_every_closure_input_exists(self):
        closure_present()          # hard, named failure on missing source

    def test_lane1_is_seal_compile_run_with_no_pkg_config(self):
        self.assertEqual(len(self.lane1), 1,
                         "lane 1: exactly one command fence")
        block = self.lane1[0]
        line = compile_line(block)
        self.assertIsNotNone(line, "lane 1: one nice-10 gcc compile")
        self.assertEqual(normalize_compile(line), EXPECTED_PLAIN)
        mktemp = [l for l in block if l.startswith("out=$(mktemp -d ")]
        self.assertEqual(mktemp,
                         ["out=$(mktemp -d build/w42-packed-recipe/"
                          "plain-XXXXXX)"],
                         "lane 1: unique mktemp dir under the w42 output root")
        self.assertIn("XXXXXX", mktemp[0], "lane 1: mktemp XX template")
        self.assertFalse(any("pkg-config" in l for l in block),
                         "lane 1 must not need pkg-config")
        runs = [l for l in block if shlex.split(l) == RUN_PLAIN]
        self.assertEqual(len(runs), 1, "lane 1: one bounded nice-10 run")

    def test_lane2_keeps_the_sdl_shape_and_bounds(self):
        self.assertEqual(len(self.lane2), 1,
                         "lane 2: exactly one command fence")
        block = self.lane2[0]
        line = compile_line(block)
        self.assertIsNotNone(line, "lane 2: one nice-10 gcc compile")
        self.assertEqual(normalize_compile(line), EXPECTED_SDL)
        mktemp = [l for l in block if l.startswith("out=$(mktemp -d ")]
        self.assertEqual(mktemp,
                         ["out=$(mktemp -d build/w42-packed-recipe/"
                          "sdl-XXXXXX)"],
                         "lane 2: unique mktemp dir under the w42 output root")
        self.assertIn("pkg-config --exists sdl3 && echo SDL-READY "
                      "|| echo SDL-MISSING", self.policy,
                      "the published probe must precede the lane")
        self.assertEqual(
            [l for l in block if l.startswith("sdlflags=")],
            ["sdlflags=$(pkg-config --cflags --libs sdl3)"],
            "lane 2: one sdlflags substitution")
        runs = [l for l in block if shlex.split(l) == RUN_SDL]
        self.assertEqual(len(runs), 1,
                         "lane 2: one bounded dummy-driver readback run")
        self.assertEqual(fenced_blocks(self.policy)[0],
                         ["pkg-config --exists sdl3 && echo SDL-READY "
                          "|| echo SDL-MISSING"])

    def test_both_lanes_seal_the_full_closure_before_compiling(self):
        for lane, block in (("lane 1", self.lane1[0]),
                            ("lane 2", self.lane2[0])):
            with self.subTest(lane=lane):
                seal = seal_region(block)
                for rel in SOURCES_ALL:
                    self.assertIn(rel, seal,
                                  "%s must hash closure input %s" % (lane, rel))
                xargs_lines = [l for l in block if "xargs sha256sum" in l]
                self.assertEqual(len(xargs_lines), 1,
                                 "%s: one whole-header-tree seal" % lane)
                self.assertIn("find runtime/include platform/host "
                              "-name '*.h' | sort | xargs sha256sum;",
                              xargs_lines[0],
                              "%s: whole header trees sealed" % lane)
                self.assertLess(
                    next(i for i, l in enumerate(block)
                         if "sha256sum" in l),
                    next(i for i, l in enumerate(block)
                         if l.startswith("nice -n 10")),
                    "%s: inputs are hashed before the compile" % lane)

    def test_portable_commands_stay_portable(self):
        for block in fenced_blocks(self.text):
            for line in block:
                parts = shlex.split(line)
                self.assertFalse(parts and parts[0] == "make",
                                 "no make in commands: %s" % line)
                lowered = line.lower()
                for needle in ("verify.py", "priv/"):
                    self.assertNotIn(needle, lowered,
                                     "portable doc must not reference %s: %s"
                                     % (needle, line))
                for token in parts:
                    if "build/" in token:
                        self.assertTrue(token.startswith("build/"
                                                         "w42-packed-recipe"),
                                        "output outside the w42 recipe root: "
                                        "%s" % token)

    def test_dependency_policy_is_published(self):
        prose = flat(self.text)
        self.assertIn("DEPENDENCY_MISSING", prose)
        self.assertIn("Do not fail it, do not silently skip it, and do not "
                      "install anything.", prose)
        self.assertIn("never papered over with an invented success", prose)
        self.assertIn("Lane 1 stays fully runnable without SDL", prose)
        self.assertIn("-lSDL3", prose,
                      "this host's recorded pkg-config resolution is named")

    def test_doc_publishes_closure_and_expected_output(self):
        prose = flat(self.text)
        for rel in SOURCES_ALL:
            self.assertIn(rel, prose)
        self.assertIn("-Wl,--wrap=d2r_mem_host_ptr", prose)
        for needle in (PASS_MOCK, PASS_SDL, SDL_BANNER, "DRIFT []",
                       "run-0u5x5cwa", "WORKTREE-DRIFTED", "73"):
            self.assertIn(needle, prose, "doc must publish %r" % needle)
        self.assertIn("one nice-10 compiler at a time", prose)
        self.assertIn("D2R_PACKED_PRESENT_RECIPE_LIVE=1", prose)
        self.assertIn("D2R_PACKED_PRESENT_RECIPE_SDL=1", prose)

    def test_fixture_forwards_to_the_real_host_ptr_never_stubs_it(self):
        self.assertTrue(FIXTURE.is_file())
        fixture = FIXTURE.read_text()
        self.assertIn("void *__real_d2r_mem_host_ptr(d2r_memory *, uint32_t, "
                      "uint32_t);", fixture)
        self.assertIn("return __real_d2r_mem_host_ptr(m, a, n);", fixture,
                      "wrap forwards to the real host ptr")
        address_space = (REPO / "runtime/src/address_space.c").read_text()
        self.assertIn("void *d2r_mem_host_ptr(d2r_memory *mem, uint32_t addr, "
                      "uint32_t len) {", address_space,
                      "the real host ptr stays defined in address_space.c")
        self.assertNotIn("void *d2r_mem_host_ptr(d2r_memory *", fixture,
                         "the test must not define the real host ptr")

    def test_sdl_readback_compares_every_pixel_and_reads_to_eof(self):
        fixture = FIXTURE.read_text()
        self.assertIn("assert(fgetc(f) == d2r_rgba_r(expected[i]));", fixture)
        self.assertIn("assert(fgetc(f) == d2r_rgba_g(expected[i]));", fixture)
        self.assertIn("assert(fgetc(f) == d2r_rgba_b(expected[i]));", fixture)
        self.assertIn("assert(fgetc(f) == EOF);", fixture,
                      "PPM must be consumed exactly, no trailing bytes")
        self.assertIn("SDL_VIDEODRIVER", doc_text(),
                      "the dummy/software environment is published")

    def test_no_duplicate_fixture_added_in_wave42(self):
        produced = sorted(path.name for path in HERE.iterdir())
        self.assertNotIn("cine_packed_present_test.c", produced,
                         "the authored w41 suite must be referenced in place, "
                         "never copied into this wave")
        self.assertNotIn("cine_packed_present.c", produced)
        self.assertIn("test_packed_present_recipe.py", produced)


class FrozenSnapshotCrossCheck(unittest.TestCase):
    """Read-only cross-check against the ignored accepted w41 evidence."""

    def setUp(self):
        if not SNAP.is_dir():
            self.skipTest("ignored build/w41-packed-presentation/"
                          "run-0u5x5cwa absent")

    def test_recorded_manifest_is_the_published_closure(self):
        manifest = parse_sha256sum((SNAP / "manifest.txt").read_text())
        self.assertEqual(len(manifest), SEALED_ENTRY_COUNT)
        non_headers = sorted(k for k in manifest if not k.endswith(".h"))
        self.assertEqual(non_headers, sorted(SOURCES_ALL))
        self.assertEqual(len(manifest) - len(non_headers),
                         SEALED_HEADER_COUNT)
        for rel in manifest:
            self.assertTrue((REPO / rel).is_file(),
                            "sealed input missing from worktree: %s" % rel)

    def test_recorded_commands_match_the_published_lanes(self):
        recorded = [shlex.split(line[2:]) for line in
                    SNAP_LOG.read_text().splitlines()
                    if line.startswith("+ nice -n 10 gcc ")]
        self.assertEqual(len(recorded), 2, "one plain + one SDL compile")
        self.assertEqual(normalize_recorded(recorded[0]), EXPECTED_PLAIN)
        self.assertEqual(normalize_recorded(recorded[1]), EXPECTED_SDL)
        text = SNAP_LOG.read_text()
        for needle in (PASS_MOCK, PASS_SDL, "DRIFT []"):
            self.assertIn(needle, text, "recorded %r" % needle)


def worktree_drift_from_snapshot(sealed: dict[str, str],
                                 snapshot: dict[str, str]) -> dict[str, list]:
    """Changed/added/removed paths between the w41 seal and this snapshot."""
    return {
        "changed": sorted(p for p in sealed.keys() & snapshot.keys()
                          if sealed[p] != snapshot[p]),
        "added": sorted(snapshot.keys() - sealed.keys()),
        "removed": sorted(sealed.keys() - snapshot.keys()),
    }


class WorktreeLiveLane(unittest.TestCase):
    """Opt-in: snapshot freeze, seal, drift label, one bounded GCC run.

    Exactly one nice-10 gcc compile and one 30s-bounded run per live pass;
    unique run dir under build/w42-packed-recipe/; the sha256 seal uses the
    same "hash␣␣path" format as the w41 manifest so drift compares line for
    line. Drift is recorded and labeled (WORKTREE vs WORKTREE-DRIFTED) so a
    green line is never mistaken for fresh-HEAD proof; shared inputs may
    legitimately move under their own owners. The clang/sanitizer/SDL matrix
    is never repeated here; the frozen w41 evidence is retained.
    """

    def setUp(self):
        if os.environ.get("D2R_PACKED_PRESENT_RECIPE_LIVE") != "1":
            self.skipTest("opt-in live compile lane "
                          "(D2R_PACKED_PRESENT_RECIPE_LIVE=1)")
        closure_present()              # meaningful missing-source failure
        if not shutil.which("gcc"):
            self.skipTest("no gcc found")
        OUT_ROOT.mkdir(parents=True, exist_ok=True)

    def snapshot_closure(self, run_dir: Path) -> dict[str, str]:
        """Copy the closure preserving relative paths; return path -> sha256."""
        seal = {}
        copies = [(REPO / rel, run_dir / rel) for rel in SOURCES_ALL]
        copies.extend((path, run_dir / path.relative_to(REPO))
                      for path in (REPO / "runtime/include").rglob("*.h"))
        copies.extend((path, run_dir / path.relative_to(REPO))
                      for path in (REPO / "platform/host").rglob("*.h"))
        for source, target in sorted(copies, key=lambda c: c[1]):
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            seal[str(target.relative_to(run_dir))] = hashlib.sha256(
                source.read_bytes()).hexdigest()
        (run_dir / "inputs.txt").write_text("".join(
            "%s  %s\n" % (digest, rel)
            for rel, digest in sorted(seal.items(), key=lambda kv: kv[0])))
        return seal

    def test_one_bounded_gcc_freeze_compile_run(self):
        run_dir = Path(tempfile.mkdtemp(
            prefix=time.strftime("%Y%m%dT%H%M%Z-"), dir=OUT_ROOT))
        seal = self.snapshot_closure(run_dir)
        label = "WORKTREE"
        if SNAP.is_dir():
            drift = worktree_drift_from_snapshot(
                parse_sha256sum((SNAP / "manifest.txt").read_text()), seal)
            if any(drift.values()):
                label = "WORKTREE-DRIFTED"
                (run_dir / "worktree-drift.txt").write_text("".join(
                    "%s:\n" % kind + "".join("  %s\n" % p for p in paths)
                    for kind, paths in drift.items() if paths))
        command = ["nice", "-n", "10", "gcc", *FLAGS, *SOURCES_PLAIN,
                   "-o", str(run_dir / "gcc-test")]
        build = subprocess.run(command, cwd=REPO, text=True,
                               stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, timeout=300)
        (run_dir / "gcc.build.log").write_text(build.stdout)
        self.assertEqual(
            build.returncode, 0,
            "gcc compile failed (%s state, not a recipe defect):\n%s"
            % (label, build.stdout[-4000:]))
        run = subprocess.run(["timeout", "30s", "nice", "-n", "10",
                              str(run_dir / "gcc-test")], cwd=REPO, text=True,
                             stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, timeout=60)
        (run_dir / "gcc.test.log").write_text(run.stdout)
        self.assertEqual(
            run.returncode, 0,
            "plain fixture failed (%s state):\n%s"
            % (label, run.stdout[-4000:]))
        self.assertIn(PASS_MOCK, run.stdout)
        self.assertNotIn(PASS_SDL, run.stdout,
                         "plain lane must not claim the SDL readback")
        print("\n%s live lane run dir: %s"
              % (label, run_dir.relative_to(REPO)))


class WorktreeLiveSdlLane(unittest.TestCase):
    """Opt-in SDL exact readback, honoring the published dependency policy.

    Requires D2R_PACKED_PRESENT_RECIPE_SDL=1 (with the live lane enabled).
    A missing sdl3 pkg-config module is DEPENDENCY_MISSING: skipped with
    that exact reason and the probe as evidence -- never a failure, never a
    silent skip, never an invented success.
    """

    def setUp(self):
        if os.environ.get("D2R_PACKED_PRESENT_RECIPE_LIVE") != "1" or \
                os.environ.get("D2R_PACKED_PRESENT_RECIPE_SDL") != "1":
            self.skipTest("opt-in SDL readback lane (set "
                          "D2R_PACKED_PRESENT_RECIPE_LIVE=1 and "
                          "D2R_PACKED_PRESENT_RECIPE_SDL=1)")
        closure_present()
        probe = subprocess.run(["pkg-config", "--exists", "sdl3"])
        if probe.returncode != 0:
            self.skipTest("SDL3 DEPENDENCY_MISSING: 'pkg-config --exists "
                          "sdl3' failed (%d); optional exact readback lane "
                          "not run -- plain lane 1 remains runnable"
                          % probe.returncode)

    def test_one_bounded_sdl_readback_run(self):
        run_dir = Path(tempfile.mkdtemp(
            prefix=time.strftime("%Y%m%dT%H%M%Z-") + "sdl-", dir=OUT_ROOT))
        self.snapshot_closure(run_dir)
        sdlflags = shlex.split(subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "sdl3"], text=True))
        command = ["nice", "-n", "10", "gcc", *FLAGS, *SDL_ONLY_FLAGS,
                   *SOURCES_ALL, "-Wl,--gc-sections", *sdlflags,
                   "-o", str(run_dir / "sdl-test")]
        build = subprocess.run(command, cwd=REPO, text=True,
                               stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, timeout=300)
        (run_dir / "sdl.build.log").write_text(build.stdout)
        self.assertEqual(build.returncode, 0,
                         "sdl lane compile failed:\n%s" % build.stdout[-4000:])
        env = dict(os.environ, SDL_VIDEODRIVER="dummy",
                   SDL_RENDER_DRIVER="software")
        run = subprocess.run(["timeout", "30s", "nice", "-n", "10",
                              str(run_dir / "sdl-test"),
                              str(run_dir / "pixels.ppm")], cwd=REPO,
                             env=env, text=True, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, timeout=60)
        (run_dir / "sdl.test.log").write_text(run.stdout)
        self.assertEqual(run.returncode, 0, "sdl lane failed:\n%s"
                         % run.stdout[-4000:])
        self.assertIn(SDL_BANNER, run.stdout)
        self.assertIn(PASS_SDL, run.stdout)
        ppm = (run_dir / "pixels.ppm").read_bytes()
        self.assertTrue(ppm.startswith(b"P6\n3 2\n255\n"),
                        "exact 3x2 PPM expected, got %r" % ppm[:12])
        self.assertEqual(len(ppm), 15 + 3 * 3 * 2,
                         "PPM must carry exactly six RGB pixels")
        print("\nSDL live readback run dir: %s" % run_dir.relative_to(REPO))


if __name__ == "__main__":
    unittest.main(verbosity=2)
