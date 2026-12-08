#!/usr/bin/env python3
"""Recipe regression for docs/fleet/RUNTIME_PREPARE_RECIPE.md (w40-runtime-recipe-update).

Static, deterministic, no compiler required: the published recipe doc is
re-parsed and its two worktree lanes are checked token-for-token against the
literal closures recorded by the private verifiers (embedded below as authored
constants, NOT copied helper code):

- the CURRENT 24-wrap closure as sealed by root in
  build/w39-runtime-quiesce/verify-03bjpbxk after the completed w37
  thread-group adoption and w39 owner-thread quiesce (gcc/clang plain lanes,
  clang sanitizer lane with the sanitizer flags prepended at -O0), identical
  to the registered GAME_RUNTIME_WRAPS Make set;
- the HISTORICAL 20-wrap w33 closure (gcc/clang plain lanes; gcc -O1
  sanitizer lane with the sanitizer tail appended) recorded in
  build/w33-runtime-prepare/verify-rmis7b8n and verify-unw0q_yo.

Also verifies that every closure input exists in the worktree, that the
fixture forwards every wrapped boundary to its real implementation (each
adapter source defines its registrar; the authored test only ever calls via
__real_) with no stub replacing one, that portable commands stay portable
(no verify.py, no make, no priv/, outputs only under
build/w40-runtime-recipe-update/), that the doc publishes the historical
difference — the recorded w33 20-wrap command no longer links the current
worktree because the fixture now also forwards __real_d2r_thread_group_begin,
__real_d2r_thread_group_end, __real_pthread_join and __real_d2r_mem_unmap —
labels verify-03bjpbxk as the accepted current snapshot and the w33 snapshots
as historical proof that excludes every actively-upgraded file, and makes no
fresh-HEAD claim while closure inputs are uncommitted or drifted. When the
ignored snapshot directories exist they are cross-checked read-only (doc
commands vs recorded gcc/clang/sanitize.command and inputs.json) and the
checks skip cleanly when build/ has been wiped. The opt-in live lane
(D2R_RUNTIME_RECIPE_LIVE=1) performs exactly ONE bounded nice-10 gcc compile
plus run into a unique run directory with a sha256 input manifest, labeled
WORKTREE when the worktree closure still matches the sealed verify-03bjpbxk
inputs, otherwise SEALED-SNAPSHOT against the sealed snapshot source copy
while active owners hold drifted closure files (drift recorded in
worktree-drift.json); it never repeats the multi-compiler failure matrix.

Run: python3 tests/astra_wave37/test_runtime_prepare_recipe.py
Live: D2R_RUNTIME_RECIPE_LIVE=1 python3 tests/astra_wave37/test_runtime_prepare_recipe.py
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
DOC = REPO / "docs" / "fleet" / "RUNTIME_PREPARE_RECIPE.md"
FIXTURE = REPO / "tests" / "astra_wave33" / "game_runtime_prepare_test.c"
OUT_ROOT = REPO / "build" / "w40-runtime-recipe-update"
# Current accepted snapshot: root, post-w39-quiesce (24 wraps).
CUR_ROOT = REPO / "build" / "w39-runtime-quiesce"
SNAP_CURRENT = CUR_ROOT / "verify-03bjpbxk"
# Historical w33 snapshots (20 wraps), frozen terminal evidence.
W33_ROOT = REPO / "build" / "w33-runtime-prepare"
SNAP_W33_TERMINAL = W33_ROOT / "verify-rmis7b8n"   # terminal w33 snapshot
SNAP_W33_PRE = W33_ROOT / "verify-unw0q_yo"        # root run, pre-adoption

# Literal recorded closure (verify-03bjpbxk/gcc.command; identical source
# list in the w33 recordings). Authored here so the doc stays checkable when
# the ignored build/ tree is absent.
SOURCES = [
    "platform/host/game_runtime.c",
    "tests/astra_wave33/game_runtime_prepare_test.c",
    "runtime/src/dispatch.c",
    "runtime/src/cpu.c",
    "runtime/src/address_space.c",
    "runtime/src/pe_image.c",
    "runtime/src/winshim.c",
    "runtime/src/user32shim.c",
    "runtime/src/kernel32_memory_adapters.c",
    "runtime/src/kernel32_process_adapters.c",
    "runtime/src/kernel32_files_adapters.c",
    "runtime/src/kernel32_sync_adapters.c",
    "runtime/src/kernel32_text_adapters.c",
    "runtime/src/advapi_adapters.c",
    "runtime/src/user32_adapters.c",
    "runtime/src/gdi32_adapters.c",
    "runtime/src/misc_adapters.c",
    "runtime/src/audio_stub_adapters.c",
    "runtime/src/import_gap_adapters.c",
    "runtime/src/kernel32_boot_adapters.c",
    "runtime/src/socket_stub_adapters.c",
    "runtime/src/winsock_adapters.c",
]
# (lane module, adapter source basename, plural registrar symbol part)
LANE_REGISTRARS = [
    ("kernel32_memory", "kernel32_memory_adapters", "kernel32_memory"),
    ("kernel32_process", "kernel32_process_adapters", "kernel32_process"),
    ("kernel32_files", "kernel32_files_adapters", "kernel32_files"),
    ("kernel32_sync", "kernel32_sync_adapters", "kernel32_sync"),
    ("kernel32_text", "kernel32_text_adapters", "kernel32_text"),
    ("advapi", "advapi_adapters", "advapi"),
    ("user32", "user32_adapters", "user32"),
    ("gdi32", "gdi32_adapters", "gdi32"),
    ("misc", "misc_adapters", "misc"),
    ("audio_stub", "audio_stub_adapters", "audio_stubs"),
    ("import_gap", "import_gap_adapters", "import_gap"),
    ("kernel32_boot", "kernel32_boot_adapters", "kernel32_boot"),
    ("socket_stub", "socket_stub_adapters", "socket_stubs"),
    ("winsock", "winsock_adapters", "winsock"),
]
REGISTRAR_WRAPS = ["-Wl,--wrap=d2r_register_" + plural
                   for _, _, plural in LANE_REGISTRARS]
EXTRA_WRAPS = ["d2r_register_shim", "d2r_register_shim_ordinal",
               "d2r_dispatch_add_image", "d2r_registry_import",
               "d2r_kernel32_files_set_current_directory", "munmap"]
# Thread-group adoption (w37) + owner-thread quiesce (w39) boundaries: the
# four wraps that turned the recorded 20-wrap set into the current 24-wrap
# set. Replaying the old 20-wrap command against the current worktree fails
# at link on exactly these __real_ symbols.
QUIESCE_WRAPS = ["d2r_mem_unmap", "pthread_join",
                 "d2r_thread_group_begin", "d2r_thread_group_end"]
WRAPS_W33 = REGISTRAR_WRAPS + ["-Wl,--wrap=" + w for w in EXTRA_WRAPS]
WRAPS_CURRENT = WRAPS_W33 + ["-Wl,--wrap=" + w for w in QUIESCE_WRAPS]
FLAGS_PLAIN = ["-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror",
               "-fno-strict-aliasing", "-Iruntime/include", "-Iplatform/host"]
FLAGS_SAN_W33 = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                 "-fno-strict-aliasing", "-Iruntime/include",
                 "-Iplatform/host"]
SAN_TAIL_W33 = ["-fno-omit-frame-pointer", "-fsanitize=address,undefined",
                "-fno-sanitize-recover=all"]
SAN_PRE_CURRENT = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
LINK = ["-pthread", "-lm"]
EXPECTED_PLAIN_CURRENT = (FLAGS_PLAIN + SOURCES + WRAPS_CURRENT + LINK
                          + ["-o", "<OUT>"])
EXPECTED_SANITIZE_CURRENT = (SAN_PRE_CURRENT + FLAGS_PLAIN + SOURCES
                             + WRAPS_CURRENT + LINK + ["-o", "<OUT>"])
EXPECTED_PLAIN_W33 = (FLAGS_PLAIN + SOURCES + WRAPS_W33 + LINK
                      + ["-o", "<OUT>"])
EXPECTED_SANITIZE_W33 = (FLAGS_SAN_W33 + SOURCES + WRAPS_W33 + LINK
                         + ["-o", "<OUT>"] + SAN_TAIL_W33)
PASS_REGISTRARS = "PASS all 14 actual registrars fail after partial registration"
PASS_GROUP = "PASS actual group binding refusal"
PASS_GROUP_TAIL = "one successful join/end"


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


def compile_line(block: list[str], compiler: str) -> str | None:
    for line in block:
        parts = line.split()
        if len(parts) >= 4 and parts[:3] == ["nice", "-n", "10"] \
                and parts[3] == compiler:
            return line
    return None


def normalize_compile(line: str, compiler: str) -> list[str]:
    """nice -n 10 <compiler> <tokens> with -o <path> collapsed to -o <OUT>."""
    tokens = shlex.split(line)
    assert tokens[:4] == ["nice", "-n", "10", compiler], tokens
    rest, out = tokens[4:], []
    i = 0
    while i < len(rest):
        if rest[i] == "-o":
            out += ["-o", "<OUT>"]
            i += 2
            continue
        out.append(rest[i])
        i += 1
    return out


def recorded_command(snap: Path, name: str) -> list[str] | None:
    f = snap / (name + ".command")
    if not f.is_file():
        return None
    tokens = shlex.split(f.read_text().strip())
    assert tokens[:3] == ["nice", "-n", "10"], tokens
    compiler = tokens[3]
    rest, out = tokens[4:], []          # drop nice -n 10 <compiler>
    i = 0
    while i < len(rest):
        if rest[i] == "-o":
            out += ["-o", "<OUT>"]
            i += 2
            continue
        out.append(rest[i])
        i += 1
    return out


class RecipeDocConsistencyTests(unittest.TestCase):
    """Doc lanes match the literal recorded closures; inputs exist."""

    def setUp(self):
        self.text = doc_text()
        self.lane1 = fenced_blocks(section(self.text, "## Lane 1",
                                           "## Lane 2"))
        self.lane2 = fenced_blocks(section(self.text, "## Lane 2",
                                           "## Clang"))
        self.difference = section(self.text, "## Historical difference",
                                  "## Lane 1")
        self.historical = section(self.text, "## Historical proof",
                                  "## No fresh HEAD claim")
        self.head = section(self.text, "## No fresh HEAD claim",
                            "## Recipe regression")

    def test_doc_exists(self):
        self.assertTrue(DOC.is_file())

    def test_lane1_is_one_bounded_gcc_compile_plus_run(self):
        self.assertEqual(len(self.lane1), 1, "exactly one fence in lane 1")
        block = self.lane1[0]
        line = compile_line(block, "gcc")
        self.assertIsNotNone(line, "lane 1 has one nice-10 gcc compile")
        self.assertEqual(normalize_compile(line, "gcc"),
                         EXPECTED_PLAIN_CURRENT)
        self.assertEqual(sum(" -Wl,--wrap=" in (" %s " % t) or
                             t.startswith("-Wl,--wrap=")
                             for t in shlex.split(line)), 24,
                         "lane 1 must carry the current 24-wrap set")
        mkdirs = [l for l in block
                  if l.startswith("mkdir -p build/w40-runtime-recipe-update")]
        self.assertGreaterEqual(len(mkdirs), 1, "run root is created")
        mktemp = [l for l in block if l.startswith(
            "out=$(mktemp -d build/w40-runtime-recipe-update/")]
        self.assertEqual(len(mktemp), 1,
                         "unique output dir under the w40 recipe root")
        runs = [l for l in block if l == 'nice -n 10 "$out/prepare"']
        self.assertEqual(len(runs), 1, "binary run once under nice 10")

    def test_lane2_is_one_bounded_clang_sanitizer_compile_plus_run(self):
        self.assertEqual(len(self.lane2), 1, "exactly one fence in lane 2")
        block = self.lane2[0]
        line = compile_line(block, "clang")
        self.assertIsNotNone(line, "lane 2 has one nice-10 clang compile")
        self.assertEqual(normalize_compile(line, "clang"),
                         EXPECTED_SANITIZE_CURRENT)
        runs = [l for l in block if l.startswith("ASAN_OPTIONS=")
                and 'nice -n 10 "$out/prepare"' in l]
        self.assertEqual(len(runs), 1)
        self.assertIn("UBSAN_OPTIONS=", runs[0])

    def test_every_closure_input_exists(self):
        for rel in SOURCES:
            self.assertTrue((REPO / rel).is_file(), "missing input: %s" % rel)
        self.assertTrue((REPO / "platform/host/game_runtime.h").is_file())
        self.assertTrue((REPO / "runtime/include").is_dir())
        self.assertTrue((REPO / "runtime/include/d2r/crt_native.h").is_file())
        self.assertTrue((REPO / "platform/host").is_dir())

    def test_real_registrars_are_wrapped_never_replaced(self):
        self.assertTrue(FIXTURE.is_file())
        fixture = FIXTURE.read_text()
        self.assertEqual(fixture.count("WRAP_LANE("), 15,
                         "macro definition + exactly 14 lane invocations")
        self.assertIn("__real_d2r_register_##name", fixture,
                      "WRAP_LANE forwards to the real registrar")
        for lane, source, plural in LANE_REGISTRARS:
            with self.subTest(lane=lane):
                adapter = (REPO / "runtime/src" / (source + ".c")).read_text()
                self.assertIn("int d2r_register_%s(" % plural, adapter,
                              "%s must define the real registrar" % source)
                self.assertIn("WRAP_LANE(%s," % plural, fixture,
                              "fixture forwards to the real registrar")
        for wrap in EXTRA_WRAPS + QUIESCE_WRAPS:
            self.assertIn("__real_" + wrap, fixture)
            self.assertIn("__wrap_" + wrap, fixture)
        self.assertNotIn("int d2r_register_audio_stubs(void) {", fixture,
                         "fixture must not define any registrar itself")

    def test_doc_prose_publishes_the_full_closure(self):
        for rel in SOURCES:
            self.assertIn(rel, self.text)
        for _, _, plural in LANE_REGISTRARS:
            self.assertIn("d2r_register_" + plural, self.text)
        for wrap in EXTRA_WRAPS + QUIESCE_WRAPS:
            self.assertIn(wrap, self.text)
        self.assertIn("GAME_RUNTIME_WRAPS", self.text)
        self.assertIn("test-game-runtime-prepare", self.text)

    def test_doc_publishes_the_historical_difference(self):
        self.assertIn("20-wrap", self.difference)
        self.assertIn("24-wrap", self.difference)
        self.assertIn("no longer links", self.difference)
        self.assertIn("verify-rmis7b8n", self.difference)
        for ref in QUIESCE_WRAPS:
            self.assertIn("__real_" + ref, self.difference,
                          "old-command link failure must name %s" % ref)
        for lane in self.lane1 + self.lane2:      # current lanes are 24-wrap
            joined = " ".join(lane)
            self.assertEqual(joined.count("-Wl,--wrap="), 24)

    def test_portable_commands_stay_portable(self):
        for block in fenced_blocks(self.text):
            for line in block:
                for needle in ("verify.py", "priv/"):
                    self.assertNotIn(needle, line)
                parts = shlex.split(line)
                self.assertFalse(parts and parts[0] == "make",
                                 "no make in commands: %s" % line)
        for block in self.lane1 + self.lane2:      # portable worktree lanes
            for line in block:
                for token in shlex.split(line):
                    if token.startswith("build/"):
                        self.assertTrue(token.startswith(
                            "build/w40-runtime-recipe-update"),
                            "lane output outside the w40 recipe root: %s"
                            % token)
                        self.assertNotIn("verify-", token,
                                         "worktree lanes never touch snapshots")

    def test_snapshots_labeled_and_active_upgrades_excluded(self):
        self.assertIn("verify-03bjpbxk", self.text)
        self.assertIn("verify-rmis7b8n", self.text)
        self.assertIn("verify-unw0q_yo", self.text)
        for needle in ("HISTORICAL", "SEALED-SNAPSHOT", "WORKTREE",
                       "excluded from every current claim", "terminal w33",
                       "w40-user32-exit", "w37-runtime-thread-adoption",
                       "w39-runtime-quiesce", "worktree-drift.json",
                       "GAME_RUNTIME_WRAPS"):
            self.assertIn(needle, self.text)
        hist = self.historical
        self.assertIn("verify-rmis7b8n", hist)
        self.assertIn("not rebuilt", hist)
        self.assertIn("handoff-drift.json", hist)

    def test_no_fresh_head_claim_is_published(self):
        head = self.head
        self.assertIn("no fresh head claim", head.lower())
        for dep in ("platform/host/game_runtime.c",
                    "platform/host/game_runtime.h",
                    "tests/astra_wave33/game_runtime_prepare_test.c"):
            self.assertIn(dep, head,
                          "uncommitted dependency must be named: %s" % dep)
        self.assertIn("untracked", head)
        for dirty in ("runtime/src/winshim.c",
                      "runtime/src/user32_adapters.c",
                      "runtime/src/user32shim.c"):
            self.assertIn(dirty, head,
                          "dirty dependency must be named: %s" % dirty)

    def test_regression_section_documents_test_and_live_env(self):
        reg = section(self.text, "## Recipe regression", "## Evidence")
        self.assertIn("tests/astra_wave37/test_runtime_prepare_recipe.py", reg)
        self.assertIn("D2R_RUNTIME_RECIPE_LIVE=1", reg)
        self.assertIn("WORKTREE", reg)
        self.assertIn("SEALED-SNAPSHOT", reg)
        self.assertIn("worktree-drift.json", reg)


class CurrentSnapshotCrossCheck(unittest.TestCase):
    """Read-only cross-check against the accepted post-quiesce evidence."""

    def setUp(self):
        if not SNAP_CURRENT.is_dir():
            self.skipTest("ignored build/w39-runtime-quiesce/verify-03bjpbxk "
                          "absent")

    def test_current_plain_lanes_match_recorded_commands(self):
        for name in ("gcc", "clang"):
            with self.subTest(compiler=name):
                recorded = recorded_command(SNAP_CURRENT, name)
                self.assertIsNotNone(recorded,
                                     "no recorded %s.command" % name)
                self.assertEqual(recorded, EXPECTED_PLAIN_CURRENT)

    def test_current_sanitize_lane_matches_recorded_command(self):
        recorded = recorded_command(SNAP_CURRENT, "sanitize")
        self.assertIsNotNone(recorded, "no recorded sanitize.command")
        self.assertEqual(recorded, EXPECTED_SANITIZE_CURRENT)

    def test_current_recorded_command_carries_24_wraps(self):
        for name in ("gcc", "clang", "sanitize"):
            recorded = recorded_command(SNAP_CURRENT, name)
            self.assertEqual(
                sum(1 for t in recorded if t.startswith("-Wl,--wrap=")), 24,
                "%s.command must seal the 24-wrap set" % name)

    def test_current_recorded_inputs_match_the_literal_closure(self):
        inputs = json.loads((SNAP_CURRENT / "inputs.json").read_text())
        c_inputs = sorted(p for p in inputs if p.endswith(".c"))
        self.assertEqual(c_inputs, sorted(SOURCES))
        self.assertIn("platform/host/game_runtime.h", inputs)
        headers = [p for p in inputs if p.startswith("runtime/include/")]
        self.assertTrue(headers, "header closure recorded")
        for header in headers:
            self.assertTrue((REPO / header).is_file(),
                            "header missing from worktree: %s" % header)

    def test_current_snapshot_was_sealed_without_drift(self):
        drift = json.loads((SNAP_CURRENT / "drift.json").read_text())
        self.assertEqual(drift, [],
                         "accepted snapshot must have been taken drift-free")

    def test_retained_snapshot_binaries_exist_for_rerun(self):
        for binary in ("gcc", "clang", "sanitize"):
            path = SNAP_CURRENT / binary
            if path.is_file():
                self.assertTrue(os.access(path, os.X_OK),
                                "%s not executable" % path)

    def test_sealed_source_copy_exists_for_live_lane(self):
        source = SNAP_CURRENT / "source"
        self.assertTrue(source.is_dir(), "sealed source/ copy recorded")
        for rel in SOURCES:
            self.assertTrue((source / rel).is_file(),
                            "sealed source missing: %s" % rel)


class HistoricalSnapshotCrossCheck(unittest.TestCase):
    """Read-only cross-check against the frozen w33 evidence (20 wraps)."""

    def setUp(self):
        if not W33_ROOT.is_dir():
            self.skipTest("ignored build/w33-runtime-prepare/ absent")
        self.terminal = SNAP_W33_TERMINAL if SNAP_W33_TERMINAL.is_dir() else None
        self.pre = SNAP_W33_PRE if SNAP_W33_PRE.is_dir() else None
        if not self.terminal and not self.pre:
            self.skipTest("no retained w33 snapshot run directories")

    def test_w33_plain_lanes_match_historical_20wrap_commands(self):
        for snap in (self.terminal, self.pre):
            if snap is None:
                continue
            for name in ("gcc", "clang"):
                with self.subTest(snapshot=snap.name, compiler=name):
                    recorded = recorded_command(snap, name)
                    self.assertIsNotNone(recorded,
                                         "no recorded %s.command" % name)
                    self.assertEqual(recorded, EXPECTED_PLAIN_W33)

    def test_w33_recorded_commands_carry_only_20_wraps(self):
        """The historical-difference anchor: w33 commands wrap 20 symbols."""
        for snap in (self.terminal, self.pre):
            if snap is None:
                continue
            for name in ("gcc", "clang"):
                recorded = recorded_command(snap, name)
                self.assertEqual(
                    sum(1 for t in recorded if t.startswith("-Wl,--wrap=")),
                    20, "%s %s.command is the 20-wrap set"
                    % (snap.name, name))

    def test_w33_sanitize_lane_matches_terminal_recorded_command(self):
        if not self.terminal:
            self.skipTest("terminal snapshot verify-rmis7b8n absent")
        self.assertEqual(recorded_command(self.terminal, "sanitize"),
                         EXPECTED_SANITIZE_W33)

    def test_w33_recorded_inputs_match_the_literal_closure(self):
        for snap in (self.terminal, self.pre):
            if snap is None:
                continue
            with self.subTest(snapshot=snap.name):
                inputs = json.loads((snap / "inputs.json").read_text())
                c_inputs = sorted(p for p in inputs if p.endswith(".c"))
                self.assertEqual(c_inputs, sorted(SOURCES))
                self.assertIn("platform/host/game_runtime.h", inputs)


def worktree_drift_from_snapshot(inputs: dict) -> list[str]:
    """Closure files whose worktree bytes differ from a sealed inputs.json."""
    changed = []
    for rel, digest in inputs.items():
        path = REPO / rel
        if not path.is_file() or hashlib.sha256(
                path.read_bytes()).hexdigest() != digest:
            changed.append(rel)
    return sorted(changed)


class WorktreeLiveLane(unittest.TestCase):
    """Opt-in: exactly ONE bounded nice-10 gcc compile + run.

    Label rule (precise worktree evidence): while the worktree closure still
    matches the sealed verify-03bjpbxk inputs (root's accepted post-quiesce
    run), the compile runs against the worktree and is labeled WORKTREE.
    Once active owners drift closure files (e.g. w40-user32-exit upgrading
    runtime/src/user32_adapters.c and runtime/src/user32shim.c), the worktree
    is excluded from claims: the drift is frozen in worktree-drift.json in
    the run dir and the same published command instead re-verifies the sealed
    snapshot source copy, labeled SEALED-SNAPSHOT. The gcc/clang/sanitizer
    failure matrix is never repeated here; one compiler, one compile, one run.
    """

    def setUp(self):
        if os.environ.get("D2R_RUNTIME_RECIPE_LIVE") != "1":
            self.skipTest("opt-in live compile lane "
                          "(D2R_RUNTIME_RECIPE_LIVE=1)")
        if not shutil.which("gcc"):
            self.skipTest("gcc not found")
        if not SNAP_CURRENT.is_dir():
            self.skipTest("accepted snapshot verify-03bjpbxk absent; no "
                          "current seal to freeze against")
        OUT_ROOT.mkdir(parents=True, exist_ok=True)
        f = SNAP_CURRENT / "inputs.json"
        self.inputs = json.loads(f.read_text()) if f.is_file() else None

    def test_one_bounded_compile_and_run(self):
        run_dir = Path(tempfile.mkdtemp(
            prefix=time.strftime("%Y%m%dT%H%M%Z-"), dir=OUT_ROOT))
        cwd, label = REPO, "WORKTREE"
        if self.inputs is not None:
            drift = worktree_drift_from_snapshot(self.inputs)
            if drift:
                # Worktree excluded mid-upgrade: fall back to the sealed
                # snapshot source copy so the bounded compile stays honest.
                source = SNAP_CURRENT / "source"
                if not source.is_dir():
                    self.skipTest("worktree closure drifted (%d files) and "
                                  "no sealed verify-03bjpbxk source to "
                                  "verify" % len(drift))
                cwd, label = source, "SEALED-SNAPSHOT"
                (run_dir / "worktree-drift.json").write_text(
                    json.dumps(drift, indent=2) + "\n")
        binary = run_dir / "prepare"
        command = ["nice", "-n", "10", "gcc", *FLAGS_PLAIN, *SOURCES,
                   *WRAPS_CURRENT, *LINK, "-o", str(binary)]
        build = subprocess.run(command, cwd=cwd, text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               timeout=600)
        (run_dir / "gcc.build.log").write_text(build.stdout)
        self.assertEqual(
            build.returncode, 0,
            "%s compile failed (%s state, not a recipe defect):\n%s"
            % (label, label, build.stdout[-4000:]))
        manifest = {rel: hashlib.sha256((cwd / rel).read_bytes()).hexdigest()
                    for rel in SOURCES}
        manifest["game_runtime.h"] = hashlib.sha256(
            (cwd / "platform/host/game_runtime.h").read_bytes()).hexdigest()
        (run_dir / "inputs.json").write_text(
            json.dumps({"label": label,
                        "wraps": len(WRAPS_CURRENT),
                        "inputs": manifest}, indent=2) + "\n")
        run = subprocess.run([str(binary)], cwd=cwd, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             timeout=300)
        (run_dir / "gcc.test.log").write_text(run.stdout)
        self.assertEqual(run.returncode, 0,
                         "%s fixture failed (%s state):\n%s"
                         % (label, label, run.stdout[-4000:]))
        self.assertIn(PASS_REGISTRARS, run.stdout)
        self.assertIn(PASS_GROUP, run.stdout)
        self.assertIn(PASS_GROUP_TAIL, run.stdout)
        print("\n%s live lane run dir: %s"
              % (label, run_dir.relative_to(REPO)))


if __name__ == "__main__":
    unittest.main(verbosity=2)
