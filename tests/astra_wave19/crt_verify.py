#!/usr/bin/env python3
"""w19-crt-regression: rerun the focused w16 CRT routing proof after the w18
FISTTP emitter additions (w19 fleet task).

The upstream focused suite `tools/recomp/test_pcodelift_crt.py` already
self-freezes its inputs and compiles GCC and Clang serially, but its default
evidence parent directory is `build/w16-crt-routing/` (another agent's path)
and nothing pins the published route-contract PASS lines. This runner packages
that exact suite into an isolated, reproducible verification owned by w19:

- Frozen inputs: the suite's full INPUTS closure (emitter `pcodelift.py`,
  `crt_match.py`, `pe.py`, the suite itself, `cpu`/`address_space`/`crt_native`
  runtime sources and headers, and the two `metadata/crt/` tables) is copied
  into `run/snapshot/` and sha256-hashed BEFORE the run; the copies are what
  execute (the frozen child resolves every repo path against the snapshot
  root). All inputs are re-hashed after the run — a concurrent w19-fisttp-decoded
  emitter write under the live tree fails the run as `live_dependency_drift`.
- Unique outputs: every run executes in its own fresh directory
  `build/w19-crt-regression/run-<UTC timestamp>-<pid>/`; the shared
  `build/w16-crt-routing/` path is never touched. GCC and Clang each produce
  separate artifacts (`{whole,chunk}-{gcc,clang}` executables plus
  `{mode}-{cc}-{build,run}.log`), compiled serially — one compiler at a time —
  at `-std=c11 -O1 -Wall -Wextra -Werror -fsanitize=undefined` under `nice -n 10`.
- Pinned contracts: a run only passes when the published lines appear exactly:
  the `CRT gates: PASS (...)` line and, for each compiler, the whole and chunk
  `CRT routing: PASS (16 authored routes; ...)` lines. The 16 authored routes
  exercise the inherited w16 contracts: direct call, indirect CALLIND, BRANCH
  and BRANCHIND tail calls, `d2r_dispatch` service fallback, alternate-entry
  bypass, exported `l_X` original bodies, unsupported-%f fallback to the
  original body, native-%d acceptance, and disabled bsearch non-routing.
- Binary distinctness: the gcc-built and clang-built executables must have
  different sha256 — two identical "passing" binaries would mean the second
  toolchain was never actually exercised.
- Manifest: `manifest.json` records toolchain versions, exact child argv,
  input hashes, drift, per-artifact evidence sha256 and an overall verdict.
  `latest.json` in the parent dir points at the newest run.

No lifter/runtime source is edited, no broad suite is run, and no default
enablement, canonical build, or game-execution claim is made: this is the
authored-fixture CRT routing proof only.

Usage:
    python3 tests/astra_wave19/crt_verify.py
    python3 tests/astra_wave19/crt_verify.py --run-id myrun

Exit codes: 0 verdict PASS, 1 verdict FAIL, 2 environment/contract error.
Python stdlib only.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = ROOT / "tools/recomp/test_pcodelift_crt.py"
EVIDENCE_PARENT = ROOT / "build/w19-crt-regression"

# The w16-crt-routing published closure (test_pcodelift_crt.INPUTS). The live
# module's list must still match exactly, otherwise the contract changed and
# this runner refuses to guess the new closure (exit 2).
EXPECTED_INPUTS = [
    "tools/recomp/pcodelift.py",
    "tools/recomp/crt_match.py",
    "tools/recomp/pe.py",
    "tools/recomp/test_pcodelift_crt.py",
    "runtime/src/cpu.c",
    "runtime/src/address_space.c",
    "runtime/src/crt_native.c",
    "runtime/include/d2r/cpu.h",
    "runtime/include/d2r/address_space.h",
    "runtime/include/d2r/crt_native.h",
    "runtime/include/d2r/fp80.h",
    "metadata/crt/overrides.json",
    "metadata/crt/crt_functions.toml",
]

GATES_LINE = ("CRT gates: PASS (identity, base, architecture, ABI, metadata, "
              "service, fallback, selection)")
ROUTING_LINE = "CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)"


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def live_inputs():
    """Read the live suite's INPUTS list without writing any bytecode cache."""
    sys.dont_write_bytecode = True
    import importlib.util
    spec = importlib.util.spec_from_file_location("w19_crt_live_suite", TEST)
    if spec is None or spec.loader is None:
        raise EnvironmentError(f"cannot load {TEST}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return list(module.INPUTS)


def first_line(argv):
    run = subprocess.run(argv, text=True, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    return run.stdout.strip().splitlines()[0] if run.stdout.strip() else ""


def tool_versions():
    versions = {}
    for cc in ("gcc", "clang"):
        line = first_line([cc, "--version"])
        if not line:
            raise EnvironmentError(f"{cc} not usable")
        versions[cc] = line
    return versions


def pinned_lines(text):
    """Exact published PASS lines that must all appear, per compiler."""
    expected = [("gates", GATES_LINE)]
    for cc in ("gcc", "clang"):
        for mode in ("whole", "chunk"):
            expected.append((f"{cc}-{mode}", f"{cc} {mode} {ROUTING_LINE}"))
    return {name: (line in text) for name, line in expected}


def tree_hashes(base):
    entries = {}
    for path in sorted(base.rglob("*")):
        if path.is_file() and path.name != "manifest.json":
            entries[str(path.relative_to(base))] = sha256_file(path)
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--run-id", help="explicit unique run directory name")
    args = parser.parse_args()

    if not TEST.is_file():
        raise SystemExit(f"missing focused suite: {TEST}")
    inputs = live_inputs()
    if sorted(inputs) != sorted(EXPECTED_INPUTS):
        print("INPUTS contract changed since the w16 baseline:", file=sys.stderr)
        print(f"  expected {sorted(EXPECTED_INPUTS)}", file=sys.stderr)
        print(f"  live     {sorted(inputs)}", file=sys.stderr)
        raise SystemExit(2)
    missing = [name for name in inputs if not (ROOT / name).is_file()]
    if missing:
        raise SystemExit(f"missing inputs: {missing}")

    EVIDENCE_PARENT.mkdir(parents=True, exist_ok=True)
    run_id = args.run_id or "run-%s-%d" % (
        datetime.datetime.now(datetime.timezone.utc)
        .strftime("%Y%m%dT%H%M%SZ"), os.getpid())
    run = EVIDENCE_PARENT / run_id
    if run.exists():
        raise SystemExit(f"run directory already exists: {run}")
    run.mkdir(parents=True)

    # Freeze the exact dependency closure before anything executes.
    snapshot = run / "snapshot"
    hashes = {}
    for name in inputs:
        data = (ROOT / name).read_bytes()
        hashes[name] = hashlib.sha256(data).hexdigest()
        dest = snapshot / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (run / "input-hashes.json").write_text(json.dumps(hashes, indent=2) + "\n")

    versions = tool_versions()
    child = snapshot / "tools/recomp/test_pcodelift_crt.py"
    # The frozen child resolves ROOT against the snapshot and compiles both
    # toolchains serially (nice -n 10, per-compiler artifacts) inside `run`.
    cmd = [sys.executable, str(child), "--frozen", str(run)]
    environment = {**os.environ, "PYTHONDONTWRITEBYTECODE": "1"}
    proc = subprocess.run(cmd, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, env=environment, cwd=run)
    (run / "verify.log").write_text(proc.stdout)
    print(proc.stdout, end="")

    drift = sorted(name for name, digest in hashes.items()
                   if sha256_file(ROOT / name) != digest)

    executables = {key: sha256_file(run / key) for key in
                   ("whole-gcc", "whole-clang", "chunk-gcc", "chunk-clang")
                   if (run / key).is_file()}
    lines = pinned_lines(proc.stdout)
    checks = {
        "child_exit_zero": proc.returncode == 0,
        "live_dependency_drift_empty": not drift,
        "pinned_pass_lines": all(lines.values()),
        "four_executables_built": len(executables) == 4,
        "gcc_clang_binaries_differ": len(executables) == 4 and
        executables["whole-gcc"] != executables["whole-clang"] and
        executables["chunk-gcc"] != executables["chunk-clang"],
    }
    verdict = "PASS" if all(checks.values()) else "FAIL"

    manifest = {
        "runner": "tests/astra_wave19/crt_verify.py",
        "run_id": run_id,
        "utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "verdict": verdict,
        "checks": checks,
        "pinned_lines": lines,
        "child_command": cmd,
        "child_returncode": proc.returncode,
        "python": platform.python_version(),
        "toolchains": versions,
        "input_sha256": hashes,
        "live_dependency_drift": drift,
        "executable_sha256": executables,
        "evidence_sha256": tree_hashes(run),
    }
    (run / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    (EVIDENCE_PARENT / "latest.json").write_text(
        json.dumps({"latest": run_id, "verdict": verdict}, indent=2) + "\n")

    print("checks:", json.dumps(checks))
    print("live_dependency_drift:", drift)
    print("Evidence:", run)
    print("verdict:", verdict)
    raise SystemExit(0 if verdict == "PASS" else 1)


if __name__ == "__main__":
    try:
        main()
    except EnvironmentError as error:
        print(f"environment error: {error}", file=sys.stderr)
        raise SystemExit(2)
