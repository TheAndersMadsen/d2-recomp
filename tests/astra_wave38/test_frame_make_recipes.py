#!/usr/bin/env python3
"""Source-only recipe verification for the registered cine-frame Make lanes.

The Makefile (owned by w38-runtime-build, used read-only here) registers
`test-cine-frame-copy{,-sanitize}` and `test-cine-frame-session{,-sanitize}`
from the frozen link sets published in docs/fleet/CINE_FRAME_COPY.md (w28)
and docs/fleet/CINE_FRAME_SESSION.md (w29). This suite verifies that those
registered recipes work from a *source-only curated closure* — the exact
test/source/header inputs staged into a fresh per-run tree with NO Makefile,
NO priv/, NO build/ helper and NO shared runner — and that the registration
matches the published closure in tools/run_fleet_fixture.py.

What each lane proves, and what it does not:

  * The staged tree contains exactly the eight curated closure files. If a
    lane compiles and passes there, its dependency closure is complete and
    self-contained; nothing else in the repository was reachable.
  * Pixels are exercised ONLY by the authored C fixtures, run exactly once
    per lane; this file re-derives no pixel behaviour, it checks that the
    registered link sets build, run and print the published PASS oracles.
  * The build commands are the published portable invocations (nice -n 10,
    C11 -Wall -Wextra -Werror, unique output directory per run, assertions
    enabled, one compiler at a time, strictly sequential). GCC only — one
    compiler is sufficient per the wave-38 brief.
  * Media-dependency absence is proved three ways: the staged sources
    include no FFmpeg/SDL header, the compile argv carries no pkg-config
    or -l flag, and ldd(1) on the produced binary lists no libav/libsw/
    SDL library (recorded honestly when ldd is unavailable).
  * Everything is written under one unique build/w38-media-recipe/ run
    directory (gitignored). The staged bytes are pinned by sha256 in
    manifest.json — a current-worktree claim, never a HEAD clean-checkout
    claim. Concurrent edits by other owners surface as a named
    STAGE_DRIFT skip, never a silent pass.
  * The opt-in live lane (D2R_FRAME_MAKE_LIVE=1) additionally runs the two
    registered Make targets with a unique BUILD_DIR, proving the targets
    themselves execute as registered. It is off by default because the
    Makefile is actively edited by its wave-38 owner.

Run:  python3 tests/astra_wave38/test_frame_make_recipes.py
Live: D2R_FRAME_MAKE_LIVE=1 python3 tests/astra_wave38/test_frame_make_recipes.py
"""

from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import re
import secrets
import shutil
import subprocess
import time
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MAKEFILE = REPO / "Makefile"
RUNNER = REPO / "tools" / "run_fleet_fixture.py"
OUT_ROOT = REPO / "build" / "w38-media-recipe"

# Published closure (docs/fleet/CINE_FRAME_COPY.md lane 1,
# docs/fleet/CINE_FRAME_SESSION.md lane 2, identical to the runner specs
# and to the Makefile CINE_FRAME_*_TEST_SRC registrations).
CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"]
INCLUDE_DIRS = ["runtime/include", "platform/host"]
LANES = (
    {
        "lane": "copy",
        "fixture": "cine-frame-copy",
        "make_target": "test-cine-frame-copy",
        "src_var": "CINE_FRAME_COPY_TEST_SRC",
        "test": "tests/astra_wave28/cine_frame_copy_test.c",
        "sources": ["platform/host/cine_frame_copy.c",
                    "runtime/src/address_space.c"],
        "headers": ["platform/host/cine_frame_copy.h"],
        "pass_line": "cine frame copy: PASS (208 checks; exact pixels, "
                     "guards, rejected-write preservation)",
    },
    {
        "lane": "session",
        "fixture": "cine-frame-session",
        "make_target": "test-cine-frame-session",
        "src_var": "CINE_FRAME_SESSION_TEST_SRC",
        "test": "tests/astra_wave29/cine_frame_session_test.c",
        "sources": ["platform/host/cine_frame_session.c",
                    "platform/host/cine_frame_copy.c",
                    "runtime/src/address_space.c"],
        "headers": ["platform/host/cine_frame_session.h",
                    "platform/host/cine_frame_copy.h"],
        "pass_line": "cine frame session: PASS (243 checks; authored "
                     "source, sequencing, timing, copy)",
    },
)
RUNTIME_HEADER = "runtime/include/d2r/address_space.h"

