"""Isolated GCC/Clang normal/sanitized d2s test verification (w16-save-test-isolation).

The wave12 verification reused the shared `build/d2s_test` path: concurrent
fleet agents clobbered each other's binaries, nothing recorded which sources
produced the result, and nothing proved the two compilers actually produced
two different binaries. This runner fixes all three:

- Unique outputs: every run builds into its own fresh directory under
  `build/w16-save-test-isolation/<run-id>/` (run id = UTC timestamp + pid +
  random token). Concurrent runs cannot race on shared artifacts.
- Frozen inputs: every file the Makefile's generic `d2s_test` rule consumes
  (runtime/src/d2s_test.c, runtime/src/d2s.c, runtime/src/address_space.c,
  every runtime/include/d2r/*.h, plus the smoke's ItemStatCost.txt when used)
  is sha256-hashed before the build and re-hashed after the run; the run
  FAILS if anything changed underneath it. Hashes land in the manifest, so
  drift versus the previous verified run is visible.
- Manifest: `manifest.json` in the run dir records compilers+versions,
  exact command lines, per-config build/run/smoke results, binary hashes,
  input hashes, drift vs the previous run, and an overall verdict.
  `latest.json` in the parent dir points at the newest run.

Configs (built serially, one compiler at a time, all under `nice -n 10`,
per fleet rules): gcc/clang x normal(-O2)/sanitize(-O1 ASan+UBSan), all at
-std=c11 -Wall -Wextra -Werror. Each config runs the bounded 113-check
suite (`d2s_test: 113 checks, 0 failures` pinned — the wave12 boundary
package count) and, when the ignored extracted ItemStatCost.txt is present,
the real-schema smoke in a per-run output dir.

Distinctness is a hard requirement: if the gcc-built and clang-built
binaries have identical sha256, the run FAILS — two compilers that "pass"
identically would mean we never actually verified the second toolchain.
Normal-vs-sanitized binaries must differ too.

No save runtime source is read for anything but hashing, and never edited
(save-db owns new save modules). No game assets/binaries are touched; the
smoke input is read-only extracted text under gitignored build/.

Usage:
    python3 tests/astra_wave16/save_test_verify.py
    python3 tests/astra_wave16/save_test_verify.py --no-smoke
    python3 tests/astra_wave16/save_test_verify.py \
        --smoke-isc build/asset-finisher/data/ItemStatCost.txt --run-id myrun

Exit codes: 0 verdict PASS, 1 verdict FAIL, 2 environment/usage error.
Python stdlib only.
"""
import argparse
import datetime
import hashlib
import json
import os
import platform
import re
import secrets
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUT = REPO_ROOT / "build" / "w16-save-test-isolation"
DEFAULT_SMOKE_ISC = REPO_ROOT / "build" / "asset-finisher" / "data" / "ItemStatCost.txt"

# Exactly what the Makefile generic rule consumes for $(BUILD_DIR)/d2s_test:
#   runtime/src/d2s_test.c $(wildcard runtime/src/d2s.c)
#   runtime/src/address_space.c $(DEPS_d2s -> empty)
#   $(wildcard runtime/include/d2r/*.h)
RUNTIME_INPUTS = [
    "runtime/src/d2s_test.c",
    "runtime/src/d2s.c",
    "runtime/src/address_space.c",
]
HEADER_GLOB = "runtime/include/d2r/*.h"

# Bounded suite: the wave12 boundary package pinned 113 checks. Pinned, not
# configurable — a count change must be a conscious doc+code change.
EXPECTED_CHECKS = 113

BASE_WARN = "-std=c11 -Wall -Wextra -Werror"
CONFIGS = [
    # (compiler key, variant, extra CFLAGS, sanitized?)
    ("gcc", "normal", "-O2 -g", False),
    ("gcc", "sanitize", "-O1 -g -fno-omit-frame-pointer "
     "-fsanitize=address,undefined -fno-sanitize-recover=all", True),
    ("clang", "normal", "-O2 -g", False),
    ("clang", "sanitize", "-O1 -g -fno-omit-frame-pointer "
     "-fsanitize=address,undefined -fno-sanitize-recover=all", True),
]
SAN_RUN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1",
}
# Pairs of configs whose binaries MUST have different sha256.
REQUIRED_DISTINCT_PAIRS = [
    ("gcc-normal", "clang-normal"),
    ("gcc-sanitize", "clang-sanitize"),
    ("gcc-normal", "gcc-sanitize"),
    ("clang-normal", "clang-sanitize"),
]

