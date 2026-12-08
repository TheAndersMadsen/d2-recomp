#!/usr/bin/env python3
"""fisttp_shapes_test.py — golden tests for the lifter's fp80 FISTTP/FISTP
stack-rotation conversion shapes (wave 44 fisttp-shapes lane).

Closes the frontier named in docs/fleet/outbox/glm2-fist-recognizer.md NEXT:
"FISTTP stack-rotation shapes (dataflow beyond direct ST0)". Characterization
(build/glm2-fisttp/, wave 44): Game.exe 1.14d contains ZERO FISTTP
instructions; all 16 x87 integer-store sites are FISTP, and the functions the
fp80 lifter actually trapped on were the four multi-FISTP bodies
(FUN_00605080 x4, FUN_00679190/00679250/0067a140 x2) where Ghidra rotates ONE
conversion-scratch unique offset through every FISTP body — the old
single-use temporary rule rejected the fold (`fp80-unrecognized-FIST-dataflow`).
The lifter's fold validator now splits into an endpoint pair check plus a
whole-function scratch audit that accepts sequential same-instruction
ROUND->TRUNC pairs on a shared unique; everything else still traps.

Through the ACTUAL pipeline (authored tiny P-code JSON fixtures ->
pcodelift.FuncLifter -> emitted C11 -> gcc/clang -Wall -Wextra -Werror -O1 ->
run -> register/memory bytes vs golden literals), in both x87 modes:

  * rotating-scratch FISTP: 2 and 4 same-scratch FISTP m32 sites in one
    function (the FUN_00605080 twin), each popping and storing its own
    value; 64-bit qword twins (in-range exact + -2^64 integer-indefinite
    0x8000000000000000 + sticky IE) and a 16-bit 0x8000 twin;
  * FISTTP stack rotation: FXCH exchange COPYs before FISTTP m16/m32/m64 —
    the stored value is the pre-FXCH ST(i), TOP advances by the pop only,
    and the rotated-out value survives at its new slot;
  * FISTTP direct-width + FLD m32/m64 mixed-precision chains (FLOAT2FLOAT
    into ST0 then FISTTP), truncation independent of the guest RC
    (3.90625 stores 3 even with RC=round-up) and C1 cleared;
  * integer-indefinite rule per docs/fleet/SW_EXACT.md: NaN source stores
    the width's indefinite with sticky IE and cleared C1;
  * trap keepers: an observable scratch temporary (foreign COPY out of the
    ROUND unique) and a broken sibling pair on the shared scratch both keep
    `fp80-unrecognized-FIST-dataflow`; FISTTP with a non-ST0 source or a
    ROUND step keeps `fp80-unrecognized-FISTTP-dataflow`;
  * single-FISTP folds (k=1) and fxch-before-FISTP folds remain
    d2r_x87_fist_x regressions.

Artifacts land in a unique per-run directory under build/glm2-fisttp/.
Python stdlib only; exit 0 = all green.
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

BASE = 0x00401000           # synthetic entries: BASE + 0x100 * case index
RUNTIME_INC = ROOT / "runtime" / "include"

ST0 = 0x1100                # 10-byte x87 input; ST(i) = ST0 + 0x10 * i
OUT16 = 0x0804
OUT32I = 0x0800
OUT64I = 0x0810
REG_FPUCW = 0x10A0
REG_MXCSR = 0x1094
REG_EXC = 0x1F02            # sticky IE..PE (bits 0..5)
REG_C1 = 0x1091             # "rounded up" byte
REG_TOP = 0x1F00            # x87 stack-top byte
MEM0 = 0x00490000           # store targets: MEM0 + k*8

CW_PC53_RN = 0x027F
CW_PC64_RN = 0x037F
CW_PC64_RU = 0x0B7F         # RC bits 10-11: 10 = round up (FISTTP must ignore)

ENC_FISTP32 = b"\xdb\x18"   # 0xdb /3  FISTP m32int
ENC_FISTP16 = b"\xdf\x18"   # 0xdf /3  FISTP m16int
ENC_FISTP64 = b"\xdf\x38"   # 0xdf /7  FISTP m64int
ENC_FISTTP16 = b"\xdf\x08"  # 0xdf /1  FISTTP m16int
ENC_FISTTP32 = b"\xdb\x08"  # 0xdb /1  FISTTP m32int
ENC_FISTTP64 = b"\xdd\x08"  # 0xdd /1  FISTTP m64int

SCRATCH = 0xAEA00           # the rotating conversion-scratch unique offset


# --------------------------------------------------------------------------
# authored golden values (x87 80-bit: sign << 79 | exp << 64 | sig)
# --------------------------------------------------------------------------

def f80(sign: int, exp: int, sig: int) -> bytes:
    return ((sign << 79) | (exp << 64) | sig).to_bytes(16, "little")[:10]


def neg80(v: bytes) -> bytes:
    b = bytearray(v)
    b[9] ^= 0x80
    return bytes(b)


V3_875 = f80(0, 0x4000, 0xF800000000000000)        # 3.875: FISTP RN -> 4,
                                                   #        FISTTP -> 3
V2_5 = f80(0, 0x4000, 0xA000000000000000)          # 2.5: FISTP RN tie -> 2
V3_5 = f80(0, 0x4000, 0xE000000000000000)          # 3.5: FISTTP -> 3
VNEG2_5 = neg80(V2_5)                              # -2.5: FISTP RN tie -> -2
V300_5 = f80(0, 0x4007, 601 << 54)                 # 300.5: RN tie -> 300
V2P64NEG = f80(1, 0x403F, 0x8000000000000000)      # -2^64   -> indef64
V40000 = f80(0, 0x400E, 0x9C40000000000000)        # > int16 -> indef16
QW_EXACT = f80(0, 16383 + 60, 1234567890123456789 << 3)   # exact qword
VQNaN = f80(0, 0x7FFF, 0xC000000000000001)         # QNaN    -> indef32
INDEF16 = struct.pack("<H", 0x8000)
INDEF32 = struct.pack("<I", 0x80000000)
INDEF64 = struct.pack("<Q", 0x8000000000000000)
F32_3_9499 = struct.pack("<I", 0x407CCCCD)         # f32 3.9499998... -> trunc 3
F64_2_5 = struct.pack("<Q", 0x4004000000000000)    # f64 2.5 -> trunc 2


# --------------------------------------------------------------------------
# fixture authoring
# --------------------------------------------------------------------------

CASES: list[dict] = []


def reg(off: int, size: int) -> dict:
    return {"space": "register", "offset": off, "size": size}


def uniq(off: int, size: int) -> dict:
    return {"space": "unique", "offset": off, "size": size}


def const(off: int, size: int) -> dict:
    return {"space": "const", "offset": off, "size": size}


class Insn:
    """One authored instruction at its own pc: image bytes + p-code ops."""

    def __init__(self, pc: int, enc: bytes):
        self.pc = pc
        self.next = pc + len(enc)
        self.enc = enc
        self.ops: list[dict] = []

    def add(self, op: str, inputs: list[dict], out: list[dict] | None = None):
        self.ops.append({"pc": self.pc, "next": self.next,
                         "seq": len(self.ops), "op": op,
                         "inputs": inputs, "out": out or []})
        return self


def add_fistp_site(insn: Insn, width: int, tmp_off: int, out_off: int,
                   mem_addr: int | None) -> None:
    """One FISTP body: ROUND ST0 -> scratch, 7 pop COPYs, TRUNC scratch ->
    out, STORE (mem_addr) when the destination is memory."""
    insn.add("ROUND", [reg(ST0, 10)], [uniq(tmp_off, 10)])
    for k in range(7):
        insn.add("COPY", [reg(ST0 + 0x10 * (k + 1), 10)],
                 [reg(ST0 + 0x10 * k, 10)])
    tout: dict = (uniq(out_off, width) if mem_addr is not None
                  else reg({2: OUT16, 4: OUT32I, 8: OUT64I}[width], width))
    insn.add("TRUNC", [uniq(tmp_off, 10)], [tout])
    if mem_addr is not None:
        insn.add("STORE", [const(1, 4), const(mem_addr, 4), tout])


def add_fisttp_body(insn: Insn, width: int, out_off: int,
                    mem_addr: int | None) -> None:
    """One FISTTP body (direct ST0 source): TRUNC ST0 -> out, STORE, then
    the 7 pop COPYs (Ghidra's raw FISTTP p-code order, per the frozen
    wave19 decoded export)."""
    tout: dict = (uniq(out_off, width) if mem_addr is not None
                  else reg({2: OUT16, 4: OUT32I, 8: OUT64I}[width], width))
    insn.add("TRUNC", [reg(ST0, 10)], [tout])
    if mem_addr is not None:
        insn.add("STORE", [const(1, 4), const(mem_addr, 4), tout])
    for k in range(7):
        insn.add("COPY", [reg(ST0 + 0x10 * (k + 1), 10)],
                 [reg(ST0 + 0x10 * k, 10)])


def add_fxch(insn: Insn, i: int) -> None:
    """FXCH ST(i): COPY ST0->u, COPY STi->ST0, COPY u->STi (real Ghidra
    exchange shape, decoded for this Ghidra version)."""
    u = 0xBA900
    insn.add("COPY", [reg(ST0, 10)], [uniq(u, 10)])
    insn.add("COPY", [reg(ST0 + 0x10 * i, 10)], [reg(ST0, 10)])
    insn.add("COPY", [uniq(u, 10)], [reg(ST0 + 0x10 * i, 10)])


def add_case(name: str, insns: list[Insn], seeds: list[tuple[int, bytes]],
             checks: list[tuple[int, int, bytes]], *, cw: int = CW_PC53_RN,
             mem: list[tuple[int, int, bytes]] | None = None,
             n_fist: int | None = None) -> None:
    ops: list[dict] = []
    for insn in insns:
        ops.extend(insn.ops)
    entry = insns[0].pc
    last = insns[-1]
    ops.append({"pc": last.next, "next": last.next + 1, "seq": 0,
                "op": "RETURN", "inputs": [], "out": []})
    CASES.append({"name": name, "entry": entry, "insns": insns, "ops": ops,
                  "seeds": seeds, "checks": checks, "cw": cw,
                  "mem": mem or [],
                  "n_fist": sum(1 for i in insns
                                if i.enc in (ENC_FISTP16, ENC_FISTP32,
                                             ENC_FISTP64))
                  if n_fist is None else n_fist,
                  "n_fisttp": sum(1 for i in insns
                                  if i.enc in (ENC_FISTTP16, ENC_FISTTP32,
                                               ENC_FISTTP64))})


# ---- A. rotating-scratch FISTP (the multi-site frontier fix) ---------------

def scratch2(name_prefix: str, width: int, enc: bytes, v1: bytes, v2: bytes,
             g1: bytes, g2: bytes, extra_exc: int = 0,
             exc2: int = 0x20) -> None:
    i = len(CASES)
    base = BASE + 0x100 * i
    mw = width                     # width is in bytes (2/4/8)
    i1 = Insn(base, enc)
    add_fistp_site(i1, width, SCRATCH, 0xA300, MEM0)
    i2 = Insn(i1.next, enc)
    add_fistp_site(i2, width, SCRATCH, 0xA310, MEM0 + 8)
    add_case(f"{name_prefix}-scratch2",
             [i1, i2],
             [(ST0, v1), (ST0 + 0x10, v2)],
             [(REG_EXC, 1, bytes([extra_exc | exc2])),
              (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x02")],
             mem=[(MEM0, mw, g1), (MEM0 + 8, mw, g2)],
             n_fist=2)


scratch2("fistp32", 4, ENC_FISTP32, V3_875, V2_5,
         struct.pack("<I", 4), struct.pack("<I", 2))          # RN: 3.875->4
scratch2("fistp64", 8, ENC_FISTP64, QW_EXACT, V2P64NEG,
         struct.pack("<Q", 1234567890123456789), INDEF64,
         extra_exc=0x01, exc2=0x00)   # site1 exact (no PE); site2 IE only
scratch2("fistp16", 2, ENC_FISTP16, V300_5, V40000,
         struct.pack("<H", 300), INDEF16,
         extra_exc=0x20, exc2=0x01)   # site1 PE (inexact tie); site2 IE

i = len(CASES)
base = BASE + 0x100 * i
vals = [V3_875, V2_5, VNEG2_5, V300_5]
want = [4, 2, 0xFFFFFFFE, 300]        # FISTP rounds at guest RC (RN)
insns = []
for k in range(4):
    ik = Insn(base + k * len(ENC_FISTP32), ENC_FISTP32)
    add_fistp_site(ik, 4, SCRATCH, 0xA300 + 0x10 * k, MEM0 + 8 * k)
    insns.append(ik)
add_case("fistp32-scratch4", insns,
         [(ST0 + 0x10 * k, v) for k, v in enumerate(vals)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x04")],
         mem=[(MEM0 + 8 * k, 4, struct.pack("<I", w))
              for k, w in enumerate(want)])

# ---- B. FISTTP stack rotation (FXCH before the store) ----------------------

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xd9\xcb")                   # fxch st(3)
add_fxch(i1, 3)
i2 = Insn(i1.next, ENC_FISTTP32)
add_fisttp_body(i2, 4, 0xA300, MEM0)
VC = f80(0, 0x4002, 0xA000000000000000)        # 2.5 at ST1: survives rotation
add_case("fisttp32-fxch3", [i1, i2],
         [(ST0, V3_5), (ST0 + 0x10, VC), (ST0 + 0x30, V2_5)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01"),
          (ST0, 10, VC)],                      # rotated-out value at ST0
         mem=[(MEM0, 4, struct.pack("<I", 2))])   # trunc(pre-fxch ST3) = 2

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xd9\xc9")                   # fxch st(1)
add_fxch(i1, 1)
i2 = Insn(i1.next, ENC_FISTTP16)
add_fisttp_body(i2, 2, 0xA300, MEM0)
add_case("fisttp16-fxch1", [i1, i2],
         [(ST0, VNEG2_5), (ST0 + 0x10, V3_875)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01")],
         mem=[(MEM0, 2, struct.pack("<H", 3))])   # trunc(fxch'd ST0=3.875)

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xd9\xc9")                   # fxch st(1)
add_fxch(i1, 1)
i2 = Insn(i1.next, ENC_FISTTP64)
add_fisttp_body(i2, 8, 0xA300, MEM0)
add_case("fisttp64-fxch1-overflow", [i1, i2],
         [(ST0, V3_5), (ST0 + 0x10, V2P64NEG)],
         [(REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01")],
         mem=[(MEM0, 8, INDEF64)])

# ---- C. FISTTP direct + mixed-precision chains + RC independence -----------

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, ENC_FISTTP32)
add_fisttp_body(i1, 4, 0xA300, MEM0)
add_case("fisttp32-rc-independent", [i1], [(ST0, V3_875)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01")],
         cw=CW_PC64_RU,                        # round-up RC must be ignored
         mem=[(MEM0, 4, struct.pack("<I", 3))])

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, ENC_FISTTP32)
add_fisttp_body(i1, 4, 0xA300, MEM0)
add_case("fisttp32-nan-indefinite", [i1], [(ST0, VQNaN)],
         [(REG_EXC, 1, b"\x01"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01")],
         mem=[(MEM0, 4, INDEF32)])

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xd9\x00")                   # fld dword [eax] (push + widen)
u_push = 0x4E300
i1.add("COPY", [reg(ST0 + 0x70, 10)], [uniq(u_push, 10)])
for k in range(6, -1, -1):
    i1.add("COPY", [reg(ST0 + 0x10 * k, 10)], [reg(ST0 + 0x10 * (k + 1), 10)])
i1.add("COPY", [uniq(u_push, 10)], [reg(ST0, 10)])
i1.add("FLOAT2FLOAT", [reg(0x40, 4)], [reg(ST0, 10)])   # m32 source value
i2 = Insn(i1.next, ENC_FISTTP32)
add_fisttp_body(i2, 4, 0xA300, MEM0)
add_case("fisttp32-after-fldm32", [i1, i2],
         [(ST0, V3_5), (0x40, F32_3_9499)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x00")],
         mem=[(MEM0, 4, struct.pack("<I", 3))])

i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xdd\x00")                   # fld qword [eax] (push + widen)
i1.add("COPY", [reg(ST0 + 0x70, 10)], [uniq(u_push, 10)])
for k in range(6, -1, -1):
    i1.add("COPY", [reg(ST0 + 0x10 * k, 10)], [reg(ST0 + 0x10 * (k + 1), 10)])
i1.add("COPY", [uniq(u_push, 10)], [reg(ST0, 10)])
i1.add("FLOAT2FLOAT", [reg(0x48, 8)], [reg(ST0, 10)])   # m64 source value
i2 = Insn(i1.next, ENC_FISTTP32)
add_fisttp_body(i2, 4, 0xA300, MEM0)
add_case("fisttp32-after-fldm64", [i1, i2],
         [(ST0, V3_5), (0x48, F64_2_5)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x00")],
         mem=[(MEM0, 4, struct.pack("<I", 2))])

# fxch before a foldable FISTP: rotation + FIST fold in one function
i = len(CASES)
base = BASE + 0x100 * i
i1 = Insn(base, b"\xd9\xc9")
add_fxch(i1, 1)
i2 = Insn(i1.next, ENC_FISTP32)
add_fistp_site(i2, 4, SCRATCH, 0xA300, MEM0)
add_case("fistp32-fxch1-fold", [i1, i2],
         [(ST0, V3_5), (ST0 + 0x10, V2_5)],
         [(REG_EXC, 1, b"\x20"), (REG_C1, 1, b"\x00"), (REG_TOP, 1, b"\x01")],
         mem=[(MEM0, 4, struct.pack("<I", 2))])

# --------------------------------------------------------------------------
# static-only fixtures (lift-surface assertions, no run)
# --------------------------------------------------------------------------

STATIC_CASES: list[dict] = []


def add_static(name: str, insns: list[Insn]) -> dict:
    ops: list[dict] = []
    for insn in insns:
        ops.extend(insn.ops)
    last = insns[-1]
    ops.append({"pc": last.next, "next": last.next + 1, "seq": 0,
                "op": "RETURN", "inputs": [], "out": []})
    c = {"name": name, "entry": insns[0].pc, "insns": insns, "ops": ops}
    STATIC_CASES.append(c)
    return c


# observable scratch temporary: a COPY out of the ROUND unique after the pair
def static_orphan(entry: int) -> list[Insn]:
    i1 = Insn(entry, ENC_FISTP32)
    add_fistp_site(i1, 4, SCRATCH, 0xA300, MEM0)
    i1.add("COPY", [uniq(SCRATCH, 10)], [reg(OUT32I + 0x40, 10)])
    return [i1]


E0 = BASE + 0x100 * len(CASES) + 0x100 * len(STATIC_CASES)
add_static("trap-scratch-orphan", static_orphan(E0))

# broken sibling pair poisons the shared scratch (TRUNC width mismatch)
def static_broken_sibling(entry: int) -> list[Insn]:
    i1 = Insn(entry, ENC_FISTP32)
    add_fistp_site(i1, 4, SCRATCH, 0xA300, MEM0)
    i2 = Insn(i1.next, ENC_FISTP32)
    add_fistp_site(i2, 2, SCRATCH, 0xA310, MEM0 + 8)   # word out, m32 encoding
    return [i1, i2]


E1 = E0 + 0x100
add_static("trap-broken-sibling", static_broken_sibling(E1))

# FISTTP with a non-ST0 source (wave19 contract) and a ROUND step
E2 = E1 + 0x100
i = Insn(E2, ENC_FISTTP32)
i.add("TRUNC", [reg(ST0 + 0x10, 10)], [uniq(0xA300, 4)])
i.add("STORE", [const(1, 4), const(MEM0, 4), uniq(0xA300, 4)])
add_static("trap-fisttp-st1-source", [i])

E3 = E2 + 0x100
i = Insn(E3, ENC_FISTTP32)
i.add("ROUND", [reg(ST0, 10)], [uniq(SCRATCH, 10)])
i.add("TRUNC", [uniq(SCRATCH, 10)], [uniq(0xA300, 4)])
i.add("STORE", [const(1, 4), const(MEM0, 4), uniq(0xA300, 4)])
add_static("trap-fisttp-round-step", [i])

# k=1 regression: one FISTP on its own scratch still folds
E4 = E3 + 0x100
i = Insn(E4, ENC_FISTP32)
add_fistp_site(i, 4, SCRATCH, 0xA300, MEM0)
add_static("fold-single-fistp", [i])

# --------------------------------------------------------------------------
# fixture JSON + image + lift + harness
# --------------------------------------------------------------------------

def fixture_doc() -> dict:
    fns = [{"name": f"fstp_{c['name']}", "entry": c["entry"], "ops": c["ops"]}
           for c in CASES + STATIC_CASES]
    return {"binary": "fisttp-shapes-golden",
            "language_id": "x86:LE:32:default", "compiler_spec": "default",
            "image_base": 0x400000, "functions": fns}


def fake_image_reader() -> object:
    img = bytearray(0x100000)
    for c in CASES + STATIC_CASES:
        off = c["entry"] - BASE
        for insn in c["insns"]:
            o = insn.pc - BASE
            img[o:o + len(insn.enc)] = insn.enc
    img[0xFF000] = 0x90                          # a NOP for RETURN slots

    def reader(va: int, n: int):
        o = va - BASE
        if 0 <= o and 0 <= n and 0 <= o + n <= len(img):
            return bytes(img[o:o + n])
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
        for off, data in c["seeds"]:
            b = ",".join(f"0x{x:02X}" for x in data)
            out.append(f'    {{ static const uint8_t s[] = {{{b}}};')
            out.append(f"      put_reg(&cpu, {off:#x}u, s, {len(data)}u); }}")
        out.append(f"    {{ uint16_t cw = {c['cw']:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_FPUCW:#x}, &cw, 2); }}")
        out.append(f"    {{ uint32_t mx = {0x1F80:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_MXCSR:#x}, &mx, 4); }}")
        out.append("    memset((uint8_t *)cpu.reg + 0x1090u, 0, 4);")
        out.append(f"    memset((uint8_t *)cpu.reg + {REG_EXC:#x}, 0, 1);")
        out.append(f"    memset((uint8_t *)cpu.reg + {REG_TOP:#x}, 0, 1);")
        out.append(f"    f_{c['entry']:08x}(&cpu); ran++;")
        for off, size, want in c["checks"]:
            wb = ",".join(f"0x{x:02X}" for x in want)
            out.append(f'    {{ static const uint8_t w[] = {{{wb}}};')
            out.append(f"      uint8_t g[{size}];")
            out.append(f"      memcpy(g, (const uint8_t *)cpu.reg + "
                       f"{off:#x}, {size}u);")
            where = f"reg {off:#x}"
            out.append(f'      if (memcmp(g, w, {size}u) != 0) {{'
                       ' printf("FAIL %s at %s: got", '
                       f'"{c["name"]}", "{where}");')
            out.append('        for (int k = 0; k < ' + str(size) +
                       '; k++) printf(" %02x", g[k]);')
            out.append('        printf(", want"); for (int k = 0; k < ' +
                       str(size) + '; k++) printf(" %02x", w[k]);')
            out.append('        printf("\\n"); fails++; } }')
        for off, size, want in c["mem"]:
            wb = ",".join(f"0x{x:02X}" for x in want)
            out.append(f'    {{ static const uint8_t w[] = {{{wb}}};')
            out.append(f"      uint8_t g[{size}];")
            for k in range(size):
                out.append(f"      g[{k}] = d2r_load8(cpu.mem, "
                           f"{off + k:#x}u, 0);")
            where = f"mem {off:#x}"
            out.append(f'      if (memcmp(g, w, {size}u) != 0) {{'
                       ' printf("FAIL %s at %s: got", '
                       f'"{c["name"]}", "{where}");')
            out.append('        for (int k = 0; k < ' + str(size) +
                       '; k++) printf(" %02x", g[k]);')
            out.append('        printf(", want"); for (int k = 0; k < ' +
                       str(size) + '; k++) printf(" %02x", w[k]);')
            out.append('        printf("\\n"); fails++; } }')
    out.append("    d2r_mem_destroy(cpu.mem);")
    out.append('    if (fails) { printf("%d/%d fisttp golden check(s) '
               'FAILED\\n", fails, ran); return 1; }')
    out.append('    printf("%s: all %d fisttp golden cases PASS\\n", ran ? '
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


def main() -> int:
    stamp = f"{int(time.time())}_{os.getpid()}"
    root_out = ROOT / "build" / "glm2-fisttp" / f"golden_{stamp}"
    root_out.mkdir(parents=True, exist_ok=True)

    fxdir = root_out / "fixtures"
    fxdir.mkdir()
    fxpath = fxdir / "fisttp_shapes_fixtures.json"
    fxpath.write_text(json.dumps(fixture_doc(), indent=1) + "\n",
                      encoding="utf-8")
    doc = json.loads(fxpath.read_text(encoding="utf-8"))
    reader = fake_image_reader()

    failures: list[str] = []
    passed: list[str] = []
    ccs = find_cc()
    trap_case = next(c for c in STATIC_CASES
                     if c["name"] == "trap-scratch-orphan")

    # ---- static lift-surface assertions (both modes) ----------------------
    for mode in ("fp80", "fp80-standalone"):
        mod = make_module(doc, reader)
        liftd: dict[int, pl.FuncLifter] = {}
        bodies: dict[str, str] = {}
        for f in mod.functions.values():
            lf = pl.FuncLifter(mod.functions[int(f["entry"])], mod,
                               set(mod.functions), x87=mode)
            bodies[f["name"]] = lf.emit()
            liftd[int(f["entry"])] = lf

        for c in CASES:
            lf = liftd[c["entry"]]
            if lf.trapped:
                failures.append(f"{mode}: {c['name']}: static traps "
                                f"{dict(lf.trapped)}")
            body = bodies[f"fstp_{c['name']}"]
            n_fist = body.count("d2r_x87_fist_x")
            n_trunc = body.count("d2r_x87_trunc_x")
            if c["name"].startswith("fistp"):
                if n_fist != c["n_fist"]:
                    failures.append(f"{mode}: {c['name']}: expected "
                                    f"{c['n_fist']} FIST folds, got {n_fist}")
            elif c["name"].startswith("fisttp"):
                if n_trunc != c["n_fisttp"] or n_fist:
                    failures.append(f"{mode}: {c['name']}: expected exactly "
                                    f"{c['n_fisttp']} FISTTP trunc(s), "
                                    f"fist={n_fist} trunc={n_trunc}")
            if "d2r_x87_top_add(c, 1)" not in body:
                failures.append(f"{mode}: {c['name']}: pop TOP tracking "
                                "missing")

        for c in STATIC_CASES:
            lf = liftd[c["entry"]]
            body = bodies[f"fstp_{c['name']}"]
            if c["name"].startswith("trap-"):
                want = ("fp80-unrecognized-FISTTP-dataflow"
                        if "fisttp" in c["name"]
                        else "fp80-unrecognized-FIST-dataflow")
                if want not in lf.trapped:
                    failures.append(f"{mode}: {c['name']}: expected {want}, "
                                    f"got {dict(lf.trapped)}")
            elif c["name"] == "fold-single-fistp":
                if "d2r_x87_fist_x" not in body:
                    failures.append(f"{mode}: {c['name']}: k=1 FIST fold "
                                    "regressed")
            else:
                failures.append(f"{mode}: unhandled static case {c['name']}")

        if mode == "fp80-standalone":
            tu = pl.emit_tu(mod, set(liftd), liftd)
            for needle in ("static uint64_t d2r_x87_fist_x(",
                           "static uint64_t d2r_x87_trunc_x("):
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

    # ---- compiled trap keeper ---------------------------------------------
    tmod = make_module(dict(doc, functions=[]), reader)
    tmod.functions[trap_case["entry"]] = {
        "name": f"fstp_{trap_case['name']}", "entry": trap_case["entry"],
        "ops": trap_case["ops"]}
    tlf = pl.FuncLifter(tmod.functions[trap_case["entry"]], tmod,
                        {trap_case["entry"]}, x87="fp80-standalone")
    ttu = pl.emit_tu(tmod, {trap_case["entry"]}, {trap_case["entry"]: tlf})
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
                failures.append("trap keeper: observable scratch temporary "
                                f"did not trap as expected (rc={r.returncode})")
            else:
                passed.append(f"trap({Path(cc).name}): observable scratch "
                              "temporary still traps: "
                              "fp80-unrecognized-FIST-dataflow")

    # ---- scratch-audit unit checks (no compiler) ---------------------------
    def scan_module(case: dict) -> pl.FuncLifter:
        m = pl.Module()
        m.binary = "scan"
        m.language_id = "x86:LE:32:default"
        m.image_base = 0x400000
        m.code_reader = reader
        lf = pl.FuncLifter({"entry": case["entry"], "ops": case["ops"]}, m,
                           {case["entry"]}, x87="fp80")
        lf.cur = lf.ops[0]
        return lf

    s2 = next(c for c in CASES if c["name"] == "fistp32-scratch2")
    lf = scan_module(s2)
    if not lf.x87_fist_scratch(uniq(SCRATCH, 10)):
        failures.append("scan: 2-site shared scratch must audit clean")
    s4 = next(c for c in CASES if c["name"] == "fistp32-scratch4")
    lf = scan_module(s4)
    if not lf.x87_fist_scratch(uniq(SCRATCH, 10)):
        failures.append("scan: 4-site shared scratch must audit clean")
    orphan = next(c for c in STATIC_CASES if c["name"] == "trap-scratch-orphan")
    lf = scan_module(orphan)
    if lf.x87_fist_scratch(uniq(SCRATCH, 10)):
        failures.append("scan: orphan scratch COPY must decline the audit")
    broken = next(c for c in STATIC_CASES if c["name"] == "trap-broken-sibling")
    lf = scan_module(broken)
    if lf.x87_fist_scratch(uniq(SCRATCH, 10)):
        failures.append("scan: broken sibling pair must decline the audit")
    if lf.x87_fist_scratch(reg(ST0, 10)):
        failures.append("scan: non-unique scratch must decline the audit")

    print(f"fixtures: {len(CASES)} golden + {len(STATIC_CASES)} static "
          f"cases, ops: {sum(len(c['ops']) for c in CASES + STATIC_CASES)}")
    for line in passed:
        print(f"PASS  {line}")
    for line in failures:
        print(f"FAIL  {line}")
    print(f"fisttp shapes: {len(passed)} pass, {len(failures)} fail"
          f" -> {root_out}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
