#!/usr/bin/env python3
"""Recipe regression for docs/fleet/SURFACE_OWNER_RECIPE.md (w39-surface-portable).

Static, deterministic, no compiler required: the published recipe doc is
re-parsed and its three lanes are checked token-for-token against the literal
closure recorded by the accepted w38 frozen run
(build/w38-surface-lease/verify-ca36jio_, embedded below as authored
constants, NOT copied helper code): exact source order, C11 flags, -pthread
and the single -Wl,--wrap=d2r_mem_unmap wrapper, plus the sanitizer lane's
flag placement and leak-detection environment. Also verifies that every
closure input exists in the worktree (a missing source is a hard, named
failure -- worktree state, not a silent skip), that the authored test's
__wrap_d2r_mem_unmap forwards to the real d2r_mem_unmap instead of stubbing
it, that portable commands stay portable (no verify.py, no
cine_surface_provider_bridge, no make, no priv/, no FFmpeg/SDL/pkg-config
token, outputs only under build/w39-surface-portable/), that this wave adds
no duplicate owner-semantics fixture (the authored w38 C suite is referenced
in place), and -- when the ignored frozen run exists -- cross-checks this doc
read-only against the recorded manifest.json/commands.json (skips cleanly
when build/ has been wiped). The opt-in live lane
(D2R_SURFACE_OWNER_RECIPE_LIVE=1) snapshots the closure into a unique run
directory with a sha256 manifest, then compiles and runs the GCC and Clang
plain lanes sequentially, one nice-10 compiler at a time, bounded by the
published timeout 30s; the sanitizer matrix is never repeated (the frozen
w38 san lane evidence is retained).

Run: python3 tests/astra_wave39/test_surface_owner_recipe.py
Live: D2R_SURFACE_OWNER_RECIPE_LIVE=1 python3 tests/astra_wave39/test_surface_owner_recipe.py
"""
from __future__ import annotations

import hashlib
import json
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
DOC = REPO / "docs" / "fleet" / "SURFACE_OWNER_RECIPE.md"
FIXTURE = REPO / "tests" / "astra_wave38" / "cine_surface_owner_test.c"
OUT_ROOT = REPO / "build" / "w39-surface-portable"
SNAP = REPO / "build" / "w38-surface-lease" / "verify-ca36jio_"

# Literal accepted w38 closure (verify-ca36jio_/manifest.json, commands.json).
CLOSURE_COPIED = [                      # snapshot-copied tracked inputs
    "tests/astra_wave38/cine_surface_owner_test.c",
    "platform/host/cine_surface_owner.c",
    "platform/host/cine_surface_owner.h",
    "platform/host/cine_frame_copy.c",
    "platform/host/cine_frame_copy.h",
    "runtime/src/address_space.c",
]
SOURCES = ["<SRC>/tests/astra_wave38/cine_surface_owner_test.c",
           "<SRC>/platform/host/cine_surface_owner.c",
           "<SRC>/platform/host/cine_frame_copy.c",
           "<SRC>/runtime/src/address_space.c"]
INCLUDES = ["-I<SRC>/runtime/include", "-I<SRC>/platform/host"]
FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"]
LINK = ["-pthread", "-Wl,--wrap=d2r_mem_unmap"]
SAN = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
       "-fno-omit-frame-pointer"]
EXPECTED_PLAIN = FLAGS + INCLUDES + SOURCES + LINK + ["-o", "<OUT>"]
EXPECTED_SAN = FLAGS + INCLUDES + SAN + SOURCES + LINK + ["-o", "<OUT>"]
PASS_LINES = [
    "surface owner: PASS allocation / bounds / context / generation / RW / "
    "release / thread / retry / actual frame copy",
    "surface owner: PASS concurrent release / protect / close / arena "
    "teardown wait for callback pin",
    "surface owner: standalone opt-in proof only; no Glide integration or "
    "playback activation",
]
RUN_LINES = {"gcc": 'timeout 30s nice -n 10 "$out/test-gcc"',
             "clang": 'timeout 30s nice -n 10 "$out/test-clang"',
             "san": 'ASAN_OPTIONS=detect_leaks=1 timeout 30s '
                    'nice -n 10 "$out/test-san"'}