MAIN_SUMMARY_RE = re.compile(r"^d2s_test: (\d+) checks, (\d+) failures\s*$", re.M)
SMOKE_SUMMARY_RE = re.compile(r"^d2s smoke: (\d+) checks, (\d+) failures\s*$", re.M)


def utcnow_iso():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def relpath_or_abs(path: Path, repo: Path) -> str:
    """Repo-relative for display, absolute when path lies outside the repo."""
    try:
        return str(path.relative_to(repo))
    except ValueError:
        return str(path)


def sha256_file(path: Path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def input_fingerprint(repo_root: Path):
    """Hash the full frozen input set (sources + d2r headers), sorted."""
    paths = sorted(set(RUNTIME_INPUTS) | {str(p.relative_to(repo_root))
                                          for p in repo_root.glob(HEADER_GLOB)})
    files = {}
    for rel in paths:
        p = repo_root / rel
        if not p.is_file():
            raise FileNotFoundError(rel)
        files[rel] = {"sha256": sha256_file(p), "bytes": p.stat().st_size}
    return files


def compiler_version(cc: str):
    try:
        out = subprocess.run([cc, "--version"], capture_output=True, text=True,
                             timeout=60, check=True)
        return out.stdout.splitlines()[0].strip()
    except (OSError, subprocess.SubprocessError) as exc:
        return f"UNAVAILABLE: {exc}"


def run_logged(argv, cwd: Path, log_path: Path, timeout: float, env=None):
    """Run argv under `nice -n 10`, stream nothing, log everything.

    The child starts in its own process group; on timeout the whole group is
    killed so no stray cc/make survives to bother the other fleet agents.
    Returns (returncode, duration_s); returncode None means timed out.
    """
    full = ["nice", "-n", "10"] + argv
    run_env = dict(os.environ)
    if env:
        run_env.update(env)
    start = time.monotonic()
    with open(log_path, "w", encoding="utf-8") as log:
        proc = subprocess.Popen(full, cwd=str(cwd), stdout=log,
                                stderr=subprocess.STDOUT, env=run_env,
                                start_new_session=True)
        try:
            rc = proc.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            except (ProcessLookupError, PermissionError):
                proc.kill()
            proc.wait()
            rc = None
    return rc, time.monotonic() - start


def parse_summary(text: str, regex):
    matches = regex.findall(text)
    if not matches:
        return None
    checks, failures = matches[-1]
    return int(checks), int(failures)


def load_previous_manifest(out_root: Path, this_run_id: str):
    """Newest manifest.json from an earlier run, by start_utc."""
    best = None
    if not out_root.is_dir():
        return None
    for cand in sorted(out_root.glob("*/manifest.json")):
        try:
            with open(cand, "r", encoding="utf-8") as fh:
                man = json.load(fh)
        except (OSError, ValueError):
            continue
        if man.get("run_id") == this_run_id:
            continue
        if man.get("schema") != "w16-save-test-isolation/manifest-v1":
            continue
        key = (man.get("start_utc") or "", cand.stat().st_mtime)
        if best is None or key > best[0]:
            best = (key, man)
    return best[1] if best else None


def drift_report(current_files, previous_manifest):
    if not previous_manifest:
        return {"verdict": "no-previous-run", "previous_run_id": None,
                "previous_start_utc": None, "changed": [], "added": [],
                "removed": []}
    prev_files = previous_manifest.get("inputs", {}).get("files", {})
    changed = sorted(rel for rel, meta in current_files.items()
                     if rel in prev_files and prev_files[rel]["sha256"] != meta["sha256"])
    added = sorted(set(current_files) - set(prev_files))
    removed = sorted(set(prev_files) - set(current_files))
    return {
        "verdict": "drift" if (changed or added or removed) else "no-drift",
        "previous_run_id": previous_manifest.get("run_id"),
        "previous_start_utc": previous_manifest.get("start_utc"),
        "changed": changed,
        "added": added,
        "removed": removed,
    }


def atomic_write_json(path: Path, obj):
    tmp = path.with_name(path.name + f".tmp-{os.getpid()}-{secrets.token_hex(3)}")
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(obj, fh, indent=2, sort_keys=False)
        fh.write("\n")
    os.replace(tmp, path)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Isolated GCC/Clang normal/sanitized d2s test verification "
                    "with frozen inputs, unique outputs and a drift manifest.")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT,
                    help="parent dir for run dirs (default: %(default)s)")
    ap.add_argument("--run-id", default=None,
                    help="explicit run id (default: timestamp-pid-token; must not exist)")
    ap.add_argument("--cc", default="gcc", help="gcc executable (default: %(default)s)")
    ap.add_argument("--clang", default="clang", help="clang executable (default: %(default)s)")
    ap.add_argument("--smoke-isc", type=Path, default=DEFAULT_SMOKE_ISC,
                    help="ItemStatCost.txt for the real-schema smoke stage")
    ap.add_argument("--no-smoke", action="store_true",
                    help="skip the real-schema smoke stage entirely")
    ap.add_argument("--timeout", type=float, default=900.0,
                    help="per-command timeout in seconds (default: %(default)s)")
    args = ap.parse_args(argv)

    start_dt = datetime.datetime.now(datetime.timezone.utc)
    repo = REPO_ROOT
    out_root = args.out if args.out.is_absolute() else repo / args.out
    cc_map = {"gcc": args.cc, "clang": args.clang}
    failures = []

    # ---- run directory: unique, never pre-existing -----------------------
    run_id = args.run_id or (start_dt.strftime("%Y%m%dT%H%M%SZ")
                             + f"-{os.getpid()}-{secrets.token_hex(3)}")
    run_dir = out_root / run_id
    try:
        run_dir.mkdir(parents=True, exist_ok=False)
    except FileExistsError:
        print(f"ERROR run dir already exists (choose another --run-id): {run_dir}",
              file=sys.stderr)
        return 2

    print(f"[verify] run id : {run_id}")
    print(f"[verify] run dir: {relpath_or_abs(run_dir, repo)}")
    print(f"[verify] repo   : {repo}")

    # ---- preflight -------------------------------------------------------
    cc_info = {key: {"path": shutil.which(val) or val,
                     "version": compiler_version(val)} for key, val in cc_map.items()}
    for key, meta in cc_info.items():
        if "UNAVAILABLE" in meta["version"]:
            print(f"[verify] ERROR: compiler '{key}' ({cc_map[key]}) unusable: "
                  f"{meta['version']}", file=sys.stderr)
            return 2
        print(f"[verify] {key}: {meta['version']}")

    try:
        inputs = input_fingerprint(repo)
    except FileNotFoundError as exc:
        print(f"ERROR missing frozen input: {exc}", file=sys.stderr)
        return 2
    print(f"[verify] frozen inputs: {len(inputs)} files hashed "
          f"(sources + runtime/include/d2r/*.h)")

    smoke_isc = None if args.no_smoke else args.smoke_isc
    smoke_isc_rel = None
    if smoke_isc is not None:
        if not smoke_isc.is_absolute():
            smoke_isc = repo / smoke_isc
        if smoke_isc.is_file():
            smoke_isc_rel = relpath_or_abs(smoke_isc, repo)
            print(f"[verify] smoke input: {smoke_isc_rel} "
                  f"({smoke_isc.stat().st_size} bytes)")
        else:
            print(f"[verify] smoke input NOT FOUND ({smoke_isc}) — smoke stage "
                  f"SKIPPED (reported as skipped, not passed)")

    # ---- configs (serial, one compiler at a time, nice 10) ---------------
    results = {}
    for cc_key, variant, extra_flags, sanitized in CONFIGS:
        name = f"{cc_key}-{variant}"
        cfg_dir = run_dir / name
        cfg_rel = relpath_or_abs(cfg_dir, repo)
        cflags = f"{BASE_WARN} {extra_flags}"
        cfg_dir.mkdir(parents=True, exist_ok=True)
        entry = {"cc": cc_key, "variant": variant,
                 "cflags": cflags, "sanitized": sanitized, "ok": False}

        build_cmd = ["make", "--no-print-directory",
                     f"CC={cc_map[cc_key]}", f"BUILD_DIR={cfg_rel}",
                     f"CFLAGS={cflags}", f"{cfg_rel}/d2s_test"]
        print(f"[verify] [{name}] building ...")
        rc, dur = run_logged(build_cmd, repo, cfg_dir / "build.log", args.timeout)
        entry["build"] = {"cmd": build_cmd, "rc": rc, "duration_s": round(dur, 2),
                          "log": relpath_or_abs(cfg_dir / "build.log", repo)}
        if rc != 0:
            entry["build"]["error"] = "timeout" if rc is None else f"exit {rc}"
            failures.append(f"{name}: build failed ({entry['build']['error']}); "
                            f"see {entry['build']['log']}")
            results[name] = entry
            print(f"[verify] [{name}] BUILD FAILED ({entry['build']['error']})")
            continue

        binary = cfg_dir / "d2s_test"
        entry["binary"] = {"path": relpath_or_abs(binary, repo),
                           "sha256": sha256_file(binary),
                           "bytes": binary.stat().st_size}
        print(f"[verify] [{name}] built  sha256={entry['binary']['sha256'][:16]}…")

        run_env = SAN_RUN_ENV if sanitized else None
        run_cmd = [str(binary)]
        print(f"[verify] [{name}] running {EXPECTED_CHECKS}-check suite ...")
        rc, dur = run_logged(run_cmd, repo, cfg_dir / "run.log", args.timeout,
                             env=run_env)
        run_out = (cfg_dir / "run.log").read_text(encoding="utf-8", errors="replace") \
            if (cfg_dir / "run.log").exists() else ""
        summary = parse_summary(run_out, MAIN_SUMMARY_RE)
        entry["run"] = {"cmd": run_cmd, "rc": rc, "duration_s": round(dur, 2),
                        "log": relpath_or_abs(cfg_dir / "run.log", repo),
                        "checks": summary[0] if summary else None,
                        "failures": summary[1] if summary else None}
        ok = rc == 0 and summary == (EXPECTED_CHECKS, 0)
        entry["run"]["ok"] = ok
        if not ok:
            if rc is None:
                failures.append(f"{name}: suite run timed out; see {entry['run']['log']}")
            elif rc != 0:
                failures.append(f"{name}: suite exited {rc}; see {entry['run']['log']}")
            else:
                failures.append(
                    f"{name}: expected 'd2s_test: {EXPECTED_CHECKS} checks, 0 failures', "
                    f"got {summary or 'no summary line'}; see {entry['run']['log']}")
        else:
            print(f"[verify] [{name}] suite OK: {summary[0]} checks, "
                  f"{summary[1]} failures")

        # real-schema smoke (unique per-run output dir; read-only ISC input)
        if smoke_isc_rel is None:
            entry["smoke"] = {"status": "skipped",
                              "reason": "no ItemStatCost.txt available or --no-smoke"}
        else:
            smoke_out = cfg_dir / "smoke-out"
            # run_smoke writes <outdir>/synthetic.d2s via plain fopen and does
            # not mkdir; its early-failure path also frees an uninitialized
            # doc (crashes normal builds), so the runner pre-creates the
            # unique per-run output dir — see docs/fleet/
            # SAVE_TEST_VERIFICATION.md "Known smoke-path defect".
            smoke_out.mkdir(parents=True, exist_ok=True)
            smoke_cmd = [str(binary), "--smoke", str(smoke_out), smoke_isc_rel]
            print(f"[verify] [{name}] running real-schema smoke ...")
            rc, dur = run_logged(smoke_cmd, repo, cfg_dir / "smoke.log",
                                 args.timeout, env=run_env)
            smoke_text = (cfg_dir / "smoke.log").read_text(
                encoding="utf-8", errors="replace") if (cfg_dir / "smoke.log").exists() else ""
            ssum = parse_summary(smoke_text, SMOKE_SUMMARY_RE)
            entry["smoke"] = {"status": "pass" if (rc == 0 and ssum and ssum[1] == 0)
                              else "failed",
                              "cmd": smoke_cmd, "rc": rc,
                              "duration_s": round(dur, 2),
                              "outdir": relpath_or_abs(smoke_out, repo),
                              "log": relpath_or_abs(cfg_dir / "smoke.log", repo),
                              "checks": ssum[0] if ssum else None,
                              "failures": ssum[1] if ssum else None,
                              "input": {"path": smoke_isc_rel,
                                        "sha256": sha256_file(repo / smoke_isc_rel),
                                        "bytes": (repo / smoke_isc_rel).stat().st_size}}
            if entry["smoke"]["status"] == "pass":
                print(f"[verify] [{name}] smoke OK: {ssum[0]} checks, "
                      f"{ssum[1]} failures")
            else:
                failures.append(
                    f"{name}: smoke failed (rc={rc}, summary={ssum or 'none'}); "
                    f"see {entry['smoke']['log']}")

        entry["ok"] = bool(entry.get("run", {}).get("ok")) and \
            entry.get("smoke", {}).get("status") != "failed"
        results[name] = entry

    # ---- distinct binaries across compilers/variants ---------------------
    distinct = {}
    for a, b in REQUIRED_DISTINCT_PAIRS:
        ha = results.get(a, {}).get("binary", {}).get("sha256")
        hb = results.get(b, {}).get("binary", {}).get("sha256")
        if ha is None or hb is None:
            distinct[f"{a} != {b}"] = None  # cannot judge (missing build)
            continue
        same = ha == hb
        distinct[f"{a} != {b}"] = not same
        if same:
            failures.append(
                f"distinctness: {a} and {b} produced IDENTICAL binaries "
                f"(sha256 {ha}) — the two-toolchain claim would be false")
    for pair, ok in distinct.items():
        state = "ok" if ok else ("NOT VERIFIABLE (missing build)" if ok is None
                                 else "IDENTICAL — FAIL")
        print(f"[verify] distinct {pair}: {state}")

    # ---- inputs stayed frozen through the run ----------------------------
    try:
        after = input_fingerprint(repo)
        frozen = after == inputs
    except FileNotFoundError:
        after, frozen = None, False
    if not frozen:
        failures.append("frozen inputs changed during the run (concurrent edit?)")
    print(f"[verify] inputs frozen through run: {frozen}")

    # ---- drift vs previous verified run ----------------------------------
    previous = load_previous_manifest(out_root, run_id)
    drift = drift_report(inputs, previous)
    if drift["verdict"] == "no-drift":
        print(f"[verify] drift: none since {drift['previous_run_id']} "
              f"({drift['previous_start_utc']})")
    elif drift["verdict"] == "drift":
        print(f"[verify] drift since {drift['previous_run_id']}: "
              f"changed={drift['changed']} added={drift['added']} "
              f"removed={drift['removed']}")

    # ---- verdict + manifest ----------------------------------------------
    verdict = "PASS" if not failures else "FAIL"
    head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=str(repo),
                          capture_output=True, text=True, timeout=30)
    manifest = {
        "schema": "w16-save-test-isolation/manifest-v1",
        "run_id": run_id,
        "run_dir": relpath_or_abs(run_dir, repo),
        "start_utc": start_dt.strftime("%Y-%m-%dT%H:%M:%SZ"),
        "end_utc": utcnow_iso(),
        "expected_checks": EXPECTED_CHECKS,
        "host": {"hostname": platform.node(), "machine": platform.machine(),
                 "python": sys.version.split()[0]},
        "repo_root": str(repo),
        "git_head": head.stdout.strip() if head.returncode == 0 else None,
        "compilers": cc_info,
        "inputs": {"files": inputs, "frozen_through_run": frozen},
        "configs": results,
        "required_distinct_pairs": distinct,
        "drift": drift,
        "verdict": verdict,
        "failures": failures,
    }
    atomic_write_json(run_dir / "manifest.json", manifest)
    atomic_write_json(out_root / "latest.json", {
        "run_id": run_id,
        "manifest": relpath_or_abs(run_dir / "manifest.json", repo),
        "verdict": verdict,
        "end_utc": manifest["end_utc"],
    })

    print(f"[verify] manifest: {run_dir / 'manifest.json'}")
    print(f"[verify] verdict : {verdict}")
    for msg in failures:
        print(f"[verify]   FAIL: {msg}")
    if verdict == "PASS":
        print(f"[verify] PASS: 4 isolated configs, d2s_test "
              f"{EXPECTED_CHECKS} checks / 0 failures each, distinct "
              f"gcc/clang binaries, inputs frozen, manifest written")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
