#!/usr/bin/env python3
"""Measure guarded inline unsigned division/remainder on real proof chains."""
import argparse
import os
from pathlib import Path
import random
import re

from run import RUNTIME, UNSIGNED_HELPERS, command, dump, inline_unsigned_math, private, summary, width_specialize


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--cpu", type=int, default=2)
    args = ap.parse_args(); out = private(args.matrix); snap = out/"snapshot"
    dest = out/"math"; dest.mkdir(exist_ok=False)
    original = (snap/"proof_closure.c").read_text()
    candidate, changes = inline_unsigned_math(original)
    both, width_changes = width_specialize(candidate)
    dump(dest/"changes.json", {"unsigned_math": changes, "width": width_changes})
    variants = {"baseline": original, "inline": candidate, "inline_width": both}
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I"+str(snap/"include"), "-I"+str(snap)]
    oracle = (snap/"m1_oracle.txt").read_text(); builds = []
    for name, code in variants.items():
        source = dest/(name+".c"); source.write_text(code)
        exe = dest/name
        files = [snap/"proof_bench.c", source, snap/"contracts.c"]
        files += [out/"o2"/(n+".o") for n in RUNTIME[:4]]
        record, _ = command(["gcc", *flags, "-DD2R_PROOF_OWN_TEB", *files, "-pthread", "-lm", "-o", exe], dest/(name+"-build.log"))
        builds.append(record)
        _, proc = command([exe, snap/"Game.exe"], dest/(name+"-proof.log"))
        if proc.stdout != oracle: raise RuntimeError("oracle mismatch "+name)
    check = dest/"math_check.c"
    check.write_text(UNSIGNED_HELPERS+r'''
#include <stdio.h>
#include <string.h>
static unsigned traps;
static const char *what;
static uint32_t last_pc;
static void trap(const char *text, uint32_t pc, void *user) {
    (void)user; ++traps; what=text; last_pc=pc;
}
int main(void) {
    d2r_cpu_set_trap(trap,NULL);
    uint64_t x=1;
    for (unsigned i=0;i<100000;++i) {
        x=x*6364136223846793005ull+1;
        uint64_t a=x, b=x^(x>>17);
        if (i%7==0) b=0;
        if (i%11==0) b=1;
        if (i%13==0) b=1ull<<32;
        for (uint32_t size=0;size<=8;++size) {
            for (unsigned rem=0;rem<2;++rem) {
                traps=0; what=""; last_pc=0;
                uint64_t base=rem ? d2r_rem(a,b,size,123) : d2r_div(a,b,size,123);
                unsigned n=traps; const char *w=what; uint32_t pc=last_pc;
                traps=0; what=""; last_pc=0;
                uint64_t candidate=rem ? d2r_perf_rem(a,b,size,123) : d2r_perf_div(a,b,size,123);
                if (base!=candidate || traps!=n || pc!=last_pc || strcmp(w,what)) return 1;
            }
        }
    }
    puts("unsigned math: PASS (1800000 cases, widths 0..8, masked divisors, zero traps)");
    return 0;
}
''')
    for cc in ("gcc", "clang"):
        exe = dest/(cc+"-check")
        record, _ = command([cc, *flags, check, snap/"src/cpu.c", snap/"src/address_space.c", "-pthread", "-lm", "-o", exe], dest/(cc+"-build.log"))
        builds.append(record)
        _, proc = command([exe], dest/(cc+"-check.log")); print(cc, proc.stdout.strip(), flush=True)
    os.sched_setaffinity(0, {args.cpu}); raw=[]; rng=random.Random(77)
    for run in range(8):
        order=list(variants); rng.shuffle(order)
        for name in order:
            _, p=command([dest/name,snap/"Game.exe","10000"],dest/f"{name}-{run}.log")
            m=re.search(r"PERF_STORM (\d+) ([\d.]+) ([\d.]+)",p.stderr)
            raw.append({"run":run,"variant":name,"wall_ns":float(m[2]),"cpu_ns":float(m[3])})
    results={name:{clock:summary([r[clock] for r in raw if r['variant']==name and r['run']])
                  for clock in ('wall_ns','cpu_ns')} for name in variants}
    dump(dest/"results.json",results); dump(dest/"raw.json",raw); dump(dest/"builds.json",builds)
    for name, row in results.items(): print(name,row['cpu_ns'],flush=True)


if __name__ == "__main__": main()
