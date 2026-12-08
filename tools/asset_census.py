#!/usr/bin/env python3
"""asset_census.py — real-asset decode census over extracted Diablo II data
(wave 44 glm2-asset-census lane).

Validates the shipped decoder stack (runtime/src/dc6.c, dcc.c, dt1.c,
ds1.c, d2pal.c) against REAL extracted game data — the one evidence gap
the synthetic fixtures cannot close.

Method
------
1.  Compiles tests/glm_wave2/asset_census_harness.c against the shipped
    decoder sources (exact generic runtime test link set) into a unique
    per-run output directory under build/glm2-asset-census/.
2.  Runs the harness `--self-test` (authored-in-code DC6 fixture) and
    aborts unless it passes — the lane must be verifiable without priv/.
3.  Walks the extracted tree (default priv/game/1.14d/Files, the 1.14d
    data-patch payload), selects decodable candidates by extension
    (.dc6/.dcc/.dt1/.ds1/.dat/.pl2, case-insensitive), hashes each file
    (sha256 — hashes only, never bytes), and decodes each one through the
    harness: one bounded subprocess per file (nice + timeout, per-file and
    total-budget walls).
4.  Aggregates per-format OK/FAIL rates, the failure histogram by decoder
    error string, and writes census.json + census.md into the run dir.

Graceful skip: when the root has no decodable candidates (e.g. the
directory is absent, or only non-asset payload is present), the tool
prints a SKIP line, writes a stub report, and exits 0.

Honesty contract of the report: success means "the shipped decoder
accepted and fully decoded the file", NOT pixel-verified rendering; the
default sample is the 1.14d data-patch payload, NOT full MPQ contents.

Usage
-----
    python3 tools/asset_census.py                       # default root
    python3 tools/asset_census.py --root DIR            # any extracted tree
    python3 tools/asset_census.py --self-test-only      # harness gate only

Python stdlib only. Read-only over priv/**; all writes go to the run dir.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HARNESS_SRC = os.path.join(REPO, "tests/glm_wave2/asset_census_harness.c")
DEFAULT_ROOT = os.path.join(REPO, "priv/game/1.14d/Files")
DEFAULT_OUTBASE = os.path.join(REPO, "build/glm2-asset-census")

# Extension -> harness format token (case-insensitive on the extension).
EXT_FORMATS = {
    ".dc6": "dc6",
    ".dcc": "dcc",
    ".dt1": "dt1",
    ".ds1": "ds1",
    ".dat": "dat",
    ".pl2": "pl2",
}

FORMAT_ORDER = ["dc6", "dcc", "dt1", "ds1", "dat", "pl2"]


def log(msg: str) -> None:
    print(f"[asset-census] {msg}", flush=True)


def default_out_dir() -> str:
    return os.path.join(DEFAULT_OUTBASE,
                        time.strftime("run-%Y%m%d-%H%M%S"))


def compile_harness(compiler: str, out_path: str) -> None:
    runtime = os.path.join(REPO, "runtime/src")
    sources = [HARNESS_SRC] + [os.path.join(runtime, f)
                               for f in ("dc6.c", "dcc.c", "dt1.c", "ds1.c",
                                         "d2pal.c", "address_space.c")]
    cmd = [compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
           "-I" + os.path.join(REPO, "runtime/include"),
           "-o", out_path] + sources
    log("compile: " + " ".join(os.path.relpath(s, REPO) for s in cmd))
    proc = subprocess.run(cmd, cwd=REPO, capture_output=True, text=True)
    if proc.returncode != 0:
        sys.stderr.write(proc.stderr)
        raise SystemExit(f"harness compile failed ({compiler})")


def run_self_test(harness: str) -> None:
    proc = subprocess.run([harness, "--self-test"], capture_output=True,
                          text=True, timeout=60)
    for line in (proc.stdout or "").splitlines():
        log("harness: " + line)
    if proc.returncode != 0:
        sys.stderr.write(proc.stderr or "")
        raise SystemExit("harness --self-test FAILED; refusing to census")


def find_candidates(root: str) -> list[tuple[str, str, int]]:
    """Return sorted (abs path, format, size) for decodable files."""
    found: list[tuple[str, str, int]] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for name in sorted(filenames):
            fmt = EXT_FORMATS.get(os.path.splitext(name)[1].lower())
            if not fmt:
                continue
            path = os.path.join(dirpath, name)
            try:
                size = os.path.getsize(path)
            except OSError:
                continue
            found.append((path, fmt, size))
    found.sort()
    return found


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def decode_one(harness: str, fmt: str, path: str, timeout_s: float,
               use_nice: bool) -> tuple[str, str, float]:
    """Run the harness on one file.

    Returns (verdict OK|FAIL|TIMEOUT, detail, elapsed seconds). The detail
    is bounded and carries only decoder error strings / counts.
    """
    cmd = []
    if use_nice and shutil.which("nice"):
        cmd += ["nice", "-n", "5"]
    if shutil.which("timeout"):
        cmd += ["timeout", "-k", "2", f"{timeout_s:.0f}"]
    cmd += [harness, fmt, path]
    start = time.monotonic()
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              timeout=timeout_s + 5)
    except subprocess.TimeoutExpired:
        return ("TIMEOUT", f"harness exceeded {timeout_s:.0f}s wall",
                time.monotonic() - start)
    elapsed = time.monotonic() - start
    lines = [ln for ln in (proc.stdout or "").splitlines() if ln.strip()]
    if len(lines) == 1:
        fields = lines[0].split("\t")
        if len(fields) == 3 and fields[1] in ("OK", "FAIL"):
            return (fields[1], fields[2][:200], elapsed)
        return ("FAIL", f"malformed harness line: {lines[0][:80]}", elapsed)
    if not lines:
        rc = proc.returncode
        return ("TIMEOUT" if rc in (-9, 124, 137) else "FAIL",
                f"harness printed nothing (exit {rc})", elapsed)
    return ("FAIL", f"harness printed {len(lines)} lines", elapsed)


def write_reports(out_dir: str, root: str, compiler: str, records: list,
                  skipped: list, budget_reached: bool, elapsed_total: float) -> None:
    by_format: dict[str, dict] = {
        fmt: {"total": 0, "ok": 0, "fail": 0, "timeout": 0, "bytes": 0}
        for fmt in FORMAT_ORDER
    }
    failures: dict[str, int] = {}
    for rec in records:
        agg = by_format[rec["format"]]
        agg["bytes"] += rec["bytes"]
        if rec["verdict"] == "OK":
            agg["ok"] += 1
        elif rec["verdict"] == "TIMEOUT":
            agg["timeout"] += 1
            failures.setdefault("TIMEOUT: " + rec["detail"], 0)
            failures["TIMEOUT: " + rec["detail"]] += 1
        else:
            agg["fail"] += 1
            failures.setdefault(rec["detail"], 0)
            failures[rec["detail"]] += 1
        agg["total"] += 1

    json_path = os.path.join(out_dir, "census.json")
    with open(json_path, "w") as fh:
        json.dump({
            "root": root,
            "compiler": compiler,
            "elapsed_seconds": round(elapsed_total, 2),
            "budget_reached": budget_reached,
            "formats": by_format,
            "failures": dict(sorted(failures.items(),
                                    key=lambda kv: -kv[1])),
            "not_run": len(skipped),
            "records": records,
        }, fh, indent=1)

    md_path = os.path.join(out_dir, "census.md")
    with open(md_path, "w") as fh:
        fh.write("# Asset decode census (raw run output)\n\n")
        fh.write(f"- root: `{os.path.relpath(root, REPO)}`\n")
        fh.write(f"- harness: gcc/clang-built "
                 f"`tests/glm_wave2/asset_census_harness.c` over shipped "
                 f"decoder sources (this run: {compiler})\n")
        fh.write(f"- elapsed: {elapsed_total:.1f}s; files not reached: "
                 f"{len(skipped)}\n\n")
        fh.write("| format | files | OK | FAIL | TIMEOUT | rate |\n")
        fh.write("|---|---|---|---|---|---|\n")
        for fmt in FORMAT_ORDER:
            a = by_format[fmt]
            if not a["total"]:
                continue
            rate = 100.0 * a["ok"] / a["total"]
            fh.write(f"| {fmt} | {a['total']} | {a['ok']} | {a['fail']} | "
                     f"{a['timeout']} | {rate:.1f}% |\n")
        fh.write("\n## Failure histogram (decoder error string -> count)\n\n")
        if failures:
            for key, count in sorted(failures.items(), key=lambda kv: -kv[1]):
                fh.write(f"- {count} x `{key}`\n")
        else:
            fh.write("- none\n")
        fh.write("\n## Honesty notes\n\n")
        fh.write("- OK = the shipped decoder parsed and fully decoded the "
                 "file; NOT pixel-verified rendering.\n")
        fh.write("- Sample = the files under the root above (the 1.14d "
                 "data-patch payload when the default root is used), NOT "
                 "full MPQ contents.\n")
        fh.write("- Per-file sha256 hashes live in census.json; no game "
                 "bytes are written anywhere in this run.\n")
    log("wrote " + os.path.relpath(json_path, REPO))
    log("wrote " + os.path.relpath(md_path, REPO))
    return md_path


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=DEFAULT_ROOT,
                    help="extracted asset tree to walk")
    ap.add_argument("--out-dir", default=None,
                    help="run output dir (default build/glm2-asset-census/run-*)")
    ap.add_argument("--compiler", default="gcc", choices=["gcc", "clang"])
    ap.add_argument("--budget-seconds", type=float, default=300.0,
                    help="total decode budget (default 300)")
    ap.add_argument("--per-file-timeout", type=float, default=10.0,
                    help="per-file harness wall (default 10)")
    ap.add_argument("--max-input-bytes", type=int, default=256 << 20,
                    help="skip candidates larger than this")
    ap.add_argument("--self-test-only", action="store_true",
                    help="compile + self-test the harness, then stop")
    args = ap.parse_args(argv)

    out_dir = args.out_dir or default_out_dir()
    os.makedirs(out_dir, exist_ok=True)
    harness = os.path.join(out_dir, "asset_census_harness")
    compile_harness(args.compiler, harness)
    run_self_test(harness)
    if args.self_test_only:
        log("self-test-only: OK")
        return 0

    root = os.path.abspath(args.root)
    if not os.path.isdir(root):
        log(f"SKIP: root {root} is absent; nothing to census (exit 0)")
        write_reports(out_dir, root, args.compiler, [], [], False, 0.0)
        return 0
    candidates = find_candidates(root)
    if not candidates:
        log(f"SKIP: no decodable candidates under {root}; exit 0")
        write_reports(out_dir, root, args.compiler, [], [], False, 0.0)
        return 0
    log(f"root {root}: {len(candidates)} decodable candidate(s)")

    started = time.monotonic()
    records, not_run = [], 0
    for i, (path, fmt, size) in enumerate(candidates):
        if time.monotonic() - started > args.budget_seconds:
            not_run = len(candidates) - i
            log(f"budget {args.budget_seconds:.0f}s reached; "
                f"{not_run} file(s) not run")
            break
        if size > args.max_input_bytes:
            records.append({"path": os.path.relpath(path, root),
                            "format": fmt, "bytes": size,
                            "sha256": None, "verdict": "FAIL",
                            "detail": "input too large (driver cap)",
                            "seconds": 0.0})
            continue
        digest = sha256_file(path)
        verdict, detail, elapsed = decode_one(
            harness, fmt, path, args.per_file_timeout, use_nice=True)
        records.append({"path": os.path.relpath(path, root), "format": fmt,
                        "bytes": size, "sha256": digest, "verdict": verdict,
                        "detail": detail, "seconds": round(elapsed, 3)})
        if verdict != "OK":
            log(f"  {verdict} {fmt} {os.path.relpath(path, root)}: {detail}")

    elapsed_total = time.monotonic() - started
    write_reports(out_dir, root, args.compiler, records, [], not_run > 0,
                  elapsed_total)

    ok = sum(1 for r in records if r["verdict"] == "OK")
    log(f"done: {ok}/{len(records)} OK in {elapsed_total:.1f}s "
        f"(not run: {not_run})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
