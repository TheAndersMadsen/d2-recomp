"""Isolated GCC/Clang normal/sanitized DC6 test verification (w18-dc6-fixtures).

The canonical `make runtime` dc6 build lands in the shared `build/` tree, so
concurrent fleet agents can race on the same binary paths, and nothing records
which source bytes produced a passing run. This runner packages the existing
DC6 focused suite (runtime/src/dc6_test.c) into a fully isolated, reproducible
verification instead:

- Frozen inputs: every file the Makefile generic `%_test` rule consumes for
  dc6 (runtime/src/dc6_test.c, runtime/src/dc6.c, runtime/src/address_space.c,
  every runtime/include/d2r/*.h) is copied into the run dir and sha256-hashed
  BEFORE the build; the copies are what gets compiled, and all inputs are
  re-hashed after the run — any concurrent edit underneath fails the run.
- Unique outputs: every run builds and executes in its own fresh directory
  `build/w18-dc6-fixtures/run-<UTC timestamp>-<pid>/`, one private cwd per
  config. Concurrent runs cannot race on shared artifacts and no shared
  `build/` path is touched.
- Manifest: `manifest.json` in the run dir records compiler versions, exact
  command lines, per-config build/run results, binary hashes, input hashes,
  drift and an overall verdict. `latest.json` in the parent dir points at the
  newest run.

Configs (built serially — one compiler at a time — all under `nice -n 10`,
per fleet rules): gcc/clang x normal(-O2)/sanitize(-O1 ASan+UBSan), all at
-std=c11 -Wall -Wextra -Werror. Sanitized runs use the exact Makefile
runtime-sanitize flags and env (detect_leaks=1, halt_on_error=1).

Precise coverage: the suite's authored checks are pinned by their exact PASS
lines (six `dc6: ...` checks + the final `runtime dc6: PASS`). A config only
passes when every pinned line was printed; a missing or extra check line is a
failure, so an upstream test change cannot silently pass against stale docs.

Binary distinctness is a hard requirement: gcc-built and clang-built binaries
must have different sha256 (two identical "passing" binaries would mean the
second toolchain was never actually exercised); normal vs sanitized must
differ as well.

Real-asset smoke: `--smoke FILE.dc6 PAL.dat` additionally runs the suite's
existing `build/dc6_test <dc6> <pal> <out.ppm>` mode (one file, explicit
paths) with the PPM written into the private run dir. The decoded index-buffer
FNV-1a hash must be identical across all four configs. Default is no smoke:
no extracted DC6/palette pair exists in this tree, nothing is downloaded, and
no binary asset is published (all outputs stay under gitignored build/).

This runner never edits decoder or test sources and makes no claim about
actual game sprite rendering: the smoke path was not exercised here (see
docs/fleet/DC6_VERIFICATION.md).

Usage:
    python3 tests/astra_wave18/dc6_verify.py
    python3 tests/astra_wave18/dc6_verify.py --run-id myrun
    python3 tests/astra_wave18/dc6_verify.py --smoke FILE.dc6 PAL.dat

Exit codes: 0 verdict PASS, 1 verdict FAIL, 2 environment/usage error.
Python stdlib only.
"""
import argparse
import datetime
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUT = REPO_ROOT / "build" / "w18-dc6-fixtures"

# Exactly what the Makefile generic rule consumes for $(BUILD_DIR)/dc6_test:
#   runtime/src/dc6_test.c $(wildcard runtime/src/dc6*.c)
#   runtime/src/address_space.c $(DEPS_dc6 -> empty)
#   $(wildcard runtime/include/d2r/*.h)
RUNTIME_INPUTS = [
    "runtime/src/dc6_test.c",
    "runtime/src/dc6.c",
    "runtime/src/address_space.c",
]
HEADER_GLOB = "runtime/include/d2r/*.h"

