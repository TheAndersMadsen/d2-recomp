#!/usr/bin/env python3
"""Count runtime/helper entries separately from timings on a frozen perf matrix."""
import argparse
import json
from pathlib import Path
import re
import shutil
import sys

from run import ROOT, RUNTIME, command, digest, dump, private


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--matrix", type=Path, required=True)
    args = p.parse_args()
    out = private(args.matrix)
    dest = out / "instrumented"
    dest.mkdir(exist_ok=False)
    snap = out / "snapshot"
    inputs = json.loads((out / "inputs.json").read_text())
    shutil.copy2(ROOT/"tools/perf/profile.c", dest/"profile.c")
    dump(dest/"counter-source.json", {"sha256": digest((dest/"profile.c").read_bytes())})
    common = ["gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
              "-fno-pie", "-I"+str(snap/"include")]
    commands = []
    for src in inputs["boot_sources"]:
        obj = dest / (Path(src).stem + ".o")
        defines = inputs["boot_defines"][Path(src).name]
        r, _ = command(common + defines + ["-finstrument-functions", "-c", src, "-o", obj], obj.with_suffix(".log"))
        commands.append(r)
    r, _ = command(common + ["-c", dest/"profile.c", "-o", dest/"profile.o"], dest/"profile.log")
    commands.append(r)
    for mode in ("boot", "proof"):
        if mode == "boot":
            files = [dest/(Path(s).stem+".o") for s in inputs["boot_sources"]] + [snap/"libgame114b.a"]
        else:
            files = [snap/"m1_proof.c", snap/"proof_closure.c", snap/"contracts.c"]
            files += [dest/(name+".o") for name in RUNTIME[:4]]
        r, _ = command(common + ["-finstrument-functions", "-DD2R_PROOF_OWN_TEB", *files,
                                dest/"profile.o", "-no-pie", "-pthread", "-lm", "-o", dest/mode],
                       dest/(mode+"-link.log"))
        commands.append(r)
        argv = [dest/mode, snap/"Game.exe"]
        if mode == "boot":
            root = dest/"sandbox"
            root.mkdir()
            argv = [dest/mode, "--image", snap/"Game.exe", "--root", root, "--entry", "0x6854f2",
                    "--cmdline", "Game.exe -w -ns", "--timeout", "120"]
        _, proc = command(argv, dest/(mode+".log"), 150)
        _, symbols = command(["nm", "-n", dest/mode], dest/(mode+"-symbols.log"))
        names = {}
        for line in symbols.stdout.splitlines():
            fields = line.split()
            if len(fields) == 3:
                try: names[int(fields[0], 16)] = fields[2]
                except ValueError: pass
        counts = {}
        for addr, count in re.findall(r"PERF_COUNT (0x[0-9a-f]+) (\d+)", proc.stderr):
            name = names.get(int(addr, 16), addr)
            counts[name] = counts.get(name, 0) + int(count)
        if not counts or "PERF_DROPPED 0" not in proc.stderr:
            raise RuntimeError("incomplete counters")
        dump(dest/(mode+"-counts.json"), dict(sorted(counts.items(), key=lambda kv: -kv[1])))
        print(mode, "top 12:", list(sorted(counts.items(), key=lambda kv: -kv[1]))[:12])
    dump(dest/"commands.json", commands)
    return 0


if __name__ == "__main__":
    sys.exit(main())