# The frozen verify.py snapshot kept address_space.c at src/runtime/src/,
# while the published portable command (CINE_SURFACE_OWNER.md) copies it to
# src/runtime/. Same tracked file, two snapshot-relative spellings; both
# canonicalize to the tracked path so doc and recorded commands compare.
CANON_SUFFIX = {rel: rel for rel in CLOSURE_COPIED}
CANON_SUFFIX["runtime/address_space.c"] = "runtime/src/address_space.c"
# Live-lane snapshot layout: exactly the published command's layout
# (CINE_SURFACE_OWNER.md portable reproduction); address_space.c is copied
# flat into src/runtime/ next to the include tree.
SNAPSHOT_LAYOUT = {rel: rel for rel in CLOSURE_COPIED}
SNAPSHOT_LAYOUT["runtime/src/address_space.c"] = "runtime/address_space.c"


def canonicalize(token: str) -> str:
    """<SRC>/<suffix> -> <SRC>/<tracked relpath> (layout-independent)."""
    if token.startswith("<SRC>/"):
        return "<SRC>/" + CANON_SUFFIX.get(token[len("<SRC>/"):],
                                           token[len("<SRC>/"):])
    return token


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
    """nice -n 10 <cc> <tokens> with $src/<path> -> <SRC>/<path>, -o <OUT>."""
    tokens = shlex.split(line)
    assert tokens[:3] == ["nice", "-n", "10"] and tokens[3] in ("gcc",
                                                                "clang"), tokens
    rest, out = tokens[4:], []
    i = 0
    while i < len(rest):
        token = rest[i]
        if token == "-o":
            out += ["-o", "<OUT>"]
            i += 2
            continue
        if token.startswith("-I$src/"):
            out.append("-I<SRC>/" + token[len("-I$src/"):])
        elif token.startswith("$src/"):
            out.append(canonicalize("<SRC>/" + token[len("$src/"):]))
        else:
            out.append(token)
        i += 1
    return out


def closure_present() -> None:
    """Meaningful missing-source failure naming the absent input."""
    for rel in CLOSURE_COPIED:
        if not (REPO / rel).is_file():
            raise AssertionError(
                "missing input: %s (worktree state; the published surface "
                "owner recipe cannot be verified without it)" % rel)
    for inc in ("runtime/include", "platform/host"):
        if not (REPO / inc).is_dir():
            raise AssertionError("missing include dir: %s" % inc)