# Pinned authored checks (exact output lines of runtime/src/dc6_test.c).
EXPECTED_CHECKS = [
    "dc6: basic decode exact",
    "dc6: shared frame pointer decodes through both entries",
    "dc6: flipped (top-down) storage decodes exact",
    "dc6: row boundaries, transparent runs, output guards and negative errors exact",
    "dc6: two directions, reordered pointers, signed extrema and output reuse exact",
    "dc6: malformed input (truncation+garble at every byte) handled",
]
EXPECTED_FINAL = "runtime dc6: PASS"

BASE_FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
# Mirror Makefile SANITIZE_FLAGS byte for byte.
SANITIZE_FLAGS = [
    "-O1", "-fno-omit-frame-pointer",
    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
]
SANITIZE_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1",
}
RUN_TIMEOUT_S = 600


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def cc_version(cc: str) -> str:
    try:
        out = subprocess.run([cc, "--version"], capture_output=True, text=True,
                             timeout=30)
        return (out.stdout or out.stderr).splitlines()[0].strip()
    except Exception as exc:  # missing compiler etc.
        return f"unavailable: {exc}"


def freeze_inputs(run_dir: Path) -> dict:
    """Copy every input into run_dir/frozen and hash the frozen copies."""
    frozen_root = run_dir / "frozen"
    inputs = []
    rels = list(RUNTIME_INPUTS) + sorted(
        str(p.relative_to(REPO_ROOT))
        for p in REPO_ROOT.glob(HEADER_GLOB))
    for rel in rels:
        src = REPO_ROOT / rel
        dst = frozen_root / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        os.chmod(dst, 0o444)  # frozen: read-only for the rest of the run
        inputs.append({
            "path": rel,
            "frozen": str(dst.relative_to(run_dir)),
            "sha256": sha256(dst),
            "bytes": dst.stat().st_size,
        })
    return {"frozen_root": "frozen", "inputs": inputs}


def refreeze_check(run_dir: Path, manifest_inputs: list) -> list:
    """Re-hash frozen + live inputs after the run; report any drift."""
    drift = []
    for entry in manifest_inputs:
        frozen = run_dir / entry["frozen"]
        live = REPO_ROOT / entry["path"]
        if sha256(frozen) != entry["sha256"]:
            drift.append({"path": entry["path"], "what": "frozen copy changed"})
        if sha256(live) != entry["sha256"]:
            drift.append({"path": entry["path"],
                          "what": "live tree changed during run"})
    return drift


def build_config(run_dir: Path, cc: str, mode: str, inputs) -> dict:
    """Compile one config from the frozen copies; return its result record."""
    cfg_dir = run_dir / f"{cc}-{mode}"
    cfg_dir.mkdir(parents=True, exist_ok=True)
    flags = BASE_FLAGS + (["-O2"] if mode == "normal" else SANITIZE_FLAGS)
    binary = cfg_dir / "dc6_test"
    argv = ([cc] + flags
            + ["-I", str((run_dir / "frozen" / "runtime" / "include"))]
            + ["-o", str(binary)]
            + [str(run_dir / i["frozen"]) for i in RUNTIME_INPUTS_RECORD])
    started = time.monotonic()
    proc = subprocess.run(argv, capture_output=True, text=True,
                          timeout=RUN_TIMEOUT_S)
    record = {
        "config": f"{cc}-{mode}",
        "compiler": cc,
        "mode": mode,
        "compile_argv": argv,
        "compile_returncode": proc.returncode,
        "compile_stderr": proc.stderr[-4000:],
        "binary_sha256": sha256(binary) if binary.exists() else None,
        "dir": str(cfg_dir.relative_to(run_dir)),
        "wall_seconds": round(time.monotonic() - started, 3),
    }
    record["built"] = proc.returncode == 0 and binary.exists()
    return record


