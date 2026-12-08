#!/usr/bin/env python3
"""Build/run the MIT Abyss/native differential oracle; never exports game bytes.

All outputs must live under build/abyss-harvest (override the root with
XCHECK_BUILD_ROOT for private per-agent runs). Uses only Python's stdlib.
Each member gets a separate bounded process because upstream aborts on some
valid MPQ features. Failures remain failures in JSON/exit status; never hidden.

Runner exit codes per member: 0 pass, 2 decoder mismatch, 3 harness/usage
error, 4 runner-classified unsupported (e.g. non-Woo font layout precheck).
Classified unsupported members are never counted as passes: they are reported
separately from failures and still make the sweep exit nonzero.
"""
from __future__ import annotations
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("XCHECK_BUILD_ROOT") or ROOT / "build/abyss-harvest")
UPSTREAM = ROOT / "reference/prior-art/abyss/AbyssEngine"
SOURCES = ["types/MPQ.c", "types/MPQHeader.c", "types/MPQHash.c", "types/MPQBlock.c",
           "common/MpqStream.c", "common/MemoryStream.c", "util/Crypto.c",
           "util/Mutex.c", "util/Implode.c", "util/Huffman.c", "util/BitReader.c",
           "util/WavDecompress.c", "types/DC6.c", "types/DC6Frame.c",
           "types/Palette.c", "types/Font.c"]


def build(out: Path, cc: str) -> Path:
    out.mkdir(parents=True, exist_ok=True)
    includes = ["-I" + str(ROOT / "runtime/include"), "-I" + str(UPSTREAM / "src")]
    sdl = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"], text=True))
    objects = []
    with (out / "compile.log").open("w") as log:
        paths = [(ROOT / "tools/xcheck/abyss_xcheck.c", True)]
        paths += [(ROOT / "runtime/src" / (s + ".c"), True) for s in ["mpq", "dc6", "d2pal", "palette", "wavfile"]]
        paths += [(UPSTREAM / "src" / s, False) for s in SOURCES]
        for i, (path, owned) in enumerate(paths):
            obj = out / f"{i}.o"
            cmd = ["nice", "-n", "10", cc, "-std=c11", "-D_POSIX_C_SOURCE=200809L", "-O1", "-g",
                   "-Wall", "-Wextra", *(["-Werror"] if owned else []), *includes,
                   *[s for s in sdl if s.startswith(("-I", "-D"))], "-c", str(path), "-o", str(obj)]
            log.write(shlex.join(cmd) + "\n"); log.flush()
            subprocess.run(cmd, stdout=log, stderr=log, check=True)
            objects.append(str(obj))
        binary = out / "abyss_xcheck"
        subprocess.run([cc, *objects, *sdl, "-lz", "-lbz2", "-pthread", "-o", str(binary)], stdout=log, stderr=log, check=True)
    return binary


def kind(name: str) -> str:
    low = name.lower().replace("/", "\\")
    if low.endswith(".dc6"): return "dc6"
    if low.endswith("\\pal.dat"): return "pal"
    if low.endswith(".tbl") and "\\font" in low: return "font"
    if low.endswith(".wav"): return "wav"
    return "raw"


