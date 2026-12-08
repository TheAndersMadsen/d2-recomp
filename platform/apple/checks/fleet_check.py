#!/usr/bin/env python3
"""Run the required fleet gate in a private source snapshot, never shared build/."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import signal
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cc", choices=("gcc", "clang"), default="gcc")
    ap.add_argument("--timeout", type=int, default=480)
    args = ap.parse_args()
    parent = ROOT / "build/apple-shell-wave11"
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix=f"fleet-{args.cc}-", dir=parent))
    work = run / "work"
    work.mkdir()
    for name in ("Makefile", ".gitignore", "runtime", "tools", "tests", "metadata",
                 "platform", "docs", "third_party", "assets"):
        source, destination = ROOT / name, work / name
        if source.is_dir():
            shutil.copytree(source, destination, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        elif source.is_file():
            shutil.copy2(source, destination)
    for name in ("fib.exe", "fib_pcode.json", "glm-wave1/abi_contracts/verified_contracts.json"):
        source, destination = ROOT / "build" / name, work / "build" / name
        if source.is_file():
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)
    manifest = {str(p.relative_to(work)): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in work.rglob("*") if p.is_file()}
    (run / "source-sha256.json").write_text(json.dumps(manifest, indent=2) + "\n")
    command = ["nice", "-n", "10", "make", "-j1", "poc", "test", "runtime",
               f"CC={args.cc}", "CFLAGS=-std=c11 -O0 -g -Wall -Wextra -Werror"]
    print(f"RUN {run}", flush=True)
    started = time.monotonic()
    with (run / "make.log").open("w") as log:
        process = subprocess.Popen(command, cwd=work, stdout=log, stderr=subprocess.STDOUT,
                                   start_new_session=True,
                                   env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
        try:
            code = process.wait(timeout=args.timeout)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
            code = 124
            log.write("\nTIMEOUT: terminated only this private snapshot's process group\n")
    drift = [name for name, digest in manifest.items()
             if not name.startswith("build/") and
             (not (ROOT / name).is_file() or
              hashlib.sha256((ROOT / name).read_bytes()).hexdigest() != digest)]
    result = dict(source_drift=drift, command=command, cwd=str(work), exit=code,
                  seconds=round(time.monotonic() - started, 2), log=str(run / "make.log"))
    (run / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result), flush=True)
    return code


if __name__ == "__main__":
    raise SystemExit(main())
