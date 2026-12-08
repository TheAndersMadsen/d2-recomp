#!/usr/bin/env python3
"""Private source edits for owner review: cache, raster copy, line validation.

Uses an existing frozen matrix. Never modifies shared runtime/codegen files.
"""
import argparse
import json
import os
from pathlib import Path
import random
import shutil

from run import ROOT, RUNTIME, command, dump, private, summary


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("source shape changed: " + old[:70])
    return text.replace(old, new)


def patches(snap, dest):
    cpu = (snap/"src/cpu.c").read_text()
    cpu = once(cpu, "static uint32_t          g_target_count;", """static uint32_t          g_target_count;
/* set_targets already requires external quiescence; this generation invalidates
 * every thread's cache, including same-address table replacement. */
static uint64_t perf_generation;
static _Thread_local uint64_t perf_seen;
static _Thread_local const d2r_target *perf_cache[64];""")
    cpu = once(cpu, "    g_targets = sorted;", "    ++perf_generation;\n    g_targets = sorted;")
    cpu = once(cpu, "const d2r_target *d2r_find_target(uint32_t addr) {", """const d2r_target *d2r_find_target(uint32_t addr) {
    if (perf_seen != perf_generation) {
        memset(perf_cache, 0, sizeof perf_cache); perf_seen = perf_generation;
    }
    uint32_t slot = ((addr >> 4) ^ (addr >> 12)) & 63u;
    const d2r_target *cached = perf_cache[slot];
    if (cached && cached->addr == addr) return cached;""")
    cpu = once(cpu, "            return &g_targets[mid];", "            perf_cache[slot] = &g_targets[mid];\n            return &g_targets[mid];")
    (dest/"cpu.c").write_text(cpu)
    raster = (snap/"src/raster.c").read_text()
    raster = once(raster, "    size_t scratch_bytes = (size_t)x.count * y.count;", """    /* Conservative full-surface disjointness; arbitrary overlap keeps the
     * original snapshot semantics and validation/error paths. */
    uintptr_t sa = (uintptr_t)src->indices, da = (uintptr_t)dst->indices;
    size_t ss = (size_t)(src->h - 1u) * src->pitch + src->w;
    size_t ds = (size_t)(dst->h - 1u) * dst->pitch + dst->w;
    int disjoint = sa <= da ? ss <= da - sa : ds <= sa - da;
    if (disjoint && (!options || (!options->translation && !options->transparent))) {
        for (uint32_t row = 0; row < y.count; ++row)
            memcpy(dst->indices + (size_t)(y.dst + row) * dst->pitch + x.dst,
                   src->indices + (size_t)(y.src + row) * src->pitch + x.src, x.count);
        return D2R_RASTER_OK;
    }
    size_t scratch_bytes = (size_t)x.count * y.count;""")
    (dest/"raster.c").write_text(raster)
    driver = (snap/"src/d2gfx_driver.c").read_text()
    driver = once(driver, "static void put_pixel(int32_t x, int32_t y, uint8_t color) {\n    if (x < 0 || x >= W() || y < 0 || y >= H()) return;\n    uint8_t *p = fb_host();", "static void put_pixel(uint8_t *p, int32_t x, int32_t y, uint8_t color) {\n    if (x < 0 || x >= W() || y < 0 || y >= H()) return;")
    # Both line routines contain no guest calls or mapping changes in the loop.
    import re
    driver, count = re.subn(r"(static void (?:dda_line|s_draw_line)\([^\{]+\{)",
                            r"\1\n    uint8_t *pixels = fb_host();", driver)
    if count != 2: raise ValueError("line routine shape changed")
    driver, count = re.subn(r"    put_pixel\(x, y, (color|col)\);", r"    put_pixel(pixels, x, y, \1);", driver)
    if count != 4: raise ValueError("pixel call shape changed")
    (dest/"d2gfx_driver.c").write_text(driver)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--cpu", type=int, default=2)
    args = ap.parse_args()
    out = private(args.matrix); snap = out/"snapshot"
    dest = out/"experiments"; dest.mkdir(exist_ok=False)
    patched = dest/"patched"; patched.mkdir()
    patches(snap, patched)
    # Freeze authored probes and test sources before compilation.
    shutil.copy2(ROOT/"tools/perf/driver.c", dest/"driver.c")
    for name in ("cpu_test.c", "dispatch_test.c", "raster_test.c", "d2gfx_driver_test.c"):
        shutil.copy2(ROOT/"runtime/src"/name, patched/name)
    tests = []
    for cc in ("gcc", "clang"):
        flags = [cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                 "-I"+str(snap/"include"), "-I"+str(snap/"src")]
        for name in ("cpu", "dispatch", "raster", "d2gfx_driver", "address_space"):
            sources = [snap/"src/address_space.c"]
            if name == "address_space":
                extra = ["-DD2R_SELFTEST"]
            elif name == "cpu":
                sources += [patched/"cpu.c", patched/"cpu_test.c"]; extra = []
            elif name == "dispatch":
                sources += [snap/"src/dispatch.c", patched/"dispatch_test.c"]; extra = []
            elif name == "raster":
                sources += [patched/"raster.c", patched/"raster_test.c"]; extra = []
            else:
                # d2gfx_driver_test includes cpu/dispatch/raster from its own dir.
                sources += [patched/"d2gfx_driver.c", patched/"d2gfx_driver_test.c"]; extra = []
            exe = dest/f"{cc}-{name}-test"
            r, _ = command(flags + extra + sources + ["-pthread", "-lm", "-o", exe], exe.with_suffix(".build.log"))
            tests.append(r)
            r, p = command([exe], exe.with_suffix(".run.log")); tests.append(r)
            print(cc, name, p.stdout.strip().splitlines()[-1], flush=True)
    dump(dest/"checks.json", tests)
    flags = ["gcc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I"+str(snap/"include")]
    variants = {"base": {}, "cache": {"cpu": patched/"cpu.c"},
                "raster": {"raster": patched/"raster.c"},
                "driver": {"d2gfx_driver": patched/"d2gfx_driver.c"}}
    for variant, overrides in variants.items():
        for mode in ("micro", "driver"):
            src = snap/"micro.c" if mode == "micro" else dest/"driver.c"
            names = RUNTIME + (("d2gfx_driver",) if mode == "driver" else ())
            sources = [src] + [overrides.get(n, out/"o2"/(n+".o")) for n in names]
            exe = dest/f"{variant}-{mode}"
            command(flags + sources + ["-pthread", "-lm", "-o", exe], exe.with_suffix(".build.log"))
    os.sched_setaffinity(0, {args.cpu})
    raw = []; rng = random.Random(1007)
    for run in range(8):
        order = list(variants); rng.shuffle(order)
        for variant in order:
            metrics = {}
            for mode in ("micro", "driver"):
                argv = [dest/f"{variant}-{mode}"]
                if mode == "micro": argv += ["2000000", snap/"Game.exe"]
                _, p = command(argv, dest/f"{variant}-{mode}-{run}.log")
                for line in p.stdout.splitlines():
                    name, n, wall, cpu, checksum = line.split()
                    metrics[name] = {"wall_ns": float(wall), "cpu_ns": float(cpu), "checksum": checksum}
            raw.append({"run": run, "variant": variant, "metrics": metrics})
        dump(dest/"raw.json", raw)
    results = {}
    for variant in variants:
        rows = [r["metrics"] for r in raw if r["variant"] == variant and r["run"]]
        results[variant] = {name: {clock: summary([r[name][clock] for r in rows])
                                  for clock in ("wall_ns", "cpu_ns")} for name in rows[0]}
    dump(dest/"results.json", results)
    for variant, name in (("cache", "dispatch_repeated_16k"), ("cache", "dispatch_random_16k"),
                          ("raster", "raster_800x600_opaque_frame"), ("driver", "driver_line_800_pixels")):
        a = results["base"][name]["cpu_ns"]["median"]; b = results[variant][name]["cpu_ns"]["median"]
        print(variant, name, f"{a:.3f} -> {b:.3f} ns; speedup {a/b:.3f}x", flush=True)


if __name__ == "__main__": main()
