#!/usr/bin/env python3
"""w18-wave-fixtures: isolated GCC/Clang normal/sanitized verification of the
existing runtime/src/wavfile_test.c suite. No runtime source is edited.

What this runner does
  1. Freezes the exact dependency closure the shared Makefile links for this
     module (wavfile_test.c + wavfile.c + address_space.c + the d2r headers)
     into a private per-run snapshot under build/w18-wave-fixtures/.
  2. Records a sha256 manifest of every frozen input, the runner itself and
     the toolchain versions.
  3. Scans the frozen test/implementation sources for file-output and
     environment APIs (fopen/open/getenv/...) and records the findings; the
     canonical suite writes only to stdout, but this inspection is re-proved
     on every run instead of being trusted from a comment.
  4. Builds four variants sequentially, one nice-10 compiler at a time:
       gcc normal (-O0 -g), gcc ASan/UBSan (-O1 -g),
       clang normal, clang ASan/UBSan
     all at -std=c11 -Wall -Wextra -Werror, mirroring the Makefile's
     CFLAGS and runtime-sanitize flags.
  5. Runs each variant binary with its own private cwd directory and checks
     exit status plus the suite's own "wavfile_test: N checks, F failures"
     summary line (F must be 0). Sanitized runs get leak detection.
  6. After the run, re-hashes the live repo inputs and reports any peer
     drift against the frozen bytes (informational; the verdict is about the
     frozen bytes that were actually compiled).

Scope: this verifies the host-side in-memory RIFF/WAVE parser on synthetic
fixtures only. It does not exercise game assets, MPQ decode, the mixer, SDL,
DirectSound or any audio playback, and makes no such claim.

Python stdlib only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import re
import shutil
import string
import subprocess
import sys
import time
from pathlib import Path

REPO_SOURCES = [
    "runtime/src/wavfile_test.c",
    "runtime/src/wavfile.c",
    "runtime/src/address_space.c",  # linked into every runtime test by the shared rule
]
HEADER_DIR = "runtime/include/d2r"

NORMAL_FLAGS = ["-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror"]
SANITIZE_FLAGS = [
    "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
    "-fno-omit-frame-pointer",
    "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
]
SAN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1",
}
COMPILE_TIMEOUT = 300
RUN_TIMEOUT = 300
SUMMARY_RE = re.compile(r"wavfile_test:\s*(\d+)\s+checks?,\s*(\d+)\s+failures?")
# Word-boundary patterns so e.g. riff_open( does not match \bopen\s*\(.
OUTPUT_API_RES = [
    re.compile(r"\bfopen\s*\("), re.compile(r"\bfreopen\s*\("),
    re.compile(r"\bopen\s*\("), re.compile(r"\bcreat\s*\("),
    re.compile(r"\bmkstemp\s*\("), re.compile(r"\bmkdtemp\s*\("),
    re.compile(r"\bremove\s*\("), re.compile(r"\bunlink\s*\("),
    re.compile(r"\brename\s*\("), re.compile(r"\bgetenv\s*\("),
    re.compile(r"\bputenv\s*\("), re.compile(r"\bsetenv\s*\("),
    re.compile(r"TMPDIR"), re.compile(r"/tmp/"),
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def unique_suffix() -> str:
    stamp = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())
    rand = "".join(random.Random(f"{os.getpid()}-{time.time_ns()}")  # nosec
                   .choice(string.ascii_letters + string.digits) for _ in range(6))
    return f"{stamp}-{rand}"


def nice10(cmd: list[str]) -> list[str]:
    return ["nice", "-n", "10"] + cmd


class Transcript:
    def __init__(self, path: Path):
        self.path = path
        self._fh = path.open("w", encoding="utf-8")

    def log(self, line: str) -> None:
        print(line, flush=True)
        self._fh.write(line + "\n")
        self._fh.flush()

    def cmd(self, cmd: list[str], cwd: Path | None, env: dict | None,
            timeout: int) -> tuple[int, str]:
        shown = " ".join(cmd)
        self.log(f"$ {shown}" + (f"   [cwd={cwd}]" if cwd else ""))
        run_env = dict(os.environ)
        if env:
            run_env.update(env)
            self.log(f"  env: {env}")
        try:
            proc = subprocess.run(
                cmd, cwd=str(cwd) if cwd else None, env=run_env,
                capture_output=True, text=True, timeout=timeout)
            rc, out = proc.returncode, (proc.stdout or "") + (proc.stderr or "")
        except subprocess.TimeoutExpired as exc:
            rc = -1
            out = f"TIMEOUT after {timeout}s: {exc}"
        for block in out.splitlines():
            self._fh.write("  | " + block + "\n")
        self._fh.flush()
        self.log(f"  -> rc={rc}")
        return rc, out

    def close(self) -> None:
        self._fh.close()


def scan_output_apis(text: str) -> list[str]:
    hits = []
    for lineno, line in enumerate(text.splitlines(), 1):
        for pattern in OUTPUT_API_RES:
            if pattern.search(line):
                hits.append(f"{lineno}: {line.strip()[:120]}")
                break
    return hits


def toolchain_info(ts_log: Transcript, compiler: str) -> dict:
    rc, out = ts_log.cmd(nice10([compiler, "--version"]), None, None, 60)
    first = out.splitlines()[0].strip() if out.splitlines() else "?"
    resolved = shutil.which(compiler) or "?"
    return {"path": resolved, "version_first_line": first, "rc": rc}


def freeze_inputs(repo: Path, snapshot: Path, ts_log: Transcript) -> tuple[list[dict], dict]:
    inputs = []
    for rel in REPO_SOURCES:
        src = repo / rel
        dst = snapshot / "src" / Path(rel).name
        shutil.copyfile(src, dst)
        inputs.append({"path": rel, "sha256": sha256_file(src),
                       "bytes": src.stat().st_size, "frozen_to": str(dst)})
    hdr_dst = snapshot / "include" / "d2r"
    hdr_dst.mkdir(parents=True, exist_ok=True)
    for hdr in sorted((repo / HEADER_DIR).glob("*.h")):
        shutil.copyfile(hdr, hdr_dst / hdr.name)
        inputs.append({"path": f"{HEADER_DIR}/{hdr.name}",
                       "sha256": sha256_file(hdr),
                       "bytes": hdr.stat().st_size,
                       "frozen_to": str(hdr_dst / hdr.name)})
    scan = {}
    for rel in REPO_SOURCES:
        text = (snapshot / "src" / Path(rel).name).read_text(encoding="utf-8", errors="replace")
        scan[rel] = scan_output_apis(text)
    return inputs, scan


def build_and_run(variant_cc: str, mode: str, snapshot: Path, out_dir: Path,
                  ts_log: Transcript) -> dict:
    flags = NORMAL_FLAGS if mode == "normal" else SANITIZE_FLAGS
    binary = out_dir / "wavfile_test"
    cmd = nice10([variant_cc] + flags
                 + [f"-I{snapshot / 'include'}", "-o", str(binary),
                    str(snapshot / "src" / "wavfile_test.c"),
                    str(snapshot / "src" / "wavfile.c"),
                    str(snapshot / "src" / "address_space.c")])
    record: dict = {"compiler": variant_cc, "mode": mode,
                    "flags": " ".join(flags),
                    "compile_cmd": " ".join(cmd)}
    rc, out = ts_log.cmd(cmd, None, None, COMPILE_TIMEOUT)
    record["compile_rc"] = rc
    (out_dir / "compile.log").write_text(out, encoding="utf-8")
    if rc != 0:
        record.update({"run_rc": None, "verdict": "COMPILE_FAIL"})
        return record
    record["binary_sha256"] = sha256_file(binary)

    cwd_box = out_dir / "cwd"
    cwd_box.mkdir()
    env = SAN_ENV if mode == "sanitized" else None
    rc, out = ts_log.cmd([str(binary)], cwd_box, env, RUN_TIMEOUT)
    record["run_rc"] = rc
    (out_dir / "run.log").write_text(out, encoding="utf-8")
    match = SUMMARY_RE.search(out)
    if match:
        record["checks"] = int(match.group(1))
        record["failures"] = int(match.group(2))
    record["cwd_stray_files"] = sorted(
        p.name for p in cwd_box.rglob("*") if p.is_file())
    if rc == 0 and match and record["failures"] == 0:
        record["verdict"] = "PASS"
    elif rc != 0:
        record["verdict"] = "RUN_FAIL"
    else:
        record["verdict"] = "SUMMARY_MISSING"
    return record


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--repo-root", type=Path, default=None,
                        help="repository root (default: derived from this script)")
    args = parser.parse_args(argv)

    repo = (args.repo_root.resolve() if args.repo_root
            else Path(__file__).resolve().parents[2])
    if not (repo / "runtime/src/wavfile_test.c").is_file():
        print(f"ERROR: wavfile_test.c not found under {repo}", file=sys.stderr)
        return 2

    run_dir = repo / "build" / "w18-wave-fixtures" / f"run-{unique_suffix()}"
    snapshot = run_dir / "snapshot"
    (snapshot / "src").mkdir(parents=True)
    ts_log = Transcript(run_dir / "transcript.log")

    started = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    ts_log.log(f"== w18-wave-fixtures wav_verify run {run_dir.name}")
    ts_log.log(f"repo_root={repo}")
    ts_log.log(f"run_dir={run_dir}")

    inputs, scan = freeze_inputs(repo, snapshot, ts_log)
    for item in scan:
        status = "no file-output/env APIs found" if not scan[item] \
            else f"{len(scan[item])} hit(s): {scan[item]}"
        ts_log.log(f"output-path scan {item}: {status}")

    toolchain = {cc: toolchain_info(ts_log, cc) for cc in ("gcc", "clang")}

    variants = [("gcc", "normal"), ("gcc", "sanitized"),
                ("clang", "normal"), ("clang", "sanitized")]
    results = []
    for cc, mode in variants:
        ts_log.log(f"== variant {cc}/{mode}")
        out_dir = run_dir / "out" / f"{cc}-{mode}"
        out_dir.mkdir(parents=True)
        results.append(build_and_run(cc, mode, snapshot, out_dir, ts_log))

    # Re-hash every live input against the frozen bytes; drift is reported,
    # never silently ignored. The verdict stays about the frozen bytes.
    drift = []
    for item in inputs:
        live = repo / item["path"]
        live_hash = sha256_file(live) if live.is_file() else "MISSING"
        drift.append({"path": item["path"], "frozen_sha256": item["sha256"],
                      "live_sha256": live_hash,
                      "drifted": live_hash != item["sha256"]})
    drifted = [d["path"] for d in drift if d["drifted"]]

    runner_src = Path(__file__).resolve()
    manifest = {
        "run_id": run_dir.name,
        "started_utc": started,
        "finished_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repo_root": str(repo),
        "runner": str(runner_src),
        "runner_sha256": sha256_file(runner_src),
        "mirrors_makefile_rule": (
            "$(BUILD_DIR)/%_test: runtime/src/%_test.c runtime/src/$*.c "
            "runtime/src/address_space.c $(DEPS_$*) runtime/include/d2r/*.h "
            "with CFLAGS='-std=c11 -O0 -g -Wall -Wextra -Werror' and "
            "runtime-sanitize's -O1 -fsanitize=address,undefined "
            "-fno-sanitize-recover=all + ASAN/UBSAN halt_on_error + "
            "detect_leaks=1"),
        "inputs": inputs,
        "toolchain": toolchain,
        "output_path_scan": scan,
        "variants": results,
        "post_run_drift": drift,
        "drifted_paths": drifted,
    }
    (run_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    summary = {
        "run_id": run_dir.name,
        "overall": "PASS" if all(r["verdict"] == "PASS" for r in results)
        else "FAIL",
        "variants": [{k: r[k] for k in
                      ("compiler", "mode", "verdict", "compile_rc", "run_rc",
                       "checks", "failures", "binary_sha256",
                       "cwd_stray_files") if k in r} for r in results],
        "drifted_paths": drifted,
        "manifest": str(run_dir / "manifest.json"),
        "transcript": str(run_dir / "transcript.log"),
    }
    (run_dir / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    ts_log.log("== summary")
    for r in results:
        ts_log.log("  {}/{}: {} (checks={}, failures={}, run_rc={}, "
                   "binary sha256={})".format(
                       r["compiler"], r["mode"], r["verdict"],
                       r.get("checks"), r.get("failures"), r.get("run_rc"),
                       r.get("binary_sha256", "-")))
    if drifted:
        ts_log.log(f"  PEER DRIFT after freeze: {drifted}")
    else:
        ts_log.log("  peer drift: none (live inputs still match frozen hashes)")
    ts_log.log(f"WAV_VERIFY RESULT: {summary['overall']}  run_dir={run_dir}")
    ts_log.close()
    return 0 if summary["overall"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