# Every staged file, deduplicated across lanes, with its role.
MANIFEST_FILES: list[tuple[str, str]] = []
_seen: set[str] = set()
for _lane in LANES:
    for _rel, _role in (
            [(_lane["test"], "test")]
            + [(_s, "source") for _s in _lane["sources"]]
            + [(_h, "header") for _h in _lane["headers"]]
            + [(RUNTIME_HEADER, "header")]):
        if _rel not in _seen:
            _seen.add(_rel)
            MANIFEST_FILES.append((_rel, _role))

MANIFEST_SCHEMA = "frame-make-recipes-manifest/1"
FORBIDDEN_RECIPE_TOKENS = ["pkg-config", "libav", "avcodec", "avformat",
                           "avutil", "swscale", "swresample", "SDL",
                           "ffmpeg", "HOST_LIBS", "CINE_RATE_PKGS"]
MEDIA_SONAME_PAT = re.compile(r"lib(av|swscale|swresample|SDL)", re.I)
SOURCE_MEDIA_INCLUDE_PAT = re.compile(
    r'#\s*include\s*[<"](libav|libsw|SDL|cine\.h|cine_ffmpeg|cine_binding)',
    re.I)


# ---- per-run unique output directory and staged tree (lazy singletons) ----

_STATE: dict = {}


class MissingDependency(Exception):
    """A closure file is absent from the worktree (named, never silent)."""


def run_dir() -> Path:
    if "run_dir" not in _STATE:
        stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
        d = OUT_ROOT / f"recipes-{stamp}-{secrets.token_hex(3)}"
        d.mkdir(parents=True)
        _STATE["run_dir"] = d
    return _STATE["run_dir"]


def stage_tree(dest: Path, source_root: Path = REPO) -> list[dict]:
    """Copy the curated closure from source_root into dest; return records."""
    records = []
    for rel, role in MANIFEST_FILES:
        src = source_root / rel
        if not src.is_file():
            raise MissingDependency(f"{rel} ({role})")
        data = src.read_bytes()
        target = dest / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        records.append({"path": rel, "role": role, "bytes": len(data),
                        "sha256": hashlib.sha256(data).hexdigest()})
    payload = {
        "schema": MANIFEST_SCHEMA,
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "source": "current worktree (dirty) — explicit staged-bytes claim, "
                  "NOT a HEAD clean-checkout claim",
        "files": records,
    }
    (dest / "manifest.json").write_text(json.dumps(payload, indent=2) + "\n")
    return records


def staged_tree() -> Path:
    if "tree_error" in _STATE:
        raise _STATE["tree_error"]
    if "tree" not in _STATE:
        dest = run_dir() / "tree"
        try:
            _STATE["records"] = stage_tree(dest)
        except MissingDependency as exc:
            _STATE["tree_error"] = exc
            raise
        _STATE["tree"] = dest
    return _STATE["tree"]


def require_tree(test: unittest.TestCase) -> Path:
    try:
        return staged_tree()
    except MissingDependency as exc:
        test.skipTest(f"MISSING_DEPENDENCY (not a recipe failure): {exc}")


def stage_drift(test: unittest.TestCase) -> None:
    """Named skip when another owner edited a closure file mid-run."""
    for entry in _STATE.get("records", []):
        live = REPO / entry["path"]
        if not live.is_file():
            continue
        digest = hashlib.sha256(live.read_bytes()).hexdigest()
        if digest != entry["sha256"]:
            test.skipTest(
                f"STAGE_DRIFT (not a recipe failure): {entry['path']} "
                f"changed in the worktree during the run "
                f"(staged {entry['sha256'][:12]}…, live {digest[:12]}…); "
                f"re-run to re-pin")


def note(lane: str, **payload) -> None:
    """Append-merge a per-lane evidence record in the run directory."""
    path = run_dir() / f"record-{lane}.json"
    merged: dict = {}
    if path.is_file():
        merged = json.loads(path.read_text())
    merged.update(payload)
    path.write_text(json.dumps(merged, indent=2) + "\n")


def portable_argv(lane: dict, out_bin: str) -> list[str]:
    """The published portable invocation, word for word."""
    nice = shutil.which("nice")
    cmd = [nice, "-n", "10"] if nice else []
    cmd += ["gcc", *CFLAGS]
    cmd += [f"-I{d}" for d in INCLUDE_DIRS]
    cmd += [lane["test"], *lane["sources"], "-o", out_bin]
    return cmd


def run_cmd(argv: list[str], cwd: Path, timeout: int = 600,
            env_extra: dict | None = None) -> subprocess.CompletedProcess:
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    if env_extra:
        env.update(env_extra)
    return subprocess.run(argv, cwd=str(cwd), env=env, text=True,
                          capture_output=True, timeout=timeout)


# ---- staged closure ----

