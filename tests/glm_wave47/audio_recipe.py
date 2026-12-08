#!/usr/bin/env python3
"""Portable focused recipe for the committed de8b899 audio regression tests.

w47-audio-registration (sole Makefile owner, FLEET_WAVE47). Registers and runs
exactly one of the two authored Wave45 closures committed in de8b899, per the
accepted W46_AUDIO_REVIEW portable reproduction:

    cleanup-retry        tests/astra_wave45/audio_cleanup_retry_test.c
                         wraps: pthread_create, d2r_mem_unmap, malloc
    runtime-integration  tests/astra_wave45/runtime_integration_test.c
                         wraps: pthread_create, d2r_mem_unmap

The link closure is NOT duplicated here: the portable SOURCES list is read by
AST literal assignment from tests/astra_wave41/test_runtime_session_recipe.py
(same provenance chain as the W46_AUDIO_REVIEW reruns). That closure links the
real runtime/session/worker/binding/adapter modules — no mock replaces any
tested component; the only injection is each test's own published -Wl,--wrap
fault contract. SDL3 via pkg-config is the single external dependency and is
probed honestly: a missing toolchain fails with DEPENDENCY_MISSING, never a
silent skip. No private assets, no guest execution, no aggregate.

Every run freezes all inputs (test + SOURCES + project headers) into a unique
directory under build/w47-audio-registration/ and compiles from that frozen
copy, so concurrent fleet edits cannot mix revisions; LIVE_DRIFT reports any
input that changed during the run (expected: none). One nice-10 compiler at a
time; compile bounded to 180s, each binary bounded to 25s (the tests' own
alarm(20) bounds them further). The sanitizer twin carries the repo ASan/UBSan
convention with leak detection.

    python3 tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc gcc
    python3 tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc clang --sanitize
    python3 tests/glm_wave47/audio_recipe.py --test runtime-integration --cc gcc
"""
from __future__ import annotations

import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
PORTABLE_RECIPE = ROOT / "tests/astra_wave41/test_runtime_session_recipe.py"
OUT_ROOT = ROOT / "build/w47-audio-registration"

TESTS = {
    "cleanup-retry": (
        "tests/astra_wave45/audio_cleanup_retry_test.c",
        "-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap,--wrap=malloc",
    ),
    "runtime-integration": (
        "tests/astra_wave45/runtime_integration_test.c",
        "-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap",
    ),
}
HEADER_DIRS = ["runtime/include", "platform/host", "platform/apple"]
CFLAGS = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
          "-fno-strict-aliasing"]
SANITIZER_CFLAGS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-fno-omit-frame-pointer"]
COMPILE_TIMEOUT = 180
RUN_TIMEOUT = 25


def portable_sources() -> list[str]:
    """The exact SOURCES list of the Wave41 recipe, by AST literal reading.

    The historical fixture is parsed, never executed (W46_AUDIO_REVIEW
    provenance). A moved or renamed list fails loudly instead of guessing.
    """
    tree = ast.parse(PORTABLE_RECIPE.read_text())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(
                isinstance(t, ast.Name) and t.id == "SOURCES"
                for t in node.targets):
            sources = ast.literal_eval(node.value)
            if not isinstance(sources, list) or not all(
                    isinstance(s, str) for s in sources):
                break
            return sources
    raise SystemExit("DEPENDENCY_MISSING: portable SOURCES list not found in %s"
                     % PORTABLE_RECIPE.relative_to(ROOT))


