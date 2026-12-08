#!/usr/bin/env python3
"""Frozen-input native cost study. Only emits private artifacts in build/perf.

The proof matrix recompiles just the direct-call closure of its four entries.
The boot matrix recompiles runtime/adapters and retains the frozen O1 archive.
Neither is a claim to recompile or benchmark the entire game at O3/LTO.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import random
import re
import shutil
import statistics
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
RUNTIME = ("dispatch", "cpu", "address_space", "pe_image", "raster", "palette")
VARIANTS = {
    "o2": ["-O2"],
    "o2_nosa": ["-O2", "-fno-strict-aliasing"],
    "o3": ["-O3"],
    "o3_nosa": ["-O3", "-fno-strict-aliasing"],
    "o3_lto": ["-O3", "-flto=1"],
    "o3_lto_nosa": ["-O3", "-flto=1", "-fno-strict-aliasing"],
    "o2_width": ["-O2"],
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def private(path):
    path = Path(path).resolve()
    base = (ROOT / "build/perf").resolve()
    if path == base or not path.is_relative_to(base):
        raise ValueError("use a new directory strictly under build/perf")
    return path


def dump(path, obj):
    path.write_text(json.dumps(obj, indent=2) + "\n")


def command(argv, log, timeout=300):
    start = time.monotonic()
    p = subprocess.run(list(map(str, argv)), cwd=ROOT, capture_output=True,
                       text=True, timeout=timeout)
    log.write_text(p.stdout + p.stderr)
    if p.returncode:
        raise RuntimeError(f"command rc={p.returncode}: {argv}; see {log}")
    return {"argv": list(map(str, argv)), "seconds": time.monotonic()-start,
            "log": str(log), "warnings": p.stderr.count("warning:")}, p


def width_specialize(source):
    """Rewrite constant 1/2/4-byte accesses; preserve load uint64 promotion.

    Balanced parentheses are required: generated addresses contain casts/calls.
    8-byte accesses deliberately retain split-access/wrap semantics.
    """
    pattern = re.compile(r"\bd2r_(load|store)\(")
    parts, last, count = [], 0, 0
    for m in pattern.finditer(source):
        depth, begin, args, end = 1, m.end(), [], m.end()
        for end in range(begin, len(source)):
            ch = source[end]
            if ch == "(": depth += 1
            elif ch == ")": depth -= 1
            if ch == "," and depth == 1:
                args.append(source[begin:end].strip()); begin = end + 1
            elif depth == 0:
                args.append(source[begin:end].strip()); break
        if depth or len(args) != (4 if m[1] == "load" else 5):
            raise ValueError("unrecognized generated access")
        if args[2] not in ("1u", "2u", "4u"):
            continue
        bits = int(args.pop(2)[:-1]) * 8
        call = f"d2r_{m[1]}{bits}({', '.join(args)})"
        if m[1] == "load": call = f"((uint64_t){call})"
        parts += [source[last:m.start()], call]
        last = end + 1; count += 1
    parts.append(source[last:])
    return "".join(parts), count


UNSIGNED_HELPERS = r'''
#include "d2r/cpu.h"
static inline uint64_t d2r_perf_div(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (size < 8) {
        uint64_t mask = size ? ((uint64_t)1 << (8u * size)) - 1 : 0;
        a &= mask; b &= mask;
    }
    if (!b) { d2r_trap("INT_DIV by zero", pc); return 0; }
    return a / b;
}
static inline uint64_t d2r_perf_rem(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (size < 8) {
        uint64_t mask = size ? ((uint64_t)1 << (8u * size)) - 1 : 0;
        a &= mask; b &= mask;
    }
    if (!b) { d2r_trap("INT_REM by zero", pc); return 0; }
    return a % b;
}
'''


def inline_unsigned_math(source):
    source, changes = re.subn(r"\bd2r_(div|rem)\(", r"d2r_perf_\1(", source)
    return (UNSIGNED_HELPERS + source if changes else source), changes


def freeze(out, probe):
    snap = out / "snapshot"
    manifest = {}
    def copy(src, dst):
        data = src.read_bytes()
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(data)
        manifest[str(src.relative_to(ROOT))] = {"sha256": digest(data), "bytes": len(data),
                                               "snapshot": str(dst.relative_to(out))}
    # Use the already frozen boot inputs for runtime consistency.
    report = json.loads((probe / "report.json").read_text())
    includes = Path(next(a[2:] for a in report["build"]["units"][0]["artifact_argv"]
                         if a.startswith("-I")))
    for p in includes.rglob("*.h"):
        copy(p, snap / "include" / p.relative_to(includes))
    boot_sources = []
    boot_defines = {}
    for unit in report["build"]["units"]:
        p = Path(unit["src"])
        dst = snap / "src" / p.name
        copy(p, dst); boot_sources.append(str(dst))
        boot_defines[p.name] = [a for a in unit["artifact_argv"] if a.startswith("-D")]
    library = next(Path(a) for a in report["build"]["link_argv"] if a.endswith(".a"))
    copy(library, snap / "libgame114b.a")
    image = Path(report["runs"][0]["cmd"][2])
    copy(image, snap / "Game.exe")
    for name in ("m1_proof.c", "m1_oracle.txt"):
        copy(ROOT / "build/game" / name, snap / name)
    for name in ("micro.c", "profile.c"):
        copy(ROOT / "tools/perf" / name, snap / name)
    for name in ("game_protos.h", "contracts.c"):
        copy(ROOT / "build/game/src" / name, snap / name)
    # Index generated definitions without storing any game-derived data in tools/.
    bodies = {}
    for path in sorted((ROOT / "build/game/src").glob("*.c")):
        data = path.read_bytes(); text = data.decode()
        matches = list(re.finditer(r"^void (f_[0-9a-fA-F]{8})\(d2r_cpu \*c\) \{", text, re.M))
        if not matches: continue
        manifest[str(path.relative_to(ROOT))] = {"sha256": digest(data), "bytes": len(data)}
        for m in matches:
            end = text.index("\n}", m.end()) + 2
            bodies[m[1]] = text[m.start():end]
    selected = set(); todo = ["f_0068e662", "f_00687f96", "f_00516d70", "f_00516bc0"]
    while todo:
        name = todo.pop()
        if name in selected: continue
        body = bodies[name]; selected.add(name)
        todo.extend(set(re.findall(r"\b(f_[0-9a-fA-F]{8})\(c\)", body)) - selected)
    code = '#include "game_protos.h"\n#include <math.h>\n'
    code += "\n\n".join(bodies[n] for n in sorted(selected))
    code += "\nconst d2r_target g_d2r_targets[] = {\n"
    code += "".join(f"{{0x{n[2:]}u, {n}}},\n" for n in sorted(selected))
    code += f"}};\nconst uint32_t g_d2r_target_count = {len(selected)}u;\n"
    (snap / "proof_closure.c").write_text(code)
    specialized, changes = width_specialize(code)
    (snap / "proof_width.c").write_text(specialized)
    # Original proof stays intact. A second harness measures repeated real chains
    # after running all original proof comparisons, outside I/O and snapshot copies.
    proof = (snap / "m1_proof.c").read_text().replace("#include <stdio.h>", "#include <stdio.h>\n#include <time.h>")
    timing = '''
    if (argc > 2) {
        const unsigned repeats = (unsigned)strtoul(argv[2], NULL, 10);
        struct timespec w0, w1, c0, c1;
        clock_gettime(CLOCK_MONOTONIC, &w0);
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
        for (unsigned i = 0; i < repeats; ++i)
            (void)d2r_call_guest(&cpu, 0x516d70u, NULL, 0);
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
        clock_gettime(CLOCK_MONOTONIC, &w1);
        double wall = (w1.tv_sec-w0.tv_sec)*1e9 + w1.tv_nsec-w0.tv_nsec;
        double used = (c1.tv_sec-c0.tv_sec)*1e9 + c1.tv_nsec-c0.tv_nsec;
        fprintf(stderr, "PERF_STORM %u %.3f %.3f\\n", repeats, wall/repeats, used/repeats);
    }
'''
    (snap / "proof_bench.c").write_text(proof.replace("    d2r_dispatch_stats st", timing + "    d2r_dispatch_stats st"))
    dump(out / "inputs.json", {"files": manifest, "closure_entries": sorted(selected),
                              "width_rewrites": changes, "boot_sources": boot_sources,
                              "boot_defines": boot_defines})
    return boot_sources


def build(out, cc, boot_sources):
    snap = out / "snapshot"; records = []
    defines = json.loads((out/"inputs.json").read_text())["boot_defines"]
    common = [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I"+str(snap/"include")]
    for variant, flags in VARIANTS.items():
        dest = out / variant; dest.mkdir()
        objs = []
        # Serial compilation prevents exceeding the fleet's three-job limit.
        for source in boot_sources:
            obj = dest / (Path(source).stem + ".o")
            r, _ = command(common + flags + defines[Path(source).name] + ["-c", source, "-o", obj], obj.with_suffix(".log"))
            records.append(r); objs.append(obj)
        for name in ("micro", "proof", "proof_bench", "boot"):
            exe = dest / name
            if name == "micro":
                files = [snap/"micro.c"] + [dest/(n+".o") for n in RUNTIME]
            elif name == "boot": files = objs + [snap/"libgame114b.a"]
            else:
                files = [snap/("m1_proof.c" if name == "proof" else "proof_bench.c"),
                         snap/("proof_width.c" if variant == "o2_width" else "proof_closure.c"),
                         snap/"contracts.c"] + [dest/(n+".o") for n in RUNTIME[:4]]
            r, _ = command(common + flags + ["-DD2R_PROOF_OWN_TEB", *files,
                                            "-pthread", "-lm", "-o", exe], dest/(name+"-link.log"))
            records.append(r)
        print("built", variant, flush=True)
        dump(out / "builds.json", records)


def summary(samples):
    return {"n": len(samples), "median": statistics.median(samples), "min": min(samples),
            "max": max(samples), "samples": samples}


def measure(out, repeats, cpu):
    if cpu is not None: os.sched_setaffinity(0, {cpu})
    snap = out/"snapshot"; raw = []; rng = random.Random(1010)
    oracle = (snap/"m1_oracle.txt").read_text()
    proofs = {}
    for variant in VARIANTS:
        _, p = command([out/variant/"proof", snap/"Game.exe"], out/variant/"proof-output.log")
        proofs[variant] = {"oracle_equal": p.stdout == oracle, "sha256": digest(p.stdout.encode())}
        if p.stdout != oracle: raise RuntimeError("proof oracle mismatch: "+variant)
    dump(out/"proofs.json", proofs)
    for run in range(repeats + 1):
        order = list(VARIANTS); rng.shuffle(order)
        for variant in order:
            dest = out/variant
            _, p = command([dest/"micro", "2000000", snap/"Game.exe"], dest/f"micro-{run}.log")
            samples = {}
            for line in p.stdout.splitlines():
                name, n, wall, used, checksum = line.split()
                samples[name] = {"n": int(n), "wall_ns": float(wall), "cpu_ns": float(used),
                                 "checksum": checksum}
            _, p = command([dest/"proof_bench", snap/"Game.exe", "3000"], dest/f"storm-{run}.log")
            m = re.search(r"PERF_STORM (\d+) ([\d.]+) ([\d.]+)", p.stderr)
            samples["storm_table_chain"] = {"n": int(m[1]), "wall_ns": float(m[2]), "cpu_ns": float(m[3])}
            sandbox = dest / f"sandbox-{run}"
            sandbox.mkdir()
            started = time.monotonic()
            _, p = command([dest/"boot", "--image", snap/"Game.exe", "--entry", "0x6854f2",
                            "--cmdline", "Game.exe -w -ns", "--root", sandbox, "--timeout", "120"],
                           dest/f"boot-{run}.log", 130)
            samples["boot_process"] = {"n": 1, "wall_ns": (time.monotonic()-started)*1e9,
                                        "output_sha256": digest(p.stdout.encode())}
            stats = re.search(r"STATS import_calls=(\d+) shim_calls=(\d+) unresolved=(\d+)", p.stdout)
            if not stats or int(stats[1]) == 0 or int(stats[3]) != 0:
                raise RuntimeError("boot trace missing or unresolved calls; inspect log")
            samples["boot_process"]["stats"] = list(map(int, stats.groups()))
            raw.append({"run": run, "warmup": run == 0, "variant": variant, "samples": samples})
        dump(out/"raw.json", raw)
        print("round", run, "complete", flush=True)
    results = {}
    for variant in VARIANTS:
        runs = [r for r in raw if r["variant"] == variant and not r["warmup"]]
        results[variant] = {}
        for name in runs[0]["samples"]:
            results[variant][name] = {clock: summary([r["samples"][name][clock] for r in runs])
                                     for clock in ("wall_ns", "cpu_ns") if clock in runs[0]["samples"][name]}
    dump(out/"results.json", results)
    print("proofs: 7/7 byte-identical to stored Unicorn oracle (limited proof scope)")
    for variant, metrics in results.items():
        print(variant, "storm_ns", metrics["storm_table_chain"]["cpu_ns"]["median"],
              "boot_ms", round(metrics["boot_process"]["wall_ns"]["median"]/1e6, 3))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--probe", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--repeats", type=int, default=7)
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--measure-only", action="store_true")
    args = parser.parse_args()
    out = private(args.out)
    if args.repeats < 3: parser.error("at least three measured rounds required")
    if not args.measure_only:
        out.mkdir(parents=True, exist_ok=False)
        dump(out/"host.json", {"uname": list(os.uname()), "cpu_affinity": sorted(os.sched_getaffinity(0)),
                              "load": os.getloadavg(), "pin": args.cpu,
                              "compiler": subprocess.check_output([args.cc, "--version"], text=True),
                              "variants": VARIANTS, "started": time.time()})
        sources = freeze(out, args.probe.resolve())
        build(out, args.cc, sources)
    measure(out, args.repeats, args.cpu)


if __name__ == "__main__":
    main()