def run_config(run_dir: Path, rec: dict, smoke=None) -> dict:
    """Run one built config in its private cwd; pin coverage lines."""
    cfg_dir = run_dir / rec["dir"]
    binary = cfg_dir / "dc6_test"
    argv = [str(binary)]
    smoke_note = None
    if smoke:
        ppm = cfg_dir / "smoke_frame.ppm"
        argv += [str(Path(smoke[0]).resolve()), str(Path(smoke[1]).resolve()),
                 str(ppm)]
        smoke_note = str(ppm.relative_to(run_dir))
    env = dict(os.environ)
    if rec["mode"] == "sanitize":
        env.update(SANITIZE_ENV)
    started = time.monotonic()
    try:
        proc = subprocess.run(argv, capture_output=True, text=True, cwd=cfg_dir,
                              env=env, timeout=RUN_TIMEOUT_S)
        out, err, rc = proc.stdout, proc.stderr, proc.returncode
        timed_out = False
    except subprocess.TimeoutExpired as exc:
        out, err, rc = exc.stdout or "", exc.stderr or "", -1
        timed_out = True
    rec["run_argv"] = argv
    rec["run_returncode"] = rc
    rec["run_timed_out"] = timed_out
    rec["run_stderr_tail"] = (err or "")[-4000:]
    rec["wall_seconds"] = round(rec["wall_seconds"]
                                + time.monotonic() - started, 3)
    lines = [ln.strip() for ln in out.splitlines() if ln.strip()]
    rec["run_stdout"] = lines
    found = [ln for ln in lines if ln.startswith("dc6: ")]
    missing = [ln for ln in EXPECTED_CHECKS if ln not in found]
    extra = [ln for ln in found if ln not in EXPECTED_CHECKS
             and ln != EXPECTED_FINAL]
    rec["coverage_found"] = found
    rec["coverage_missing"] = missing
    rec["coverage_unexpected"] = extra
    rec["final_line"] = EXPECTED_FINAL in lines
    if smoke:
        smoke_lines = [ln for ln in lines if ln.startswith("smoke dc6 ")]
        rec["smoke_output"] = smoke_note
        rec["smoke_lines"] = smoke_lines
        rec["smoke_idxhash"] = (smoke_lines[0].rsplit("idxhash=", 1)[-1]
                                if smoke_lines else None)
    rec["pass"] = (rec["built"] and rc == 0 and not timed_out
                   and not missing and not extra and rec["final_line"]
                   and (not smoke or (rec.get("smoke_lines")
                                      and rec["smoke_idxhash"])))
    return rec


RUNTIME_INPUTS_RECORD = None  # set in main(): frozen-input records, in link order