def select(names: list[str], limit: int) -> list[str]:
    groups: dict[str, list[str]] = {}
    for name in sorted(set(names)):
        groups.setdefault(kind(name), []).append(name)
    chosen = []
    for group in groups.values():
        # Even spacing avoids checking only one alphabetical asset family.
        n = min(len(group), limit)
        chosen += [group[i * len(group) // n] for i in range(n)]
    return chosen


def classify(returncode: int) -> str:
    """Bucket a runner exit code: pass, unsupported, or fail.

    Exit 4 is a runner-classified unsupported case; it is never a pass and
    never merged into decoder failures, so sweep counts stay interpretable.
    """
    if returncode == 0:
        return "pass"
    if returncode == 4:
        return "unsupported"
    return "fail"


def run(binary: Path, archives: list[Path], out: Path, limit: int, timeout: int) -> dict:
    totals: Counter = Counter()
    outcomes: Counter = Counter()
    failures = []
    unsupported = []
    with (out / "members.jsonl").open("w") as log:
        for archive in archives:
            try:
                listed = subprocess.run([str(binary), str(archive), "-", "list"],
                                        capture_output=True, text=True, timeout=timeout)
            except subprocess.TimeoutExpired:
                failures.append({"archive": str(archive), "stage": "list",
                                 "stderr": f"list timeout after {timeout}s"})
                continue
            if listed.returncode:
                failures.append({"archive": str(archive), "stage": "list", "stderr": listed.stderr})
                continue
            names = select(listed.stdout.splitlines(), limit)
            archive_counts: Counter = Counter()
            for name in names:
                command = [str(binary), str(archive), name, kind(name)]
                row = {"archive": str(archive), "member": name, "kind": kind(name), "command": shlex.join(command)}
                try:
                    proc = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
                    row.update(returncode=proc.returncode, stderr=proc.stderr[-4000:])
                    verdict = classify(proc.returncode)
                    row["outcome"] = verdict
                    if verdict == "pass":
                        measured = json.loads(proc.stdout)
                        row["measurements"] = measured
                        totals.update(measured)
                        outcomes[kind(name) + "_pass"] += 1
                        archive_counts["pass"] += 1
                    elif verdict == "unsupported":
                        outcomes[kind(name) + "_unsupported"] += 1
                        unsupported.append(row)
                        archive_counts["unsupported"] += 1
                    else:
                        outcomes[kind(name) + "_fail"] += 1
                        failures.append(row)
                        archive_counts["fail"] += 1
                except subprocess.TimeoutExpired:
                    row.update(returncode="timeout")
                    failures.append(row)
                    outcomes[kind(name) + "_timeout"] += 1
                    archive_counts["timeout"] += 1
                log.write(json.dumps(row) + "\n"); log.flush()
            print(archive.name, dict(archive_counts), flush=True)
    summary = {"archives": [str(a) for a in archives], "limit_per_kind_per_archive": limit,
               "outcomes": dict(outcomes), "totals": dict(totals), "failures": failures,
               "unsupported": unsupported,
               "unsupported_note": "runner exit 4 (e.g. non-Woo font layout precheck); "
                                   "classified separately, never counted as a pass",
               "font_note": "layout check only: no native font TBL API",
               "wav_note": "MPQ WAV decompression compared to Abyss; RIFF/PCM parsing compared to SDL2"}
    (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets", type=Path, help="Explicit MPQ directory; no silent version fallback")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--cc", default="gcc", choices=["gcc", "clang"])
    parser.add_argument("--limit", type=int, default=40)
    parser.add_argument("--timeout", type=int, default=15)
    parser.add_argument("--build-only", action="store_true")
    args = parser.parse_args()
    BUILD.mkdir(parents=True, exist_ok=True)
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="xcheck-", dir=BUILD))
    if not out.is_relative_to(BUILD.resolve()): parser.error("--out must be under the xcheck build root")
    if args.limit < 1 or args.timeout < 1: parser.error("limit and timeout must be positive")
    print("output:", out, flush=True)
    binary = build(out, args.cc)
    print("binary:", binary, flush=True)
    if args.build_only: return 0
    if not args.assets: parser.error("--assets is required unless --build-only")
    archives = sorted(p.resolve() for p in args.assets.rglob("*") if p.suffix.lower() == ".mpq")
    if not archives: parser.error("no MPQs in requested directory")
    summary = run(binary, archives, out, args.limit, args.timeout)
    print(json.dumps({k: summary[k] for k in ["outcomes", "totals"]}, sort_keys=True))
    print("failures:", len(summary["failures"]), "unsupported:", len(summary["unsupported"]))
    # Unsupported members are not passes: any nonpassing member fails the sweep.
    return int(bool(summary["failures"]) or bool(summary["unsupported"]))


if __name__ == "__main__":
    raise SystemExit(main())
