#!/usr/bin/env python3
"""dt1_recipe.py — w47-dt1-recipe portable focused recipe (W47_DT1_RECIPE.md).

Runs the completed w46-dt1_shared lane's source-only test
tests/astra_wave46/dt1_shared_test.c directly from the current worktree,
replacing its pruned-build private verifier
(build/w46-dt1_shared/.../verify.py, see docs/fleet/W46_DT1_SHARED.md) with a
recipe that needs no ignored build tree and no game assets by default:

  * asset-free default: the authored in-file fixture only (no arguments to the
    test binary); it needs no pruned build/ evidence and no priv/ or
    build/glm2-asset-sweep bytes, and honestly prints the test's own
    "real: NOT RUN" line — real coverage is never claimed without samples;
  * actual compilers: every run builds and runs the real test binary three
    times, sequentially (one nice-10 compiler at a time), each into its own
    subdirectory of a unique run dir under build/w47-dt1-recipe/ —
    gcc, clang, and clang with ASan+UBSan (repo sanitizer convention:
    -fno-sanitize-recover=all, detect_leaks=1, halt_on_error=1);
  * explicit opt-in real samples: --sample PATH (repeatable) passes real DT1
    files to the test binary exactly as in the W46 verify command. Samples
    must exist — a missing path is a hard error, never a silent skip. When
    samples are given, every variant's stdout must be byte-identical
    (canvas/count drift check, as in W46);
  * explicit opt-in W46 baseline: --baseline DIR (the frozen pre-metadata
    tree layout used by W46, e.g. build/w46-dt1_shared/<run>/baseline)
    additionally compiles the current test with -DDT1_SHARED_BASELINE
    against DIR's runtime/src/dt1.c + runtime/include/d2r/dt1.h and requires
    identical stdout (canvas/count drift=0). Omitted by default; the recipe
    never pretends the baseline ran when it did not;
  * drift label: the W46 frozen SHA256 of the three tracked inputs is
    embedded below and compared every run. Drift is reported as DRIFT lines
    and recorded in manifest.json — informational, because concurrent wave-47
    owners legitimately move these files; this recipe certifies its own run's
    recorded hashes, never HEAD;
  * evidence, no bulk: expanded commands, rc, stdout/stderr (commands.json,
    written incrementally), per-variant build/run logs, input SHA256s
    (manifest.json). Test binaries are removed at the end unless
    D2R_KEEP_SCRATCH=1. No Makefile, runner or production edits; the Make
    target is a proposal in the report only.

Default:    python3 tests/glm_wave47/dt1_recipe.py
Samples:    python3 tests/glm_wave47/dt1_recipe.py \
              --sample <real v4.1 file>.dt1 --sample <control>.dt1
Baseline:   python3 tests/glm_wave47/dt1_recipe.py \
              --baseline build/w46-dt1_shared/<run>/baseline
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TEST = "tests/astra_wave46/dt1_shared_test.c"
SRC = "runtime/src/dt1.c"
HDR = "runtime/include/d2r/dt1.h"
INPUTS = (SRC, HDR, TEST)
OUT_ROOT = ROOT / "build" / "w47-dt1-recipe"

CFLAGS = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror"]
SAN_CFLAGS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
              "-fno-omit-frame-pointer"]
COMPILE_TIMEOUT = 300
RUN_TIMEOUT = 120
AUTHORED_PASS = ("authored: populated/partial/exhausted/zero-declared "
                 "and v7.6 PASS")
REAL_NOT_RUN = "real: NOT RUN (supply private asset paths)"

# W46_DT1_SHARED.md "Frozen current SHA256" (2026-10-08). Informational drift
# label only: concurrent owners may legitimately move these tracked files.
W46_FROZEN_SHA256 = {
    SRC: "1ac99ebd6803d71a22c46ae84dae3435e1119ebb677ef41a7db7560bfb448a0f",
    HDR: "281eee1c2d70dccdce6e8ad89c502c06d9e98feb1a8913350dde97a167106f74",
    TEST: "156bf1114bffdbfcfae8bd9a9a8661926cbcf84578f25d14b46a26e32da7325d",
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


class Run:
    """One recipe run: unique dir, incremental evidence, strict failures."""

    def __init__(self) -> None:
        OUT_ROOT.mkdir(parents=True, exist_ok=True)
        self.dir = OUT_ROOT / (
            "run-" + time.strftime("%Y%m%d-%H%M%S") + "-" + uuid.uuid4().hex[:8])
        self.dir.mkdir()
        self.commands: list[dict] = []

    def record(self, entry: dict) -> None:
        self.commands.append(entry)
        (self.dir / "commands.json").write_text(
            json.dumps(self.commands, indent=1) + "\n")

    def spawn(self, cmd: list[str], log_name: str, timeout: int,
              env: dict | None = None) -> str:
        cmd = [str(c) for c in cmd]
        proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True,
                              timeout=timeout,
                              env={**os.environ, **(env or {})})
        log = self.dir / log_name
        log.write_text("$ " + " ".join(cmd) + "\n"
                       + proc.stdout + ("\n[stderr]\n" + proc.stderr
                                        if proc.stderr else ""))
        self.record({"command": cmd, "rc": proc.returncode,
                     "stdout_file": log.relative_to(ROOT).as_posix(),
                     "stdout": proc.stdout, "stderr": proc.stderr})
        if proc.returncode != 0:
            print(proc.stdout, file=sys.stderr)
            print(proc.stderr, file=sys.stderr)
            raise SystemExit("FAIL rc=%d: %s" % (proc.returncode, " ".join(cmd)))
        return proc.stdout

    def variant(self, name: str, cc: str, base_inc: Path, src: Path,
                extra: list[str], args: list[str], env: dict | None) -> str:
        """Compile and run one variant in its own subdirectory. Sequential."""
        sub = self.dir / name
        sub.mkdir()
        binary = sub / ("dt1_shared_" + name)
        self.spawn(["nice", "-n", "10", cc, *CFLAGS, *extra,
                    "-I" + str(base_inc), ROOT / TEST, src, "-o", binary],
                   name + "/build.log", COMPILE_TIMEOUT)
        return self.spawn(["nice", "-n", "10", binary, *args],
                          name + "/run.log", RUN_TIMEOUT, env)


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--sample", action="append", default=[], metavar="PATH",
                   help="real DT1 file passed to the test binary "
                        "(repeatable; explicit opt-in, never auto-discovered)")
    p.add_argument("--baseline", type=Path, default=None, metavar="DIR",
                   help="frozen W46 pre-metadata tree (runtime/include, "
                        "runtime/src/dt1.c); adds the -DDT1_SHARED_BASELINE "
                        "drift variant")
    return p.parse_args()


def main() -> int:
    args = parse_args()
    for name in INPUTS:
        if not (ROOT / name).is_file():
            raise SystemExit("FAIL missing tracked input: " + name)
    samples = []
    for raw in args.sample:
        path = Path(raw)
        if not path.is_file():
            raise SystemExit("FAIL --sample does not exist (no silent skip): "
                             + raw)
        samples.append(path)

    run = Run()
    env_san = {"ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
               "UBSAN_OPTIONS": "halt_on_error=1"}
    outputs = {}
    # Three actual compiler runs, each with its own output subdirectory.
    for name, cc, extra, env in [
            ("gcc", "gcc", [], None),
            ("clang", "clang", [], None),
            ("clang-san", "clang", SAN_CFLAGS, env_san)]:
        outputs[name] = run.variant(name, cc, ROOT / "runtime/include",
                                    ROOT / SRC, extra,
                                    [str(s) for s in samples], env)
        state = ("authored+" + str(len(samples)) + " sample(s)"
                 if samples else "authored")
        assert AUTHORED_PASS in outputs[name], name + ": authored fixture line"
        print("%s (%s): PASS" % (name, state))
    if len(set(outputs.values())) != 1:
        for name, text in outputs.items():
            (run.dir / (name + ".drift.txt")).write_text(text)
        raise SystemExit("FAIL canvas/count drift between compiler variants")
    if samples:
        print("samples: %d file(s), outputs byte-identical across "
              "gcc/clang/clang-san" % len(samples))
    else:
        assert REAL_NOT_RUN in outputs["gcc"]
        print("real: NOT RUN by default (explicit --sample only); authored "
              "coverage real, real-asset coverage NOT claimed")

    if args.baseline:
        base = args.baseline.resolve()
        for needed in (base / SRC, base / HDR):
            if not needed.is_file():
                raise SystemExit("FAIL --baseline tree lacks " + str(needed)
                                 + " (expected the W46 frozen layout)")
        outputs["baseline-gcc"] = run.variant(
            "baseline-gcc", "gcc", base / "runtime/include", base / SRC,
            ["-DDT1_SHARED_BASELINE"], [str(s) for s in samples], None)
        assert AUTHORED_PASS in outputs["baseline-gcc"]
        if outputs["baseline-gcc"] != outputs["gcc"]:
            raise SystemExit("FAIL canvas/count drift vs W46 baseline")
        print("baseline vs W46 frozen pre-metadata dt1: PASS; "
              "canvas/count drift=0")

    drift = [n for n, h in W46_FROZEN_SHA256.items()
             if sha256(ROOT / n) != h]
    for name in drift:
        print("DRIFT " + name + " vs W46 frozen manifest (informational)")
    if not drift:
        print("DRIFT none — worktree inputs match the W46 frozen SHA256")

    manifest = {
        "generator": "tests/glm_wave47/dt1_recipe.py",
        "lane": "w47-dt1-recipe",
        "inputs": {name: sha256(ROOT / name) for name in INPUTS},
        "w46_frozen_sha256": W46_FROZEN_SHA256,
        "drift": drift,
        "samples": {str(s): sha256(s) for s in samples},
        "baseline": str(args.baseline) if args.baseline else None,
        "variants": list(outputs),
        "commands": str((run.dir / "commands.json").relative_to(ROOT)),
    }
    (run.dir / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    if not os.environ.get("D2R_KEEP_SCRATCH"):
        for binary in run.dir.rglob("dt1_shared_*"):
            if binary.is_file():
                binary.unlink()
    print("w47-dt1-recipe: PASS (%s)" % ", ".join(manifest["variants"]))
    print("EVIDENCE " + run.dir.relative_to(ROOT).as_posix())
    return 0


if __name__ == "__main__":
    sys.exit(main())