class StagedClosureTests(unittest.TestCase):
    """The curated tree is exactly the published inputs, nothing else."""

    def test_stages_exactly_the_published_inputs(self):
        tree = require_tree(self)
        payload = json.loads((tree / "manifest.json").read_text())
        self.assertEqual(payload["schema"], MANIFEST_SCHEMA)
        self.assertIn("NOT a HEAD clean-checkout claim", payload["source"])
        expected = {rel for rel, _ in MANIFEST_FILES}
        actual = {str(p.relative_to(tree)) for p in tree.rglob("*")
                  if p.is_file()}
        self.assertEqual(actual, expected | {"manifest.json"})
        for entry in payload["files"]:
            staged = tree / entry["path"]
            self.assertEqual(
                hashlib.sha256(staged.read_bytes()).hexdigest(),
                entry["sha256"], entry["path"])
            self.assertFalse(entry["path"].startswith("priv/"), entry["path"])

    def test_staged_tree_is_small_and_helper_free(self):
        tree = require_tree(self)
        self.assertFalse((tree / "priv").exists())
        self.assertFalse((tree / "build").exists())
        self.assertFalse((tree / "Makefile").exists())
        self.assertFalse((tree / "tools").exists())
        total = sum(p.stat().st_size for p in tree.rglob("*") if p.is_file())
        self.assertLess(total, 2 * 1024 * 1024,
                        f"staged closure grew to {total} bytes")

    def test_staged_sources_include_no_media_or_decoder_header(self):
        tree = require_tree(self)
        for rel, _role in MANIFEST_FILES:
            for hit in SOURCE_MEDIA_INCLUDE_PAT.finditer(
                    (tree / rel).read_text()):
                self.fail(f"{rel}: media include {hit.group(0)!r}")


# ---- portable source-only build of each lane ----

class PortableLaneTests(unittest.TestCase):
    """Each registered link set builds and passes, sources only."""

    def _build_run_and_inspect(self, lane: dict) -> None:
        tree = require_tree(self)
        stage_drift(self)
        out_bin = str(run_dir() / f"{lane['lane']}-bin")
        argv = portable_argv(lane, out_bin)
        comp = run_cmd(argv, cwd=tree)
        (run_dir() / f"{lane['lane']}-compile.log").write_text(
            "$ " + " ".join(argv) + "\n" + comp.stdout + comp.stderr)
        note(lane["lane"], argv=argv, cwd=str(tree),
             compile_exit=comp.returncode)
        self.assertEqual(comp.returncode, 0,
                         f"{lane['lane']}: staged-source compile failed\n"
                         f"{comp.stderr[-2000:]}")
        # The recorded invocation itself carries no dependency tokens.
        for token in argv:
            self.assertFalse(token.startswith("-l")
                             or "pkg-config" in token
                             or MEDIA_SONAME_PAT.search(token),
                             f"unexpected dependency token {token!r}")
        run = run_cmd([out_bin], cwd=tree, timeout=120)
        note(lane["lane"], run_exit=run.returncode, stdout=run.stdout)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertEqual(run.stdout.strip(), lane["pass_line"])
        # The staged tree never needed priv/ or any build helper.
        self.assertFalse((tree / "priv").exists())
        # Link-level proof of media-dependency absence (recorded, not
        # asserted, when ldd itself is unavailable on this host).
        ldd = shutil.which("ldd")
        if ldd:
            proc = run_cmd([ldd, out_bin], cwd=tree)
            if proc.returncode == 0:
                media = [ln for ln in proc.stdout.splitlines()
                         if MEDIA_SONAME_PAT.search(ln)]
                note(lane["lane"], ldd=proc.stdout.splitlines())
                self.assertEqual(
                    media, [],
                    f"{lane['lane']}: unexpected media libraries {media}")
            else:
                note(lane["lane"], ldd_unavailable=proc.stderr.strip()[:120])
        else:
            note(lane["lane"], ldd_unavailable="ldd not on PATH")

    def test_copy_lane_builds_and_passes_from_sources_only(self):
        self._build_run_and_inspect(LANES[0])

    def test_session_lane_builds_and_passes_from_sources_only(self):
        self._build_run_and_inspect(LANES[1])


# ---- registration fidelity (Makefile read-only + runner spec) ----

def _makefile_block() -> str:
    """The registered cine-frame recipe block: its leading comment plus the
    code up to the next `## ` section header (robust to further wave-38+
    registrations appended after it by the build-rules owner)."""
    text = MAKEFILE.read_text()
    lines = text[text.index("## Wave-36 focused cine-frame lanes"):] \
        .splitlines(keepends=True)
    i = 0
    while i < len(lines) and lines[i].startswith("##"):
        i += 1                      # skip this block's own comment banner
    j = i
    while j < len(lines) and not lines[j].startswith("##"):
        j += 1                      # code runs until the next section header
    return "".join(lines[:j])


