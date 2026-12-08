#!/usr/bin/env python3
"""Recipe regression for docs/fleet/CINE_PORTABLE_RECIPE.md (w33-cine-portable-recipe).

Static, deterministic, no compiler required: the published recipe doc is
re-parsed and every documented command is checked against the published
runner allowlist (tools/run_fleet_fixture.py, imported read-only) for the
cine-frame-copy / cine-frame-session lanes and against the literal w31/w32
rate-metadata closures for the pkg-config lanes. Also verifies that every
referenced .c/.h input exists in the worktree, that commands stay portable
(no verify.py, no cine_decoder_bridge, no make, no private build/ paths),
that outputs stay under the unique build/w33-cine-portable-recipe/ tree,
that FFmpeg stays an optional pkg-config-only dependency (absent for lanes
1/2, exactly the five modules for lanes 3/4, honest DEPENDENCY_MISSING
handling), and that this wave added no duplicate C test. The optional live
lane (D2R_CINE_RECIPE_LIVE=1) compiles and runs the two published runner
fixtures through run_lanes: one nice-10 compiler at a time, plain mode,
unique per-run output directory; skips cleanly when no compiler exists.

Run: python3 tests/astra_wave33/test_cine_recipe.py
Live: D2R_CINE_RECIPE_LIVE=1 python3 tests/astra_wave33/test_cine_recipe.py
"""
from __future__ import annotations

import importlib.util
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import unittest

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DOC = REPO / "docs" / "fleet" / "CINE_PORTABLE_RECIPE.md"
RUNNER = REPO / "tools" / "run_fleet_fixture.py"
OUT_ROOT = REPO / "build" / "w33-cine-portable-recipe"

_spec = importlib.util.spec_from_file_location("run_fleet_fixture", RUNNER)
rff = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(rff)

CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"]
PKG_SUBST = ("$(pkg-config --cflags --libs libavformat libavcodec "
             "libswscale libswresample libavutil)")
FFMPEG_MODULES = ["libavformat", "libavcodec", "libswscale",
                  "libswresample", "libavutil"]
COPY = "cine-frame-copy"
SESSION = "cine-frame-session"

# Literal published closures for the lanes the shared runner does not own.
RATE_EXPECTED = CFLAGS + [
    "-Iruntime/include", "-Iplatform/host",
    "tests/astra_wave31/cine_rate_test.c",
    "platform/host/cine_binding.c",
    "runtime/src/audio_stub_adapters.c",
    "runtime/src/winshim.c",
    "runtime/src/address_space.c",
    "@PKG@", "-pthread", "-lm", "-o", "<OUT>"]
REVIEW_EXPECTED = CFLAGS + [
    "tests/astra_wave32/cine_rate_review_test.c",
    "@PKG@", "-lm", "-o", "<OUT>"]

LANES = [  # (doc heading start, next heading, expected compile tokens, run name)
    ("## Lane 1", "## Lane 2", None, "copy"),
    ("## Lane 2", "## Lane 3", None, "session"),
    ("## Lane 3", "## Lane 4", RATE_EXPECTED, "rate"),
    ("## Lane 4", "## FFmpeg", REVIEW_EXPECTED, "review"),
]


def doc_text() -> str:
    return DOC.read_text()


def fenced_blocks(text: str) -> list[list[str]]:
    """Command lines per ```sh block, with backslash continuations joined."""
    blocks = []
    for fence in re.findall(r"```sh\n(.*?)```", text, re.S):
        joined = fence.replace("\\\n", " ")
        blocks.append([line.strip() for line in joined.splitlines()
                       if line.strip()])
    return blocks


def lane_section(text: str, start: str, stop: str) -> str:
    begin = text.index(start)
    return text[begin:text.index(stop, begin)]


def compile_lines(block: list[str]) -> list[str]:
    hits = []
    for line in block:
        parts = line.split()
        if len(parts) >= 4 and parts[:3] == ["nice", "-n", "10"] \
                and parts[3] in ("gcc", "clang", "cc"):
            hits.append(line)
    return hits