class RecipeDocConsistencyTests(unittest.TestCase):
    """Doc lanes match the accepted w38 closure; inputs exist."""

    def setUp(self):
        self.text = doc_text()
        self.lanes = [fenced_blocks(section(self.text, "## Lane %d" % n,
                                            stop))
                      for n, stop in ((1, "## Lane 2"), (2, "## Lane 3"),
                                      (3, "## Frozen accepted evidence"))]

    def test_doc_exists(self):
        self.assertTrue(DOC.is_file())

    def test_each_lane_is_one_fenced_snapshot_compile_plus_bounded_run(self):
        for lane, (cc, binary) in zip(self.lanes, (("gcc", "test-gcc"),
                                                   ("clang", "test-clang"),
                                                   ("clang", "test-san"))):
            with self.subTest(lane=binary):
                self.assertEqual(len(lane), 1,
                                 "%s: exactly one command fence" % binary)
                block = lane[0]
                line = compile_line(block)
                self.assertIsNotNone(line, "%s: one nice-10 compile" % binary)
                expected = EXPECTED_SAN if binary == "test-san" \
                    else EXPECTED_PLAIN
                self.assertEqual(shlex.split(line)[3], cc,
                                 "%s: published compiler" % binary)
                self.assertEqual(normalize_compile(line), expected)
                mktemp = [l for l in block if l.startswith(
                    "out=$(mktemp -d build/w39-surface-portable/")]
                self.assertEqual(len(mktemp), 1,
                                 "%s: unique dir under the w39 output root"
                                 % binary)
                self.assertIn("XXXXXX", mktemp[0],
                              "%s: mktemp XX-template (unique per run)"
                              % binary)
                runs = [l for l in block if l == RUN_LINES[
                    "san" if binary == "test-san" else cc]]
                self.assertEqual(len(runs), 1,
                                 "%s: one bounded nice-10 run" % binary)

    def test_each_lane_snapshots_the_exact_closure_before_compiling(self):
        for lane in self.lanes:
            block = lane[0]
            with self.subTest(lane=block[0]):
                copies = " ".join(l for l in block if l.startswith("cp "))
                for rel in CLOSURE_COPIED:
                    self.assertIn(rel, copies,
                                  "closure input must be snapshotted: %s" % rel)
                self.assertIn("cp -R runtime/include ", copies,
                              "whole runtime include tree snapshotted")
                sums = [l for l in block if l.startswith("sha256sum ")]
                self.assertEqual(len(sums), 1, "freeze: sha256 manifest line")
                for rel in CLOSURE_COPIED:
                    self.assertIn(rel, sums[0],
                                  "hash recorded for %s" % rel)
                self.assertLess(
                    next(i for i, l in enumerate(block)
                         if l.startswith("sha256sum ")),
                    next(i for i, l in enumerate(block)
                         if l.startswith("nice -n 10")),
                    "inputs are hashed before the compile")

    def test_sanitizer_lane_places_flags_like_the_frozen_command(self):
        line = compile_line(self.lanes[2][0])
        tokens = shlex.split(line)
        self.assertEqual(tokens[tokens.index("-I$src/platform/host") + 1:
                                tokens.index("-I$src/platform/host") + 4],
                         SAN, "sanitizer flags directly after the -I pair")
        self.assertLess(tokens.index("-fsanitize=address,undefined"),
                        tokens.index("$src/tests/astra_wave38/"
                                     "cine_surface_owner_test.c"),
                         "sanitizer flags before the sources")

    def test_every_closure_input_exists(self):
        closure_present()          # hard, named failure on missing source

    def test_wrapper_forwards_to_the_real_unmap_never_stubs_it(self):
        self.assertTrue(FIXTURE.is_file())
        fixture = FIXTURE.read_text()
        self.assertIn("int __real_d2r_mem_unmap(d2r_memory *, uint32_t, "
                      "uint32_t);", fixture)
        self.assertIn("return __real_d2r_mem_unmap(m, base, capacity);",
                      fixture, "wrap forwards to the real unmap")
        address_space = (REPO / "runtime/src/address_space.c").read_text()
        self.assertIn("int d2r_mem_unmap(d2r_memory *mem, uint32_t addr, "
                      "uint32_t size) {", address_space,
                      "the real unmap stays defined in address_space.c")
        self.assertNotIn("int d2r_mem_unmap", fixture,
                         "the test must not define the real unmap")

    def test_doc_prose_publishes_the_full_closure(self):
        for rel in CLOSURE_COPIED:
            self.assertIn(rel, self.text)
        self.assertIn("-Wl,--wrap=d2r_mem_unmap", self.text)
        self.assertIn("tests/astra_wave38/cine_surface_owner_test.c", self.text)

    def test_portable_commands_stay_portable(self):
        for block in fenced_blocks(self.text):
            for line in block:
                lowered = line.lower()
                for needle in ("verify.py", "cine_surface_provider_bridge",
                               "priv/", "ffmpeg", "sdl", "pkg-config"):
                    self.assertNotIn(needle, lowered,
                                     "portable doc must not reference %s: %s"
                                     % (needle, line))
                parts = shlex.split(line)
                self.assertFalse(parts and parts[0] == "make",
                                 "no make in commands: %s" % line)
                for token in parts:
                    if token.startswith("build/"):
                        self.assertTrue(token.startswith(
                            "build/w39-surface-portable"),
                            "lane output outside the w39 recipe root: %s"
                            % token)

    def test_scope_exclusions_and_standalone_claim_are_published(self):
        self.assertIn("cine_surface_provider_bridge", self.text,
                      "the active w39 bridge must be named as excluded")
        self.assertIn("outside this closure", self.text)
        self.assertIn("no duplicate", self.text.lower(),
                      "no duplicate lifetime-semantics testing")
        self.assertIn("No Makefile", self.text)
        for needle in ("no FFmpeg", "no SDL", "no private media sample",
                       "standalone"):
            self.assertIn(needle, self.text,
                          "standalone-only claim must stay published")
        self.assertIn("verify-ca36jio_", self.text,
                      "accepted frozen w38 run named as the sealed evidence")

    def test_regression_section_documents_test_and_live_env(self):
        reg = section(self.text, "## Recipe regression", None)
        self.assertIn("tests/astra_wave39/test_surface_owner_recipe.py", reg)
        self.assertIn("D2R_SURFACE_OWNER_RECIPE_LIVE=1", reg)
        self.assertIn("one nice-10 compiler at a time", reg)

    def test_no_duplicate_owner_fixture_added_in_wave39(self):
        produced = sorted(path.name for path in HERE.iterdir())
        self.assertNotIn("cine_surface_owner_test.c", produced,
                         "the authored w38 suite must be referenced in place, "
                         "never copied into this wave")
        self.assertIn("test_surface_owner_recipe.py", produced)


