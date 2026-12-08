#!/usr/bin/env python3
"""Focused fleet-fixture runner for completed published standalone tests.

Builds and runs selected completed focused regressions -- audio, dispatch,
save-boundary, initial-save, cine-frame-copy, cine-frame-session -- from
their exact published link sets (see each fixture's "published" reference
and docs/fleet/FOCUSED_FIXTURES.md). Each invocation:

- snapshots (freezes) only the fixture's published sources/headers into a
  UNIQUE per-run output directory and records SHA-256 of every input;
- compiles with one selected compiler at a time under `nice -n 10`
  (compile flags match the published recipes exactly) and a selectable
  sanitizer mode (plain or ASan+UBSan);
- runs the fixture in the snapshot with bounded timeouts, capturing all
  output; failures are preserved, never retried or swallowed;
- reports PASS / FAIL distinctly from DEPENDENCY_MISSING (compiler,
  nice, pkg-config or SDL3 absent) and MISSING_SOURCES (worktree state),
  with exit code 0 / 1 / 2 respectively (1 wins if both occur).

One allowlisted entry is NOT a regression: `dispatch-negative-remove`
recompiles the published dispatch test as the intentional test double from
docs/fleet/DISPATCH_INTEGRATION_GAPS.md ("Negative control"). It is never
run by default and is cleanly labelled: when it fails exactly as published
(exit 1 with the published stale-binding assertion) it reports
EXPECTED_FAIL, which counts as neither a pass of production code nor a
failure; if it exits 0 the control did not trip and that is a FAIL.

stdlib only; every subprocess is a fixed argv list (no shell, no
Makefile, no canonical/boot builds, no private retained build scripts).
Results land in <out>/<timestamp-run>/results.json.

Usage:
  python3 tools/run_fleet_fixture.py --list
  python3 tools/run_fleet_fixture.py --fixture save-boundary
  python3 tools/run_fleet_fixture.py --fixture dispatch --cc clang \
      --sanitize asan-ubsan --out build/w26-test-recipes
  python3 tools/run_fleet_fixture.py --fixture dispatch-negative-remove
"""
from __future__ import annotations

import argparse
import datetime as dt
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

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUT = "build/w26-test-recipes"
NICE = ("nice", "-n", "10")
COMPILE_TIMEOUT = 300          # seconds, per compile invocation
SAN_PLAIN = "plain"
SAN_ASAN_UBSAN = "asan-ubsan"
SAN_MODES = (SAN_PLAIN, SAN_ASAN_UBSAN)
# Exactly the sanitizer environment the published verifications used.
SAN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1",
}

PASS = "PASS"
FAIL = "FAIL"
DEP_MISSING = "DEPENDENCY_MISSING"
MISSING_SOURCES = "MISSING_SOURCES"
# Cleanly-labelled outcome of an allowlisted expected-fail control lane
# (dispatch-negative-remove): the control failed exactly as its published
# doc predicts. Distinct from PASS (never a production pass) and from FAIL
# (which would mean the control did NOT trip and must be investigated).
EXPECTED_FAIL = "EXPECTED_FAIL"

