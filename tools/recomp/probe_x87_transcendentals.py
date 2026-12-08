#!/usr/bin/env python3
"""Probe the difftest oracle's x87 transcendental userops (F2XM1, FYL2X).

Runs deterministic fp80 input vectors through Unicorn's real F2XM1/FYL2X
(the difftest oracle), writes the observed outputs as literal vectors under
build/fp80-transcendental-probe/, then compiles a checker against
runtime/src/fp80.c and reports how many outputs d2r_x87_f2xm1_x /
d2r_x87_log2_x reproduce.

Established (2026-10-09, wave-44):
- The oracle computes BOTH ops fp80 -> binary64 -> its frozen libm ->
  fp80 widening and reports NO status bits (no PE even on inexact, no C1).
- f2xm1 matches pow(2.0, (double)x) - 1.0 on 65/65 probed inputs (incl.
  one invalid pseudo-NaN canonicalization); pow and exp2 agree throughout.
- log2 matches log2((double)x) on 27/40 - the oracle's frozen libm
  differs from the link-time libm by one binary64 ulp on the rest. Those
  cases are the named FYL2X oracle-narrowing divergence class (the
  lifted FYL2X multiply also stays in fp80 per the p-code model, where
  the oracle narrows the product to binary64).

Deterministic (seeded PRNG, fixed edge vectors). stdlib-only except
`unicorn`, which it re-execs under build/venv to find (the difftest
convention); skips cleanly when neither has it.
"""
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "fp80-transcendental-probe"


def oracle(code, st0, st1=None):
    from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32
    from unicorn.x86_const import (UC_X86_REG_FP0, UC_X86_REG_FP1,
                                   UC_X86_REG_FPSW, UC_X86_REG_FPTAG)
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    CODE = 0x1000
    mu.mem_map(CODE, 0x1000)
    mu.mem_write(CODE, code + b"\xf4")
    mu.reg_write(UC_X86_REG_FP0, (st0 & (2**64 - 1), (st0 >> 64) & 0xFFFF))
    if st1 is not None:
        mu.reg_write(UC_X86_REG_FP1,
                     (st1 & (2**64 - 1), (st1 >> 64) & 0xFFFF))
    mu.reg_write(UC_X86_REG_FPSW, 0)
    mu.reg_write(UC_X86_REG_FPTAG, 0)
    mu.emu_start(CODE, CODE + len(code) + 1, count=100)
    sw = mu.reg_read(UC_X86_REG_FPSW)
    top = (sw >> 11) & 7
    sig, se = mu.reg_read(UC_X86_REG_FP0 + top)
    return sig, se, sw


def vectors():
    import random
    F2XM1, FYL2X = b"\xd9\xf0", b"\xd9\xf1"
    f2, lg = [], []
    random.seed(44)
    for _ in range(60):                      # |x| in (2^-62, 1]
        se = random.randint(16383 - 62, 16383)
        sig = random.getrandbits(64) | (1 << 63)
        f2.append(((se << 64) | sig,))
    random.seed(45)
    for _ in range(40):                      # x in [1, 2^40]
        se = random.randint(16383, 16423)
        sig = random.getrandbits(64) | (1 << 63)
        lg.append(((se << 64) | sig,))
    one = (0x3FFF << 64) | (1 << 63)         # st1 = 1.0
    # edges (incl. the oracle's out-of-domain and invalid-encoding behavior)
    f2 += [((0x3FFE << 64) | (1 << 63),), ((0x3FFF << 64) | (1 << 63),),
           ((0xBFFE << 64) | (1 << 63),), ((0xBFFF << 64) | (1 << 63),),
           ((0x7FFF << 64) | (1 << 63),), ((0x7FFF << 64) | (3 << 62),),
           ((0x3FFF << 64),)]                 # pseudo-NaN (sig 0, exp ok)
    lg += [((0x4000 << 64) | 0xC90FDAA22168C235,),   # pi
           ((0x3FFF << 64) | (1 << 63),),            # 1.0 -> 0
           ((0x4000 << 64) | (1 << 63),)]            # 2.0 -> 1
    out = {"f2xm1": [], "log2": []}
    for st0, in f2:
        sig, se, sw = oracle(F2XM1, st0)
        out["f2xm1"].append((st0, sig, se, sw))
    for st0, in lg:
        sig, se, sw = oracle(FYL2X, st0, one)
        out["log2"].append((st0, sig, se, sw))
    return out


CHECKER = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "d2r/fp80.h"
#include "d2r/cpu.h"
static d2r_cpu cpu;
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "r");
    char line[128]; int n = 0, ok = 0;
    int is_f2 = argv[2][0] == 'f';
    while (fgets(line, sizeof line, f)) {
        char hi[5] = {0}, lo[17] = {0}, ors[17] = {0}, oes[5] = {0};
        if (sscanf(line, "%4s%16s %16s:%4s", hi, lo, ors, oes) != 4) continue;
        unsigned __int128 in =
            ((unsigned __int128)strtoul(hi, 0, 16) << 64)
            | strtoull(lo, 0, 16);
        uint64_t osig = strtoull(ors, 0, 16);
        uint16_t ose = (uint16_t)strtoul(oes, 0, 16);
        d2r_u128 out = is_f2 ? d2r_x87_f2xm1_x(&cpu, in)
                             : d2r_x87_log2_x(&cpu, in);
        ok += ((uint64_t)out == osig)
           && ((uint16_t)(out >> 64) == ose);
        n++;
    }
    printf("%d/%d\n", ok, n);
    return 0;
}
"""


def main():
    try:
        import unicorn  # noqa: F401
    except ImportError:
        venv = ROOT / "build" / "venv" / "bin" / "python"
        if venv.is_file():
            sys.exit(subprocess.run([str(venv), __file__]).returncode)
        print("SKIP: unicorn unavailable (build/venv missing)")
        return
    OUT.mkdir(parents=True, exist_ok=True)
    vec = vectors()
    rows = {}
    for name, entries in vec.items():
        lines = [f"{st0:016x} {sig:016x}:{se:04x}"
                 for st0, sig, se, _sw in entries]
        p = OUT / f"{name}-oracle.txt"
        p.write_text("\n".join(lines) + "\n")
        sws = sorted({sw for _st0, _sig, _se, sw in entries})
        (OUT / f"{name}-statuswords.txt").write_text(
            "\n".join(f"{sw:04x}" for sw in sws) + "\n")
        checker = OUT / "checker.c"
        checker.write_text(CHECKER)
        subprocess.run(["gcc", "-std=c11", "-O1", "-Wall",
                        "-I", str(ROOT / "runtime/include"),
                        "-o", str(OUT / "checker"), str(checker),
                        str(ROOT / "runtime/src/fp80.c"), "-lm"], check=True)
        r = subprocess.run([str(OUT / "checker"), str(p), name[0]],
                           capture_output=True, text=True, check=True)
        rows[name] = r.stdout.strip()
        print(f"{name}: impl reproduces {rows[name]} oracle outputs; "
              f"status words observed: "
              f"{[format(s, '04x') for s in sws]}")
    (OUT / "summary.txt").write_text(
        "oracle-scoped fp80 transcendental probe (see script docstring)\n"
        + "".join(f"{k}: {v}\n" for k, v in sorted(rows.items())))


if __name__ == "__main__":
    main()