class FrozenSnapshotCrossCheck(unittest.TestCase):
    """Read-only cross-check against the ignored accepted w38 evidence."""

    def setUp(self):
        if not SNAP.is_dir():
            self.skipTest("ignored build/w38-surface-lease/verify-ca36jio_ "
                          "absent")

    def normalize_recorded(self, argv: list[str]) -> list[str]:
        prefix = str(SNAP)
        out, i = [], 0
        tokens = argv[4:]              # drop nice -n 10 <compiler>
        while i < len(tokens):
            token = tokens[i]
            if token == "-o":
                out += ["-o", "<OUT>"]
                i += 2
                continue
            for lead in ("-I", ""):
                if token.startswith(lead + prefix + "/src/"):
                    out.append(canonicalize(
                        lead + "<SRC>/"
                        + token[len(lead + prefix + "/src/"):]))
                    break
            else:
                out.append(token)
            i += 1
        return out

    def test_doc_lanes_match_recorded_commands(self):
        recorded = json.loads((SNAP / "commands.json").read_text())
        pairs = [(0, EXPECTED_PLAIN), (2, EXPECTED_PLAIN), (4, EXPECTED_SAN)]
        for index, expected in pairs:
            with self.subTest(command=index):
                argv = recorded[index]
                self.assertEqual(argv[:3], ["nice", "-n", "10"])
                self.assertEqual(self.normalize_recorded(argv), expected)
        for index in (1, 3, 5):
            self.assertEqual(recorded[index][:5],
                             ["timeout", "30s", "nice", "-n", "10"],
                             "run %d keeps the published 30s bound" % index)

    def test_recorded_manifest_matches_the_literal_closure(self):
        manifest = json.loads((SNAP / "manifest.json").read_text())
        non_headers = sorted(k for k in manifest
                             if not k.startswith("runtime/include/"))
        self.assertEqual(non_headers, sorted(CLOSURE_COPIED))
        for rel in manifest:
            self.assertTrue((REPO / rel).is_file(),
                            "sealed input missing from worktree: %s" % rel)
        self.assertEqual(json.loads((SNAP / "drift.json").read_text()), [],
                         "accepted run must stay drift-free")

    def test_frozen_logs_carry_the_published_pass_lines(self):
        for name in ("gcc.log", "clang.log", "san.log"):
            with self.subTest(log=name):
                text = (SNAP / name).read_text().strip().splitlines()
                self.assertEqual(text, PASS_LINES)


def worktree_drift_from_snapshot(manifest: dict) -> list[str]:
    """Closure files whose worktree bytes differ from the sealed manifest."""
    changed = []
    for rel, digest in manifest.items():
        path = REPO / rel
        if not path.is_file() or hashlib.sha256(
                path.read_bytes()).hexdigest() != digest:
            changed.append(rel)
    return sorted(changed)


