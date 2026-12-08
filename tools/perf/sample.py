#!/usr/bin/env python3
"""Sample the real repeated Storm chain, excluding all instrumented counters."""
import argparse
import bisect
from collections import Counter
import os
from pathlib import Path
import re
import shutil

from run import ROOT, RUNTIME, command, dump, private


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--cpu", type=int, default=2)
    args = ap.parse_args()
    out = private(args.matrix); snap = out/"snapshot"
    dest = out/"samples"; dest.mkdir(exist_ok=False)
    shutil.copy2(ROOT/"tools/perf/sample.c", dest/"sample.c")
    files = [snap/"proof_bench.c", snap/"proof_closure.c", snap/"contracts.c", dest/"sample.c"]
    files += [snap/"src"/(n+".c") for n in RUNTIME[:4]]
    argv = ["gcc", "-std=c11", "-O2", "-g", "-Wall", "-Wextra", "-Werror",
            "-DD2R_PROOF_OWN_TEB", "-fno-omit-frame-pointer", "-no-pie", "-I"+str(snap/"include"),
            *files, "-pthread", "-lm", "-o", dest/"proof"]
    build, _ = command(argv, dest/"build.log")
    _, symbols = command(["nm", "-n", "-S", dest/"proof"], dest/"symbols.log")
    table = []
    for line in symbols.stdout.splitlines():
        fields = line.split()
        if len(fields) == 4 and fields[2] in ("t", "T"):
            table.append((int(fields[0], 16), int(fields[1], 16), fields[3]))
    table.sort(); starts = [t[0] for t in table]
    os.sched_setaffinity(0, {args.cpu})
    runs = []
    for run in range(3):
        _, p = command([dest/"proof", snap/"Game.exe", "100000"], dest/f"run-{run}.log")
        counts = Counter()
        for pc, lr in re.findall(r"PERF_SAMPLE ([0-9a-f]+) ([0-9a-f]+)", p.stderr):
            addr = int(pc, 16); i = bisect.bisect_right(starts, addr) - 1
            if i >= 0 and addr < table[i][0] + table[i][1]: name = table[i][2]
            else: name = "external_or_plt"
            counts[name] += 1
        total = sum(counts.values())
        if not total or "DROPPED 0" not in p.stderr: raise RuntimeError("sampler incomplete")
        runs.append({"total": total, "counts": dict(counts.most_common()),
                     "percent": {k: round(100*v/total, 3) for k, v in counts.most_common()}})
        print("run", run, "samples", total, "top", list(runs[-1]["percent"].items())[:10], flush=True)
    dump(dest/"report.json", {"build": build, "runs": runs,
                             "scope": "whole proof process dominated by 100000 repeated Storm table calls; PC attribution, LR captured but not unwound"})


if __name__ == "__main__": main()
