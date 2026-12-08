#!/usr/bin/env python3
"""float_lift_test.py — golden tests for the lifter's float pipeline (fp80).

Closes the verification loop for the lifter's float support:

  * every Ghidra float P-code op (FLOAT_ADD/SUB/MULT/DIV, FLOAT_NEG/ABS/
    SQRT/CEIL/FLOOR/ROUND, ROUND, FLOAT_NAN, the four compares, INT2FLOAT,
    UINT2FLOAT, FLOAT2FLOAT, TRUNC, plus the fscale x87 userop) is exercised
    at the widths it really occurs in, through the ACTUAL pipeline: authored
    tiny P-code JSON fixtures -> pcodelift.FuncLifter -> emitted C11 ->
    compiled -> run -> register bytes compared against golden bit patterns;
  * the golden expectations are authored literals (Fraction-derived; see
    build/glm2-float-lift/author_expectations.py for how they were produced)
    covering rounding edges (ties-to-even at PC53 vs PC64), the x87 extended
    exponent range, subnormals, infinities, NaN payloads (quieting on
    narrowing loads), every guest rounding control, integer conversion
    range edges (indefinite values) and the masked exception bytes;
  * two x87 modes are compiled and must agree bit-for-bit:
      - "fp80":            emitted TU includes d2r/fp80.h and links
                           runtime/src/fp80.c (the tested runtime path);
      - "fp80-standalone": emitted TU carries a generated support preamble
                           EXTRACTED from runtime/src/fp80.c + fp80.h at
                           emit time and links WITHOUT fp80.o — only
                           cpu.o + address_space.o, i.e. exactly the difftest
                           harness / gameexe-corpus link set;
  * the trap path is kept honest: a genuinely unsupported mix (10-byte
    FLOAT_SQRT narrowing straight to 4 bytes in fp80 mode) must still trap.

Precision policy (host is aarch64: long double = 128-bit quad, NOT x87):
the emitted helpers never use host long double; fp80 semantics are pure
integer software (uint64_t / unsigned __int128), bit-exact pack/unpack and
round-to-nearest-even — identical to runtime/src/fp80.c.

Artifacts land in a unique per-run directory under build/glm2-float-lift/.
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

BASE = 0x00401000           # synthetic entries: BASE + 0x40 * case index
RUNTIME_INC = ROOT / "runtime" / "include"

# register-file slots used by the fixtures (Ghidra x86:LE:32 layout)
ST0, ST1 = 0x1100, 0x1110   # 10-byte float inputs
IN4 = 0x0040                # 4-byte integer input
IN8 = 0x0060                # 8-byte integer input
IN64 = 0x1400               # 8-byte float (binary64) input
IN32 = 0x1408               # 4-byte float (binary32) input
OUT10 = 0x1300              # 10-byte result
OUT64 = 0x1310              # 8-byte result
OUT32 = 0x1318              # 4-byte result
OUT16 = 0x0804              # 2-byte result
OUT32I = 0x0800             # 4-byte integer result
OUT64I = 0x0810             # 8-byte integer result
CMP = 0x0820                # 1-byte compare result
REG_FPUCW = 0x10A0
REG_MXCSR = 0x1094
REG_EXC = 0x1F02

# guest FPU control words (PC bits 8-9, RC bits 10-11, masks low)
CW_PC53_RN = 0x027F         # d2r_cpu_init default
CW_PC64_RN = 0x037F
CW_PC64_RD = 0x077F         # RC bits 10-11: 00 RN, 01 RD, 10 RU, 11 RZ
CW_PC64_RU = 0x0B7F
CW_PC64_RZ = 0x0F7F
CW_PC53_RD = 0x067F
CW_PC53_RU = 0x0A7F
CW_PC53_RZ = 0x0E7F

# --------------------------------------------------------------------------
# authored golden values
# --------------------------------------------------------------------------

def f80(sign: int, exp: int, sig: int) -> int:
    return (sign << 79) | (exp << 64) | sig


def f80bytes(sign: int, exp: int, sig: int) -> bytes:
    return f80(sign, exp, sig).to_bytes(16, "little")[:10]


def f80s(se: int, sig: int) -> bytes:
    """from explicit (se, sig)."""
    return ((se << 64) | sig).to_bytes(16, "little")[:10]


def dbl(x: float) -> bytes:
    return struct.pack("<d", x)


def flt(x: float) -> bytes:
    return struct.pack("<f", x)


def op(mnem: str, seq: int, inputs: list[dict], out: dict | None = None,
       pc: int | None = None) -> dict:
    e = BASE if pc is None else pc
    return {"pc": e + seq, "next": e + seq + 1, "seq": seq, "op": mnem,
            "inputs": inputs, "out": [out] if out else []}


def reg(off: int, size: int) -> dict:
    return {"space": "register", "offset": off, "size": size}


CASES: list[dict] = []


def add_case(name: str, ops: list[dict], seed: list[tuple[int, bytes]],
             checks: list[tuple[int, int, bytes]], cw: int = CW_PC53_RN,
             set_cw_in_pcode: int | None = None) -> None:
    """Register one golden case. Helper-built ops carry seq numbers; they
    are re-pinned to this case's synthetic instruction addresses here.
    `set_cw_in_pcode` exercises a guest COPY into FPUCW as the first
    p-code op (value in low 16 bits) instead of the harness seed."""
    i = len(CASES)
    entry = BASE + 0x40 * i
    full_ops: list[dict] = []
    seq = 0
    if set_cw_in_pcode is not None:
        full_ops.append(op("COPY", seq,
                           [{"space": "const",
                             "offset": set_cw_in_pcode, "size": 2}],
                           reg(REG_FPUCW, 2), pc=entry))
        seq += 1
    for o in ops:
        full_ops.append(dict(o, pc=entry + seq, next=entry + seq + 1,
                             seq=seq))
        seq += 1
    full_ops.append(op("RETURN", seq, [], None, pc=entry))
    CASES.append({"name": name, "entry": entry, "ops": full_ops,
                  "seed": seed, "checks": checks, "cw": cw})


def st_case(name, mnem, cw, a, b, want, set_cw_in_pcode=None):
    """10-byte binary op: ST0 op ST1 -> OUT10."""
    add_case(name,
             [op(mnem, 0, [reg(ST0, 10), reg(ST1, 10)], reg(OUT10, 10))],
             [(ST0, a), (ST1, b)],
             [(OUT10, 10, want)], cw=cw)


def unary_case(name, mnem, cw, a, want, out=OUT10, outsz=10):
    add_case(name, [op(mnem, 0, [reg(ST0, 10)], reg(out, outsz))],
             [(ST0, a)], [(out, outsz, want)], cw=cw)


def conv_case(name, mnem, src, out, want, srcsz, outsz, cw=CW_PC53_RN):
    add_case(name, [op(mnem, 0, [reg(src, srcsz)], reg(out, outsz))],
             [(src, src)], [(out, outsz, want)], cw=cw)


INF80 = f80bytes(0, 0x7FFF, 0x8000000000000000)
NINF80 = f80bytes(1, 0x7FFF, 0x8000000000000000)
INDEF80 = f80bytes(1, 0x7FFF, 0xC000000000000000)
NEG0_80 = f80bytes(1, 0, 0)
ONE80 = f80bytes(0, 0x3FFF, 0x8000000000000000)
TWO80 = f80bytes(0, 0x4000, 0x8000000000000000)
THREE80 = f80bytes(0, 0x4000, 0xC000000000000000)
QNAN80 = f80bytes(0, 0x7FFF, 0xC000000000000001)

# ---- 10-byte arithmetic: PC/RC edges, extended exponent, specials --------
st_case("add-pc64-inexact", "FLOAT_ADD", CW_PC64_RN, ONE80,
        f80bytes(0, 16383 - 63, 0x8000000000000000),
        f80s(0x3FFF, 0x8000000000000001))
st_case("add-pc64-1em53-exact", "FLOAT_ADD", CW_PC64_RN, ONE80,
        f80bytes(0, 16383 - 53, 0x8000000000000000),
        f80s(0x3FFF, 0x8000000000000400))
# tie between 1.0 and 1+2^-52 at PC53: nearest-even keeps 1.0
st_case("add-pc53-tie-even", "FLOAT_ADD", CW_PC53_RN, ONE80,
        f80bytes(0, 16383 - 53, 0x8000000000000000), ONE80)
st_case("add-pc53-quarter-down", "FLOAT_ADD", CW_PC53_RN, ONE80,
        f80bytes(0, 16383 - 62, 0x8000000000000000), ONE80)
# the same fixture with the CW written by GUEST p-code, not the harness
st_case("add-pc64-guest-cw", "FLOAT_ADD", CW_PC64_RN, ONE80,
        f80bytes(0, 16383 - 63, 0x8000000000000000),
        f80s(0x3FFF, 0x8000000000000001), set_cw_in_pcode=CW_PC64_RN)
st_case("sub-pc64-borrow", "FLOAT_SUB", CW_PC64_RN, ONE80,
        f80bytes(0, 16383 - 64, 0x8000000000000000),
        f80s(0x3FFE, 0xFFFFFFFFFFFFFFFF))
# below the binary64 range: the x87 extended exponent is preserved exactly
# (3 * 2^-500 = 1.5 * 2^-499, exponent field 16383 - 499)
st_case("mul-extended-exp", "FLOAT_MULT", CW_PC64_RN,
        f80bytes(0, 16383 - 500, 0x8000000000000000), THREE80,
        f80s(0x3E0C, 0xC000000000000000))
st_case("div-third-pc64", "FLOAT_DIV", CW_PC64_RN, ONE80, THREE80,
        f80s(0x3FFD, 0xAAAAAAAAAAAAAAAB))
st_case("div-third-pc53", "FLOAT_DIV", CW_PC53_RN, ONE80, THREE80,
        f80s(0x3FFD, 0xAAAAAAAAAAAAA800))
st_case("div-third-pc64-rd", "FLOAT_DIV", CW_PC64_RD, ONE80, THREE80,
        f80s(0x3FFD, 0xAAAAAAAAAAAAAAAA))
st_case("div-third-pc64-ru", "FLOAT_DIV", CW_PC64_RU, ONE80, THREE80,
        f80s(0x3FFD, 0xAAAAAAAAAAAAAAAB))
st_case("div-negthird-rz", "FLOAT_DIV", CW_PC64_RZ,
        f80bytes(1, 0x3FFF, 0x8000000000000000), THREE80,
        f80s(0xBFFD, 0xAAAAAAAAAAAAAAAA))
st_case("div-by-zero-inf",
        "FLOAT_DIV", CW_PC53_RN, ONE80, b"\x00" * 10, INF80)
add_case("div-by-zero-exc",
         [op("FLOAT_DIV", 0, [reg(ST0, 10), reg(ST1, 10)],
             reg(OUT10, 10))],
         [(ST0, ONE80), (ST1, b"\x00" * 10)],
         [(OUT10, 10, INF80), (REG_EXC, 1, b"\x04")],   # ZE sticky
         cw=CW_PC53_RN)
unary_case("sqrt2-pc64", "FLOAT_SQRT", CW_PC64_RN, TWO80,
           f80s(0x3FFF, 0xB504F333F9DE6484))
unary_case("sqrt-neg-indefinite", "FLOAT_SQRT", CW_PC64_RN,
           f80bytes(1, 0x3FFF, 0x8000000000000000), INDEF80)
add_case("sqrt-neg-exc", [op("FLOAT_SQRT", 0, [reg(ST0, 10)],
                             reg(OUT10, 10))],
         [(ST0, f80bytes(1, 0x3FFF, 0x8000000000000000))],
         [(OUT10, 10, INDEF80), (REG_EXC, 1, b"\x01")],  # IE sticky
         cw=CW_PC64_RN)
unary_case("sqrt-negzero", "FLOAT_SQRT", CW_PC64_RN, NEG0_80, NEG0_80)
unary_case("neg-nan-payload", "FLOAT_NEG", CW_PC64_RN, QNAN80,
           f80s(0xFFFF, 0xC000000000000001))
unary_case("abs-neg", "FLOAT_ABS", CW_PC64_RN,
           f80bytes(1, 0x4001, 0xE000000000000000),
           f80s(0x4001, 0xE000000000000000))

# ---- FRNDINT (ROUND) in every guest RC ------------------------------------
unary_case("rnd-pc53-rn-25-down", "ROUND", CW_PC53_RN,
           f80bytes(0, 0x4000, 0xA000000000000000), TWO80)
unary_case("rnd-pc53-rn-35-up", "ROUND", CW_PC53_RN,
           f80bytes(0, 0x4000, 0xE000000000000000),
           f80bytes(0, 0x4001, 0x8000000000000000))
unary_case("rnd-rd-29", "ROUND", CW_PC53_RD,
           f80bytes(0, 0x4000, 0xB999999999999800), TWO80)
unary_case("rnd-ru-21", "ROUND", CW_PC53_RU,
           f80bytes(0, 0x4000, 0x8666666666666800), THREE80)
unary_case("rnd-rz-neg29", "ROUND", CW_PC53_RZ,
           f80bytes(1, 0x4000, 0xB999999999999800),
           f80s(0xC000, 0x8000000000000000))
unary_case("rnd-inf-stays", "ROUND", CW_PC53_RN, INF80, INF80)

# ---- FLOAT_CEIL / FLOAT_FLOOR --------------------------------------------
unary_case("ceil-neg-quarter-negzero", "FLOAT_CEIL", CW_PC53_RN,
           f80bytes(1, 0x3FFD, 0x8000000000000000), NEG0_80)
unary_case("floor-neg-quarter", "FLOAT_FLOOR", CW_PC53_RN,
           f80bytes(1, 0x3FFD, 0x8000000000000000),
           f80s(0xBFFF, 0x8000000000000000))
unary_case("ceil-25", "FLOAT_CEIL", CW_PC53_RN,
           f80bytes(0, 0x4000, 0xA000000000000000), THREE80)
unary_case("floor-neg25", "FLOAT_FLOOR", CW_PC53_RN,
           f80bytes(1, 0x4000, 0xA000000000000000),
           f80s(0xC000, 0xC000000000000000))

# ---- NaN-aware compares (quiet, unordered) --------------------------------
def cmp_case(name, mnem, a, b, want):
    add_case(name, [op(mnem, 0, [reg(ST0, 10), reg(ST1, 10)], reg(CMP, 1))],
             [(ST0, a), (ST1, b)], [(CMP, 1, bytes([want]))])


cmp_case("cmp-less", "FLOAT_LESS", ONE80, TWO80, 1)
cmp_case("cmp-not-less", "FLOAT_LESS", TWO80, ONE80, 0)
cmp_case("cmp-eq-pos-neg-zero", "FLOAT_EQUAL", b"\x00" * 10, NEG0_80, 1)
cmp_case("cmp-nan-ordered-false", "FLOAT_EQUAL", QNAN80, ONE80, 0)
cmp_case("cmp-nan-flag", "FLOAT_NAN", QNAN80, ONE80, 1)
cmp_case("cmp-no-nan-flag", "FLOAT_NAN", ONE80, TWO80, 0)
cmp_case("cmp-unordered-notequal", "FLOAT_NOTEQUAL", QNAN80, ONE80, 1)
cmp_case("cmp-unordered-lessequal", "FLOAT_LESSEQUAL", QNAN80, ONE80, 0)

# ---- integer -> float (INT2FLOAT exact, UINT2FLOAT exact) -----------------
def conv_case(name, mnem, src, seed, out, want, srcsz, outsz,
              cw=CW_PC53_RN):
    add_case(name, [op(mnem, 0, [reg(src, srcsz)], reg(out, outsz))],
             [(src, seed)], [(out, outsz, want)], cw=cw)


conv_case("i2f-neg7", "INT2FLOAT", IN4, struct.pack("<i", -7), OUT10,
          f80s(0xC001, 0xE000000000000000), 4, 10)
conv_case("i2f-int64min", "INT2FLOAT", IN8, struct.pack("<q", -(1 << 63)),
          OUT10, f80s(0xC03E, 0x8000000000000000), 8, 10)
conv_case("u2f-ffffffff", "UINT2FLOAT", IN4, struct.pack("<I", 0xFFFFFFFF),
          OUT10, f80s(0x401E, 0xFFFFFFFF00000000), 4, 10)
conv_case("u2f-max64", "UINT2FLOAT", IN8,
          struct.pack("<Q", 0xFFFFFFFFFFFFFFFF), OUT10,
          f80s(0x403E, 0xFFFFFFFFFFFFFFFF), 8, 10)
conv_case("u2f-zero", "UINT2FLOAT", IN4, b"\x00\x00\x00\x00", OUT10,
          b"\x00" * 10, 4, 10)

# ---- float <-> float -------------------------------------------------------
conv_case("widen-f64-min-subnormal", "FLOAT2FLOAT", IN64,
          struct.pack("<Q", 1), OUT10, f80s(0x3BCD, 0x8000000000000000),
          8, 10)
conv_case("widen-f64-snan-quiet", "FLOAT2FLOAT", IN64,
          struct.pack("<Q", 0x7FF0000000000001), OUT10,
          f80s(0x7FFF, 0xC000000000000800), 8, 10)
add_case("widen-f64-snan-exc",
         [op("FLOAT2FLOAT", 0, [reg(IN64, 8)], reg(OUT10, 10))],
         [(IN64, struct.pack("<Q", 0x7FF0000000000001))],
         [(OUT10, 10, f80s(0x7FFF, 0xC000000000000800)),
          (REG_EXC, 1, b"\x01")],                       # IE on SNaN
         cw=CW_PC53_RN)
# FLD m32 of an SNaN produces an extended NaN: exponent all-ones, payload
# preserved, quiet bit set (IE raised; asserted separately below).
conv_case("widen-f32-min-subnormal", "FLOAT2FLOAT", IN32,
          struct.pack("<I", 1), OUT10, f80s(0x3F6A, 0x8000000000000000),
          4, 10)
conv_case("widen-f32-snan-quiet", "FLOAT2FLOAT", IN32,
          struct.pack("<I", 0x7FA00001), OUT10,
          f80s(0x7FFF, 0xE000010000000000), 4, 10)
TIE64 = f80s(0x3FFF, 0x8000000000000400)   # 1 + 2^-53
add_case("narrow-f64-rn-tie-even",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT64, 8))],
         [(ST0, TIE64)], [(OUT64, 8, dbl(1.0))], cw=CW_PC53_RN)
add_case("narrow-f64-ru",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT64, 8))],
         [(ST0, TIE64)], [(OUT64, 8, struct.pack("<Q", 0x3FF0000000000001))],
         cw=CW_PC53_RU)
add_case("narrow-f64-rd",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT64, 8))],
         [(ST0, TIE64)], [(OUT64, 8, dbl(1.0))], cw=CW_PC53_RD)
add_case("narrow-f64-overflow-inf",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT64, 8))],
         [(ST0, f80bytes(0, 0x7FFE, 0xFFFFFFFFFFFFFFFF))],
         [(OUT64, 8, struct.pack("<Q", 0x7FF0000000000000))], cw=CW_PC53_RN)
TIE32 = f80s(0x3FFF, 0x8000008000000000)   # 1 + 2^-24
add_case("narrow-f32-rn-tie-even",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT32, 4))],
         [(ST0, TIE32)], [(OUT32, 4, flt(1.0))], cw=CW_PC53_RN)
add_case("narrow-f32-ru",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT32, 4))],
         [(ST0, TIE32)], [(OUT32, 4, struct.pack("<I", 0x3F800001))],
         cw=CW_PC53_RU)
add_case("resize-10-10-copy",
         [op("FLOAT2FLOAT", 0, [reg(ST0, 10)], reg(OUT10, 10))],
         [(ST0, QNAN80)], [(OUT10, 10, QNAN80)], cw=CW_PC53_RN)

# ---- TRUNC (FIST-style conversions, integer indefinite edges) -------------
add_case("trunc-39", [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT32I, 4))],
         [(ST0, f80bytes(0, 0x4000, 0xF999999999999800))],
         [(OUT32I, 4, struct.pack("<I", 3))], cw=CW_PC53_RN)
add_case("trunc-neg39", [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT32I, 4))],
         [(ST0, f80bytes(1, 0x4000, 0xF999999999999800))],
         [(OUT32I, 4, struct.pack("<I", 0xFFFFFFFD))], cw=CW_PC53_RN)
add_case("trunc-inf-indefinite",
         [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT32I, 4))],
         [(ST0, INF80)], [(OUT32I, 4, struct.pack("<I", 0x80000000))],
         cw=CW_PC53_RN)
add_case("trunc-nan-indefinite",
         [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT32I, 4))],
         [(ST0, QNAN80)], [(OUT32I, 4, struct.pack("<I", 0x80000000))],
         cw=CW_PC53_RN)
add_case("trunc-16-300", [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT16, 2))],
         [(ST0, f80bytes(0, 0x4007, 0x9600000000000000))],
         [(OUT16, 2, struct.pack("<H", 300))], cw=CW_PC53_RN)
add_case("trunc-16-overflow",
         [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT16, 2))],
         [(ST0, f80bytes(0, 0x400E, 0x9C40000000000000))],
         [(OUT16, 2, struct.pack("<H", 0x8000))], cw=CW_PC53_RN)
add_case("trunc-64-exact",
         [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT64I, 8))],
         [(ST0, f80(0, 16383 + 60, 1234567890123456789 << 3)
           .to_bytes(16, "little")[:10])],
         [(OUT64I, 8, struct.pack("<Q", 1234567890123456789))],
         cw=CW_PC53_RN)
add_case("trunc-64-2to63-indefinite",
         [op("TRUNC", 0, [reg(ST0, 10)], reg(OUT64I, 8))],
         [(ST0, f80bytes(0, 0x403E, 0x8000000000000000))],
         [(OUT64I, 8, struct.pack("<Q", 0x8000000000000000))],
         cw=CW_PC53_RN)

# ---- x87 FSCALE userop through CALLOTHER (fp80-exact in fp80 mode) --------
def fscale_case(name, a, b, want, cw=CW_PC53_RN):
    add_case(name,
             [op("CALLOTHER", 0,
                 [{"space": "const", "offset": 113, "size": 8},
                  reg(ST0, 10), reg(ST1, 10)], reg(OUT10, 10))],
             [(ST0, a), (ST1, b)], [(OUT10, 10, want)], cw=cw)


fscale_case("fscale-3x2^4", f80bytes(0, 0x4000, 0xC000000000000000),
            f80bytes(0, 0x4001, 0x9666666666666800),
            f80s(0x4004, 0xC000000000000000))
fscale_case("fscale-underflow-range", ONE80,
            f80bytes(1, 0x4009, 0x8660000000000000),
            f80s(0x3BCC, 0x8000000000000000))  # 2^-1075: extended range

# ---- narrow widths (4/8) through the same pipeline -------------------------
def w_case(name, mnem, insz, a, b, out, outsz, want, cw=CW_PC53_RN):
    add_case(name,
             [op(mnem, 0, [reg(IN32 if insz == 4 else IN64, insz),
                           reg(IN32 + 0x10 if insz == 4 else IN64 + 0x10,
                               insz)],
                 reg(out, outsz))],
             [(IN32 if insz == 4 else IN64, a),
              ((IN32 + 0x10) if insz == 4 else (IN64 + 0x10), b)],
             [(out, outsz, want)], cw=cw)


w_case("f32-add", "FLOAT_ADD", 4, flt(1.5), flt(2.25), OUT32, 4, flt(3.75))
w_case("f32-add-subnormal", "FLOAT_ADD", 4, struct.pack("<I", 1),
       struct.pack("<I", 1), OUT32, 4, struct.pack("<I", 2))
w_case("f64-add-inf-ninf-nan", "FLOAT_ADD", 8,
       struct.pack("<Q", 0x7FF0000000000000),
       struct.pack("<Q", 0xFFF0000000000000), OUT64, 8,
       struct.pack("<Q", 0xFFF8000000000000))
w_case("f64-mul", "FLOAT_MULT", 8, dbl(1.5), dbl(0.5), OUT64, 8, dbl(0.75))
w_case("f64-div-third", "FLOAT_DIV", 8, dbl(1.0), dbl(3.0), OUT64, 8,
       struct.pack("<Q", 0x3FD5555555555555))
add_case("f32-sqrt2", [op("FLOAT_SQRT", 0, [reg(IN32, 4)],
                        reg(OUT32, 4))],
         [(IN32, flt(2.0))], [(OUT32, 4, struct.pack("<I", 0x3FB504F3))])
add_case("f64-ceil-neghalf", [op("FLOAT_CEIL", 0, [reg(IN64, 8)],
                               reg(OUT64, 8))],
         [(IN64, dbl(-0.5))],
         [(OUT64, 8, struct.pack("<Q", 0x8000000000000000))])
add_case("f64-floor-neghalf", [op("FLOAT_FLOOR", 0, [reg(IN64, 8)],
                                reg(OUT64, 8))],
         [(IN64, dbl(-0.5))],
         [(OUT64, 8, struct.pack("<Q", 0xBFF0000000000000))])
add_case("f64-round-25", [op("ROUND", 0, [reg(IN64, 8)], reg(OUT64, 8))],
         [(IN64, dbl(2.5))], [(OUT64, 8, dbl(2.0))])
add_case("f32-round-25", [op("ROUND", 0, [reg(IN32, 4)], reg(OUT32, 4))],
         [(IN32, flt(2.5))], [(OUT32, 4, flt(2.0))])
add_case("f64-nan-flag", [op("FLOAT_NAN", 0, [reg(IN64, 8)],
                             reg(CMP, 1))],
         [(IN64, struct.pack("<Q", 0x7FF8000000000000))],
         [(CMP, 1, b"\x01")])
add_case("f64-nan-flag-clear", [op("FLOAT_NAN", 0, [reg(IN64, 8)],
                                 reg(CMP, 1))],
         [(IN64, dbl(1.0))],
         [(CMP, 1, b"\x00")])
add_case("i2f64-neg7", [op("INT2FLOAT", 0, [reg(IN4, 4)],
                         reg(OUT64, 8))],
         [(IN4, struct.pack("<I", 0xFFFFFFF9))],
         [(OUT64, 8, struct.pack("<Q", 0xC01C000000000000))])
add_case("u2f64-ffffffff", [op("UINT2FLOAT", 0, [reg(IN4, 4)],
                             reg(OUT64, 8))],
         [(IN4, struct.pack("<I", 0xFFFFFFFF))],
         [(OUT64, 8, struct.pack("<Q", 0x41EFFFFFFFE00000))])
add_case("f2f-4to8", [op("FLOAT2FLOAT", 0, [reg(IN32, 4)],
                       reg(OUT64, 8))],
         [(IN32, flt(1.5))],
         [(OUT64, 8, struct.pack("<Q", 0x3FF8000000000000))])
add_case("f2f-8to4-tie-even", [op("FLOAT2FLOAT", 0, [reg(IN64, 8)],
                                reg(OUT32, 4))],
         [(IN64, struct.pack("<Q", 0x3FF0000000000001))],
         [(OUT32, 4, flt(1.0))])
add_case("trunc64-neg39", [op("TRUNC", 0, [reg(IN64, 8)],
                            reg(OUT32I, 4))],
         [(IN64, dbl(-3.9))],
         [(OUT32I, 4, struct.pack("<I", 0xFFFFFFFD))])
add_case("trunc32-16", [op("TRUNC", 0, [reg(IN32, 4)], reg(OUT16, 2))],
         [(IN32, flt(300.7))], [(OUT16, 2, struct.pack("<H", 300))])

# --------------------------------------------------------------------------
# fixture JSON authoring + lift + harness generation
# --------------------------------------------------------------------------

def fixture_doc() -> dict:
    return {"binary": "float-golden", "language_id": "x86:LE:32:default",
            "compiler_spec": "default", "image_base": 0x400000,
            "functions": [{"name": f"fc_{c['name']}", "entry": c["entry"],
                           "ops": c["ops"]} for c in CASES]}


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
    out.append("    int fails = 0, ran = 0;")
    for i, c in enumerate(CASES):
        out.append(f"    /* case {i}: {c['name']} */")
        for off, data in c["seed"]:
            b = ",".join(f"0x{x:02X}" for x in data)
            out.append(f'    {{ static const uint8_t s[] = {{{b}}};')
            out.append(f"      put_reg(&cpu, {off:#x}u, s, {len(data)}u); }}")
        out.append(f"    {{ uint16_t cw = {c['cw']:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_FPUCW:#x}, &cw, 2); }}")
        out.append(f"    {{ uint32_t mx = {0x1F80:#06x}u;")
        out.append(f"      memcpy((uint8_t *)cpu.reg + {REG_MXCSR:#x}, &mx, 4); }}")
        out.append(f"    memset((uint8_t *)cpu.reg + {REG_EXC:#x}, 0, 1);")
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
    out.append('    if (fails) { printf("%d/%d float golden check(s) '
               'FAILED\\n", fails, ran); return 1; }')
    out.append('    printf("%s: all %d float golden checks PASS\\n", ran ? '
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
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
    if r.returncode != 0:
        return False, (f"run failed rc={r.returncode}: {r.stdout[-2000:]}"
                       f"{r.stderr[-2000:]}")
    return True, r.stdout.strip()


def main() -> int:
    stamp = f"{int(time.time())}_{os.getpid()}"
    root_out = ROOT / "build" / "glm2-float-lift" / f"golden_{stamp}"
    root_out.mkdir(parents=True, exist_ok=True)

    # authored fixtures -> JSON artifacts (loaded back before lifting)
    fxdir = root_out / "fixtures"
    fxdir.mkdir()
    doc = fixture_doc()
    fxpath = fxdir / "float_golden_fixtures.json"
    fxpath.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    doc = json.loads(fxpath.read_text(encoding="utf-8"))

    failures: list[str] = []
    passed: list[str] = []
    ccs = find_cc()

    for mode, needs_fp80_obj in (("fp80", True), ("fp80-standalone", False)):
        mod = pl.Module()
        mod.binary = doc["binary"]
        mod.language_id = doc["language_id"]
        mod.image_base = doc["image_base"]
        for f in doc["functions"]:
            mod.functions[int(f["entry"])] = f
        liftd = {}
        for f in doc["functions"]:
            lf = pl.FuncLifter(mod.functions[int(f["entry"])], mod,
                               set(mod.functions), x87=mode)
            lf.emit()
            if lf.trapped:
                failures.append(f"{mode}: {f.get('name')}: static traps "
                                f"{dict(lf.trapped)}")
            liftd[int(f["entry"])] = lf
        tu = pl.emit_tu(mod, set(mod.functions), liftd)
        if mode == "fp80-standalone":
            if '#include "d2r/fp80.h"' in tu:
                failures.append("standalone TU includes d2r/fp80.h")
            for needle in ("static d2r_fp80 d2r_fp80_add(",
                           "d2r_fp80_cmp d2r_fp80_compare(",
                           "static d2r_u128 d2r_x87_add_x(",
                           "static inline d2r_u128 d2r_x87_pack("):
                if needle not in tu:
                    failures.append(f"standalone TU missing preamble: "
                                    f"{needle}")
        else:
            if '#include "d2r/fp80.h"' not in tu:
                failures.append("linked fp80 TU lost its fp80.h include")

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
                                  if needs_fp80_obj else None, tag)
            if ok:
                passed.append(f"{tag}: {msg}")
            else:
                failures.append(f"{tag}: {msg}")

    # CLI path: the corpus lane drives the lifter through the CLI
    cli_out = root_out / "cli"
    cli_out.mkdir()
    one = dict(doc, functions=doc["functions"][:2])
    one_fx = cli_out / "one.json"
    one_fx.write_text(json.dumps(one), encoding="utf-8")
    for cc in ccs[:1]:
        env = dict(os.environ, CC=cc)
        p = subprocess.run(
            [sys.executable, str(ROOT / "tools/recomp/pcodelift.py"),
             str(one_fx), "-o", str(cli_out / "one.c"),
             "--x87", "fp80-standalone", "--check"],
            capture_output=True, text=True, env=env)
        if p.returncode != 0:
            failures.append(f"CLI fp80-standalone lift failed: "
                            f"{p.stderr[-2000:]}")
        else:
            passed.append(f"cli({Path(cc).name}): fp80-standalone "
                          "lift+syntax-check OK")

    # trap keeper: genuinely unsupported mixes must still trap loudly
    trap_entry = BASE + 0x40 * len(CASES)
    tmod = pl.Module()
    tmod.binary = "float-golden-trap"
    tmod.language_id = "x86:LE:32:default"
    tmod.image_base = 0x400000
    tmod.functions[trap_entry] = {
        "name": "trap_mixed_width_sqrt", "entry": trap_entry,
        "ops": [op("FLOAT_SQRT", 0, [reg(ST0, 10)], reg(OUT32, 4),
                   pc=trap_entry),
                op("RETURN", 1, [], None, pc=trap_entry)]}
    tlf = pl.FuncLifter(tmod.functions[trap_entry], tmod, {trap_entry},
                        x87="fp80-standalone")
    ttu = pl.emit_tu(tmod, {trap_entry}, {trap_entry: tlf})
    if "fp80-unsupported-operation" not in ttu:
        failures.append("trap keeper: expected fp80-unsupported-operation")
    else:
        for cc in ccs[:1]:
            wd = root_out / "trap"
            wd.mkdir(exist_ok=True)
            (wd / "lifted.c").write_text(ttu, encoding="utf-8")
            (wd / "main.c").write_text(
                '#include "d2r/cpu.h"\n#include <stdio.h>\n'
                "#include <string.h>\n"
                f"void f_{trap_entry:08x}(d2r_cpu *c);\n"
                "int main(void) {\n    d2r_cpu cpu;\n"
                "    memset(&cpu, 0, sizeof cpu);\n"
                f"    f_{trap_entry:08x}(&cpu);\n"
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
            if r.returncode == 0 or "fp80-unsupported-operation" \
                    not in (r.stderr + r.stdout):
                failures.append("trap keeper: unsupported mix did not trap "
                                f"with the expected reason (rc={r.returncode})")
            else:
                passed.append(f"trap({Path(cc).name}): unsupported mix "
                              "still traps: fp80-unsupported-operation")

    print(f"fixtures: {len(CASES)} cases, ops: "
          f"{sum(len(c['ops']) for c in CASES)}")
    for line in passed:
        print(f"PASS  {line}")
    for line in failures:
        print(f"FAIL  {line}")
    print(f"float golden: {len(passed)} pass, {len(failures)} fail"
          f" -> {root_out}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