def _code_lines(block: str) -> str:
    """Block without comment lines (comments document the *absence* of
    media deps and must not trip the dependency-token scan)."""
    return "\n".join(line for line in block.splitlines()
                     if not line.lstrip().startswith("#"))


def _read_src_var(block: str, name: str) -> list[str]:
    """Join a `NAME := a \\\n    b` Makefile continuation into tokens."""
    match = re.search(rf"^{name} :=(.*?)(?=^[A-Za-z$(])", block, re.S | re.M)
    if not match:
        raise AssertionError(f"{name} not found in the registered block")
    joined = re.sub(r"\\\s*\n\s*", " ", match.group(0))
    _head, _sep, rest = joined.partition(":=")
    return rest.split()


class MakeRegistrationTests(unittest.TestCase):
    """Registered link sets equal the published closures; no media deps."""

    def setUp(self):
        self.block = _makefile_block()

    def test_both_plain_and_sanitize_targets_are_registered(self):
        for lane in LANES:
            with self.subTest(lane=lane["lane"]):
                for needle in (f".PHONY: {lane['make_target']} "
                               f"{lane['make_target']}-sanitize",
                               f"{lane['make_target']}:",
                               f"{lane['make_target']}-sanitize:"):
                    self.assertIn(needle, self.block, needle)

    def test_registered_src_vars_equal_published_closures(self):
        for lane in LANES:
            with self.subTest(lane=lane["lane"]):
                got = _read_src_var(self.block, lane["src_var"])
                self.assertEqual(got, [lane["test"], *lane["sources"]],
                                 lane["src_var"])
                # The object rule's prerequisite headers are also the
                # published header set (plus the runtime public header).
                for header in [*lane["headers"], RUNTIME_HEADER]:
                    self.assertIn(header, self.block, header)

    def test_registered_block_has_no_media_or_helper_dependency(self):
        code = _code_lines(self.block).lower()
        for token in FORBIDDEN_RECIPE_TOKENS:
            self.assertTrue(token.lower() not in code,
                            f"media/helper token in recipes: {token}")
        # Sanitizer twins exist for both lanes, with the published env.
        self.assertEqual(self.block.count("-fsanitize=address,undefined"), 2)
        self.assertEqual(self.block.count("ASAN_OPTIONS=detect_leaks=1"), 2)

    def test_runner_specs_match_the_registered_closures(self):
        spec_mod = importlib.util.spec_from_file_location("rff", RUNNER)
        rff = importlib.util.module_from_spec(spec_mod)
        spec_mod.loader.exec_module(rff)
        for lane in LANES:
            with self.subTest(fixture=lane["fixture"]):
                spec = rff.FIXTURES[lane["fixture"]]
                self.assertEqual(spec["test"], lane["test"])
                self.assertEqual(spec["sources"], lane["sources"])
                self.assertEqual(spec["header_files"], lane["headers"])
                self.assertEqual(spec["includes"],
                                 [f"-I{d}" for d in INCLUDE_DIRS])
                self.assertEqual(spec["link"], [])
                self.assertIsNone(spec["pkg_config"])


# ---- opt-in: the registered Make targets themselves ----

class MakeTargetLiveTests(unittest.TestCase):
    """D2R_FRAME_MAKE_LIVE=1: run the two targets with a unique BUILD_DIR."""

    def setUp(self):
        if os.environ.get("D2R_FRAME_MAKE_LIVE") != "1":
            self.skipTest("opt-in Make-target lane (D2R_FRAME_MAKE_LIVE=1)")
        if not shutil.which("make") or not shutil.which("gcc"):
            self.skipTest("make/gcc not on PATH")

    def test_registered_targets_pass_with_unique_build_dir(self):
        build_dir = run_dir() / "make"
        nice = shutil.which("nice")
        cmd = ([nice, "-n", "10"] if nice else []) + [
            "make", "--no-print-directory", "CC=gcc",
            f"BUILD_DIR={build_dir}",
            LANES[0]["make_target"], LANES[1]["make_target"]]
        proc = run_cmd(cmd, cwd=REPO, timeout=600)
        (run_dir() / "make-targets.log").write_text(
            "$ " + " ".join(cmd) + "\n" + proc.stdout + proc.stderr)
        self.assertEqual(proc.returncode, 0, proc.stdout[-2000:]
                         + proc.stderr[-2000:])
        for lane in LANES:
            self.assertIn(lane["pass_line"], proc.stdout, lane["lane"])


if __name__ == "__main__":
    print(f"run dir: {run_dir()}")
    unittest.main(verbosity=2)
