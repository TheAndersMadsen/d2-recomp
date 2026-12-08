#!/usr/bin/env python3
"""fist_recognizer_test.py — golden tests for the lifter's x87 FIST/FISTP
shape recognizer + integer-indefinite rule (wave 44 fist-recognizer lane).

Covers the gap left by docs/reversing/GAMEEXE_FLOAT_CORPUS.md finding 3
(FUN_0069d0be: `fistp dword [esp+0xc]` of +2^1041 — the oracle stores the
x87 integer indefinite 0x80000000, the binary64 ROUND->TRUNC path stored
0xFFFFFFFF) and the fp80-mode `fp80-unrecognized-FIST-dataflow` traps on
the four monolith FIST rows: real Ghidra bodies separate the ROUND
(frndint) from its TRUNC by the FISTP pop's stack-shuffle COPYs
(ST1->ST0 ... ST7->ST6), which the old adjacency-only recognizer rejected.

Through the ACTUAL pipeline (authored tiny P-code JSON fixtures ->
pcodelift.FuncLifter -> emitted C11 -> gcc/clang -Wall -Wextra -Werror -O1
-> run -> register/memory bytes vs golden literals), in both x87 modes:

  * the corpus shape ROUND -> 7 pop COPYs -> TRUNC folds to
    d2r_x87_fist_x (guest-RC rounding + integer store in one step);
  * the integer-indefinite rule: out-of-range / NaN / infinity FIST
    stores 0x8000 / 0x80000000 / 0x8000000000000000 per width (16/32/64)
    and raises the sticky IE bit; invalid conversions suppress newly
    generated PE/C1 (the fp80.c precision policy, DIFFTEST_FLOAT.md:
    pure integer software, never the host FPU);
  * rounding-mode cases: FIST rounds at the guest FPUCW RC — nearest
    (ties-to-even) default, down, up, chop; C1 = "rounded up", PE sticky;
  * the adjacent ROUND->TRUNC shape (no pop) still folds (FIST, 0xdb /2);
  * shapes the machine cannot prove still trap loudly
    (fp80-unrecognized-FIST-dataflow): a non-COPY op between the
    endpoints, a COPY that writes the temporary, a width mismatch;
  * non-float regressions untouched: plain FRNDINT (no image bytes)
    still lifts to d2r_x87_rndint_x, the direct FISTTP template still
    lifts to d2r_x87_trunc_x, binary64 integer code carries no x87.

Artifacts land in a unique per-run directory under
build/glm2-fist-recognizer/. Python stdlib only; exit 0 = all green.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))
import pcodelift as pl                                     # noqa: E402

BASE = 0x00401000           # synthetic entries: BASE + 0x40 * case index
RUNTIME_INC = ROOT / "runtime" / "include"

# register-file slots used by the fixtures (Ghidra x86:LE:32 layout)
ST0 = 0x1100                # 10-byte x87 input; ST(i) = ST0 + 0x10 * i
OUT16 = 0x0804              # 2-byte integer result
OUT32I = 0x0800             # 4-byte integer result
OUT64I = 0x0810             # 8-byte integer result
REG_FPUCW = 0x10A0
REG_MXCSR = 0x1094
REG_EXC = 0x1F02            # sticky IE..PE (bits 0..5)
REG_C1 = 0x1091             # "rounded up" byte
MEM_ADDR = 0x00490000       # memory-store case target (the esp+0xc twin)

# guest FPU control words (PC bits 8-9, RC bits 10-11, masks low)
CW_PC53_RN = 0x027F         # d2r_cpu_init default
CW_PC64_RN = 0x037F
CW_PC64_RD = 0x077F         # RC bits 10-11: 00 RN, 01 RD, 10 RU, 11 RZ
CW_PC64_RU = 0x0B7F
CW_PC64_RZ = 0x0F7F

# image-backed FIST encodings (memory forms, mod != 11): opcode /reg
ENC_FISTP32 = b"\xdb\x18"   # 0xdb /3  FISTP m32int
ENC_FIST32 = b"\xdb\x10"    # 0xdb /2  FIST  m32int (no pop)
ENC_FISTP16 = b"\xdf\x18"   # 0xdf /3  FISTP m16int
ENC_FISTP64 = b"\xdf\x38"   # 0xdf /7  FISTP m64int
ENC_FISTTP16 = b"\xdf\x08"  # 0xdf /1  FISTTP m16int

# --------------------------------------------------------------------------
# authored golden values (x87 80-bit: sign << 79 | exp << 64 | sig, with the
# integer bit at sig bit 63; value = sig * 2^(exp - 16446))
# --------------------------------------------------------------------------

def f80(sign: int, exp: int, sig: int) -> bytes:
    return ((sign << 79) | (exp << 64) | sig).to_bytes(16, "little")[:10]


V3_90625 = f80(0, 0x4000, 0xF800000000000000)      # 3.90625: RN rounds up
V3_25 = f80(0, 0x4000, 0xD000000000000000)         # 3.25: RN rounds down
V2_5 = f80(0, 0x4000, 0xA000000000000000)          # 2.5: RN tie -> 2 (even)
V3_5 = f80(0, 0x4000, 0xE000000000000000)          # 3.5: RN tie -> 4 (even)
V2P1041 = f80(0, 0x4410, 0x8000000000000000)       # +2^1041 (corpus row)
VNEG_3E9 = f80(1, 0x401E, 3000000000 << 32)        # -3e9: below INT32_MIN
V301 = f80(0, 0x4007, 301 << 55)                   # exact integer
V300_5 = f80(0, 0x4007, 601 << 54)                 # 300.5: RN tie -> 300
V40000 = f80(0, 0x400E, 0x9C40000000000000)        # 40000: over int16
V2P63 = f80(0, 0x403E, 0x8000000000000000)         # +2^63: over int64
V2P64NEG = f80(1, 0x403F, 0x8000000000000000)      # -2^64: below INT64_MIN
QW_1234567890123456789 = f80(0, 16383 + 60,
                             1234567890123456789 << 3)  # exact qword
INDEF32 = struct.pack("<I", 0x80000000)
INDEF16 = struct.pack("<H", 0x8000)
INDEF64 = struct.pack("<Q", 0x8000000000000000)

# --------------------------------------------------------------------------
# fixture authoring
# --------------------------------------------------------------------------

CASES: list[dict] = []


def reg(off: int, size: int) -> dict:
    return {"space": "register", "offset": off, "size": size}


def neg80(v: bytes) -> bytes:
    """Sign-flip an 80-bit little-endian value (bit 79 = byte 9 bit 7)."""
    b = bytearray(v)
    b[9] ^= 0x80
    return bytes(b)


def add_fist_case(name: str, enc: bytes, value: bytes, cw: int,
                  checks: list[tuple[int, int, bytes]], *,
                  shuffle: bool = True, mem: bool = False) -> None:
    """One FIST instruction at the case entry: ROUND ST0 -> [pop COPYs]
    -> TRUNC (-> STORE for `mem`), then RETURN. `enc` is planted in the
    fake image so x87_encoding() sees the image-backed instruction."""
    i = len(CASES)
    entry = BASE + 0x40 * i
    width = {ENC_FISTP16: 2, ENC_FIST32: 4, ENC_FISTP32: 4,
             ENC_FISTP64: 8, ENC_FISTTP16: 2}[enc]
    insn_next = entry + len(enc)
    tmp = {"space": "unique", "offset": 0xAEA00, "size": 10}
    tout: dict = ({"space": "unique", "offset": 0xA300 + 0x10 * i,
                   "size": width} if mem else
                  reg({2: OUT16, 4: OUT32I, 8: OUT64I}[width], width))
    ops = [{"pc": entry, "next": insn_next, "seq": 0, "op": "ROUND",
            "inputs": [reg(ST0, 10)], "out": [tmp]}]
    seq = 1
    if shuffle:                       # FISTP pop: ST(i+1) -> ST(i)
        for k in range(7):
            ops.append({"pc": entry, "next": insn_next, "seq": seq,
                        "op": "COPY",
                        "inputs": [reg(ST0 + 0x10 * (k + 1), 10)],
                        "out": [reg(ST0 + 0x10 * k, 10)]})
            seq += 1
    ops.append({"pc": entry, "next": insn_next, "seq": seq, "op": "TRUNC",
                "inputs": [tmp], "out": [tout]})
    seq += 1
    if mem:
        ops.append({"pc": entry, "next": insn_next, "seq": seq,
                    "op": "STORE", "out": [],
                    "inputs": [{"space": "const", "offset": 1, "size": 4},
                               {"space": "const", "offset": MEM_ADDR,
                                "size": 4},
                               tout]})
    ops.append({"pc": insn_next, "next": insn_next + 1, "seq": 0,
                "op": "RETURN", "inputs": [], "out": []})
    CASES.append({"name": name, "entry": entry, "enc": enc, "ops": ops,
                  "seed": [(ST0, value)], "checks": checks, "cw": cw,
                  "mem": [(MEM_ADDR, 4, INDEF32)] if mem else []})


add_fist_case("fistp32-shuffle-rn-up", ENC_FISTP32, V3_90625, CW_PC53_RN,
              [(OUT32I, 4, struct.pack("<I", 4)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x01")])
add_fist_case("fistp32-shuffle-rn-down", ENC_FISTP32, V3_25, CW_PC53_RN,
              [(OUT32I, 4, struct.pack("<I", 3)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp32-shuffle-tie-even", ENC_FISTP32, V2_5, CW_PC53_RN,
              [(OUT32I, 4, struct.pack("<I", 2)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp32-shuffle-neg-in-range", ENC_FISTP32,
              neg80(V3_25), CW_PC53_RN,
              [(OUT32I, 4, struct.pack("<I", 0xFFFFFFFD)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")])
add_fist_case("fist32-adjacent-rd", ENC_FIST32, V3_90625, CW_PC64_RD,
              [(OUT32I, 4, struct.pack("<I", 3)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")],
              shuffle=False)
add_fist_case("fist32-adjacent-ru", ENC_FIST32, V3_5, CW_PC64_RU,
              [(OUT32I, 4, struct.pack("<I", 4)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x01")],
              shuffle=False)
add_fist_case("fist32-adjacent-rz", ENC_FIST32, V3_90625, CW_PC64_RZ,
              [(OUT32I, 4, struct.pack("<I", 3)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")],
              shuffle=False)
add_fist_case("fist32-adjacent-rn-tie", ENC_FIST32, V3_5, CW_PC64_RN,
              [(OUT32I, 4, struct.pack("<I", 4)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x01")],
              shuffle=False)
add_fist_case("fistp32-shuffle-neg-overflow", ENC_FISTP32, VNEG_3E9,
              CW_PC53_RN,
              [(OUT32I, 4, INDEF32),
               (REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp32-shuffle-2p1041-mem", ENC_FISTP32, V2P1041,
              CW_PC53_RN, [(REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00")],
              mem=True)
add_fist_case("fistp16-shuffle-in-range", ENC_FISTP16, V301, CW_PC53_RN,
              [(OUT16, 2, struct.pack("<H", 301)),
               (REG_EXC, 1, b"\x00"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp16-shuffle-tie-even", ENC_FISTP16, V300_5, CW_PC53_RN,
              [(OUT16, 2, struct.pack("<H", 300)),
               (REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp16-shuffle-overflow", ENC_FISTP16, V40000, CW_PC53_RN,
              [(OUT16, 2, INDEF16),
               (REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp64-shuffle-in-range", ENC_FISTP64,
              QW_1234567890123456789, CW_PC53_RN,
              [(OUT64I, 8, struct.pack("<Q", 1234567890123456789)),
               (REG_EXC, 1, b"\x00"), (REG_C1, 1, b"\x00")])
add_fist_case("fistp64-shuffle-overflow", ENC_FISTP64, V2P64NEG, CW_PC53_RN,
              [(OUT64I, 8, INDEF64),
               (REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00")])

# fixture functions used only for static (lift-surface) assertions
STATIC_CASES: list[dict] = []


def add_static_case(name: str, enc: bytes | None, ops: list[dict],
                    entry: int) -> dict:
    c = {"name": name, "entry": entry, "enc": enc, "ops": ops}
    STATIC_CASES.append(c)
    return c


def static_entry(i: int) -> int:
    return BASE + 0x40 * (len(CASES) + i)


def shuffled_fist_ops(entry: int, enc: bytes, before: str = "COPY",
                      overwrite_tmp: bool = False) -> list[dict]:
    """ROUND -> `before` op -> TRUNC, pinned to one instruction at `entry`
    (the `before` op sits where the pop COPYs would; `overwrite_tmp` makes
    it write the ROUND temporary instead of unrelated registers)."""
    insn_next = entry + len(enc)
    tmp = {"space": "unique", "offset": 0xAEA00, "size": 10}
    t2 = {"space": "unique", "offset": 0xAE900, "size": 10}
    seq = 1
    if before == "COPY":
        mid = {"pc": entry, "next": insn_next, "seq": seq, "op": "COPY",
               "inputs": [t2 if overwrite_tmp else reg(ST0 + 0x70, 10)],
               "out": [tmp if overwrite_tmp else reg(ST0 + 0x60, 10)]}
    else:
        mid = {"pc": entry, "next": insn_next, "seq": seq, "op": "INT_AND",
               "inputs": [reg(ST0 + 0x70, 10),
                          {"space": "const", "offset": 1, "size": 10}],
               "out": [reg(ST0 + 0x60, 10)]}
    return [
        {"pc": entry, "next": insn_next, "seq": 0, "op": "ROUND",
         "inputs": [reg(ST0, 10)], "out": [tmp]},
        mid,
        {"pc": entry, "next": insn_next, "seq": 2, "op": "TRUNC",
         "inputs": [tmp], "out": [reg(OUT32I, 4)]},
        {"pc": insn_next, "next": insn_next + 1, "seq": 0, "op": "RETURN",
         "inputs": [], "out": []},
    ]


SC_E0 = static_entry(0)
add_static_case("trap-intand-between", ENC_FISTP32,
                shuffled_fist_ops(SC_E0, ENC_FISTP32, before="INT_AND"),
                SC_E0)
SC_E1 = static_entry(1)
add_static_case("trap-copy-overwrites-temp", ENC_FISTP32,
                shuffled_fist_ops(SC_E1, ENC_FISTP32, overwrite_tmp=True),
                SC_E1)
SC_E2 = static_entry(2)
add_static_case("trap-width-mismatch", ENC_FISTP32,
                [
                    {"pc": SC_E2, "next": SC_E2 + 2, "seq": 0,
                     "op": "ROUND", "inputs": [reg(ST0, 10)],
                     "out": [{"space": "unique", "offset": 0xAEA00,
                              "size": 10}]},
                    {"pc": SC_E2, "next": SC_E2 + 2, "seq": 1,
                     "op": "TRUNC",
                     "inputs": [{"space": "unique", "offset": 0xAEA00,
                                 "size": 10}],
                     "out": [reg(OUT16, 2)]},          # dword encoding!
                    {"pc": SC_E2 + 2, "next": SC_E2 + 3, "seq": 0,
                     "op": "RETURN", "inputs": [], "out": []},
                ], SC_E2)
SC_E3 = static_entry(3)
add_static_case("fold-copy-not-pop-still-folds", ENC_FISTP32,
                shuffled_fist_ops(SC_E3, ENC_FISTP32), SC_E3)

# --------------------------------------------------------------------------
# fixture JSON + image + lift + harness
# --------------------------------------------------------------------------

def fixture_doc() -> dict:
    fns = [{"name": f"fist_{c['name']}", "entry": c["entry"],
            "ops": c["ops"]} for c in CASES]
    fns += [{"name": f"fist_{c['name']}", "entry": c["entry"],
             "ops": c["ops"]} for c in STATIC_CASES]
    return {"binary": "fist-golden", "language_id": "x86:LE:32:default",
            "compiler_spec": "default", "image_base": 0x400000,
            "functions": fns}


def fake_image_reader(doc: dict) -> object:
    """A code reader over a synthetic image carrying each case's FIST
    encoding at its instruction address (what x87_encoding() consumes)."""
    img = bytearray(0x10000)
    for c in CASES + STATIC_CASES:
        if c.get("enc"):
            off = c["entry"] - BASE
            img[off:off + len(c["enc"])] = c["enc"]
    img[0x2000] = 0x90                          # a NOP for RETURN slots

    def reader(va: int, n: int):
        off = va - BASE
        if 0 <= off and 0 <= n and off + n <= len(img):
            return bytes(img[off:off + n])
        return None

    return reader


def harness_main(mode: str) -> str:
    out = ['#include "d2r/cpu.h"', "#include <stdio.h>",
           "#include <string.h>", ""]
    for c in CASES:
        out.append(f"void f_{c['entry']:08x}(d2r_cpu *c);")
    out.append("")
    out.append("static void put_reg(d2r_cpu *cpu, uint32_t off, "
               "const uint8_t *b, uint32_t n) {")
    out.append("    memcpy((uint8_t *)cpu->reg + off, b, n);")
    out.append("}")
    out.append("int main(void) {")
    out.append("    d2r_cpu cpu;")
    out.append("    memset(&cpu, 0, sizeof cpu);")
    out.append("    cpu.mem = d2r_mem_create(0x500000u);")
    out.append("    if (!cpu.mem) return 2;")
    out.append("    int fails = 0, ran = 0;")
    for c in CASES:
        out.append(f"    /* case: {c['name']} */")
        for off, data in c["seed"]:
            b = ",".join(f"0x{x:02X}" for x in data)
            out.append(f'    {{ static const uint8_t s[] = {{{b}}};')
            out.append(f"      put_reg(&cpu, {off:#x}u, s, {len(data)}u); }}")
        out.append(f"    {{ uint16_t cw = {c['cw']:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_FPUCW:#x}, &cw, 2); }}")
        out.append(f"    {{ uint32_t mx = {0x1F80:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_MXCSR:#x}, &mx, 4); }}")
        out.append(f"    memset((uint8_t *)cpu.reg + {REG_EXC:#x}, 0, 1);")
        out.append("    memset((uint8_t *)cpu.reg + 0x1090u, 0, 4);")
        out.append(f"    f_{c['entry']:08x}(&cpu); ran++;")
        for off, size, want in c["checks"]:
            wb = ",".join(f"0x{x:02X}" for x in want)
            out.append(f'    {{ static const uint8_t w[] = {{{wb}}};')
            out.append(f"      uint8_t g[{size}];")
            out.append(f"      memcpy(g, (const uint8_t *)cpu.reg + "
                       f"{off:#x}, {size}u);")
            out.append(f'      if (memcmp(g, w, {size}u) != 0) {{'
                       ' printf("FAIL %s at reg %#x: got", '
                       f'"{c["name"]}", {off:#x}u);')
            out.append('        for (int k = 0; k < ' + str(size) +
                       '; k++) printf(" %02x", g[k]);')
            out.append('        printf(", want"); for (int k = 0; k < ' +
                       str(size) + '; k++) printf(" %02x", w[k]);')
            out.append('        printf("\\n"); fails++; } }')
        for addr, size, want in c["mem"]:
            wb = ",".join(f"0x{x:02X}" for x in want)
            out.append(f'    {{ static const uint8_t w[] = {{{wb}}};')
            out.append(f"      uint8_t g[{size}];")
            for k in range(size):
                out.append(f"      g[{k}] = d2r_load8(cpu.mem, "
                           f"{addr + k:#x}u, 0);")
            out.append(f'      if (memcmp(g, w, {size}u) != 0) {{'
                       ' printf("FAIL %s at mem %#x: got", '
                       f'"{c["name"]}", {addr:#x}u);')
            out.append('        for (int k = 0; k < ' + str(size) +
                       '; k++) printf(" %02x", g[k]);')
            out.append('        printf(", want"); for (int k = 0; k < ' +
                       str(size) + '; k++) printf(" %02x", w[k]);')
            out.append('        printf("\\n"); fails++; } }')
    out.append("    d2r_mem_destroy(cpu.mem);")
    out.append('    if (fails) { printf("%d/%d fist golden check(s) '
               'FAILED\\n", fails, ran); return 1; }')
    out.append('    printf("%s: all %d fist golden cases PASS\\n", ran ? '
               f'"{mode}" : "", ran);')
    out.append("    return 0;")
    out.append("}")
    return "\n".join(out) + "\n"


def find_cc() -> list[str]:
    ccs = [c for c in (os.environ.get("CC"), "gcc", "clang")
           if c and shutil.which(c)]
    seen, out = set(), []
    for c in ccs:
        p = shutil.which(c)
        if p not in seen:
            seen.add(p)
            out.append(p)
    if not out:
        raise SystemExit("no C compiler found")
    return out


def compile_run(cc: str, workdir: Path, sources: list[Path],
                extra_obj: Path | None, tag: str) -> tuple[bool, str]:
    exe = workdir / f"harness_{tag}"
    cmd = [cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
           "-fno-strict-aliasing", f"-I{RUNTIME_INC}"]
    cmd += [str(s) for s in sources]
    cmd += [str(ROOT / "runtime/src/cpu.c"),
            str(ROOT / "runtime/src/address_space.c")]
    if extra_obj is not None:
        cmd.append(str(extra_obj))
    cmd += ["-lm", "-o", str(exe)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        return False, f"compile failed ({cc}): {p.stderr[-4000:]}"
    r = subprocess.run([str(exe)], capture_output=True, text=True,
                       timeout=120)
    if r.returncode != 0:
        return False, (f"run failed rc={r.returncode}: {r.stdout[-2000:]}"
                       f"{r.stderr[-2000:]}")
    return True, r.stdout.strip()


def make_module(doc: dict, reader) -> pl.Module:
    mod = pl.Module()
    mod.binary = doc["binary"]
    mod.language_id = doc["language_id"]
    mod.image_base = doc["image_base"]
    for f in doc["functions"]:
        mod.functions[int(f["entry"])] = f
    mod.code_reader = reader
    return mod


def lift_module(mod: pl.Module, mode: str) -> tuple[dict[int, pl.FuncLifter],
                                                    dict[str, str]]:
    """Lift every fixture function in `mode`; returns (liftd, bodies)."""
    liftd: dict[int, pl.FuncLifter] = {}
    bodies: dict[str, str] = {}
    for f in mod.functions.values():
        lf = pl.FuncLifter(mod.functions[int(f["entry"])], mod,
                           set(mod.functions), x87=mode)
        bodies[f["name"]] = lf.emit()
        liftd[int(f["entry"])] = lf
    return liftd, bodies


def main() -> int:
    stamp = f"{int(time.time())}_{os.getpid()}"
    root_out = ROOT / "build" / "glm2-fist-recognizer" / f"golden_{stamp}"
    root_out.mkdir(parents=True, exist_ok=True)

    fxdir = root_out / "fixtures"
    fxdir.mkdir()
    fxpath = fxdir / "fist_golden_fixtures.json"
    fxpath.write_text(json.dumps(fixture_doc(), indent=1) + "\n",
                      encoding="utf-8")
    doc = json.loads(fxpath.read_text(encoding="utf-8"))
    reader = fake_image_reader(doc)

    failures: list[str] = []
    passed: list[str] = []
    ccs = find_cc()
    run_cases = [c for c in CASES]
    trap_case = next(c for c in STATIC_CASES
                     if c["name"] == "trap-intand-between")

    # ---- static lift-surface assertions (both modes) ----------------------
    for mode in ("fp80", "fp80-standalone"):
        mod = make_module(doc, reader)
        liftd, bodies = lift_module(mod, mode)

        def body_of(case: dict) -> str:
            return bodies[f"fist_{case['name']}"]

        for c in run_cases:
            lf = liftd[c["entry"]]
            if lf.trapped:
                failures.append(f"{mode}: {c['name']}: static traps "
                                f"{dict(lf.trapped)}")
            want_fist = "d2r_x87_fist_x" in body_of(c)
            if not want_fist:
                failures.append(f"{mode}: {c['name']}: FIST fold missing "
                                "(no d2r_x87_fist_x in body)")
        for c in STATIC_CASES:
            body = body_of(c)
            if c["name"].startswith("trap-"):
                lf = liftd[c["entry"]]
                if "fp80-unrecognized-FIST-dataflow" not in lf.trapped:
                    failures.append(f"{mode}: {c['name']}: expected "
                                    "fp80-unrecognized-FIST-dataflow, got "
                                    f"{dict(lf.trapped)}")
                if "d2r_x87_fist_x" in body:
                    failures.append(f"{mode}: {c['name']}: trapped shape "
                                    "must not fold to d2r_x87_fist_x")
            elif c["name"] == "fold-copy-not-pop-still-folds":
                if "d2r_x87_fist_x" not in body:
                    failures.append(f"{mode}: {c['name']}: COPY-separated "
                                    "ROUND->TRUNC must still fold")
            else:
                failures.append(f"{mode}: unhandled static case {c['name']}")

        # non-float regressions: plain FRNDINT (no image-backed FIST at the
        # ROUND instruction) keeps the rndint path
        frnd = static_entry(len(STATIC_CASES))
        mod.functions[frnd] = {
            "name": "fist_plain_frndint", "entry": frnd,
            "ops": [{"pc": frnd, "next": frnd + 1, "seq": 0, "op": "ROUND",
                     "inputs": [reg(ST0, 10)],
                     "out": [{"space": "unique", "offset": 0xAEA00,
                              "size": 10}]},
                    {"pc": frnd, "next": frnd + 1, "seq": 1, "op": "RETURN",
                     "inputs": [], "out": []}]}
        lf = pl.FuncLifter(mod.functions[frnd], mod, {frnd}, x87=mode)
        frnd_body = lf.emit()
        if lf.trapped or "d2r_x87_rndint_x" not in frnd_body \
                or "d2r_x87_fist_x" in frnd_body:
            failures.append(f"{mode}: plain FRNDINT regression: traps="
                            f"{dict(lf.trapped)} body has rndint="
                            f"{'d2r_x87_rndint_x' in frnd_body} fist="
                            f"{'d2r_x87_fist_x' in frnd_body}")
        # FISTTP template untouched: direct ST0 TRUNC of the encoded width
        ftp = frnd + 0x40
        mod.functions[ftp] = {
            "name": "fist_fisttp16", "entry": ftp,
            "ops": [{"pc": ftp, "next": ftp + 2, "seq": 0, "op": "TRUNC",
                     "inputs": [reg(ST0, 10)], "out": [reg(OUT16, 2)]},
                    {"pc": ftp + 2, "next": ftp + 3, "seq": 0,
                     "op": "RETURN", "inputs": [], "out": []}]}
        lf = pl.FuncLifter(mod.functions[ftp], mod, {ftp}, x87=mode)
        ftp_body = lf.emit()
        if lf.trapped or "d2r_x87_trunc_x" not in ftp_body \
                or "d2r_x87_fist_x" in ftp_body:
            failures.append(f"{mode}: FISTTP template regression: traps="
                            f"{dict(lf.trapped)} trunc="
                            f"{'d2r_x87_trunc_x' in ftp_body}")

        if mode == "fp80-standalone":
            tu = pl.emit_tu(mod, set(liftd), liftd)
            for needle in ("static uint64_t d2r_x87_fist_x(",
                           "static inline uint16_t d2r_x87_cw("):
                if needle not in tu:
                    failures.append(f"{mode}: standalone preamble missing "
                                    f"{needle}")
        else:
            tu = pl.emit_tu(mod, set(liftd), liftd)
            if '#include "d2r/fp80.h"' not in tu:
                failures.append(f"{mode}: linked TU lost its fp80.h include")

        for cc in ccs:
            tag = f"{mode}_{Path(cc).name}"
            wd = root_out / tag
            wd.mkdir()
            src = wd / "lifted.c"
            src.write_text(tu, encoding="utf-8")
            mainc = wd / "main.c"
            mainc.write_text(harness_main(mode), encoding="utf-8")
            ok, msg = compile_run(cc, wd, [src, mainc],
                                  ROOT / "runtime/src/fp80.c"
                                  if mode == "fp80" else None, tag)
            if ok:
                passed.append(f"{tag}: {msg}")
            else:
                failures.append(f"{tag}: {msg}")

    # ---- binary64 non-float regression ------------------------------------
    bmod = pl.Module()
    bmod.binary = "fist-golden-binary64"
    bmod.language_id = "x86:LE:32:default"
    bmod.image_base = 0x400000
    bentry = BASE + 0x40 * 90
    bmod.functions[bentry] = {
        "name": "fist_int_add_binary64", "entry": bentry,
        "ops": [{"pc": bentry, "next": bentry + 1, "seq": 0,
                 "op": "INT_ADD", "inputs": [reg(0x40, 4), reg(0x44, 4)],
                 "out": [reg(OUT32I, 4)]},
                {"pc": bentry, "next": bentry + 1, "seq": 1,
                 "op": "RETURN", "inputs": [], "out": []}]}
    lf = pl.FuncLifter(bmod.functions[bentry], bmod, {bentry})
    btu = pl.emit_tu(bmod, {bentry}, {bentry: lf})
    if lf.trapped or "d2r_x87" in btu:
        failures.append(f"binary64: INT_ADD regression: traps="
                        f"{dict(lf.trapped)} x87-in-tu={'d2r_x87' in btu}")
    else:
        passed.append("binary64: INT_ADD lifts with no x87 surface")

    # ---- runtime trap keeper ----------------------------------------------
    tmod = make_module(dict(doc, functions=[]), reader)
    tmod.functions[trap_case["entry"]] = {
        "name": f"fist_{trap_case['name']}", "entry": trap_case["entry"],
        "ops": trap_case["ops"]}
    tlf = pl.FuncLifter(tmod.functions[trap_case["entry"]], tmod,
                        {trap_case["entry"]}, x87="fp80-standalone")
    ttu = pl.emit_tu(tmod, {trap_case["entry"]},
                     {trap_case["entry"]: tlf})
    if "fp80-unrecognized-FIST-dataflow" not in ttu:
        failures.append("trap keeper: expected the FIST dataflow trap")
    else:
        for cc in ccs[:1]:
            wd = root_out / "trap"
            wd.mkdir(exist_ok=True)
            (wd / "lifted.c").write_text(ttu, encoding="utf-8")
            (wd / "main.c").write_text(
                '#include "d2r/cpu.h"\n#include <stdio.h>\n'
                "#include <string.h>\n"
                f"void f_{trap_case['entry']:08x}(d2r_cpu *c);\n"
                "int main(void) {\n    d2r_cpu cpu;\n"
                "    memset(&cpu, 0, sizeof cpu);\n"
                f"    f_{trap_case['entry']:08x}(&cpu);\n"
                '    puts("trap keeper did NOT trap: FAIL");\n'
                "    return 1;\n}\n", encoding="utf-8")
            exe = wd / "trap_bin"
            cmd = [cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
                   "-fno-strict-aliasing", f"-I{RUNTIME_INC}",
                   str(wd / "lifted.c"), str(wd / "main.c"),
                   str(ROOT / "runtime/src/cpu.c"),
                   str(ROOT / "runtime/src/address_space.c"), "-lm",
                   "-o", str(exe)]
            p = subprocess.run(cmd, capture_output=True, text=True)
            if p.returncode != 0:
                failures.append(f"trap binary compile failed: "
                                f"{p.stderr[-2000:]}")
                continue
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if r.returncode == 0 or "fp80-unrecognized-FIST-dataflow" \
                    not in (r.stderr + r.stdout):
                failures.append("trap keeper: unproved FIST shape did not "
                                f"trap with the expected reason "
                                f"(rc={r.returncode})")
            else:
                passed.append(f"trap({Path(cc).name}): unproved FIST shape "
                              "still traps: fp80-unrecognized-FIST-dataflow")

    # ---- recognizer unit checks (no compiler) ------------------------------
    def scan_module(ops: list[dict], entry: int, enc: bytes) -> pl.FuncLifter:
        m = pl.Module()
        m.binary = "scan"
        m.language_id = "x86:LE:32:default"
        m.image_base = 0x400000

        def reader(va: int, n: int):
            if va == entry and n == len(enc):
                return enc
            return bytes(n)

        m.code_reader = reader
        lf = pl.FuncLifter({"entry": entry, "ops": ops}, m, {entry},
                           x87="fp80")
        # the scans read the current instruction's image bytes through
        # self.cur, exactly as the emit paths do
        lf.cur = lf.ops[0]
        return lf

    adj = CASES[7]                     # fist32-adjacent-rn-tie
    lf = scan_module(adj["ops"], adj["entry"], ENC_FIST32)
    if lf.x87_fist_trunc_after(0) is None:
        failures.append("scan: adjacent ROUND->TRUNC not detected")
    shuf = CASES[0]                    # fistp32-shuffle-rn-up
    lf = scan_module(shuf["ops"], shuf["entry"], ENC_FISTP32)
    t = lf.x87_fist_trunc_after(0)
    if t is None or lf.ops[t]["op"] != "TRUNC":
        failures.append("scan: shuffle shape not detected")
    if lf.x87_fist_round_before(t) != 0:
        failures.append("scan: backward scan did not return the ROUND")
    bad = STATIC_CASES[0]              # INT_AND between
    pc0 = bad["ops"][0]["pc"]
    lf = scan_module(bad["ops"], pc0, ENC_FISTP32)
    if lf.x87_fist_trunc_after(0) is not None:
        failures.append("scan: INT_AND between endpoints must decline")
    if lf.x87_fist_round_before(2) is not None:
        failures.append("scan: backward scan must decline past INT_AND")

    print(f"fixtures: {len(CASES)} golden + {len(STATIC_CASES)} static "
          f"cases, ops: {sum(len(c['ops']) for c in CASES + STATIC_CASES)}")
    for line in passed:
        print(f"PASS  {line}")
    for line in failures:
        print(f"FAIL  {line}")
    print(f"fist golden: {len(passed)} pass, {len(failures)} fail"
          f" -> {root_out}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