class WorktreeLiveLane(unittest.TestCase):
    """Opt-in: snapshot freeze + sequential nice-10 gcc/clang compile+run.

    One compiler at a time, unique run dir under
    build/w39-surface-portable/, sha256 input manifest, published 30s run
    bound. Drift against the sealed w38 manifest is recorded and labeled
    (WORKTREE vs WORKTREE-DRIFTED) so a green line is never mistaken for
    fresh-HEAD proof. The gcc/clang/sanitizer failure matrix is never
    repeated here; the frozen san evidence is retained in the sealed run.
    """

    def setUp(self):
        if os.environ.get("D2R_SURFACE_OWNER_RECIPE_LIVE") != "1":
            self.skipTest("opt-in live compile lane "
                          "(D2R_SURFACE_OWNER_RECIPE_LIVE=1)")
        closure_present()              # meaningful missing-source failure
        self.compilers = [cc for cc in ("gcc", "clang") if shutil.which(cc)]
        if not self.compilers:
            self.skipTest("no compiler found")
        OUT_ROOT.mkdir(parents=True, exist_ok=True)
        self.sealed = None
        if (SNAP / "manifest.json").is_file():
            self.sealed = json.loads((SNAP / "manifest.json").read_text())

    def snapshot_closure(self, run_dir: Path) -> Path:
        src = run_dir / "src"
        for sub in ("runtime", "platform/host", "tests/astra_wave38"):
            (src / sub).mkdir(parents=True)
        shutil.copytree(REPO / "runtime/include", src / "runtime/include")
        for rel in CLOSURE_COPIED:
            shutil.copy2(REPO / rel, src / SNAPSHOT_LAYOUT[rel])
        return src

    def test_one_compiler_at_a_time_freeze_compile_run(self):
        run_dir = Path(tempfile.mkdtemp(
            prefix=time.strftime("%Y%m%dT%H%M%Z-"), dir=OUT_ROOT))
        src = self.snapshot_closure(run_dir)
        manifest = {rel: hashlib.sha256((REPO / rel).read_bytes()).hexdigest()
                    for rel in CLOSURE_COPIED}
        (run_dir / "inputs.json").write_text(
            json.dumps(manifest, indent=2) + "\n")
        label = "WORKTREE"
        if self.sealed is not None:
            drift = worktree_drift_from_snapshot(self.sealed)
            if drift:
                label = "WORKTREE-DRIFTED"
                (run_dir / "worktree-drift.json").write_text(
                    json.dumps(drift, indent=2) + "\n")
        for cc in self.compilers:                    # strictly sequential
            binary = run_dir / ("test-" + cc)
            command = ["nice", "-n", "10", cc, *FLAGS,
                       "-I%s/runtime/include" % src,
                       "-I%s/platform/host" % src,
                       str(src / SNAPSHOT_LAYOUT[
                           "tests/astra_wave38/cine_surface_owner_test.c"]),
                       str(src / SNAPSHOT_LAYOUT[
                           "platform/host/cine_surface_owner.c"]),
                       str(src / SNAPSHOT_LAYOUT[
                           "platform/host/cine_frame_copy.c"]),
                       str(src / SNAPSHOT_LAYOUT[
                           "runtime/src/address_space.c"]),
                       "-pthread", "-Wl,--wrap=d2r_mem_unmap",
                       "-o", str(binary)]
            build = subprocess.run(command, cwd=REPO, text=True,
                                   stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, timeout=300)
            (run_dir / ("%s.build.log" % cc)).write_text(build.stdout)
            self.assertEqual(
                build.returncode, 0,
                "%s compile failed (%s state, not a recipe defect):\n%s"
                % (cc, label, build.stdout[-4000:]))
            run = subprocess.run(["timeout", "30s", "nice", "-n", "10",
                                  str(binary)], cwd=REPO, text=True,
                                 stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, timeout=60)
            (run_dir / ("%s.test.log" % cc)).write_text(run.stdout)
            self.assertEqual(
                run.returncode, 0,
                "%s fixture failed (%s state):\n%s" % (cc, label,
                                                       run.stdout[-4000:]))
            for needle in PASS_LINES:
                self.assertIn(needle, run.stdout)
        print("\n%s live lane run dir: %s (%s)"
              % (label, run_dir.relative_to(REPO),
                 " then ".join(self.compilers)))


if __name__ == "__main__":
    unittest.main(verbosity=2)