# The allowlist: only these fixture names are accepted. Each spec is the
# EXACT published link set; do not edit flags without a published doc
# change from the owning agent.
FIXTURES = {
    "audio": {
        "published": "docs/fleet/AUDIO_INTEGRATION_GAPS.md",
        "test": "tests/astra_wave25/audio_integration_test.c",
        "sources": [
            "runtime/src/dsound_adapters.c", "runtime/src/mixer.c",
            "runtime/src/winshim.c", "runtime/src/dispatch.c",
            "runtime/src/cpu.c", "runtime/src/pe_image.c",
            "runtime/src/address_space.c",
            "platform/host/sdl_audio.c", "platform/apple/apple_audio.c",
        ],
        "header_dirs": ["runtime/include"],
        "header_files": ["platform/host/sdl_audio.h",
                         "platform/apple/apple_audio.h"],
        "includes": ["-Iruntime/include", "-Iplatform/host",
                     "-Iplatform/apple"],
        "cflags": ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                   "-fno-strict-aliasing"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-sanitize-recover=all",
                             "-fno-omit-frame-pointer"],
        "link": ["-Wl,--wrap=SDL_PutAudioStreamData", "-pthread", "-lm"],
        "pkg_config": "sdl3",
        "run_timeout": 30,
    },
    "dispatch": {
        "published": "docs/fleet/DISPATCH_INTEGRATION_GAPS.md",
        "test": "tests/astra_wave25/dispatch_integration_test.c",
        "sources": [
            "runtime/src/address_space.c", "runtime/src/cpu.c",
            "runtime/src/dispatch.c", "runtime/src/pe_image.c",
            "runtime/src/winshim.c", "platform/host/game_session.c",
        ],
        "header_dirs": ["runtime/include"],
        "header_files": ["platform/host/game_session.h"],
        "includes": ["-Iruntime/include", "-Iplatform/host"],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-omit-frame-pointer"],
        "link": ["-pthread", "-lm"],
        "pkg_config": None,
        "run_timeout": 120,
    },
    "save-boundary": {
        "published": "docs/fleet/SAVE_BOUNDARY_RESULTS.md",
        "test": "tests/astra_wave25/save_boundary_test.c",
        "sources": ["runtime/src/d2s.c", "runtime/src/d2s_itemdb.c"],
        "header_dirs": ["runtime/include"],
        "header_files": [],
        "includes": ["-Iruntime/include"],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-g", "-O1"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-omit-frame-pointer"],
        "link": [],
        "pkg_config": None,
        "run_timeout": 120,
    },
    "initial-save": {
        "published": "docs/reversing/D2S_INITIAL.md",
        "test": "tests/astra_wave24/d2s_initial_test.c",
        # Exactly the published portable 3-source link set (D2S_INITIAL.md
        # "Portable synthetic-only reproduction"): d2s.c + d2s_initial.c +
        # d2s_initial_test.c, the same set as the registered Makefile lane
        # (test-d2s-initial, D2S_INITIAL_TEST_SRC). d2s_test.c is NOT part
        # of this link set: it defines its own main() (the separate
        # 199-check suite binary of the w24 frozen verify run) and co-
        # linking it fails with "multiple definition of 'main'".
        "sources": ["runtime/src/d2s.c", "runtime/src/d2s_initial.c"],
        "header_dirs": ["runtime/include"],
        "header_files": [],
        "includes": ["-Iruntime/include"],
        "cflags": ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-omit-frame-pointer"],
        "link": [],
        "pkg_config": None,
        "run_timeout": 120,
    },
    # Published verbatim portable command in docs/fleet/CINE_FRAME_COPY.md
    # (w28-cine-copy). C11 -Wall -Wextra -Werror -O1 -g; no FFmpeg/SDL link.
    "cine-frame-copy": {
        "published": "docs/fleet/CINE_FRAME_COPY.md",
        "test": "tests/astra_wave28/cine_frame_copy_test.c",
        "sources": ["platform/host/cine_frame_copy.c",
                    "runtime/src/address_space.c"],
        "header_dirs": ["runtime/include"],
        "header_files": ["platform/host/cine_frame_copy.h"],
        "includes": ["-Iruntime/include", "-Iplatform/host"],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-sanitize-recover=all",
                             "-fno-omit-frame-pointer"],
        "link": [],
        "pkg_config": None,
        "run_timeout": 120,
    },
    # Published verbatim portable command in docs/fleet/CINE_FRAME_SESSION.md
    # (w29-cine-sequence). Composes the completed copy helper; still no
    # FFmpeg/SDL/binding link.
    "cine-frame-session": {
        "published": "docs/fleet/CINE_FRAME_SESSION.md",
        "test": "tests/astra_wave29/cine_frame_session_test.c",
        "sources": ["platform/host/cine_frame_session.c",
                    "platform/host/cine_frame_copy.c",
                    "runtime/src/address_space.c"],
        "header_dirs": ["runtime/include"],
        "header_files": ["platform/host/cine_frame_session.h",
                         "platform/host/cine_frame_copy.h"],
        "includes": ["-Iruntime/include", "-Iplatform/host"],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-sanitize-recover=all",
                             "-fno-omit-frame-pointer"],
        "link": [],
        "pkg_config": None,
        "run_timeout": 120,
    },
    # NOT a regression: the intentional test double published under
    # "Negative control" in docs/fleet/DISPATCH_INTEGRATION_GAPS.md
    # (w25-dispatch-check). Same test, same link set; only image removal
    # becomes a successful no-op via the wrap, so the first post-removal
    # assertion must reject the stale binding: run exit 1 with that exact
    # assertion line, while the image and arena are still alive. Expected
    # in full so a control that exits 0 is a FAIL, and a tripped control
    # is EXPECTED_FAIL (never a pass, never a regression failure).
    # Excluded from the default fixture set; explicit --fixture only.
    "dispatch-negative-remove": {
        "published": "docs/fleet/DISPATCH_INTEGRATION_GAPS.md",
        "test": "tests/astra_wave25/dispatch_integration_test.c",
        "sources": [
            "runtime/src/address_space.c", "runtime/src/cpu.c",
            "runtime/src/dispatch.c", "runtime/src/pe_image.c",
            "runtime/src/winshim.c", "platform/host/game_session.c",
        ],
        "header_dirs": ["runtime/include"],
        "header_files": ["platform/host/game_session.h"],
        "includes": ["-Iruntime/include", "-Iplatform/host"],
        "cflags": ["-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g"],
        "sanitizer_cflags": ["-fsanitize=address,undefined",
                             "-fno-omit-frame-pointer"],
        "variant_flags": ["-DNEGATIVE_REMOVE",
                          "-Wl,--wrap=d2r_dispatch_remove_image"],
        "link": ["-pthread", "-lm"],
        "pkg_config": None,
        "run_timeout": 120,
        "expected": {"run_exit": 1,
                     "log_contains": "traps == (pop < 0 ? 1u : 0u)"},
    },
}


