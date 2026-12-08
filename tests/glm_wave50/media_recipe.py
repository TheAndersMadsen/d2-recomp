#!/usr/bin/env python3
"""Portable focused recipe for the committed W47 excel-linker regression test.

w50-media-register (sole Makefile owner, FLEET_WAVE50, succeeding terminal
w47-audio-registration). The other four registered lanes of this wave reuse
their own committed portable runners verbatim; this recipe exists for the one
registered lane that has none:

    excel-linkers  tests/astra_wave47/excel_linker_test.c

over the EXACT two-source closure published in docs/fleet/W47_EXCEL_LINKERS.md
(native W47 authored regression; W45 compiler test and W46 review test stay in
their own accepted lanes, unchanged):

    runtime/src/excel_compile.c + runtime/include/d2r/excel_compile.h

The closure is self-contained (C11 stdlib only): no SDL3, no pkg-config, no
pthread/libm. The single external dependency is the compiler named by --cc;
a missing one fails with DEPENDENCY_MISSING and exit 2 — never a silent skip,
never an install. A missing source fails with MISSING_SOURCES, also exit 2.

Every run freezes all inputs (test + source + every project header under
runtime/include) into a unique directory under build/w50-media-register/ and
compiles from that frozen copy, so concurrent fleet edits cannot mix
revisions; LIVE_DRIFT reports any input that changed during the run
(expected: []). One nice-10 compiler at a time; compile bounded to 180s, the
binary bounded to 25s. The --sanitize twin carries the repo ASan/UBSan
convention with leak detection, matching the W47_EXCEL_LINKERS portable rerun
(gcc -O2 default lane; sanitizer lane -O1 -g plus ASan/UBSan).

    python3 tests/glm_wave50/media_recipe.py --test excel-linkers --cc gcc
    python3 tests/glm_wave50/media_recipe.py --test excel-linkers --cc clang --sanitize
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_ROOT = Path(os.environ.get("D2R_MEDIA_RECIPE_OUT")
                or ROOT / "build/w50-media-register").resolve()

TESTS = {
    "excel-linkers": "tests/astra_wave47/excel_linker_test.c",
}
# The exact W47_EXCEL_LINKERS published closure — nothing added, nothing
# replaced (the header is picked up from the frozen runtime/include copy).
SOURCES = ["runtime/src/excel_compile.c"]
HEADER_DIRS = ["runtime/include"]
CFLAGS = ["-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror"]
SANITIZER_CFLAGS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-fno-omit-frame-pointer"]
COMPILE_TIMEOUT = 180
RUN_TIMEOUT = 25


def probe_cc(cc: str) -> tuple[bool, str]:
    """(ready, evidence) for the single external dependency: the compiler."""
    parts = shlex.split(cc)
    if not parts:
        return False, "empty --cc command"
    if shutil.which(parts[0]) is None:
        return False, "compiler %r not found on PATH" % parts[0]
    return True, parts[0]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test", required=True, choices=sorted(TESTS),
                        help="which committed focused closure to build and run")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"),
                        help="compiler command (one nice-10 compiler at a time)")
    parser.add_argument("--sanitize", action="store_true",
                        help="ASan/UBSan twin with leak detection")
    args = parser.parse_args()

    ready, evidence = probe_cc(args.cc)
    print("CC-%s (%s)" % ("READY" if ready else "MISSING", evidence),
          file=sys.stderr)
    if not ready:
        print("DEPENDENCY_MISSING: %s — do not install; the focused "
              "excel-linkers registration cannot run honestly without its "
              "compiler" % evidence, file=sys.stderr)
        return 2

    test = TESTS[args.test]
    missing = [p for p in (test, *SOURCES) if not (ROOT / p).is_file()]
    if missing:
        print("MISSING_SOURCES: %s" % ", ".join(missing), file=sys.stderr)
        return 2

    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    run = Path(os.path.join(str(OUT_ROOT), "run-%d" % time.time_ns()))
    (run / "source").mkdir(parents=True)
    print("RUN=%s" % run, flush=True)

    # Freeze every compilation input; compile from the frozen copy only.
    inputs = {test, *SOURCES}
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
        json.dumps({"generator": "tests/glm_wave50/media_recipe.py",
                    "lane": "w50-media-register", "test": test,
                    "sources": SOURCES, "sanitize": args.sanitize,
                    "inputs": manifest}, indent=1) + "\n")

    cflags = list(CFLAGS)
    if args.sanitize:
        # Repo sanitizer convention (ASan/UBSan, leak-checked); keeps the
        # W47 sanitizer lane's -O1 -g profile instead of the -O2 default.
        cflags = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                  *SANITIZER_CFLAGS]
    binary = "linkers" + ("-san" if args.sanitize else "")
    cmd = ["nice", "-n", "10"] + shlex.split(args.cc) + cflags + [
        "-Iruntime/include", test, *SOURCES,
        "-o", str(run / binary)]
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
                           str(run / binary)],
                          env=env, cwd=run / "source",
                          timeout=RUN_TIMEOUT + 15,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True)
    (run / ("run" + ("-san" if args.sanitize else "") + ".log")).write_text(
        done.stdout)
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