def main() -> int:
    global RUNTIME_INPUTS_RECORD
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--run-id", default=None,
                    help="override the unique per-run directory suffix")
    ap.add_argument("--smoke", nargs=2, metavar=("FILE.DC6", "PAL.DAT"),
                    default=None,
                    help="optionally also run the single-file real-asset "
                         "smoke mode (paths used read-only; PPM lands in "
                         "the private run dir)")
    args = ap.parse_args()

    for tool in ("gcc", "clang"):
        if shutil.which(tool) is None:
            print(f"environment error: {tool} not found", file=sys.stderr)
            return 2
    for rel in RUNTIME_INPUTS:
        if not (REPO_ROOT / rel).is_file():
            print(f"environment error: missing input {rel}", file=sys.stderr)
            return 2
    if args.smoke and not all(Path(p).is_file() for p in args.smoke):
        print(f"environment error: smoke inputs missing: {args.smoke}",
              file=sys.stderr)
        return 2

    try:
        os.nice(10)  # fleet rule: be nice to concurrent agents
    except OSError:
        pass

    out_root = DEFAULT_OUT
    out_root.mkdir(parents=True, exist_ok=True)
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    run_id = args.run_id or f"run-{stamp}-p{os.getpid()}"
    run_dir = out_root / run_id
    if run_dir.exists():
        print(f"environment error: run dir already exists: {run_dir}",
              file=sys.stderr)
        return 2
    run_dir.mkdir(parents=True)

    head = None
    try:
        head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=REPO_ROOT,
                              capture_output=True, text=True,
                              timeout=30).stdout.strip() or None
    except Exception:
        pass

    frozen = freeze_inputs(run_dir)
    RUNTIME_INPUTS_RECORD = [
        e for rel in RUNTIME_INPUTS
        for e in frozen["inputs"] if e["path"] == rel]

    manifest = {
        "runner": "tests/astra_wave18/dc6_verify.py",
        "run_id": run_id,
        "run_dir": str(run_dir),
        "started_utc": stamp,
        "finished_utc": None,
        "git_head": head,
        "host": {"platform": platform.platform(),
                 "machine": platform.machine(),
                 "python": platform.python_version(),
                 "nice": 10},
        "compilers": {cc: cc_version(cc) for cc in ("gcc", "clang")},
        "expected_checks": EXPECTED_CHECKS,
        "expected_final": EXPECTED_FINAL,
        "inputs": frozen["inputs"],
        "smoke_requested": bool(args.smoke),
        "configs": [],
        "drift_after_run": None,
        "verdict": None,
    }
    print(f"[dc6_verify] run dir: {run_dir}")
    for entry in frozen["inputs"]:
        print(f"[dc6_verify] frozen {entry['path']} "
              f"sha256={entry['sha256'][:16]}... ({entry['bytes']} B)")

    # Serial configs: one compiler at a time, both modes before switching.
    for cc in ("gcc", "clang"):
        for mode in ("normal", "sanitize"):
            print(f"[dc6_verify] building {cc} {mode} ...")
            rec = build_config(run_dir, cc, mode, frozen)
            if rec["built"]:
                print(f"[dc6_verify] running  {cc} {mode} ...")
                rec = run_config(run_dir, rec, smoke=args.smoke)
                print(f"[dc6_verify] {'PASS' if rec['pass'] else 'FAIL'} "
                      f"{cc}-{mode} rc={rec['run_returncode']} "
                      f"checks={len(rec['coverage_found'])}/"
                      f"{len(EXPECTED_CHECKS)} "
                      f"({rec['wall_seconds']}s)")
            else:
                rec.update({"run_returncode": None, "pass": False})
                print(f"[dc6_verify] FAIL {cc}-{mode} build rc="
                      f"{rec['compile_returncode']}")
            manifest["configs"].append(rec)

    # Hard requirement: the four binaries must actually be four binaries.
    hashes = [c["binary_sha256"] for c in manifest["configs"] if c["built"]]
    distinct = len(hashes) == len(set(hashes))
    manifest["binaries_distinct"] = distinct

    smoke_hashes = {c["config"]: c.get("smoke_idxhash")
                    for c in manifest["configs"] if c.get("smoke_idxhash")}
    smoke_consistent = (not args.smoke
                        or (len(smoke_hashes) == len(manifest["configs"])
                            and len(set(smoke_hashes.values())) == 1))
    manifest["smoke_idxhashes"] = smoke_hashes
    manifest["smoke_consistent"] = smoke_consistent

    manifest["drift_after_run"] = refreeze_check(run_dir, frozen["inputs"])
    all_pass = (all(c["pass"] for c in manifest["configs"])
                and distinct and smoke_consistent
                and not manifest["drift_after_run"])
    manifest["verdict"] = "PASS" if all_pass else "FAIL"
    manifest["finished_utc"] = datetime.datetime.now(
        datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")

    (run_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n")
    (out_root / "latest.json").write_text(
        json.dumps({"latest_run": str(run_dir),
                    "verdict": manifest["verdict"],
                    "finished_utc": manifest["finished_utc"]}, indent=2) + "\n")

    print(f"[dc6_verify] binaries distinct: {distinct}")
    if args.smoke:
        print(f"[dc6_verify] smoke idxhashes: {smoke_hashes} "
              f"consistent={smoke_consistent}")
    if manifest["drift_after_run"]:
        print(f"[dc6_verify] DRIFT: {manifest['drift_after_run']}")
    print(f"[dc6_verify] VERDICT {manifest['verdict']} "
          f"({len(manifest['configs'])} configs, "
          f"coverage pinned at {len(EXPECTED_CHECKS)} checks)")
    return 0 if all_pass else 1


if __name__ == "__main__":
    sys.exit(main())
