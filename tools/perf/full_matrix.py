#!/usr/bin/env python3
"""Recompile all frozen generated TUs privately (at most three workers).

Extends run.py's inexpensive five-function study to complete native archives.
It does not relift, regenerate Blizzard-derived code into tracked files, or
modify the canonical archive. Compiler variants use run.py's frozen runtime.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
from pathlib import Path
import random
import re
import time

from run import ROOT, RUNTIME, VARIANTS, command, digest, dump, private, summary


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--variants", nargs="+", default=[k for k in VARIANTS if k != "o2_width"], choices=list(VARIANTS)[:-1])
    ap.add_argument("--jobs", type=int, choices=(1,2,3), default=3)
    ap.add_argument("--cpu", type=int, default=2)
    args = ap.parse_args(); matrix=private(args.matrix); snap=matrix/"snapshot"
    out=private(args.out); out.mkdir(parents=True, exist_ok=False)
    source=out/"src"; source.mkdir(); manifest={}
    for p in sorted((ROOT/"build/game/src").iterdir()):
        if p.suffix not in (".c", ".h"): continue
        data=p.read_bytes(); (source/p.name).write_bytes(data)
        manifest[p.name]={"sha256":digest(data),"bytes":len(data)}
    dump(out/"inputs.json",manifest)
    sources=sorted(source.glob("*.c"),key=lambda p:-p.stat().st_size)
    flags=["gcc","-std=c11","-Wall","-Wextra","-Werror","-I"+str(snap/"include")]
    records=[]; proof_results={}
    for variant in args.variants:
        dest=out/variant; dest.mkdir(); start=time.monotonic()
        opts=VARIANTS[variant]
        def compile_one(p):
            obj=dest/(p.stem+".o")
            record,_=command(flags+opts+["-c",p,"-o",obj],obj.with_suffix(".log"),900)
            return obj,record
        objects=[]
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            future=[pool.submit(compile_one,p) for p in sources]
            for i,f in enumerate(as_completed(future),1):
                obj,record=f.result(); objects.append(obj); records.append(record)
                if i%10==0 or i==len(sources): print(variant,f"{i}/{len(sources)} TUs",f"{time.monotonic()-start:.1f}s",flush=True)
        command(["gcc-ar","rcs",dest/"libgame114b.a",*sorted(objects)],dest/"archive.log")
        for mode in ("proof","boot"):
            if mode=="proof":
                files=[snap/"proof_bench.c"]+[matrix/variant/(n+".o") for n in RUNTIME[:4]]
            else:
                inputs=json.loads((matrix/"inputs.json").read_text())
                files=[matrix/variant/(Path(p).stem+".o") for p in inputs['boot_sources']]
            record,_=command(flags+opts+["-DD2R_PROOF_OWN_TEB",*files,dest/"libgame114b.a","-pthread","-lm","-o",dest/mode],dest/(mode+"-link.log"),900)
            records.append(record)
        _,p=command([dest/"proof",snap/"Game.exe"],dest/"proof.log")
        equal=p.stdout==(snap/"m1_oracle.txt").read_text()
        proof_results[variant]={"oracle_equal":equal,"archive_bytes":(dest/"libgame114b.a").stat().st_size,
                                "proof_bytes":(dest/"proof").stat().st_size,"boot_bytes":(dest/"boot").stat().st_size,
                                "build_seconds":time.monotonic()-start}
        dump(out/"builds.json",records); dump(out/"proofs.json",proof_results)
        if not equal: raise RuntimeError("full archive proof mismatch: "+variant)
    os.sched_setaffinity(0,{args.cpu}); rng=random.Random(2026); raw=[]
    for run in range(8):
        order=list(args.variants); rng.shuffle(order)
        for variant in order:
            dest=out/variant
            _,p=command([dest/"proof",snap/"Game.exe","3000"],dest/f"storm-{run}.log")
            m=re.search(r"PERF_STORM (\d+) ([\d.]+) ([\d.]+)",p.stderr)
            sandbox=dest/f"sandbox-{run}"; sandbox.mkdir()
            began=time.monotonic()
            _,boot=command([dest/"boot","--image",snap/"Game.exe","--entry","0x6854f2","--root",sandbox,
                            "--cmdline","Game.exe -w -ns","--timeout","120"],dest/f"boot-{run}.log",150)
            stats=re.search(r"STATS import_calls=(\d+) shim_calls=(\d+) unresolved=(\d+)",boot.stdout)
            if not stats or int(stats[1])==0 or int(stats[3]): raise RuntimeError("boot trace missing/unresolved")
            raw.append({"run":run,"variant":variant,"storm_wall_ns":float(m[2]),"storm_cpu_ns":float(m[3]),
                        "boot_wall_ms":(time.monotonic()-began)*1000,"boot_stats":list(map(int,stats.groups()))})
        dump(out/"raw.json",raw); print("full round",run,"complete",flush=True)
    results={v:{metric:summary([r[metric] for r in raw if r['variant']==v and r['run']])
                for metric in ('storm_wall_ns','storm_cpu_ns','boot_wall_ms')} for v in args.variants}
    dump(out/"results.json",results)
    for v,r in results.items(): print(v,"storm_ns",r['storm_cpu_ns']['median'],"boot_ms",r['boot_wall_ms']['median'],flush=True)


if __name__=="__main__": main()