def normalize_compile(line: str) -> list[str]:
    """nice/compiler/strip -> tokens with <OUT> and @PKG@ placeholders."""
    tokens = shlex.split(line.replace(PKG_SUBST, " @PKG@ "))
    self_check(tokens)
    rest = tokens[4:]                      # drop nice -n 10 <compiler>
    out: list[str] = []
    index = 0
    while index < len(rest):
        if rest[index] == "-o":
            out += ["-o", "<OUT>"]
            index += 2
            continue
        out.append(rest[index])
        index += 1
    return out


def self_check(tokens: list[str]) -> None:
    if tokens[:3] != ["nice", "-n", "10"]:
        raise AssertionError("compile command must run nice -n 10: %r"
                             % (tokens,))
    if tokens[3] not in ("gcc", "clang", "cc"):
        raise AssertionError("unexpected compiler token %r" % tokens[3])


def expected_from_spec(name: str) -> list[str]:
    """Doc tokens must equal the published runner spec, -o <OUT> last."""
    spec = rff.FIXTURES[name]
    return list(spec["cflags"]) + list(spec["includes"]) + [
        spec["test"], *spec["sources"], "-o", "<OUT>", *spec["link"]]


class RecipeDocConsistencyTests(unittest.TestCase):
    """Doc commands match published closures; referenced inputs exist."""

    def setUp(self):
        self.text = doc_text()
        self.blocks = fenced_blocks(self.text)

    def lane_block(self, lane: tuple) -> list[str]:
        section = lane_section(self.text, lane[0], lane[1])
        blocks = fenced_blocks(section)
        self.assertEqual(len(blocks), 1,
                         "%s: exactly one command fence expected" % lane[0])
        return blocks[0]

    def test_each_lane_has_one_nice10_compile_matching_its_closure(self):
        for lane in LANES:
            with self.subTest(lane=lane[0]):
                block = self.lane_block(lane)
                compiles = compile_lines(block)
                self.assertEqual(len(compiles), 1,
                                 "%s: one compile command" % lane[0])
                got = normalize_compile(compiles[0])
                expected = lane[2] if lane[2] is not None \
                    else expected_from_spec(COPY if lane[3] == "copy"
                                            else SESSION)
                self.assertEqual(got, expected)

    def test_each_lane_creates_unique_output_and_runs_the_binary(self):
        for lane in LANES:
            with self.subTest(lane=lane[0]):
                block = self.lane_block(lane)
                mktemp = [line for line in block
                          if line.startswith("out=$(mktemp -d "
                                             "build/w33-cine-portable-recipe/")]
                self.assertEqual(len(mktemp), 1,
                                 "%s: unique dir under the w33 output root"
                                 % lane[0])
                runs = [line for line in block
                        if line.startswith('nice -n 10 "$out/%s"'
                                           % lane[3])]
                self.assertEqual(len(runs), 1,
                                 "%s: binary run under nice 10" % lane[0])

    def test_every_referenced_input_exists(self):
        for block in self.blocks:
            for line in compile_lines(block):
                for token in shlex.split(line.replace(PKG_SUBST, " @PKG@ ")):
                    if token.endswith((".c", ".h")):
                        self.assertTrue((REPO / token).is_file(),
                                        "missing input: %s" % token)
                    elif token.startswith("-I"):
                        self.assertTrue((REPO / token[2:]).is_dir(),
                                        "missing include dir: %s" % token)

    def test_commands_stay_portable(self):
        forbidden = ("verify.py", "cine_decoder_bridge", "priv/")
        for block in self.blocks:
            for line in block:
                for needle in forbidden:
                    self.assertNotIn(needle, line,
                                     "portable doc must not reference %s"
                                     % needle)
                for token in shlex.split(line):
                    private = token == "make" or token.startswith("make")
                    stray = (token.startswith("build/")
                             and not token.startswith(
                                 "build/w33-cine-portable-recipe"))
                    self.assertFalse(private or stray,
                                     "no make/private build path: %s" % line)

    def test_runner_specs_match_the_doc_closures(self):
        spec = rff.FIXTURES[COPY]
        self.assertEqual(spec["test"],
                         "tests/astra_wave28/cine_frame_copy_test.c")
        self.assertEqual(spec["sources"],
                         ["platform/host/cine_frame_copy.c",
                          "runtime/src/address_space.c"])
        self.assertEqual(spec["header_files"],
                         ["platform/host/cine_frame_copy.h"])
        self.assertEqual(spec["header_dirs"], ["runtime/include"])
        self.assertEqual(spec["includes"],
                         ["-Iruntime/include", "-Iplatform/host"])
        self.assertEqual(spec["cflags"], CFLAGS)
        self.assertEqual(spec["link"], [])
        self.assertIsNone(spec["pkg_config"])
        spec = rff.FIXTURES[SESSION]
        self.assertEqual(spec["test"],
                         "tests/astra_wave29/cine_frame_session_test.c")
        self.assertEqual(spec["sources"],
                         ["platform/host/cine_frame_session.c",
                          "platform/host/cine_frame_copy.c",
                          "runtime/src/address_space.c"])
        self.assertEqual(spec["header_files"],
                         ["platform/host/cine_frame_session.h",
                          "platform/host/cine_frame_copy.h"])
        self.assertIsNone(spec["pkg_config"])

    def test_doc_and_runner_agree_on_the_two_published_fixtures(self):
        names = rff.fixture_names()
        self.assertIn(COPY, names)
        self.assertIn(SESSION, names)
        proc = subprocess.run([sys.executable, str(RUNNER), "--list"],
                              capture_output=True, text=True, cwd=REPO)
        self.assertEqual(proc.returncode, 0)
        listed = [line.split()[0] for line in proc.stdout.splitlines()
                  if line and not line.startswith(" ")]
        self.assertIn(COPY, listed)
        self.assertIn(SESSION, listed)

    def test_rate_lanes_are_not_runner_fixtures(self):
        self.assertNotIn("cine-rate", rff.fixture_names())
        self.assertNotIn("cine-rate-review", rff.fixture_names())

    def test_ffmpeg_optional_dependency_is_honest(self):
        section = lane_section(self.text, "## FFmpeg", "## Frozen")
        self.assertIn("pkg-config --exists " + " ".join(FFMPEG_MODULES),
                      section)
        self.assertIn("DEPENDENCY_MISSING", section)
        self.assertIn("FFMPEG-MISSING", section)
        self.assertIn("do not install", section)
        # Lanes 1/2 need no FFmpeg; lanes 3/4 name exactly the five modules.
        self.assertEqual(self.text.count(PKG_SUBST), 2)
        for module in FFMPEG_MODULES:
            self.assertIn(module, self.text)

    def test_frozen_alternative_uses_the_shared_runner(self):
        section = lane_section(self.text, "## Frozen",
                               "## Recipe regression")
        self.assertIn("--fixture %s" % COPY, section)
        self.assertIn("--fixture %s" % SESSION, section)
        self.assertIn("--out build/w33-cine-portable-recipe", section)

    def test_no_duplicate_c_test_added_in_wave33(self):
        produced = sorted(path.name for path in HERE.iterdir())
        self.assertEqual([name for name in produced
                          if name.endswith((".c", ".h"))], [],
                         "this wave adds no C test")
        self.assertIn("test_cine_recipe.py", produced)


class LiveLaneTests(unittest.TestCase):
    """Opt-in: compile and run the published runner fixtures for real."""

    def setUp(self):
        if os.environ.get("D2R_CINE_RECIPE_LIVE") != "1":
            self.skipTest("opt-in live compile lane "
                          "(D2R_CINE_RECIPE_LIVE=1)")
        compilers = [cc for cc in ("gcc", "clang") if shutil.which(cc)]
        if not compilers:
            self.skipTest("no compiler found")
        self.compilers = compilers

    def test_published_cine_fixtures_pass_frozen(self):
        failed, skipped, run_dir = rff.run_lanes(
            names=[COPY, SESSION], compilers=self.compilers,
            sanitize="plain", out_parent=OUT_ROOT)
        self.assertEqual((failed, skipped), (0, 0))
        self.assertTrue((run_dir / "results.json").is_file())
        self.assertTrue(run_dir.is_relative_to(OUT_ROOT))


if __name__ == "__main__":
    unittest.main(verbosity=2)