def probe_sdl3() -> tuple[bool, str]:
    """(ready, evidence). Reports honestly; never installs anything."""
    if shutil.which("pkg-config") is None:
        return False, "pkg-config not found"
    done = subprocess.run(["pkg-config", "--modversion", "sdl3"],
                          capture_output=True, text=True)
    if done.returncode != 0:
        return False, ("pkg-config sdl3 failed: %s"
                       % (done.stderr.strip() or "not found"))
    return True, "SDL3 %s" % done.stdout.strip()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test", required=True, choices=sorted(TESTS),
                        help="which committed audio closure to build and run")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"),
                        help="compiler command (one nice-10 compiler at a time)")
    parser.add_argument("--sanitize", action="store_true",
                        help="ASan/UBSan twin with leak detection")
    args = parser.parse_args()

    ready, evidence = probe_sdl3()
    print("SDL3-%s (%s)" % ("READY" if ready else "MISSING", evidence),
          file=sys.stderr)
    if not ready:
        print("DEPENDENCY_MISSING: %s — do not install; the focused audio "
              "registration cannot run honestly without SDL3" % evidence,
              file=sys.stderr)
        return 2

    test, wraps = TESTS[args.test]
    if not (ROOT / test).is_file():
        print("MISSING_SOURCES: %s" % test, file=sys.stderr)
        return 2
    sources = portable_sources()
    absent = [s for s in sources if not (ROOT / s).is_file()]
    if absent:
        print("MISSING_SOURCES: %s" % ", ".join(absent), file=sys.stderr)
        return 2

    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    run = Path(os.path.join(str(OUT_ROOT), "run-%d" % time.time_ns()))
    (run / "source").mkdir(parents=True)
    print("RUN=%s" % run, flush=True)

    # Freeze every compilation input; compile from the frozen copy only.
    inputs = {test, *sources}
    for d in HEADER_DIRS:
        inputs.update(str(p.relative_to(ROOT))
                      for p in (ROOT / d).rglob("*.h"))
    manifest = {}
    for name in sorted(inputs):
        data = (ROOT / name).read_bytes()
        manifest[name] = hashlib.sha256(data).hexdigest()
        out = run / "source" / name
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
    (run / "inputs.json").write_text(
        json.dumps({"generator": "tests/glm_wave47/audio_recipe.py",
                    "lane": "w47-audio-registration", "test": test,
                    "wraps": wraps, "sanitize": args.sanitize,
                    "inputs": manifest}, indent=1) + "\n")

    cflags = list(CFLAGS)
    if args.sanitize:
        cflags += SANITIZER_CFLAGS
    pkg = shlex.split(subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "sdl3"], text=True))
    cmd = ["nice", "-n", "10"] + shlex.split(args.cc) + cflags + [
        "-Iruntime/include", "-Iplatform/host", "-Iplatform/apple",
        test, *sources, *pkg, wraps, "-pthread", "-lm",
        "-o", str(run / ("test" + ("-san" if args.sanitize else "")))]
    (run / "command.json").write_text(json.dumps(cmd, indent=1) + "\n")
    done = subprocess.run(cmd, cwd=run / "source", timeout=COMPILE_TIMEOUT,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True)
    (run / "compile.log").write_text(done.stdout)
    if done.returncode:
        print(done.stdout, file=sys.stderr)
        print("COMPILE_FAILED rc=%d" % done.returncode, file=sys.stderr)
        return done.returncode

    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:handle_abort=0")
    done = subprocess.run(["nice", "-n", "10", "timeout", str(RUN_TIMEOUT),
                           str(run / ("test" + ("-san" if args.sanitize else "")))],
                          env=env, cwd=run / "source", timeout=RUN_TIMEOUT + 15,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True)
    (run / ("run" + ("-san" if args.sanitize else "") + ".log")).write_text(done.stdout)
    sys.stdout.write(done.stdout)
    sys.stdout.flush()
    if done.returncode:
        print("RUN_FAILED rc=%d (timeout=%ss)" % (done.returncode, RUN_TIMEOUT),
              file=sys.stderr)
        return done.returncode

    drift = [name for name, digest in manifest.items()
             if hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest]
    (run / "drift.json").write_text(json.dumps(drift) + "\n")
    print("LIVE_DRIFT=%s" % json.dumps(drift), flush=True)
    print("OK %s cc=%s sanitize=%s run=%s"
          % (args.test, args.cc, args.sanitize, run), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