def fixture_names() -> list[str]:
    """The explicit allowlist, sorted."""
    return sorted(FIXTURES)


def is_expected_fail_control(name: str) -> bool:
    """True for allowlisted lanes whose published outcome is a failure."""
    return "expected" in FIXTURES[name]


def default_names() -> list[str]:
    """Regression fixtures run when no --fixture is given.

    The expected-fail control (dispatch-negative-remove) is deliberately
    excluded: it is opt-in only, so a default run never depends on an
    intentional test double.
    """
    return [name for name in fixture_names()
            if not is_expected_fail_control(name)]


def missing_sources(root: Path, spec: dict) -> list[str]:
    """Published inputs absent from the worktree (worktree-state problem)."""
    names = [spec["test"], *spec["sources"], *spec["header_files"]]
    names += [d for d in spec["header_dirs"] if not (root / d).is_dir()]
    return sorted(name for name in names if not (root / name).is_file())


def dependency_problem(spec: dict, cc: str) -> str | None:
    """Machine/environment gap, checked without compiling. None = ready."""
    if shutil.which(shlex.split(cc)[0]) is None:
        return f"compiler not found: {cc}"
    if shutil.which(NICE[0]) is None:
        return "nice(1) not found"
    if spec["pkg_config"]:
        if shutil.which("pkg-config") is None:
            return "pkg-config not found (needed for %s)" % spec["pkg_config"]
        for flag in ("--cflags", "--libs"):
            probe = subprocess.run(
                ["pkg-config", flag, spec["pkg_config"]],
                stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            if probe.returncode != 0:
                return ("pkg-config %s %s failed: %s"
                        % (flag, spec["pkg_config"], probe.stderr.strip()))
    return None


def pkg_config_flags(spec: dict) -> tuple[list[str], list[str]]:
    """SDL3 cflags/libs via fixed pkg-config argv (caller checked presence)."""
    cflags = subprocess.run(["pkg-config", "--cflags", spec["pkg_config"]],
                            check=True, stdout=subprocess.PIPE,
                            text=True).stdout
    libs = subprocess.run(["pkg-config", "--libs", spec["pkg_config"]],
                          check=True, stdout=subprocess.PIPE, text=True).stdout
    return shlex.split(cflags), shlex.split(libs)


def make_run_dir(out_parent: Path) -> Path:
    """Unique per-run output directory (never reused, never shared)."""
    out_parent.mkdir(parents=True, exist_ok=True)
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    return Path(tempfile.mkdtemp(prefix=stamp + "-", dir=out_parent))


def freeze_inputs(root: Path, run_dir: Path, spec: dict) -> dict:
    """Copy the published inputs once into run_dir/source; hash them all."""
    names = [spec["test"], *spec["sources"], *spec["header_files"]]
    hashes = {}
    for name in names:
        data = (root / name).read_bytes()
        dst = run_dir / "source" / name
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    for header_dir in spec["header_dirs"]:
        for header in sorted((root / header_dir).rglob("*.h")):
            rel = header.relative_to(root).as_posix()
            data = header.read_bytes()
            dst = run_dir / "source" / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(data)
            hashes[rel] = hashlib.sha256(data).hexdigest()
    (run_dir / "inputs-sha256.json").write_text(
        json.dumps(hashes, indent=2, sort_keys=True) + "\n")
    return hashes


def input_drift(root: Path, hashes: dict) -> list[str]:
    """Published inputs edited since the snapshot (informational only)."""
    return sorted(name for name, digest in hashes.items()
                  if not (root / name).is_file()
                  or hashlib.sha256((root / name).read_bytes()).hexdigest()
                  != digest)


def plan_compile(*, run_dir: Path, spec: dict, cc: str, sanitize: str,
                 use_nice: bool = True,
                 sdl3_cflags: list[str] | None = None,
                 sdl3_libs: list[str] | None = None) -> list[str]:
    """Exact compile argv for a frozen snapshot. Pure; unit-testable.

    Order mirrors the published recipes: [nice] cc CFLAGS [sanitizer]
    [includes] [variant flags] [pkg-config cflags] -o BIN TEST SOURCES...
    [link] [pkg-config libs]. `variant_flags` reproduces the published
    per-variant flag position (e.g. the dispatch negative control's
    `-DNEGATIVE_REMOVE -Wl,--wrap=...` sits after the includes, before the
    sources, exactly as in the owning agent's frozen verification).
    The binary lands outside source/ in the run dir.
    """
    argv: list[str] = [NICE[0], NICE[1], NICE[2]] if use_nice else []
    argv += shlex.split(cc)
    argv += list(spec["cflags"])
    if sanitize == SAN_ASAN_UBSAN:
        argv += list(spec["sanitizer_cflags"])
    argv += list(spec["includes"])
    argv += list(spec.get("variant_flags", []))
    if sdl3_cflags is not None:
        argv += sdl3_cflags
    binary = run_dir / ("bin-%s-%s" % (re.sub(r"\W", "_", cc), sanitize))
    argv += ["-o", str(binary), spec["test"], *spec["sources"]]
    argv += list(spec["link"])
    if sdl3_libs is not None:
        argv += sdl3_libs
    return argv


def run_logged(argv: list[str], *, cwd: Path, log: Path,
               env: dict | None, timeout: int) -> tuple[int, bool]:
    """Run one bounded subprocess, teeing all output into `log`.

    Returns (exit code, timed_out). Never raises for child failures.
    """
    with log.open("w") as stream:
        stream.write("cwd: " + str(cwd) + "\n")
        stream.write("command: " + shlex.join(argv) + "\n")
        stream.flush()
        try:
            done = subprocess.run(argv, cwd=cwd, env=env,
                                  stdout=stream, stderr=subprocess.STDOUT,
                                  timeout=timeout)
            return done.returncode, False
        except subprocess.TimeoutExpired:
            stream.write("\nTIMEOUT after %ss: process killed\n" % timeout)
            return 124, True
        except OSError as exc:
            stream.write("could not execute: %s\n" % exc)
            return 127, False


def run_fixture(root: Path, run_dir: Path, name: str, cc: str,
                sanitize: str, spec: dict | None = None) -> dict:
    """Freeze, compile and run one fixture/compiler/sanitizer lane.

    `spec` defaults to the published FIXTURES[name]; authored specs may be
    passed explicitly (used by the synthetic tests). The allowlist is
    enforced where user input enters: the CLI argument parser.
    """
    spec = spec or FIXTURES[name]
    tag = "%s-%s-%s" % (name, re.sub(r"\W", "_", cc), sanitize)
    row: dict = {"fixture": name, "cc": cc, "sanitize": sanitize}
    if spec.get("published"):
        row["published"] = spec["published"]

    gap = dependency_problem(spec, cc)
    if gap:
        row.update(status=DEP_MISSING, reason=gap)
        return row
    absent = missing_sources(root, spec)
    if absent:
        row.update(status=MISSING_SOURCES, reason="missing: "
                   + ", ".join(absent))
        return row

    use_nice = shutil.which(NICE[0]) is not None
    row["nice_used"] = use_nice
    hashes = freeze_inputs(root, run_dir, spec)

    sdl_cflags = sdl_libs = None
    if spec["pkg_config"]:
        sdl_cflags, sdl_libs = pkg_config_flags(spec)
    compile_argv = plan_compile(run_dir=run_dir, spec=spec, cc=cc,
                                sanitize=sanitize, use_nice=use_nice,
                                sdl3_cflags=sdl_cflags, sdl3_libs=sdl_libs)
    row["compile_command"] = shlex.join(compile_argv)
    started = time.monotonic()
    code, timed_out = run_logged(
        compile_argv, cwd=run_dir / "source",
        log=run_dir / (tag + "-compile.log"),
        env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"),
        timeout=COMPILE_TIMEOUT)
    row["compile_seconds"] = round(time.monotonic() - started, 2)
    if code:
        row.update(status=FAIL, stage="compile-timeout" if timed_out
                   else "compile", exit=code,
                   log=str(run_dir / (tag + "-compile.log")))
        return row

    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    if sanitize == SAN_ASAN_UBSAN:
        env.update(SAN_ENV)
    run_argv = ([NICE[0], NICE[1], NICE[2]] if use_nice else []) + [
        str(run_dir / ("bin-%s-%s" % (re.sub(r"\W", "_", cc), sanitize)))]
    row["run_command"] = shlex.join(run_argv)
    started = time.monotonic()
    code, timed_out = run_logged(
        run_argv, cwd=run_dir / "source",
        log=run_dir / (tag + "-run.log"), env=env,
        timeout=spec["run_timeout"])
    row["run_seconds"] = round(time.monotonic() - started, 2)
    row["exit"] = code
    row["log"] = str(run_dir / (tag + "-run.log"))
    expected = spec.get("expected")
    if expected and not timed_out \
            and code == expected.get("run_exit") \
            and expected.get("log_contains", "") in Path(row["log"]) \
            .read_text(errors="replace"):
        # Cleanly labelled expected failure: the control tripped exactly
        # as its published doc predicts. Never counted as pass or fail.
        row["status"] = EXPECTED_FAIL
        row["expected"] = ("run exit=%s with %r in output, as published"
                           % (expected.get("run_exit"),
                              expected.get("log_contains")))
    elif code:
        row.update(status=FAIL,
                   stage="run-timeout" if timed_out else "run")
    elif expected:
        # An expected-fail control that exits 0 did NOT trip: real failure.
        row.update(status=FAIL, stage="control-passed",
                   reason="expected-fail control exited 0; published "
                          "control requires run exit=%s"
                          % expected.get("run_exit"))
    else:
        row["status"] = PASS
    row["drift"] = input_drift(root, hashes)
    return row


def run_lanes(*, names: list[str], compilers: list[str], sanitize: str,
              out_parent: Path, specs: dict | None = None,
              root: Path = ROOT) -> tuple[int, int, Path]:
    """Run the selected lanes strictly sequentially in one unique run dir.

    Returns (failed_count, not_run_count, run_dir). `specs` overrides the
    published allowlist mapping (synthetic tests inject authored specs).
    """
    specs = specs if specs is not None else FIXTURES
    run_dir = make_run_dir(Path(out_parent))
    print("RUN " + str(run_dir), flush=True)
    rows = []
    for cc in compilers:            # strictly sequential: one compiler at a time
        for name in names:
            row = run_fixture(root, run_dir, name, cc, sanitize,
                              spec=specs[name])
            rows.append(row)
            line = "%-24s %-8s %-11s %s" % (row["fixture"], row["cc"],
                                            row["sanitize"], row["status"])
            if "stage" in row:
                line += " (%s, exit=%s)" % (row["stage"], row["exit"])
            if row["status"] == EXPECTED_FAIL:
                line += " (expected-fail control, as published)"
            if row["status"] != PASS and "reason" in row:
                line += " (%s)" % row["reason"]
            print(line, flush=True)
            if row["status"] == FAIL and "log" in row:
                tail = Path(row["log"]).read_text(errors="replace") \
                    .splitlines()[-12:]
                print("\n".join(tail), flush=True)
    (run_dir / "results.json").write_text(
        json.dumps({"run": str(run_dir), "sanitize": sanitize,
                    "results": rows}, indent=2) + "\n")
    failed = sum(r["status"] == FAIL for r in rows)
    skipped = sum(r["status"] in (DEP_MISSING, MISSING_SOURCES) for r in rows)
    expected = sum(r["status"] == EXPECTED_FAIL for r in rows)
    print("RESULT %d passed, %d expected-fail, %d failed, %d not run "
          "(dependency/source); %s"
          % (len(rows) - failed - skipped - expected, expected,
             failed, skipped, run_dir / "results.json"), flush=True)
    return failed, skipped, run_dir


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--fixture", action="append",
                        choices=fixture_names(), metavar="NAME",
                        help="fixture to run (repeatable; default: all "
                             "published regressions -- the expected-fail "
                             "control dispatch-negative-remove is opt-in "
                             "only)")
    parser.add_argument("--cc", action="append", metavar="COMPILER",
                        help="compiler to use (repeatable; run strictly "
                             "sequentially, one nice10 compiler at a time; "
                             "default gcc)")
    parser.add_argument("--sanitize", choices=SAN_MODES, default=SAN_PLAIN,
                        help="sanitizer mode (default: %(default)s)")
    parser.add_argument("--out", default=DEFAULT_OUT, metavar="DIR",
                        help="output parent; each run gets a unique "
                             "child directory (default: %(default)s)")
    parser.add_argument("--list", action="store_true",
                        help="list allowlisted fixtures and exit")
    args = parser.parse_args(argv)
    if args.list:
        for name in fixture_names():
            marker = "  [EXPECTED-FAIL control, opt-in only]" \
                if is_expected_fail_control(name) else ""
            print("%s  (link set: %s)%s"
                  % (name, FIXTURES[name]["published"], marker))
        return 0

    failed, skipped, _ = run_lanes(
        names=args.fixture or default_names(), compilers=args.cc or ["gcc"],
        sanitize=args.sanitize, out_parent=ROOT / args.out)
    if failed:
        return 1
    if skipped:
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
