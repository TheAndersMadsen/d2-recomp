#!/usr/bin/env python3
"""test_pcodelift.py — per-opcode semantic tests for pcodelift.py.

Strategy: for every P-code op (and every tricky semantic edge), build a tiny
synthetic raw-pcode function, lift it with the production lifter, compile the
resulting C together with the runtime, run it, and compare every result
against a pure-Python reference implementation — including carry/borrow/
signed-overflow edges, shift-by-width, INT_MIN/-1, p-code-relative branches,
jump tables, native CALL/RETURN wiring, and float bit-exactness.

Layout:
  * one big batch TU with one tc_N() per case + a main() that embeds the
    Python-computed expectations, compiled with -Werror -Wall -Wextra at
    -O1 -fno-strict-aliasing (the release flags: the lifter output must be
    warning-free),
  * small separate binaries for cases whose expected behavior is a trap
    (division by zero, CALLOTHER, software interrupts and privileged
    instructions raising their Windows exception, unlifted call, unknown
    indirect target),
  * the full fib end-to-end: lift build/fib_pcode.json + PE-backed harness,
    compile, run, expect fib(10)=55 (the brief's VERIFY 1, automated).

Usage:  python3 tools/recomp/test_pcodelift.py
"""
from __future__ import annotations

import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import pcodelift as pl                                    # noqa: E402

RES_BASE = 0x00100000       # result slots in the test arena
MEM_SIZE = 0x00200000
UA, UB, UO = 0, 64, 128     # dense unique slots used by case builders
PC = 0x00001000             # synthetic instruction address
SPACE_RAM = {"space": "const", "offset": 417, "size": 8}  # LOAD/STORE space id


# --------------------------------------------------------------------------
# Python reference semantics (width-exact, C-truncating division)
# --------------------------------------------------------------------------

def u(v: int, size: int) -> int:
    return v & ((1 << (8 * size)) - 1)


def sext(v: int, size: int) -> int:
    sign = 1 << (8 * size - 1)
    return (v ^ sign) - sign


def f80(x: float) -> bytes:
    """x87 80-bit encoding of a (normal or zero) double — reference for the
    10-byte cases."""
    bits = struct.unpack("<Q", struct.pack("<d", x))[0]
    sign, e11, frac = bits >> 63, (bits >> 52) & 0x7FF, bits & ((1 << 52) - 1)
    if e11 == 0 and frac == 0:
        mant, e15 = 0, 0
    else:
        mant, e15 = (1 << 63) | (frac << 11), e11 - 1023 + 16383
    return (mant | ((sign << 15 | e15) << 64)).to_bytes(10, "little")


def cbytes(b: bytes) -> str:
    return ",".join(str(x) for x in b)


def cdiv(a: int, b: int) -> int:      # C: truncate toward zero
    q = abs(a) // abs(b)
    return -q if (a < 0) != (b < 0) else q


def crem(a: int, b: int) -> int:      # C: remainder keeps dividend sign
    return a - cdiv(a, b) * b


def f32(bits: int) -> float:
    return struct.unpack("<f", struct.pack("<I", bits & 0xFFFFFFFF))[0]


def to32(x: float) -> int:
    return struct.unpack("<I", struct.pack("<f", x))[0]


def f64(bits: int) -> float:
    return struct.unpack("<d", struct.pack("<Q", bits & 0xFFFFFFFFFFFFFFFF))[0]


def to64(x: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def c_round(x: float) -> float:       # C round(): ties away from zero
    return math.copysign(math.floor(abs(x) + 0.5), x)


# --------------------------------------------------------------------------
# Case model
# --------------------------------------------------------------------------

@dataclass
class Case:
    name: str
    ops: list[dict]
    checks: list[tuple] = field(default_factory=list)   # (addr, width, expect)
    byte_checks: list[tuple] = field(default_factory=list)  # (addr, bytes)
    pre: list[str] = field(default_factory=list)        # C stmts before call
    entry: int = 0

    def slot(self) -> int:
        return RES_BASE + 16 * CASE_SLOT[0]


CASE_SLOT = [0]

def vn_unique(off: int, size: int) -> dict:
    return {"space": "unique", "offset": off, "size": size}


def vn_reg(off: int, size: int) -> dict:
    return {"space": "register", "offset": off, "size": size}


def vn_const(value: int, size: int) -> dict:
    return {"space": "const", "offset": u(value, max(size, 8)), "size": size}


def vn_ram(addr: int, size: int = 4) -> dict:
    return {"space": "ram", "offset": addr, "size": size}


def op(mnem: str, seq: int, inputs: list, out=None, pc: int | None = None):
    # synthetic layout: one (fictional) byte per seq so that (pc, seq) sort
    # order == execution order, matching how real dumps are laid out
    return {"pc": pc if pc is not None else PC + seq, "next": PC + seq + 1,
            "seq": seq, "op": mnem, "inputs": inputs,
            "out": [out] if out else []}


def copy_const(dst: dict, value: int, seq: int, size: int) -> dict:
    return op("COPY", seq, [vn_const(value, size)], dst)


def store_val(src: dict, addr: int, seq: int, pc: int | None = None) -> dict:
    return op("STORE", seq, [SPACE_RAM, vn_const(addr, 4), src], pc=pc)


_CASES: list[Case] = []


def add_case(name: str, ops: list[dict], checks: list[tuple],
             byte_checks: list[tuple] | None = None,
             pre: list[str] | None = None) -> None:
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    ops = list(ops) + [op("RETURN", len(ops), [])]
    _CASES.append(Case(name, ops, checks, byte_checks or [],
                       pre or [], entry=0))

def binop_case(name, mnem, size, a, b, expect, outsize=None, width=None):
    """COPY a, COPY b, <mnem>, STORE result. Expect is cross-checked against
    the Python reference implementation at build time."""
    osz = outsize or size
    addr = RES_BASE + 16 * CASE_SLOT[0]
    ops = [
        copy_const(vn_unique(UA, size), a, 0, size),
        copy_const(vn_unique(UB, size), b, 1, size),
        op(mnem, 2, [vn_unique(UA, size), vn_unique(UB, size)],
           vn_unique(UO, osz)),
        store_val(vn_unique(UO, osz), addr, 3),
    ]
    add_case(name, ops, [(addr, width or osz, expect)])
    _CASES[-1].refcheck = (mnem, a, b, size, osz, expect)


# ---- reference implementations (authoritative expectations) ----------------

INT_REFS = {
    "INT_ADD": lambda a, b, s: u(a + b, s),
    "INT_SUB": lambda a, b, s: u(a - b, s),
    "INT_MULT": lambda a, b, s: u(a * b, s),
    "INT_AND": lambda a, b, s: a & b,
    "INT_OR": lambda a, b, s: a | b,
    "INT_XOR": lambda a, b, s: a ^ b,
    "INT_DIV": lambda a, b, s: u(a // b, s),
    "INT_SDIV": lambda a, b, s: u(cdiv(sext(a, s), sext(b, s)), s),
    "INT_REM": lambda a, b, s: u(a % b, s),
    "INT_SREM": lambda a, b, s: u(crem(sext(a, s), sext(b, s)), s),
    "INT_LEFT": lambda a, b, s: u(a << b, s) if b < s * 8 else 0,
    "INT_RIGHT": lambda a, b, s: (a >> b) if b < s * 8 else 0,
    "INT_SRIGHT": lambda a, b, s: u(sext(a, s) >> min(b, s * 8 - 1), s),
    "INT_EQUAL": lambda a, b, s: int(a == b),
    "INT_NOTEQUAL": lambda a, b, s: int(a != b),
    "INT_LESS": lambda a, b, s: int(a < b),
    "INT_LESSEQUAL": lambda a, b, s: int(a <= b),
    "INT_SLESS": lambda a, b, s: int(sext(a, s) < sext(b, s)),
    "INT_SLESSEQUAL": lambda a, b, s: int(sext(a, s) <= sext(b, s)),
    "INT_CARRY": lambda a, b, s: ((a + b) >> (s * 8)) & 1,
    "INT_SCARRY": lambda a, b, s: ((~(a ^ b) & (a ^ u(a + b, s)))
                                   >> (s * 8 - 1)) & 1,
    "INT_SBORROW": lambda a, b, s: (((a ^ b) & (a ^ u(a - b, s)))
                                    >> (s * 8 - 1)) & 1,
    "INT_NEGATE": lambda a, b, s: u(~a, s),
    "INT_2COMP": lambda a, b, s: u(-a, s),
    "BOOL_NEGATE": lambda a, b, s: int(a == 0),
    "BOOL_AND": lambda a, b, s: a & b,
    "BOOL_OR": lambda a, b, s: a | b,
    "BOOL_XOR": lambda a, b, s: a ^ b,
    "POPCOUNT": lambda a, b, s: bin(a).count("1"),
    "LZCOUNT": lambda a, b, s: s * 8 - a.bit_length(),
    "INT_ZEXT": None,
    "INT_SEXT": None,
    "PIECE": None,
    "SUBPIECE": None,
}


def ref_expect(mnem, a, b, size, osz):
    """Authoritative expectation for a synthetic binary-op case."""
    if mnem in INT_REFS and INT_REFS[mnem] is not None:
        return INT_REFS[mnem](a, b, size)
    if mnem == "INT_ZEXT":
        return u(a, osz)
    if mnem == "INT_SEXT":
        return u(sext(a, size), osz)
    if mnem == "PIECE":
        return u((a << size * 8) | b, osz)
    if mnem == "SUBPIECE":
        return u(a >> (b * 8), osz) if b < 8 else 0
    if mnem in ("FLOAT_ADD", "FLOAT_SUB", "FLOAT_MULT", "FLOAT_DIV",
                "FLOAT_EQUAL", "FLOAT_NOTEQUAL", "FLOAT_LESS",
                "FLOAT_LESSEQUAL"):
        x, y = (f32(a), f32(b)) if size == 4 else (f64(a), f64(b))
        sym = {"FLOAT_ADD": lambda: x + y, "FLOAT_SUB": lambda: x - y,
               "FLOAT_MULT": lambda: x * y, "FLOAT_DIV": lambda: x / y,
               "FLOAT_EQUAL": lambda: x == y, "FLOAT_NOTEQUAL": lambda: x != y,
               "FLOAT_LESS": lambda: x < y,
               "FLOAT_LESSEQUAL": lambda: x <= y}[mnem]
        r = sym()
        if isinstance(r, bool):
            return int(r)
        return to32(r) if size == 4 else to64(r)
    if mnem in ("FLOAT_NEG", "FLOAT_ABS", "FLOAT_SQRT", "FLOAT_CEIL",
                "FLOAT_FLOOR", "FLOAT_ROUND", "ROUND", "FLOAT_NAN"):
        x = f32(a) if size == 4 else f64(a)
        fn = {"FLOAT_NEG": lambda: -x, "FLOAT_ABS": lambda: abs(x),
              "FLOAT_SQRT": lambda: math.sqrt(x), "FLOAT_CEIL": lambda: math.ceil(x),
              "FLOAT_FLOOR": lambda: math.floor(x), "FLOAT_ROUND": lambda: float(round(x)),
              "ROUND": lambda: float(round(x)),   # half-even, like rint
              "FLOAT_NAN": lambda: x != x}[mnem]
        r = fn()
        if isinstance(r, bool):
            return int(r)
        return to32(r) if size == 4 else to64(r)
    if mnem == "INT2FLOAT":
        x = float(sext(a, size))
        return to32(x) if osz == 4 else to64(x)
    if mnem == "UINT2FLOAT":
        x = float(a)
        return to32(x) if osz == 4 else to64(x)
    if mnem == "FLOAT2FLOAT":
        x = f32(a) if size == 4 else f64(a)
        return to32(x) if osz == 4 else to64(x)
    if mnem == "TRUNC":
        x = f32(a) if size == 4 else f64(a)
        return u(int(x), osz)
    raise AssertionError(f"no reference for {mnem}")


def verify_case_matrix() -> None:
    """Every binop/float expectation must equal the Python reference."""
    bad = []
    for case in _CASES:
        meta = getattr(case, "refcheck", None)
        if not meta:
            continue
        mnem, a, b, size, osz, expect = meta
        want = ref_expect(mnem, a, b, size, osz)
        if want != expect:
            bad.append(f"{case.name}: expect {expect:#x} but ref says "
                       f"{want:#x}")
    if bad:
        raise SystemExit("case matrix contradicts reference:\n  "
                         + "\n  ".join(bad))


def float_binop_case(name, mnem, size, a_bits, b_bits, expect_bits):
    binop_case(name, mnem, size, a_bits, b_bits, expect_bits)


# --------------------------------------------------------------------------
# Wide (> 16-byte) integer varnodes: pcodelift's d2rw_* lowering
# --------------------------------------------------------------------------
# Ghidra models SSSE3 PALIGNR on 32-byte temporaries; the lifter lowers
# every integer op over such a varnode to byte-array helpers. These cases
# build 32-byte uniques, run each op and compare the stored bytes with the
# same Python references the narrow cases use (they are width-generic).

WIDE = 32
WRES = RES_BASE + 0x8000           # 64 result bytes per wide case
WA, WB, WO, WC = 256, 320, 384, 448  # 32-byte unique clusters
WSCR = 768                           # two 16-byte pieces of an input
WRAM = RES_BASE + 0xC000             # ram operand / ram result slot
WIDE_FLAG_OPS = ("INT_EQUAL", "INT_NOTEQUAL", "INT_LESS", "INT_LESSEQUAL",
                 "INT_SLESS", "INT_SLESSEQUAL", "INT_CARRY", "INT_SCARRY",
                 "INT_SBORROW")


def const16(off: int, value: int, seq: int) -> list[dict]:
    """Ops that build the 16-byte unique `off` from a constant through the
    ordinary (narrow) path: two 8-byte halves joined by PIECE. P-code dumps
    carry no constant wider than 8 bytes (neither Game.exe nor the
    CheckRevision module does), so wider test values are assembled."""
    return [copy_const(vn_unique(off, 8), u(value, 8), seq, 8),
            copy_const(vn_unique(off + 8, 8), u(value >> 64, 8), seq + 1, 8),
            op("PIECE", seq + 2, [vn_unique(off + 8, 8), vn_unique(off, 8)],
               vn_unique(off, 16))]


def wide_input(off: int, value: int, seq: int) -> tuple[list[dict], int]:
    """Ops that build the 32-byte unique `off` from a constant: two 16-byte
    halves joined by the wide PIECE path. Returns (ops, next seq)."""
    ops = const16(WSCR, u(value, 16), seq)
    ops += const16(WSCR + 16, u(value >> 128, 16), seq + 3)
    ops.append(op("PIECE", seq + 6, [vn_unique(WSCR + 16, 16), vn_unique(WSCR, 16)],
                  vn_unique(off, WIDE)))
    return ops, seq + 7


def wide_two(a: int, b: int) -> tuple[list[dict], int]:
    """A and B as 32-byte uniques; (ops, next seq)."""
    ops, seq = wide_input(WA, a, 0)
    more, seq = wide_input(WB, b, seq)
    return ops + more, seq


def wide_bytes(expect: int, osz: int) -> bytes:
    return u(expect, osz).to_bytes(osz, "little")


def concat_int(v: int) -> int:
    return u(v, 32)


def wide_case(name: str, ops: list[dict], addr: int, expect: int, osz: int,
              pre: list[str] | None = None) -> None:
    ops.append(store_val(vn_unique(WO, osz), addr, len(ops)))
    add_case(name, ops, [(addr, min(osz, 8), u(expect, min(osz, 8)))],
             [(addr, wide_bytes(expect, osz))], pre)


def build_wide_cases() -> None:
    n = [0]

    def slot() -> int:
        n[0] += 1
        return WRES + 64 * n[0]

    # ---- the PALIGNR idiom exactly as the CheckRevision dump carries it ----
    for k, (dst, src, cnt) in enumerate((
            (0x0F0E0D0C0B0A09080706050403020100, 0x1F1E1D1C1B1A19181716151413121110, 12),
            (0x0F0E0D0C0B0A09080706050403020100, 0x1F1E1D1C1B1A19181716151413121110, 8),
            (0x0F0E0D0C0B0A09080706050403020100, 0x1F1E1D1C1B1A19181716151413121110, 0),
            (0x0F0E0D0C0B0A09080706050403020100, 0x1F1E1D1C1B1A19181716151413121110, 15),
            (0, (1 << 128) - 1, 1), ((1 << 128) - 1, 0, 1),
            (0xdeadbeefcafebabe0123456789abcdef, 0, 3))):
        ops = [op("INT_ZEXT", 0, [vn_const(dst, 16)], vn_unique(WA, WIDE)),
               op("INT_LEFT", 1, [vn_unique(WA, WIDE), vn_const(128, 4)],
                  vn_unique(WB, WIDE)),
               op("INT_ZEXT", 2, [vn_const(src, 16)], vn_unique(WC, WIDE)),
               op("INT_OR", 3, [vn_unique(WB, WIDE), vn_unique(WC, WIDE)],
                  vn_unique(WA, WIDE)),
               op("INT_MULT", 4, [vn_const(cnt, 4), vn_const(8, 4)],
                  vn_unique(WB, 4)),
               op("INT_RIGHT", 5, [vn_unique(WA, WIDE), vn_unique(WB, 4)],
                  vn_unique(WO, WIDE))]
        addr = slot()
        # the instruction takes the low 16 bytes: a narrower varnode at the
        # same unique offset, exactly like the dump's COPY
        ops.append(op("COPY", 6, [vn_unique(WO, 16)], vn_unique(WB, 16)))
        ops.append(store_val(vn_unique(WB, 16), addr, 7))
        # SDM PALIGNR: TEMP := (SRC1 << 128) OR SRC2; DEST := TEMP >> imm8*8,
        # SRC1 being the destination register -> bytes 0..15 hold SRC2.
        concat = u((dst << 128) | src, 256).to_bytes(32, "little")
        isa = concat[cnt:cnt + 16]
        assert isa == u(concat_int((dst << 128) | src) >> (8 * cnt), 16).to_bytes(16, "little")
        add_case(f"wide palignr {k}", ops, [], [(addr, isa)])

    # ---- shifts (const and variable counts, at / beyond the width) --------
    # 32-byte little-endian patterns: a is positive, b negative when signed
    a = int.from_bytes(bytes(range(0x1F, 0x00, -1)) + bytes([0x7F]), "little")
    b = int.from_bytes(bytes(range(0x01, 0x20)) + bytes([0x80]), "little")
    assert a.bit_length() <= 256 and b.bit_length() == 256
    for mnem, cnts in (("INT_LEFT", (0, 1, 7, 8, 96, 248, 255, 256, 257, 300)),
                       ("INT_RIGHT", (0, 1, 7, 8, 96, 248, 255, 256, 257, 300)),
                       ("INT_SRIGHT", (0, 1, 7, 8, 96, 248, 255, 256, 257, 300))):
        for j, cnt in enumerate(cnts):
            ops, seq = wide_input(WA, a, 0)
            args = [vn_unique(WA, WIDE)]
            if j % 2:                          # variable count: a 4-byte unique
                ops.append(copy_const(vn_unique(WB, 4), cnt, seq, 4))
                args.append(vn_unique(WB, 4))
            else:
                args.append(vn_const(cnt, 4))
            ops.append(op(mnem, seq + (1 if j % 2 else 0), args, vn_unique(WO, WIDE)))
            wide_case(f"wide {mnem} {cnt}", ops, slot(), INT_REFS[mnem](a, cnt, WIDE), WIDE)

    # ---- logic, arithmetic, compares over 32 bytes -------------------------
    for mnem in ("INT_AND", "INT_OR", "INT_XOR", "INT_ADD", "INT_SUB"):
        ops, seq = wide_two(a, b)
        ops.append(op(mnem, seq, [vn_unique(WA, WIDE), vn_unique(WB, WIDE)],
                      vn_unique(WO, WIDE)))
        wide_case(f"wide {mnem}", ops, slot(), INT_REFS[mnem](a, b, WIDE), WIDE)
    for mnem in ("INT_2COMP", "INT_NEGATE"):
        ops, seq = wide_input(WA, a, 0)
        ops.append(op(mnem, seq, [vn_unique(WA, WIDE)], vn_unique(WO, WIDE)))
        wide_case(f"wide {mnem}", ops, slot(), INT_REFS[mnem](a, 0, WIDE), WIDE)
    for k, (x, y) in enumerate(((3, 7), (0xFFFFFFFFFFFFFFFF, 0xFFFFFFFFFFFFFFFF),
                                (1 << 200, (1 << 64) - 1), (0x123456789ABCDEF, 0))):
        ops, seq = wide_two(x, y)
        ops.append(op("INT_MULT", seq, [vn_unique(WA, WIDE), vn_unique(WB, WIDE)],
                      vn_unique(WO, WIDE)))
        wide_case(f"wide INT_MULT {k}", ops, slot(), INT_REFS["INT_MULT"](x, y, WIDE), WIDE)
    pairs = ((0, 0), (a, a), (a, b), (b, a),
             (0x80 << 248, (0x7F << 248) | 1), ((0x7F << 248) | 1, 0x80 << 248),
             ((1 << 256) - 1, 0), (0, (1 << 256) - 1),
             ((1 << 255) - 1, 1 << 255), (0, (1 << 255) - 1))
    for mnem in WIDE_FLAG_OPS:
        for k, (x, y) in enumerate(pairs):
            ops, seq = wide_two(x, y)
            ops.append(op(mnem, seq, [vn_unique(WA, WIDE), vn_unique(WB, WIDE)],
                          vn_unique(WO, 1)))
            wide_case(f"wide {mnem} {k}", ops, slot(), INT_REFS[mnem](x, y, WIDE), 1)

    # ---- count ops -----------------------------------------------------------
    for mnem in ("POPCOUNT", "LZCOUNT"):
        for k, x in enumerate((0, 1, a, (1 << 256) - 1, 1 << 255)):
            ops, seq = wide_input(WA, x, 0)
            ops.append(op(mnem, seq, [vn_unique(WA, WIDE)], vn_unique(WO, 4)))
            wide_case(f"wide {mnem} {k}", ops, slot(), INT_REFS[mnem](x, 0, WIDE), 4)

    # ---- widening / narrowing ------------------------------------------------
    for k, v in enumerate((0x000102030405060708090A0B0C0D0E0F, 0x8001020304050607,
                           0x08090A0B0C0D0E0F, 0xFFFEFDFCFBFAF9F8)):
        for mnem in ("INT_ZEXT", "INT_SEXT"):
            ops = const16(WSCR, v, 0) + [
                op(mnem, 3, [vn_unique(WSCR, 16)], vn_unique(WO, WIDE))]
            wide_case(f"wide {mnem} 16->32 {k}", ops, slot(),
                      ref_expect(mnem, v, 0, 16, WIDE), WIDE)
        for osz, pos in ((8, 0), (16, 16), (20, 12), (32, 0), (8, 30), (4, 32), (4, 40)):
            ops = const16(WSCR, v, 0) + [
                op("PIECE", 3, [vn_unique(WSCR, 16), vn_unique(WSCR, 16)],
                   vn_unique(WA, WIDE)),
                op("SUBPIECE", 4, [vn_unique(WA, WIDE), vn_const(pos, 1)],
                   vn_unique(WO, osz))]
            # bytes pos..pos+osz of the 32-byte source, zero past its end
            src = ((v << 128) | v).to_bytes(WIDE, "little")
            want = int.from_bytes(src[pos:pos + osz].ljust(osz, b"\0"), "little")
            wide_case(f"wide SUBPIECE {pos}:{osz} {k}", ops, slot(), want, osz)

    # ---- register and ram operands, ram result --------------------------------
    xmm = 0x00112233445566778899AABBCCDDEEFF
    ops = [op("INT_ZEXT", 0, [vn_reg(0x1200, 16)], vn_unique(WO, WIDE))]
    wide_case("wide ZEXT from XMM0", ops, slot(), xmm, WIDE,
              [f"d2r_reg_put128(&cpu, 0x1200u, 16u, "
               f"(d2r_u128){u(xmm >> 64, 8):#018x}ull << 64 | {u(xmm, 8):#018x}ull);"])
    rb = wide_bytes(b, WIDE)
    ops, seq = wide_input(WA, a, 0)
    ops.append(op("INT_XOR", seq, [vn_unique(WA, WIDE), vn_ram(WRAM, WIDE)],
                  {"space": "ram", "offset": WRAM + 32, "size": WIDE}))
    add_case("wide XOR ram operand -> ram", ops, [],
             [(WRAM + 32, wide_bytes(a ^ b, WIDE))],
             [f"{{ static const uint8_t rb[{WIDE}] = {{{cbytes(rb)}}}; "
              f"d2r_storebuf(cpu.mem, {WRAM:#x}u, rb, {WIDE}u, 0); }}"])


def float_unop_case(name, mnem, size, a_bits, expect_bits):
    addr = RES_BASE + 16 * CASE_SLOT[0]
    ops = [
        copy_const(vn_unique(UA, size), a_bits, 0, size),
        op(mnem, 1, [vn_unique(UA, size)], vn_unique(UO, size)),
        store_val(vn_unique(UO, size), addr, 2),
    ]
    add_case(name, ops, [(addr, size, expect_bits)])
    _CASES[-1].refcheck = (mnem, a_bits, 0, size, size, expect_bits)


# --------------------------------------------------------------------------
# The case matrix: every op, with semantic edge cases
# --------------------------------------------------------------------------

def build_cases() -> None:
    # ---- INT_ADD / SUB / MULT ------------------------------------------
    binop_case("INT_ADD wrap", "INT_ADD", 4, 0xFFFFFFFF, 1, 0)
    binop_case("INT_ADD signed edge", "INT_ADD", 4, 0x7FFFFFFF, 1, 0x80000000)
    binop_case("INT_ADD 16", "INT_ADD", 2, 0xBEEF, 0x0111, 0xC000)
    binop_case("INT_SUB underflow", "INT_SUB", 4, 0, 1, 0xFFFFFFFF)
    binop_case("INT_SUB 16", "INT_SUB", 2, 0x1000, 0x0001, 0x0FFF)
    binop_case("INT_MULT wrap", "INT_MULT", 4, 0x10000, 0x10000, 0)
    binop_case("INT_MULT 16", "INT_MULT", 2, 300, 300, u(90000, 2))
    binop_case("INT_MULT 8", "INT_MULT", 8, 0x100000000, 2, 0x200000000)
    binop_case("INT_MULT 1", "INT_MULT", 1, 16, 16, 0)

    # ---- division family -------------------------------------------------
    binop_case("INT_DIV", "INT_DIV", 4, 7, 2, 3)
    binop_case("INT_DIV u32 big", "INT_DIV", 4, 0xFFFFFFFE, 3, 0x55555554)
    binop_case("INT_DIV small width", "INT_DIV", 2, 5, 7, 0)
    binop_case("INT_SDIV -7/2", "INT_SDIV", 4, u(-7, 4), 2, u(-3, 4))
    binop_case("INT_SDIV INT_MIN/-1 wraps", "INT_SDIV", 4,
               0x80000000, 0xFFFFFFFF, 0x80000000)
    binop_case("INT_SDIV 8 INT64_MIN/-1", "INT_SDIV", 8,
               0x8000000000000000, 0xFFFFFFFFFFFFFFFF, 0x8000000000000000)
    binop_case("INT_SDIV -1/-1", "INT_SDIV", 4, u(-1, 4), u(-1, 4), 1)
    binop_case("INT_REM", "INT_REM", 4, 7, 2, 1)
    binop_case("INT_SREM -7 mod 2", "INT_SREM", 4, u(-7, 4), 2, u(-1, 4))
    binop_case("INT_SREM INT_MIN mod -1", "INT_SREM", 4,
               0x80000000, 0xFFFFFFFF, 0)
    binop_case("INT_SREM 8 INT64_MIN mod -1", "INT_SREM", 8,
               0x8000000000000000, 0xFFFFFFFFFFFFFFFF, 0)

    # ---- bitwise / negation ---------------------------------------------
    binop_case("INT_AND", "INT_AND", 2, 0xF0F0, 0x0FF0, 0x00F0)
    binop_case("INT_OR", "INT_OR", 1, 0xF0, 0x0F, 0xFF)
    binop_case("INT_XOR", "INT_XOR", 4, 0xAAAA5555, 0xFFFF0000, 0x55555555)
    binop_case("INT_NEGATE 16", "INT_NEGATE", 2, 0x00FF, 0, u(~0x00FF, 2))
    binop_case("INT_NEGATE 8 sign", "INT_NEGATE", 1, 0x80, 0, 0x7F)
    binop_case("INT_2COMP 5", "INT_2COMP", 4, 5, 0, u(-5, 4))
    binop_case("INT_2COMP INT_MIN", "INT_2COMP", 4, 0x80000000, 0, 0x80000000)

    # ---- shifts: incl. shift-by-width and beyond (P-code 0/sign fill) ----
    binop_case("INT_LEFT by 31", "INT_LEFT", 4, 1, 31, 0x80000000)
    binop_case("INT_LEFT by 32 -> 0", "INT_LEFT", 4, 0xDEADBEEF, 32, 0)
    binop_case("INT_LEFT by 33 -> 0", "INT_LEFT", 4, 0xDEADBEEF, 33, 0)
    binop_case("INT_LEFT 1 by 8 -> 0", "INT_LEFT", 1, 0x80, 8, 0)
    binop_case("INT_LEFT 8 by 63", "INT_LEFT", 8, 1, 63, 0x8000000000000000)
    binop_case("INT_LEFT 8 by 64 -> 0", "INT_LEFT", 8, 0x123456789ABCDEF0,
               64, 0)
    binop_case("INT_RIGHT by 31", "INT_RIGHT", 4, 0x80000000, 31, 1)
    binop_case("INT_RIGHT by 32 -> 0", "INT_RIGHT", 4, 0x80000000, 32, 0)
    binop_case("INT_RIGHT 16", "INT_RIGHT", 2, 0x8000, 15, 1)
    binop_case("INT_RIGHT 8 by 40", "INT_RIGHT", 8, 0xFF00000000000000,
               40, 0xFF0000)
    binop_case("INT_SRIGHT by 31", "INT_SRIGHT", 4, 0x80000000, 31, 0xFFFFFFFF)
    binop_case("INT_SRIGHT by 32 sign fill", "INT_SRIGHT", 4, 0x80000000, 32,
               0xFFFFFFFF)
    binop_case("INT_SRIGHT pos by 32 -> 0", "INT_SRIGHT", 4, 0x7FFFFFFF, 32, 0)
    binop_case("INT_SRIGHT 1 by 7", "INT_SRIGHT", 1, 0x80, 7, 0xFF)
    binop_case("INT_SRIGHT 1 by 8 sign", "INT_SRIGHT", 1, 0x80, 8, 0xFF)
    binop_case("INT_SRIGHT 16", "INT_SRIGHT", 2, 0x8000, 1, 0xC000)
    binop_case("INT_SRIGHT 8 by 64", "INT_SRIGHT", 8, 0x8000000000000000, 64,
               0xFFFFFFFFFFFFFFFF)
    binop_case("INT_SRIGHT 8 pos", "INT_SRIGHT", 8, 0x4000000000000000, 60,
               0x4)

    # ---- compares ---------------------------------------------------------
    binop_case("INT_EQUAL t", "INT_EQUAL", 4, 5, 5, 1, outsize=1)
    binop_case("INT_EQUAL f", "INT_EQUAL", 4, 5, 6, 0, outsize=1)
    binop_case("INT_NOTEQUAL f", "INT_NOTEQUAL", 1, 0, 0, 0, outsize=1)
    binop_case("INT_NOTEQUAL t", "INT_NOTEQUAL", 2, 0x1234, 0x1235, 1,
               outsize=1)
    binop_case("INT_LESS u t", "INT_LESS", 4, 1, 0xFFFFFFFF, 1, outsize=1)
    binop_case("INT_LESS u f", "INT_LESS", 4, 0xFFFFFFFF, 1, 0, outsize=1)
    binop_case("INT_LESS u vs 0 (folds)", "INT_LESS", 4, 0x12345678, 0, 0,
               outsize=1)
    # identities on a REGISTER input: x <u 0 == 0, x <=u max == 1 (any x)
    slot7 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("INT_LESS reg <u 0 identity", [
        copy_const(vn_reg(0, 4), 0xDEADBEEF, 0, 4),
        op("INT_LESS", 1, [vn_reg(0, 4), vn_const(0, 4)], vn_unique(UO, 1)),
        store_val(vn_unique(UO, 1), slot7, 2),
    ], [(slot7, 1, 0)])
    slot8 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("INT_LESSEQUAL reg <=u max identity", [
        copy_const(vn_reg(0, 4), 0xDEADBEEF, 0, 4),
        op("INT_LESSEQUAL", 1, [vn_reg(0, 4), vn_const(0xFFFFFFFF, 4)],
           vn_unique(UO, 1)),
        store_val(vn_unique(UO, 1), slot8, 2),
    ], [(slot8, 1, 1)])
    binop_case("INT_LESSEQUAL eq", "INT_LESSEQUAL", 4, 5, 5, 1, outsize=1)
    binop_case("INT_SLESS neg", "INT_SLESS", 4, u(-1, 4), 1, 1, outsize=1)
    binop_case("INT_SLESS pos", "INT_SLESS", 4, 1, u(-1, 4), 0, outsize=1)
    binop_case("INT_SLESS 16", "INT_SLESS", 2, 0x8000, 0x7FFF, 1, outsize=1)
    binop_case("INT_SLESSEQUAL eq neg", "INT_SLESSEQUAL", 4, u(-1, 4),
               u(-1, 4), 1, outsize=1)

    # ---- carry / scarry / sborrow edges ------------------------------------
    binop_case("INT_CARRY wrap", "INT_CARRY", 4, 0xFFFFFFFF, 1, 1, outsize=1)
    binop_case("INT_CARRY no", "INT_CARRY", 4, 0x7FFFFFFF, 1, 0, outsize=1)
    binop_case("INT_CARRY max+max", "INT_CARRY", 4, 0xFFFFFFFF, 0xFFFFFFFF, 1,
               outsize=1)
    binop_case("INT_CARRY 16", "INT_CARRY", 2, 0xFFFF, 1, 1, outsize=1)
    binop_case("INT_CARRY 1", "INT_CARRY", 1, 0xFF, 1, 1, outsize=1)
    binop_case("INT_CARRY 8", "INT_CARRY", 8, 0x8000000000000000,
               0x8000000000000000, 1, outsize=1)
    binop_case("INT_SCARRY pos ovf", "INT_SCARRY", 4, 0x7FFFFFFF, 1, 1,
               outsize=1)
    binop_case("INT_SCARRY neg+pos", "INT_SCARRY", 4, 0xFFFFFFFF, 1, 0,
               outsize=1)
    binop_case("INT_SCARRY neg ovf", "INT_SCARRY", 4, 0x80000000, 0x80000000,
               1, outsize=1)
    binop_case("INT_SCARRY plain", "INT_SCARRY", 4, 5, 3, 0, outsize=1)
    binop_case("INT_SCARRY 16", "INT_SCARRY", 2, 0x7FFF, 1, 1, outsize=1)
    binop_case("INT_SCARRY 8", "INT_SCARRY", 8, 0x7FFFFFFFFFFFFFFF, 1, 1,
               outsize=1)
    binop_case("INT_SBORROW min-1", "INT_SBORROW", 4, 0x80000000, 1, 1,
               outsize=1)
    binop_case("INT_SBORROW 5-INT_MIN", "INT_SBORROW", 4, 5, 0x80000000, 1,
               outsize=1)
    binop_case("INT_SBORROW plain", "INT_SBORROW", 4, 5, 3, 0, outsize=1)
    binop_case("INT_SBORROW 0-1 (no)", "INT_SBORROW", 1, 0, 1, 0, outsize=1)
    binop_case("INT_SBORROW 16", "INT_SBORROW", 2, 0x8000, 1, 1, outsize=1)
    binop_case("INT_SBORROW 8", "INT_SBORROW", 8, 0x8000000000000000, 1, 1,
               outsize=1)

    # ---- extension / composition -------------------------------------------
    binop_case("INT_ZEXT 1->4", "INT_ZEXT", 1, 0xFF, 0, 0xFF, outsize=4)
    binop_case("INT_ZEXT 2->8", "INT_ZEXT", 2, 0x8000, 0, 0x8000, outsize=8)
    binop_case("INT_SEXT 1->4 neg", "INT_SEXT", 1, 0xFF, 0, 0xFFFFFFFF,
               outsize=4)
    binop_case("INT_SEXT 1->4 pos", "INT_SEXT", 1, 0x7F, 0, 0x7F, outsize=4)
    binop_case("INT_SEXT 2->4 neg", "INT_SEXT", 2, 0x8000, 0, 0xFFFF8000,
               outsize=4)
    binop_case("INT_SEXT 4->8 neg", "INT_SEXT", 4, 0x80000000, 0,
               0xFFFFFFFF80000000, outsize=8)

    # ---- BOOL ops ------------------------------------------------------------
    binop_case("BOOL_NEGATE 0", "BOOL_NEGATE", 1, 0, 0, 1, outsize=1)
    binop_case("BOOL_NEGATE 1", "BOOL_NEGATE", 1, 1, 0, 0, outsize=1)
    binop_case("BOOL_NEGATE FF", "BOOL_NEGATE", 1, 0xFF, 0, 0, outsize=1)
    binop_case("BOOL_AND", "BOOL_AND", 1, 1, 1, 1, outsize=1)
    binop_case("BOOL_AND 0", "BOOL_AND", 1, 0, 1, 0, outsize=1)
    binop_case("BOOL_OR", "BOOL_OR", 1, 0, 1, 1, outsize=1)
    binop_case("BOOL_XOR", "BOOL_XOR", 1, 1, 1, 0, outsize=1)

    # ---- POPCOUNT / LZCOUNT ----------------------------------------------------
    binop_case("POPCOUNT 32", "POPCOUNT", 4, 0xFFFFFFFF, 0, 32, outsize=1)
    binop_case("POPCOUNT 0", "POPCOUNT", 4, 0, 0, 0, outsize=1)
    binop_case("POPCOUNT 1B", "POPCOUNT", 1, 0xF0, 0, 4, outsize=1)
    binop_case("POPCOUNT 16", "POPCOUNT", 2, 0xAAAA, 0, 8, outsize=1)
    binop_case("POPCOUNT 8", "POPCOUNT", 8, 0xFFFFFFFFFFFFFFFF, 0, 64,
               outsize=1)
    binop_case("LZCOUNT 0", "LZCOUNT", 4, 0, 0, 32, outsize=1)
    binop_case("LZCOUNT 1", "LZCOUNT", 4, 1, 0, 31, outsize=1)
    binop_case("LZCOUNT msb", "LZCOUNT", 4, 0x80000000, 0, 0, outsize=1)
    binop_case("LZCOUNT 16", "LZCOUNT", 2, 1, 0, 15, outsize=1)
    binop_case("LZCOUNT 1B", "LZCOUNT", 1, 0, 0, 8, outsize=1)
    binop_case("LZCOUNT 8", "LZCOUNT", 8, 1, 0, 63, outsize=1)

    # ---- PIECE / SUBPIECE -------------------------------------------------------
    binop_case("PIECE 2+2", "PIECE", 2, 0x1234, 0x5678, 0x12345678,
               outsize=4)
    binop_case("PIECE 1+1", "PIECE", 1, 0x12, 0x34, 0x1234, outsize=2)
    binop_case("PIECE 4+4", "PIECE", 4, 0x12345678, 0x9ABCDEF0,
               0x123456789ABCDEF0, outsize=8)
    binop_case("SUBPIECE pos0", "SUBPIECE", 4, 0x12345678, 0, 0x5678,
               outsize=2)
    binop_case("SUBPIECE pos2", "SUBPIECE", 4, 0x12345678, 2, 0x1234,
               outsize=2)
    binop_case("SUBPIECE pos4 -> 0", "SUBPIECE", 4, 0x12345678, 4, 0,
               outsize=2)
    binop_case("SUBPIECE 8 pos4", "SUBPIECE", 8, 0x123456789ABCDEF0, 4,
               0x12345678, outsize=4)

    # ---- register aliasing through the lifter's offset path --------------------
    slot0 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("reg alias AX into EAX", [
        copy_const(vn_reg(0, 4), 0xAABBCCDD, 0, 4),           # EAX
        copy_const(vn_reg(0, 2), 0x1212, 1, 2),               # AX
        store_val(vn_reg(0, 4), slot0, 2),
    ], [(slot0, 4, 0xAABB1212)])
    slot1 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("reg alias AH", [
        copy_const(vn_reg(0, 4), 0xAABBCCDD, 0, 4),
        copy_const(vn_reg(1, 1), 0xEE, 1, 1),                 # AH
        store_val(vn_reg(0, 4), slot1, 2),
    ], [(slot1, 4, 0xAABBEEDD)])
    slot2 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("flags are registers (CF via INT_CARRY)", [
        copy_const(vn_unique(UA, 4), 0xFFFFFFFF, 0, 4),
        copy_const(vn_unique(UB, 4), 1, 1, 4),
        op("INT_CARRY", 2, [vn_unique(UA, 4), vn_unique(UB, 4)],
           vn_reg(0x200, 1)),
        store_val(vn_reg(0x200, 1), slot2, 3),
        op("INT_ADD", 4, [vn_unique(UA, 4), vn_unique(UB, 4)],
           vn_unique(UO, 4)),
        store_val(vn_unique(UO, 4), slot2 + 4, 5),
    ], [(slot2, 1, 1), (slot2 + 4, 4, 0)])

    # ---- op chains through uniques ----------------------------------------------
    slot3 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("op chain (1+2)+2", [
        copy_const(vn_unique(UA, 4), 1, 0, 4),
        copy_const(vn_unique(UB, 4), 2, 1, 4),
        op("INT_ADD", 2, [vn_unique(UA, 4), vn_unique(UB, 4)],
           vn_unique(UA, 4)),
        op("INT_ADD", 3, [vn_unique(UA, 4), vn_unique(UB, 4)],
           vn_unique(UA, 4)),
        store_val(vn_unique(UA, 4), slot3, 4),
    ], [(slot3, 4, 5)])

    # ---- control flow: CBRANCH both polarities -----------------------------------
    for cond, expect in ((0, 99), (1, 7)):
        addr = RES_BASE + 16 * CASE_SLOT[0]
        add_case(f"CBRANCH ram taken={cond}", [
            copy_const(vn_unique(UA, 4), 7, 0, 4),
            copy_const(vn_unique(UB, 1), cond, 1, 1),
            op("CBRANCH", 2, [vn_ram(PC + 4), vn_unique(UB, 1)]),
            copy_const(vn_unique(UA, 4), 99, 3, 4),
            op("COPY", 4, [vn_unique(UA, 4)], vn_unique(UO, 4)),
            store_val(vn_unique(UO, 4), addr, 5),
        ], [(addr, 4, expect)])

    # ---- p-code-relative branches -------------------------------------------------
    # Ghidra raw convention (emulate.cc executeBranch): a const destination
    # is an op offset relative to the branch op itself, within the current
    # instruction; offset == ops-left-in-instruction means "fall through to
    # the next instruction". diff-oracle DT R1/R2 pinned this.
    def insn(pc, nxt, *specs):
        """ops sharing one instruction address (pc, next)."""
        out = []
        for seq, (mnem, ins, o) in specs:
            out.append({"pc": pc, "next": nxt, "seq": seq, "op": mnem,
                        "inputs": ins, "out": [o] if o else []})
        return out

    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("BRANCH rel +2 lands on op index+2", insn(PC, PC + 1,
        (0, ("COPY", [vn_const(5, 4)], vn_unique(UA, 4))),
        (1, ("BRANCH", [vn_const(2, 4)], None)),                  # -> seq 3
        (2, ("COPY", [vn_const(0xEE, 4)], vn_unique(UA, 4))),     # skipped
        (3, ("COPY", [vn_unique(UA, 4)], vn_unique(UO, 4)))) + [
        store_val(vn_unique(UO, 4), addr, 4, pc=PC + 1)], [(addr, 4, 5)])
    for cond, expect in ((1, 5), (0, 0xEE)):
        addr = RES_BASE + 16 * CASE_SLOT[0]
        add_case(f"CBRANCH rel +2 taken={cond}", insn(PC, PC + 1,
            (0, ("COPY", [vn_const(5, 4)], vn_unique(UA, 4))),
            (1, ("COPY", [vn_const(cond, 1)], vn_unique(UB, 1))),
            (2, ("CBRANCH", [vn_const(2, 4), vn_unique(UB, 1)], None)),
            (3, ("COPY", [vn_const(0xEE, 4)], vn_unique(UA, 4))),
            (4, ("COPY", [vn_unique(UA, 4)], vn_unique(UO, 4)))) + [
            store_val(vn_unique(UO, 4), addr, 5, pc=PC + 1)],
            [(addr, 4, expect)])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("CBRANCH rel past last op = fall through", insn(PC, PC + 1,
        (0, ("COPY", [vn_const(5, 4)], vn_unique(UA, 4))),
        (1, ("CBRANCH", [vn_const(2, 4), vn_const(1, 1)], None)),  # -> next insn
        (2, ("COPY", [vn_const(0xEE, 4)], vn_unique(UA, 4)))) + [
        store_val(vn_unique(UA, 4), addr, 3, pc=PC + 1)], [(addr, 4, 5)])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("CBRANCH rel negative loops (rep-style)", insn(PC, PC + 1,
        (0, ("COPY", [vn_const(3, 4)], vn_unique(UB, 4))),
        (1, ("INT_ADD", [vn_reg(0, 4), vn_const(2, 4)], vn_reg(0, 4))),
        (2, ("INT_SUB", [vn_unique(UB, 4), vn_const(1, 4)], vn_unique(UB, 4))),
        (3, ("INT_NOTEQUAL", [vn_unique(UB, 4), vn_const(0, 4)],
             vn_unique(UO, 1))),
        (4, ("CBRANCH", [vn_const(-3, 4), vn_unique(UO, 1)], None))) + [
        store_val(vn_reg(0, 4), addr, 5, pc=PC + 1)], [(addr, 4, 6)],
        pre=["d2r_reg_put(&cpu, 0u, 4u, 0u);"])

    # ---- software interrupts and segment arithmetic -------------------------------
    # INTO is `intloc = swi(4); if (OF != 1) goto next; call [intloc]`: with
    # OF clear nothing is raised (the default trap hook aborts, so reaching
    # the store proves it) and execution continues at the next instruction.
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("INTO with OF clear raises nothing", [
        copy_const(vn_reg(0x20B, 1), 0, 0, 1)] + insn(PC + 1, PC + 2,
        (1, ("CALLOTHER", [vn_const(16, 4), vn_const(4, 1)],
             vn_unique(UA, 4))),
        (2, ("INT_NOTEQUAL", [vn_reg(0x20B, 1), vn_const(1, 1)],
             vn_unique(UB, 1))),
        (3, ("CBRANCH", [vn_const(2, 4), vn_unique(UB, 1)], None)),
        (4, ("CALLIND", [vn_unique(UA, 4)], None))) + [
        op("COPY", 5, [vn_const(0x600D, 4)], vn_unique(UO, 4), pc=PC + 2),
        store_val(vn_unique(UO, 4), addr, 6, pc=PC + 2)],
        [(addr, 4, 0x600D)])
    # swi's value is the opaque kernel-space handler token, never zero
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("swi(n) yields the opaque vector token", [
        op("CALLOTHER", 0, [vn_const(16, 4), vn_const(3, 1)],
           vn_unique(UA, 4)),
        store_val(vn_unique(UA, 4), addr, 1)],
        [(addr, 4, pl.SWI_VECTOR_BASE | 3)])
    # segment(seg, off16): a 16-bit effective address in a flat 32-bit
    # process is the zero-extended offset (ES/CS/SS/DS bases are zero) ...
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("segment(DS, SI) is the zero-extended offset", [
        copy_const(vn_reg(0x18, 4), 0xDEAD8000, 0, 4),
        op("CALLOTHER", 1, [vn_const(0, 4), vn_reg(0x106, 2),
                            vn_reg(0x18, 2)], vn_unique(UA, 4)),
        store_val(vn_unique(UA, 4), addr, 2)], [(addr, 4, 0x8000)])
    # ... and FS adds the TEB base the runtime keeps in FS_OFFSET
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("segment(FS, SI) adds the FS base", [
        copy_const(vn_reg(0x110, 4), 0x00140000, 0, 4),
        copy_const(vn_reg(0x18, 4), 0xDEAD0010, 1, 4),
        op("CALLOTHER", 2, [vn_const(0, 4), vn_reg(0x108, 2),
                            vn_reg(0x18, 2)], vn_unique(UA, 4)),
        store_val(vn_unique(UA, 4), addr, 3)], [(addr, 4, 0x00140010)])

    # ---- CALL/RETURN: native call graph --------------------------------------------
    global _CALL_ENTRIES
    slot4 = RES_BASE + 16 * CASE_SLOT[0]
    callee_ops = [
        copy_const(vn_unique(UA, 4), 1, 0, 4),
        op("INT_ADD", 1, [vn_reg(0, 4), vn_unique(UA, 4)], vn_reg(0, 4)),
        op("RETURN", 2, []),
    ]
    add_case("CALL lifted sibling", [
        copy_const(vn_reg(0, 4), 20, 0, 4),
        op("CALL", 1, [vn_ram(0x00005000)]),
        store_val(vn_reg(0, 4), slot4, 2),
    ], [(slot4, 4, 21)])
    _CALLER_CASE = _CASES[-1]
    _CALLEE_CASE = Case("CALL sibling callee", callee_ops, entry=0x00005000)
    # caller must come after callee in TU order? prototypes cover both; append
    _CASES.append(_CALLEE_CASE)
    CASE_SLOT[0] += 0  # callee uses no slot

    # tail BRANCH into a sibling function
    slot5 = RES_BASE + 16 * CASE_SLOT[0]
    add_case("tail BRANCH to sibling", [
        copy_const(vn_reg(0, 4), 0x777, 0, 4),
        op("BRANCH", 1, [vn_ram(0x00006000)]),
    ], [])
    _CASES.append(Case("tail sibling", [
        store_val(vn_reg(0, 4), slot5, 0, pc=0x00006000),
        op("RETURN", 1, [], pc=0x00006000),
    ], [(slot5, 4, 0x777)], entry=0x00006000))

    # ---- BRANCHIND with recovered jumptable -> switch/goto -------------------------
    # Order matters: after the switch jump lands on the 0x1010 block,
    # execution falls through its stores, so the LAST store must be the
    # expected value (11).
    slot6 = RES_BASE + 16 * CASE_SLOT[0]
    jt_ops = [
        copy_const(vn_unique(UA, 4), PC + 6, 0, 4),           # target addr
        copy_const(vn_unique(UB, 4), 22, 1, 4),
        store_val(vn_unique(UB, 4), slot6, 2),                # 22 first
        op("BRANCHIND", 3, [vn_unique(UA, 4)]),
        copy_const(vn_unique(UB, 4), 33, 4, 4),               # block @ PC+4
        store_val(vn_unique(UB, 4), slot6, 5),                # (never runs)
        copy_const(vn_unique(UB, 4), 11, 6, 4),               # block @ PC+6
        store_val(vn_unique(UB, 4), slot6, 7),                # final: 11
        op("RETURN", 8, []),
    ]
    case = Case("BRANCHIND jumptable switch", jt_ops,
                [(slot6, 4, 11)], entry=PC)
    case.jumptables = {PC + 3: [PC + 4, PC + 6]}   # keyed by BRANCHIND's pc
    _CASES.append(case)
    CASE_SLOT[0] += 1

    # ---- float family (bit-exact IEEE via C float/double) ---------------------------
    float_binop_case("FLOAT_ADD f", "FLOAT_ADD", 4, 0x3F800000, 0x40000000,
                     to32(3.0))
    float_binop_case("FLOAT_SUB d", "FLOAT_SUB", 8, to64(2.5), to64(1.25),
                     to64(1.25))
    float_binop_case("FLOAT_MULT f", "FLOAT_MULT", 4, to32(0.5), to32(4.0),
                     to32(2.0))
    float_binop_case("FLOAT_DIV d", "FLOAT_DIV", 8, to64(1.0), to64(4.0),
                     to64(0.25))
    float_unop_case("FLOAT_NEG f", "FLOAT_NEG", 4, to32(1.5), to32(-1.5))
    float_unop_case("FLOAT_ABS f", "FLOAT_ABS", 4, to32(-2.5), to32(2.5))
    float_unop_case("FLOAT_SQRT d", "FLOAT_SQRT", 8, to64(4.0), to64(2.0))
    float_unop_case("FLOAT_CEIL f", "FLOAT_CEIL", 4, to32(1.5), to32(2.0))
    float_unop_case("FLOAT_FLOOR f", "FLOAT_FLOOR", 4, to32(1.5), to32(1.0))
    # x86 rounds per MXCSR.RC / FPUControlWord.RC: nearest-even by default
    float_unop_case("FLOAT_ROUND f ties even", "FLOAT_ROUND", 4, to32(2.5),
                    to32(2.0))
    float_unop_case("FLOAT_ROUND d neg tie", "FLOAT_ROUND", 8, to64(-2.5),
                    to64(-2.0))
    float_unop_case("ROUND d ties even up (x86 ROUNDSD)", "ROUND", 8,
                    to64(3.5), to64(4.0))
    float_unop_case("ROUND d neg", "ROUND", 8, to64(-2.6), to64(-3.0))
    float_unop_case("FLOAT_NAN f yes", "FLOAT_NAN", 4, 0x7FC00000, 1)
    float_unop_case("FLOAT_NAN d no", "FLOAT_NAN", 8, to64(1.0), 0)
    float_binop_case("FLOAT_EQUAL t", "FLOAT_EQUAL", 4, to32(1.0), to32(1.0),
                     1)
    float_binop_case("FLOAT_NOTEQUAL f", "FLOAT_NOTEQUAL", 4, to32(1.0),
                     to32(1.0), 0)
    float_binop_case("FLOAT_LESS d", "FLOAT_LESS", 8, to64(1.0), to64(2.0), 1)
    float_binop_case("FLOAT_LESSEQUAL eq", "FLOAT_LESSEQUAL", 4, to32(2.0),
                     to32(2.0), 1)
    # INT2FLOAT / UINT2FLOAT / FLOAT2FLOAT / TRUNC
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("INT2FLOAT 4->8 (-10)", [
        copy_const(vn_unique(UA, 4), u(-10, 4), 0, 4),
        op("INT2FLOAT", 1, [vn_unique(UA, 4)], vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 2),
    ], [(addr, 8, to64(-10.0))])
    _CASES[-1].refcheck = ("INT2FLOAT", u(-10, 4), 0, 4, 8, to64(-10.0))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("UINT2FLOAT 4->4 (2^32-1)", [
        copy_const(vn_unique(UA, 4), 0xFFFFFFFF, 0, 4),
        op("UINT2FLOAT", 1, [vn_unique(UA, 4)], vn_unique(UO, 4)),
        store_val(vn_unique(UO, 4), addr, 2),
    ], [(addr, 4, to32(4294967296.0))])     # float32 rounds up to 2^32
    _CASES[-1].refcheck = ("UINT2FLOAT", 0xFFFFFFFF, 0, 4, 4,
                           to32(4294967296.0))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("FLOAT2FLOAT 4->8", [
        copy_const(vn_unique(UA, 4), to32(0.5), 0, 4),
        op("FLOAT2FLOAT", 1, [vn_unique(UA, 4)], vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 2),
    ], [(addr, 8, to64(0.5))])
    _CASES[-1].refcheck = ("FLOAT2FLOAT", to32(0.5), 0, 4, 8, to64(0.5))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("FLOAT2FLOAT 8->4", [
        copy_const(vn_unique(UA, 8), to64(0.25), 0, 8),
        op("FLOAT2FLOAT", 1, [vn_unique(UA, 8)], vn_unique(UO, 4)),
        store_val(vn_unique(UO, 4), addr, 2),
    ], [(addr, 4, to32(0.25))])
    _CASES[-1].refcheck = ("FLOAT2FLOAT", to64(0.25), 0, 8, 4, to32(0.25))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("TRUNC 8->4 (-2.9)", [
        copy_const(vn_unique(UA, 8), to64(-2.9), 0, 8),
        op("TRUNC", 1, [vn_unique(UA, 8)], vn_unique(UO, 4)),
        store_val(vn_unique(UO, 4), addr, 2),
    ], [(addr, 4, u(-2, 4))])
    _CASES[-1].refcheck = ("TRUNC", to64(-2.9), 0, 8, 4, u(-2, 4))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("TRUNC 4->8 (7.9)", [
        copy_const(vn_unique(UA, 4), to32(7.9), 0, 4),
        op("TRUNC", 1, [vn_unique(UA, 4)], vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 2),
    ], [(addr, 8, 7)])
    _CASES[-1].refcheck = ("TRUNC", to32(7.9), 0, 4, 8, 7)

    # ---- 10-byte x87 moves (byte paths only; arithmetic traps separately) ----------
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("10-byte LOAD->unique->STORE", [
        op("LOAD", 0, [SPACE_RAM, vn_const(0x001800, 4)],
           vn_unique(UO, 10)),
        store_val(vn_unique(UO, 10), addr, 1),
    ], [], byte_checks=[(addr, bytes(range(10)))],
        pre=[f'd2r_storebuf(cpu.mem, 0x1800u, pat10, 10u, 0);'])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("10-byte reg<->unique<->ram", [
        op("LOAD", 0, [SPACE_RAM, vn_const(0x001800, 4)],
           vn_unique(UA, 10)),
        op("COPY", 1, [vn_unique(UA, 10)], vn_reg(0x220, 10)),   # ST0
        op("COPY", 2, [vn_reg(0x220, 10)], vn_unique(UO, 10)),
        store_val(vn_unique(UO, 10), addr, 3),
    ], [], byte_checks=[(addr, bytes((i * 7 + 3) & 0xFF for i in range(10)))],
        pre=[f'd2r_storebuf(cpu.mem, 0x1800u, pat10b, 10u, 0);'])

    # ---- diff-oracle regressions (docs/reversing/DIFFTEST.md, repros.py) ------------
    def at(pc, nxt, seq, mnem, ins, o=None):
        return {"pc": pc, "next": nxt, "seq": seq, "op": mnem, "inputs": ins,
                "out": [o] if o else []}

    def ret(pc, seq):
        return at(pc, pc + 1, seq, "RETURN", [])

    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-R3 shift 4-byte value by 1-byte count", [
        copy_const(vn_unique(UA, 4), 1, 0, 4),
        copy_const(vn_unique(UB, 1), 4, 1, 1),
        op("INT_LEFT", 2, [vn_unique(UA, 4), vn_unique(UB, 1)],
           vn_unique(UO, 4)),
        op("INT_SRIGHT", 3, [vn_const(0x80000000, 4), vn_unique(UB, 1)],
           vn_unique(UO + 8, 4)),
        op("INT_ZEXT", 4, [vn_const(0x80000000, 4)], vn_unique(UO + 16, 8)),
        op("INT_LEFT", 5, [vn_unique(UO + 16, 8), vn_const(0x20, 4)],
           vn_unique(UO + 24, 8)),
        op("SUBPIECE", 6, [vn_unique(UO + 24, 8), vn_const(4, 4)],
           vn_unique(UO + 32, 4)),
        store_val(vn_unique(UO, 4), addr, 7),
        store_val(vn_unique(UO + 8, 4), addr + 4, 8),
        store_val(vn_unique(UO + 32, 4), addr + 8, 9),
    ], [(addr, 4, 16), (addr + 4, 4, 0xF8000000), (addr + 8, 4, 0x80000000)])

    # R4: last instruction's successor is outside the body -> transfer there
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("DT-R4 fall-through out of body", [
        at(0x7000, 0x7005, 0, "COPY", [vn_const(0x41, 4)], vn_reg(0, 4)),
    ], [], entry=0x7000))
    _CASES.append(Case("DT-R4 successor", [
        at(0x7005, 0x7006, 0, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_reg(0, 4)]),
        ret(0x7006, 1),
    ], [(addr, 4, 0x41)], entry=0x7005))
    _CASES[-2].checks, _CASES[-1].checks = _CASES[-1].checks, []
    # R4b: body ends in CALL (Ghidra guessed noreturn) -> continue at next
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("DT-R4b CALL at end of body continues", [
        at(0x7100, 0x7105, 0, "CALL", [vn_ram(0x00005000)]),  # EAX += 1
    ], [(addr, 4, 0x43)], entry=0x7100,
        pre=["d2r_reg_put(&cpu, 0u, 4u, 0x42u);"]))
    _CASES.append(Case("DT-R4b successor", [
        at(0x7105, 0x7106, 0, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_reg(0, 4)]),
        ret(0x7106, 1),
    ], [], entry=0x7105))
    # NOP padding between listed instructions is proven with the image bytes
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("NOP gap (image-proven) falls through", [
        at(0x7200, 0x7202, 0, "COPY", [vn_const(9, 4)], vn_unique(UA, 4)),
        at(0x7208, 0x7209, 1, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_unique(UA, 4)]),     # 0x7202..7208: NOPs
        ret(0x7209, 2),
    ], [(addr, 4, 9)], entry=0x7200))
    # Cross-body entries (LIFTER.md §2 shared-state transfer): a BRANCH,
    # CALL or fall-through into the interior of another function enters the
    # owner's body at that instruction (alt entry), not at its start.
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("XB BRANCH into another body", [
        at(0x7500, 0x7505, 0, "COPY", [vn_const(0x7777, 4)], vn_reg(0, 4)),
        at(0x7505, 0x7507, 1, "BRANCH", [vn_ram(0x7405)]),
    ], [(addr, 4, 0x7777)], entry=0x7500))
    _CASES.append(Case("XB owner", [
        at(0x7400, 0x7405, 0, "COPY", [vn_const(0x5555, 4)], vn_reg(0, 4)),
        at(0x7405, 0x7406, 1, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_reg(0, 4)]),
        ret(0x7406, 2),
    ], [(addr, 4, 0x5555)], entry=0x7400))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("XB CALL into another body returns", [
        at(0x7600, 0x7605, 0, "CALL", [vn_ram(0x7705)]),
        at(0x7605, 0x7606, 1, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_reg(0, 4)]),
        ret(0x7606, 2),
    ], [(addr, 4, 0x30)], entry=0x7600,
        pre=["d2r_reg_put(&cpu, 0u, 4u, 0x20u);"]))
    _CASES.append(Case("XB CALL owner", [
        at(0x7700, 0x7705, 0, "COPY", [vn_const(1, 4)], vn_reg(0, 4)),
        at(0x7705, 0x7708, 1, "INT_ADD", [vn_reg(0, 4), vn_const(0x10, 4)],
           vn_reg(0, 4)),
        ret(0x7708, 2),
    ], [], entry=0x7700))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("XB fall-through into another body", [
        at(0x7800, 0x7905, 0, "COPY", [vn_const(0x99, 4)], vn_reg(0, 4)),
    ], [(addr, 4, 0x99)], entry=0x7800))
    _CASES.append(Case("XB fall-through owner", [
        at(0x7900, 0x7905, 0, "COPY", [vn_const(0, 4)], vn_reg(0, 4)),
        at(0x7905, 0x7906, 1, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_reg(0, 4)]),
        ret(0x7906, 2),
    ], [(addr, 4, 0)], entry=0x7900))
    # R5: entry above a lower chunk of the same function
    addr = RES_BASE + 16 * CASE_SLOT[0]
    CASE_SLOT[0] += 1
    _CASES.append(Case("DT-R5 entry above a lower chunk", [
        at(0x7300, 0x7301, 0, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                        vn_unique(UA, 4)]),
        ret(0x7301, 1),
        at(0x7310, 0x7315, 2, "COPY", [vn_const(0x2222, 4)], vn_unique(UA, 4)),
        at(0x7315, 0x7317, 3, "BRANCH", [vn_ram(0x7300)]),
    ], [(addr, 4, 0x2222)], entry=0x7310))
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-R6 x87 status word lives above reg 0x1000", [
        op("COPY", 0, [vn_const(0x3800, 2)], vn_reg(0x10A2, 2)),
        op("INT_ZEXT", 1, [vn_reg(0x10A2, 2)], vn_unique(UO, 4)),
        store_val(vn_unique(UO, 4), addr, 2),
    ], [(addr, 4, 0x3800)])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-R7 LOCK/UNLOCK userops are a lock bracket", [
        op("CALLOTHER", 0, [vn_const(17, 4)]),
        copy_const(vn_unique(UO, 4), 7, 1, 4),
        op("CALLOTHER", 2, [vn_const(18, 4)]),
        store_val(vn_unique(UO, 4), addr, 3),
    ], [(addr, 4, 7)])

    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-007 packed eflags always has reserved bit 1", [
        op("COPY", 0, [vn_const(0x201, 4)], vn_reg(0x280, 4)),
        store_val(vn_reg(0x280, 4), addr, 1),
    ], [(addr, 4, 0x203)])

    def st(i):
        return vn_reg(0x1100 + 0x10 * i, 10)

    def push_rot(pc, nxt, base_seq):
        ops = [at(pc, nxt, base_seq, "COPY", [st(7)], vn_unique(0x500, 10))]
        for i in range(7, 0, -1):
            ops.append(at(pc, nxt, base_seq + 8 - i, "COPY", [st(i - 1)], st(i)))
        ops.append(at(pc, nxt, base_seq + 8, "COPY", [vn_unique(0x500, 10)],
                      st(0)))
        return ops

    def pop_rot(pc, nxt, base_seq):
        return [at(pc, nxt, base_seq + i, "COPY", [st(i + 1)], st(i))
                for i in range(7)]

    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-010 x87 TOP: push, push, pop, fcom-write, fnstsw", (
        push_rot(PC, PC + 1, 0) + push_rot(PC + 1, PC + 2, 9)
        + pop_rot(PC + 2, PC + 3, 18)
        + [at(PC + 3, PC + 4, 25, "COPY", [vn_unique(0x600, 2)],
              vn_reg(0x10A2, 2)),               # fcom: C-bits only (0x4100)
           at(PC + 4, PC + 5, 26, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                             vn_reg(0x10A2, 2)]),
           ret(PC + 5, 27)]),
        [(addr, 2, 0x4100 | (7 << 11))],          # TOP: 0 -> 7 -> 6 -> 7
        pre=["cpu.reg[D2R_REG_X87_TOP] = 0;"])
    _CASES[-1].ops.insert(0, {"pc": PC - 1, "next": PC, "seq": 0, "op": "COPY",
                              "inputs": [vn_const(0x4100, 2)],
                              "out": [vn_unique(0x600, 2)]})
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-010 finit (const 0 status) resets TOP", (
        push_rot(PC, PC + 1, 0)
        + [at(PC + 1, PC + 2, 9, "COPY", [vn_const(0, 2)], vn_reg(0x10A2, 2)),
           at(PC + 2, PC + 3, 10, "STORE", [SPACE_RAM, vn_const(addr, 4),
                                             vn_reg(0x10A2, 2)]),
           ret(PC + 3, 11)]),
        [(addr, 2, 0)])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-011 x86 indefinite NaN / NaN propagation", [
        op("FLOAT_DIV", 0, [vn_const(0, 4), vn_const(0, 4)], vn_unique(UA, 4)),
        op("FLOAT_SUB", 1, [vn_const(0x7FF0000000000000, 8),
                            vn_const(0x7FF0000000000000, 8)], vn_unique(UB, 8)),
        op("FLOAT_ADD", 2, [vn_const(0x7F800001, 4), vn_const(0x3F800000, 4)],
           vn_unique(UO, 4)),                    # SNaN + 1 -> quieted SNaN
        op("FLOAT_SQRT", 3, [vn_const(0xBFF0000000000000, 8)],
           vn_unique(UO + 8, 8)),                # sqrt(-1)
        store_val(vn_unique(UA, 4), addr, 4),
        store_val(vn_unique(UB, 8), addr + 4, 5),
        store_val(vn_unique(UO, 4), addr - 0x20, 6),
        store_val(vn_unique(UO + 8, 8), addr - 0x18, 7),
    ], [(addr, 4, 0xFFC00000), (addr + 4, 8, 0xFFF8000000000000),
        (addr - 0x20, 4, 0x7FC00001), (addr - 0x18, 8, 0xFFF8000000000000)])

    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("DT-007 AF from add/sub carry-out of bit 3; logic clears it", [
        op("INT_CARRY", 0, [vn_const(0x0F, 4), vn_reg(0x1C, 4)],
           vn_reg(0x200, 1)),                    # add 0x0F, EDI(=1): AF=1
        store_val(vn_reg(0x204, 1), addr, 1),
        op("INT_SBORROW", 2, [vn_const(0x10, 4), vn_reg(0x1C, 4)],
           vn_reg(0x20B, 1)),                    # sub 0x10, 1: AF=1
        store_val(vn_reg(0x204, 1), addr + 1, 3),
        op("INT_SBORROW", 4, [vn_const(0x11, 4), vn_reg(0x1C, 4)],
           vn_reg(0x20B, 1)),                    # sub 0x11, 1: AF=0
        store_val(vn_reg(0x204, 1), addr + 2, 5),
        op("INT_CARRY", 6, [vn_const(0x0F, 4), vn_reg(0x1C, 4)],
           vn_reg(0x200, 1)),
        op("COPY", 7, [vn_const(0, 1)], vn_reg(0x20B, 1)),   # xor/test
        store_val(vn_reg(0x204, 1), addr + 3, 8),
    ], [(addr, 4, 0x00000101)], pre=["d2r_reg_put(&cpu, 0x1Cu, 4u, 1u);",
                                     "d2r_reg_put(&cpu, 0x204u, 1u, 1u);"])

    # ---- x87 80-bit arithmetic (computed in double) ------------------------------
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("x87 FLOAT_ADD/MULT 10-byte", [
        op("LOAD", 0, [SPACE_RAM, vn_const(0x1840, 4)], vn_unique(UA, 10)),
        op("LOAD", 1, [SPACE_RAM, vn_const(0x1850, 4)], vn_unique(UB, 10)),
        op("FLOAT_ADD", 2, [vn_unique(UA, 10), vn_unique(UB, 10)],
           vn_reg(0x1100, 10)),                                   # ST0
        op("FLOAT_MULT", 3, [vn_reg(0x1100, 10), vn_unique(UB, 10)],
           vn_unique(UO, 10)),
        store_val(vn_unique(UO, 10), addr, 4),
    ], [], byte_checks=[(addr, f80(3.75 * 2.25))],
        pre=[f"d2r_storebuf(cpu.mem, 0x1840u, (const uint8_t[]){{{cbytes(f80(1.5))}}}, 10u, 0);",
             f"d2r_storebuf(cpu.mem, 0x1850u, (const uint8_t[]){{{cbytes(f80(2.25))}}}, 10u, 0);"])
    for cw, val, want, tag in ((0x027F, 2.5, 2, "nearest-even"),
                               (0x0E7F, 2.7, 2, "RC=chop (_ftol)"),
                               (0x067F, -2.5, u(-3, 4), "RC=down")):
        addr = RES_BASE + 16 * CASE_SLOT[0]
        add_case(f"x87 FIST {tag}", [
            op("LOAD", 0, [SPACE_RAM, vn_const(0x1860, 4)], vn_reg(0x1100, 10)),
            op("ROUND", 1, [vn_reg(0x1100, 10)], vn_unique(UA, 10)),
            op("TRUNC", 2, [vn_unique(UA, 10)], vn_unique(UO, 4)),
            store_val(vn_unique(UO, 4), addr, 3),
        ], [(addr, 4, want)],
            pre=[f"d2r_reg_put(&cpu, 0x10A0u, 2u, {cw:#x}u);",
                 f"d2r_storebuf(cpu.mem, 0x1860u, (const uint8_t[]){{{cbytes(f80(val))}}}, 10u, 0);"])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("x87 FILD (INT2FLOAT -> 10) + FST m64 (FLOAT2FLOAT 10->8)", [
        op("INT2FLOAT", 0, [vn_const(u(-7, 4), 4)], vn_unique(UA, 10)),
        op("FLOAT2FLOAT", 1, [vn_unique(UA, 10)], vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 2),
    ], [(addr, 8, to64(-7.0))])
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("x87 fscale userop", [
        op("LOAD", 0, [SPACE_RAM, vn_const(0x1840, 4)], vn_reg(0x1100, 10)),
        op("LOAD", 1, [SPACE_RAM, vn_const(0x1870, 4)], vn_reg(0x1110, 10)),
        op("CALLOTHER", 2, [vn_const(113, 4), vn_reg(0x1100, 10),
                            vn_reg(0x1110, 10)], vn_reg(0x1100, 10)),
        op("FLOAT2FLOAT", 3, [vn_reg(0x1100, 10)], vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 4),
    ], [(addr, 8, to64(12.0))],                    # 1.5 * 2^3
        pre=[f"d2r_storebuf(cpu.mem, 0x1840u, (const uint8_t[]){{{cbytes(f80(1.5))}}}, 10u, 0);",
             f"d2r_storebuf(cpu.mem, 0x1870u, (const uint8_t[]){{{cbytes(f80(3.9))}}}, 10u, 0);"])

    # ---- 128-bit (XMM) integer values ---------------------------------------------
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("XMM 16-byte ZEXT/LEFT/OR/XOR/SUBPIECE", [
        op("INT_ZEXT", 0, [vn_const(0xAABBCCDD, 4)], vn_reg(0x1200, 16)),
        op("INT_LEFT", 1, [vn_reg(0x1200, 16), vn_const(64, 4)],
           vn_reg(0x1200, 16)),
        op("INT_ZEXT", 2, [vn_const(0x11, 1)], vn_unique(UA, 16)),
        op("INT_OR", 3, [vn_reg(0x1200, 16), vn_unique(UA, 16)],
           vn_reg(0x1240, 16)),
        op("INT_XOR", 4, [vn_reg(0x1240, 16), vn_reg(0x1240, 16)],
           vn_unique(UB, 16)),
        op("SUBPIECE", 5, [vn_reg(0x1240, 16), vn_const(8, 4)],
           vn_unique(UO, 8)),
        store_val(vn_unique(UO, 8), addr, 6),
        store_val(vn_reg(0x1240, 8), addr + 8, 7),            # XMM1_Qa alias
        op("STORE", 8, [SPACE_RAM, vn_const(addr - 0x40, 4), vn_unique(UB, 16)]),
    ], [(addr, 8, 0xAABBCCDD), (addr + 8, 8, 0x11), (addr - 0x40, 8, 0)])

    # ---- overlapping unique varnodes keep their aliasing -----------------------
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("unique overlap (offset+2 aliases the high half)", [
        op("COPY", 0, [vn_const(0x12345678, 4)], vn_unique(0x300, 4)),
        op("COPY", 1, [vn_unique(0x302, 2)], vn_unique(0x400, 2)),
        store_val(vn_unique(0x400, 2), addr, 2),
    ], [(addr, 2, 0x1234)])

    # ---- RETURN-only function --------------------------------------------------------
    addr = RES_BASE + 16 * CASE_SLOT[0]
    add_case("bare RETURN leaves slot 0", [], [(addr, 4, 0)])

    # ---- wide (> 16-byte) integer varnodes -------------------------------------------
    build_wide_cases()


_CALL_ENTRIES = (0x00005000, 0x00006000)


# --------------------------------------------------------------------------
# Emission: batch TU + trap-only mini binaries
# --------------------------------------------------------------------------

def assign_jumptables(module: pl.Module) -> None:
    """Propagate per-case jumptables into the module view (pc -> targets)."""
    for case in _CASES:
        jt = getattr(case, "jumptables", None)
        if jt:
            module.jumptables.update(jt)


def rebase_ops(ops: list[dict], entry: int) -> list[dict]:
    """Move a case's synthetic instruction addresses so its first op sits at
    the function entry (the lifter requires the entry inside the body).
    Ram branch targets into the case's own address range move along."""
    if not ops or any(o["pc"] == entry for o in ops):
        return ops
    lo = min(o["pc"] for o in ops)
    hi = max(o["next"] for o in ops)
    delta = entry - lo

    def mv(vn):
        if vn and vn.get("space") == "ram" and lo <= vn["offset"] <= hi:
            return dict(vn, offset=vn["offset"] + delta)
        return vn

    out = []
    for o in ops:
        o = dict(o, pc=o["pc"] + delta, next=o["next"] + delta)
        if o["op"] in ("BRANCH", "CBRANCH"):
            o["inputs"] = [mv(o["inputs"][0])] + o["inputs"][1:]
        out.append(o)
    return out


def emit_batch_tu() -> tuple[str, str]:
    """(lifted TU, main TU) with embedded expectations."""
    module = pl.Module()
    module.binary = "pcodelift-testgen"
    # image view for the NOP-gap case: 0x7202..0x7207 is padding
    nops = {0x7202: bytes.fromhex("8d642400"), 0x7206: bytes.fromhex("6690")}
    module.code_reader = lambda a, n: (b"".join(nops[k] for k in sorted(nops))
                                       if (a, n) == (0x7202, 6) else None)
    for i, case in enumerate(_CASES):
        e = case.entry or (0x00010000 + 0x100 * i)
        module.functions[e] = {
            "name": f"tc_{i}_{case.name}",
            "entry": e,
            "ops": rebase_ops(case.ops, e),
        }
    assign_jumptables(module)
    module.compute_alt_entries()
    want_alts = {0x7405: 0x7400, 0x7705: 0x7700, 0x7905: 0x7900}
    if module.alt_owner != want_alts:
        raise SystemExit(f"FAIL alt entries: {module.alt_owner} != {want_alts}")
    selected = set(module.functions)
    liftd = {e: pl.FuncLifter(module.functions[e], module, selected)
             for e in selected}
    entry_of = [case.entry or (0x00010000 + 0x100 * i)
                for i, case in enumerate(_CASES)]
    tu = pl.emit_tu(module, selected, liftd)

    main: list[str] = []
    main.append('#include "d2r/cpu.h"')
    main.append("#include <stdio.h>")
    main.append("#include <string.h>")
    main.append("")
    main.append("extern const d2r_target g_d2r_targets[];")
    main.append("extern const uint32_t g_d2r_target_count;")
    for i, e in enumerate(entry_of):
        main.append(f"void f_{e:08x}(d2r_cpu *c);")
    main.append("")
    main.append("static const uint8_t pat10[10] = "
                "{0,1,2,3,4,5,6,7,8,9};")
    main.append("static const uint8_t pat10b[10] = "
                "{" + ",".join(str((i * 7 + 3) & 0xFF)
                               for i in range(10)) + "};")
    main.append("""
/* synthetic function table for CALLIND tests */
static void f_00500000(d2r_cpu *c);   /* not used; table needs >=1 entry */
static const d2r_target test_targets[] = {
    { 0x00500000u, f_00500000 },
};
static void f_00500000(d2r_cpu *c) { (void)c; }

int main(void) {
    d2r_cpu cpu;
    memset(&cpu, 0, sizeof cpu);
    cpu.mem = d2r_mem_create(""" + f"{MEM_SIZE:#x}" + """u);
    if (!cpu.mem) return 2;
    d2r_set_targets(test_targets, 1);
    int fails = 0;
    int ran = 0;""")
    for i, (case, e) in enumerate(zip(_CASES, entry_of)):
        main.append(f"    /* case {i}: {case.name} */")
        for stmt in case.pre:
            main.append(f"    {stmt}")
        main.append(f"    f_{e:08x}(&cpu); ran++;")
        for (caddr, cwidth, cexpect) in case.checks:
            lit_exp = pl.lit(cexpect, cwidth)
            main.append(
                f"    if (d2r_load(cpu.mem, {caddr:#x}u, {cwidth}u, 0) != "
                f"{lit_exp}) {{ printf(\"FAIL {case.name}: got %llx want "
                f"{lit_exp}\\n\", (unsigned long long)d2r_load(cpu.mem, "
                f"{caddr:#x}u, {cwidth}u, 0)); fails++; }}")
        for (caddr, cbytes) in case.byte_checks:
            want = "".join(f"0x{b:02X}," for b in cbytes)
            main.append(
                f"    {{ uint8_t got[{len(cbytes)}]; "
                f"d2r_loadbuf(cpu.mem, {caddr:#x}u, got, {len(cbytes)}u, 0); "
                f"static const uint8_t want[] = {{{want}}}; "
                f"if (memcmp(got, want, {len(cbytes)}u) != 0) "
                f"{{ printf(\"FAIL {case.name}: bytes mismatch\\n\"); "
                f"fails++; }} }}")
    main.append("""
    d2r_mem_destroy(cpu.mem);
    if (fails) { printf("%d case(s) FAILED\\n", fails); return 1; }
    printf("all %d pcode semantic cases PASS\\n", ran);
    return 0;
}""")
    return tu, "\n".join(main) + "\n"


def emit_trap_binary(kind: str) -> tuple[str, str]:
    """(lifted TU, main TU) for a case whose correct behavior is a trap."""
    module = pl.Module()
    module.binary = f"pcodelift-trap-{kind}"
    entry = PC                      # synthetic ops live at PC + seq
    if kind == "INT_DIV-by-zero":
        ops = [
            copy_const(vn_unique(UA, 4), 1, 0, 4),
            copy_const(vn_unique(UB, 4), 0, 1, 4),
            op("INT_DIV", 2, [vn_unique(UA, 4), vn_unique(UB, 4)],
               vn_unique(UO, 4)),
        ]
    elif kind == "INT_SDIV-by-zero":
        ops = [
            copy_const(vn_unique(UA, 4), 0x80000000, 0, 4),
            copy_const(vn_unique(UB, 4), 0, 1, 4),
            op("INT_SDIV", 2, [vn_unique(UA, 4), vn_unique(UB, 4)],
               vn_unique(UO, 4)),
        ]
    elif kind == "CALLOTHER":
        ops = [op("CALLOTHER", 0, [vn_const(7, 4)])]
    elif kind in ("INT3", "INT-06h", "INT1", "INT-01h", "INT-2Eh"):
        # x86 INT n: `intloc = swi(n); call [intloc]` in ONE instruction.
        # Windows raises the vector's exception; the lifted code hands the
        # same exception to the runtime's exception policy (d2r_interrupt).
        # The DPL-3 system-service gates stay lifter traps.
        vector, length = {"INT3": (3, 1), "INT-06h": (6, 2), "INT1": (1, 1),
                          "INT-01h": (1, 2), "INT-2Eh": (0x2E, 2)}[kind]
        ops = [{"pc": PC, "next": PC + length, "seq": 0, "op": "CALLOTHER",
                "inputs": [vn_const(16, 4), vn_const(vector, 1)],
                "out": [vn_unique(UA, 4)]},
               {"pc": PC, "next": PC + length, "seq": 1, "op": "CALLIND",
                "inputs": [vn_unique(UA, 4)], "out": []}]
    elif kind == "INT3-reduced":
        # reduced p-code without a handler address: the userop is the
        # whole interrupt (difftest repro REG-002's shape)
        ops = [op("CALLOTHER", 0, [vn_const(16, 4), vn_const(3, 1)])]
    elif kind == "INTO-taken":
        ops = [copy_const(vn_reg(0x20B, 1), 1, 0, 1),
               {"pc": PC + 1, "next": PC + 2, "seq": 1, "op": "CALLOTHER",
                "inputs": [vn_const(16, 4), vn_const(4, 1)],
                "out": [vn_unique(UA, 4)]},
               {"pc": PC + 1, "next": PC + 2, "seq": 2, "op": "INT_NOTEQUAL",
                "inputs": [vn_reg(0x20B, 1), vn_const(1, 1)],
                "out": [vn_unique(UB, 1)]},
               {"pc": PC + 1, "next": PC + 2, "seq": 3, "op": "CBRANCH",
                "inputs": [vn_const(2, 4), vn_unique(UB, 1)], "out": []},
               {"pc": PC + 1, "next": PC + 2, "seq": 4, "op": "CALLIND",
                "inputs": [vn_unique(UA, 4)], "out": []}]
    elif kind == "IN-port":
        # IN EAX, DX at IOPL 0: #GP -> EXCEPTION_PRIV_INSTRUCTION
        ops = [op("CALLOTHER", 0, [vn_const(1, 4), vn_reg(8, 2)],
                  vn_reg(0, 4))]
    elif kind == "CALL-unlifted":
        ops = [op("CALL", 0, [vn_ram(0xDEAD0000)])]
    elif kind == "BRANCHIND-unknown":
        ops = [
            copy_const(vn_unique(UA, 4), 0x00770000, 0, 4),
            op("BRANCHIND", 1, [vn_unique(UA, 4)]),
        ]
    elif kind == "wide-INT_DIV":
        # a 32-byte division: no such op in a real dump -> an explicit trap
        ops = [op("INT_ZEXT", 0, [vn_const(7, 16)], vn_unique(WA, WIDE)),
               op("INT_ZEXT", 1, [vn_const(2, 16)], vn_unique(WB, WIDE)),
               op("INT_DIV", 2, [vn_unique(WA, WIDE), vn_unique(WB, WIDE)],
                  vn_unique(WO, WIDE))]
    elif kind == "wide-128-bytes":
        # wider than the lifter's wide ceiling (WIDE_MAX): still a loud trap
        ops = [op("INT_ZEXT", 0, [vn_const(7, 16)], vn_unique(WA, 128)),
               op("INT_ZEXT", 1, [vn_const(2, 16)], vn_unique(WB, 128)),
               op("INT_ADD", 2, [vn_unique(WA, 128), vn_unique(WB, 128)],
                  vn_unique(WO, 128))]
    else:
        raise AssertionError(kind)
    module.functions[entry] = {"name": f"trap_{kind}", "entry": entry,
                               "ops": ops + [op("RETURN", len(ops), [])]}
    selected = {entry}
    liftd = {entry: pl.FuncLifter(module.functions[entry], module, selected)}
    tu = pl.emit_tu(module, selected, liftd)
    main = f"""#include "d2r/cpu.h"
#include <stdio.h>
#include <string.h>
void f_{entry:08x}(d2r_cpu *c);
int main(void) {{
    d2r_cpu cpu;
    memset(&cpu, 0, sizeof cpu);   /* zero regs; no mem needed for traps */
    d2r_set_targets(0, 0);
    f_{entry:08x}(&cpu);
    puts("trap binary did NOT trap: FAIL");
    return 1;
}}
"""
    return tu, main


# --------------------------------------------------------------------------
# Build & run
# --------------------------------------------------------------------------

def find_cc() -> str:
    for cc in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if cc and shutil.which(cc):
            return cc
    raise SystemExit("no C compiler found")


def compile_and_run(cc: str, tmp: Path, name: str, sources: list[Path],
                    expect_rc: int = 0, expect_trap: bool | str = False,
                    extra_flags: list[str] | None = None) -> None:
    binpath = tmp / name
    cmd = ([cc] + pl.CCFLAGS + ["-Werror", "-Iruntime/include"]
           + (extra_flags or [])
           + [str(s) for s in sources]
           + ["runtime/src/cpu.c", "runtime/src/address_space.c", "-lm",
              "-o", str(binpath)])
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        print(proc.stdout + proc.stderr)
        raise SystemExit(f"FAIL: cc returned {proc.returncode} for {name}")
    if proc.stderr.strip():
        print(proc.stderr)
        raise SystemExit(f"FAIL: compiler warnings for {name} (want none)")
    run = subprocess.run([str(binpath)], capture_output=True, text=True)
    if expect_trap:
        if run.returncode == 0:
            raise SystemExit(f"FAIL: {name} should have trapped "
                             f"(rc=0): {run.stdout}")
        if "TRAP" not in (run.stderr + run.stdout):
            raise SystemExit(f"FAIL: {name} trapped without a TRAP report")
        first = (run.stderr.strip().splitlines() or [""])[0]
        if expect_trap is not True and expect_trap not in first:
            raise SystemExit(f"FAIL: {name} trapped for the wrong reason: "
                             f"{first!r} (want {expect_trap!r})")
        print(f"trap-ok {name}: {first}")
        return
    if run.returncode != expect_rc:
        print(run.stdout + run.stderr)
        raise SystemExit(f"FAIL: {name} rc={run.returncode}")
    print(run.stdout.strip())


def jsonl_load_check(tmp: Path) -> None:
    """The loader must accept JSONL (one function per line) as well as JSON.
    Requires build_cases() to have run."""
    lines = []
    for i, case in enumerate(_CASES[:5]):
        entry = case.entry or (0x00010000 + 0x100 * i)
        lines.append(json.dumps({"name": f"jl_{i}", "entry": entry,
                                 "size": 0, "op_count": len(case.ops),
                                 "ops": case.ops}))
    lines.append(json.dumps({"binary": "jsonl-probe", "language_id":
                             "x86:LE:32:default"}))
    p = tmp / "probe_pcode.jsonl"
    p.write_text("\n".join(lines) + "\n", encoding="utf-8")
    module = pl.load_module(str(p))
    assert len(module.functions) == 5, "JSONL function count mismatch"
    assert module.binary == "jsonl-probe"
    liftd = {e: pl.FuncLifter(module.functions[e], module,
                              set(module.functions))
             for e in module.functions}
    tu = pl.emit_tu(module, set(module.functions), liftd)
    assert "void f_00010000" in tu
    # no > 16-byte integer varnode: no wide helper reaches the translation unit
    assert "d2rw_" not in tu and pl.wide_preamble(set()) == ""
    print(f"jsonl-load ok: {len(module.functions)} functions from JSONL")


def fib_e2e(cc: str, tmp: Path) -> None:
    """Brief VERIFY 1: lift fib_pcode.json with the PE-backed harness."""
    bdir = Path(os.environ.get("BUILD_DIR", "build"))
    if not (bdir / "fib_pcode.json").exists() and Path("build/fib_pcode.json").exists():
        bdir = Path("build")
    outdir = tmp / "lift_fib"
    cmd = [sys.executable, "tools/recomp/pcodelift.py",
           str(bdir / "fib_pcode.json"), "-o", str(outdir),
           "--image", str(bdir / "fib.exe"),
           "--entry", "0x401000", "--result", "0x402000", "--expect", "55"]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        print(proc.stdout + proc.stderr)
        raise SystemExit("FAIL: pcodelift fib run")
    binpath = tmp / "fib_native"
    cmd = ([cc] + pl.CCFLAGS + ["-Werror", "-Iruntime/include"]
           + [str(outdir / f) for f in
              ("lifted.c", "targets.c", "image.c", "main.c")]
           + ["runtime/src/cpu.c", "runtime/src/address_space.c", "-lm",
              "-o", str(binpath)])
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        print(proc.stdout + proc.stderr)
        raise SystemExit("FAIL: cc fib harness")
    if proc.stderr.strip():
        print(proc.stderr)
        raise SystemExit("FAIL: fib harness compiled with warnings")
    run = subprocess.run([str(binpath)], capture_output=True, text=True)
    if run.returncode != 0 or "PASS" not in run.stdout:
        print(run.stdout + run.stderr)
        raise SystemExit("FAIL: fib harness run")
    print(f"fib-e2e ok: {run.stdout.strip().splitlines()[0]}")


TRAP_CASES = (
    ("INT_DIV-by-zero", "INT_DIV by zero"),
    ("INT_SDIV-by-zero", "INT_SDIV by zero"),
    ("CALLOTHER", "CALLOTHER userop_7"),
    ("INT3", "INT 03h raises EXCEPTION_BREAKPOINT "
     "(code 80000003) at 00001000"),
    ("INT3-reduced", "INT 03h raises EXCEPTION_BREAKPOINT"),
    ("INT1", "INT 01h raises EXCEPTION_SINGLE_STEP "
     "(code 80000004) at 00001001"),
    ("INT-01h", "INT 01h raises EXCEPTION_ACCESS_VIOLATION"),
    ("INT-06h", "INT 06h raises EXCEPTION_ACCESS_VIOLATION "
     "(code c0000005) at 00001000"),
    ("INTO-taken", "INT 04h raises EXCEPTION_INT_OVERFLOW "
     "(code c0000095) at 00001001"),
    ("IN-port", "privileged instruction raises EXCEPTION_PRIV_INSTRUCTION "
     "(code c0000096) at 00001000"),
    ("INT-2Eh", "INT46-system-service"),
    ("CALL-unlifted", "unlifted extern 0xdead0000"),
    ("BRANCHIND-unknown", "0x00770000 not lifted"),
    ("wide-INT_DIV", "wide-INT_DIV"),
    ("wide-128-bytes", "value-width-128"))


def relocatable_check(cc: str, tmp: Path) -> None:
    """Relocatable module emission + compilation + execution at shifted base."""
    CANON = 0x12000000
    LIVE = 0x7E100000
    relocs_path = tmp / "relocs.json"
    relocs_path.write_text(json.dumps({
        "canonical_base": CANON,
        "mapped_size": 0x6000,
        "relocs": [
            {"rva": 0x1001, "target_rva": 0x3010},
            {"rva": 0x1008, "target_rva": 0x4098},
            {"rva": 0x1013, "target_rva": 0x4098},
        ],
    }), encoding="utf-8")

    # Build a synthetic relocatable p-code module testing:
    # 1. const reloc (mov reg, 0x12003010)
    # 2. direct RAM store/load via reloc (0x12004098)
    # 3. CALL pushing return address (next=0x12001025 -> rva 0x1025)
    # 4. BRANCHIND jumptable switch at 0x12001030
    m = pl.Module()
    m.binary = "synth.mod"
    m.language_id = "x86:LE:32:default"
    m.image_base = CANON
    m.load_relocs(relocs_path)

    def ins_vn(space, off, size=4):
        return {"space": space, "offset": off, "size": size}

    callee = CANON + 0x1100
    entry = CANON + 0x1000
    jt_pc = CANON + 0x1030
    jt_a = CANON + 0x1040
    jt_b = CANON + 0x1050

    ops_main = [
        {"pc": CANON + 0x1000, "next": CANON + 0x1006, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("const", CANON + 0x3010)], "out": [ins_vn("register", 0)]},
        {"pc": CANON + 0x1006, "next": CANON + 0x1010, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("register", 0)], "out": [ins_vn("ram", CANON + 0x4098)]},
        {"pc": CANON + 0x1010, "next": CANON + 0x1020, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("ram", CANON + 0x4098)], "out": [ins_vn("register", 4)]},
        {"pc": CANON + 0x1020, "next": CANON + 0x1025, "seq": 0, "op": "INT_SUB",
         "inputs": [ins_vn("register", 16), ins_vn("const", 4)], "out": [ins_vn("register", 16)]},
        {"pc": CANON + 0x1020, "next": CANON + 0x1025, "seq": 1, "op": "STORE",
         "inputs": [SPACE_RAM, ins_vn("register", 16), ins_vn("const", CANON + 0x1025)], "out": []},
        {"pc": CANON + 0x1020, "next": CANON + 0x1025, "seq": 2, "op": "CALL",
         "inputs": [ins_vn("ram", callee)], "out": []},
        {"pc": CANON + 0x1025, "next": jt_pc, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("register", 4)], "out": [ins_vn("register", 4)]},
        {"pc": jt_pc, "next": jt_a, "seq": 0, "op": "BRANCHIND",
         "inputs": [ins_vn("register", 8)], "out": []},
        {"pc": jt_a, "next": jt_b, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("const", 111)], "out": [ins_vn("register", 12)]},
        {"pc": jt_a, "next": jt_b, "seq": 1, "op": "RETURN", "inputs": [], "out": []},
        {"pc": jt_b, "next": jt_b + 1, "seq": 0, "op": "COPY",
         "inputs": [ins_vn("const", 222)], "out": [ins_vn("register", 12)]},
        {"pc": jt_b, "next": jt_b + 1, "seq": 1, "op": "RETURN", "inputs": [], "out": []},
    ]
    ops_callee = [
        {"pc": callee, "next": callee + 2, "seq": 0, "op": "LOAD",
         "inputs": [SPACE_RAM, ins_vn("register", 16)], "out": [ins_vn("register", 24)]},
        {"pc": callee + 2, "next": callee + 3, "seq": 0, "op": "INT_ADD",
         "inputs": [ins_vn("register", 16), ins_vn("const", 4)], "out": [ins_vn("register", 16)]},
        {"pc": callee + 2, "next": callee + 3, "seq": 1, "op": "RETURN", "inputs": [], "out": []},
    ]
    m.functions[entry] = {"name": "reloc_entry", "entry": entry, "ops": ops_main}
    m.functions[callee] = {"name": "reloc_callee", "entry": callee, "ops": ops_callee}
    m.jumptables[jt_pc] = [jt_a, jt_b]
    m.compute_alt_entries()
    selected = set(m.functions)
    liftd = {e: pl.FuncLifter(m.functions[e], m, selected) for e in selected}
    tu = pl.emit_tu(m, selected, liftd)
    m.verify_relocs(selected)

    assert "d2r_mod_base(c) + 0x3010u" in tu
    assert "d2r_mod_base(c) + 0x4098u" in tu
    assert "d2r_mod_base(c) + 0x1025u" in tu
    assert "_d2r_jt - d2r_mod_base(c)" in tu

    # Verify missed in-code reloc raises LiftError
    m_bad = pl.Module()
    m_bad.binary = "bad.mod"
    m_bad.language_id = "x86:LE:32:default"
    m_bad.image_base = CANON
    m_bad.reloc_base = CANON
    m_bad.reloc_mapped_size = 0x6000
    m_bad.reloc_by_rva = {0x1002: 0x3010}
    m_bad.functions[callee] = {"name": "c", "entry": callee, "ops": ops_callee}
    m_bad.functions[entry] = {"name": "bad_fn", "entry": entry, "ops": [
        {"pc": CANON + 0x1000, "next": CANON + 0x1005, "seq": 0, "op": "RETURN",
         "inputs": [], "out": []}
    ]}
    bad_sel = set(m_bad.functions)
    for e in bad_sel:
        pl.FuncLifter(m_bad.functions[e], m_bad, bad_sel).emit()
    try:
        m_bad.verify_relocs(bad_sel)
        raise AssertionError("expected LiftError on missed in-code reloc")
    except pl.LiftError:
        pass

    # Compile and execute at shifted LIVE base
    main_c = f"""#include "d2r/cpu.h"
#include <stdio.h>
#include <string.h>
void f_{entry:08x}(d2r_cpu *c);
int main(void) {{
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) return 10;
    if (d2r_mem_map(mem, 0x00070000u, 0x20000u,
                    D2R_PROT_READ | D2R_PROT_WRITE) != 0) return 11;
    if (d2r_mem_map(mem, {LIVE:#x}u, 0x6000u,
                    D2R_PROT_READ | D2R_PROT_WRITE) != 0) return 12;
    d2r_cpu cpu;
    d2r_cpu_init(&cpu, mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4u, 0x00080000u);
    d2r_mod_base_set(&cpu, {LIVE:#x}u);
    d2r_reg_put(&cpu, D2R_REG_EDX, 4u, {LIVE + (jt_b - CANON):#x}u);
    d2r_set_targets(0, 0);
    f_{entry:08x}(&cpu);
    if (d2r_reg_get(&cpu, D2R_REG_ECX, 4u) != {LIVE + 0x3010:#x}u) return 2;
    if (d2r_load32(mem, {LIVE + 0x4098:#x}u, 0) != {LIVE + 0x3010:#x}u) return 3;
    if (d2r_reg_get(&cpu, D2R_REG_ESI, 4u) != {LIVE + 0x1025:#x}u) return 4;
    if (d2r_reg_get(&cpu, D2R_REG_EBX, 4u) != 222u) return 5;
    puts("relocatable-e2e: PASS");
    d2r_mem_destroy(mem);
    return 0;
}}
"""
    p1 = tmp / "reloc_lifted.c"
    p2 = tmp / "reloc_main.c"
    p1.write_text(tu, encoding="utf-8")
    p2.write_text(main_c, encoding="utf-8")
    compile_and_run(cc, tmp, "reloc_e2e", [p1, p2])


def main() -> int:
    build_cases()
    verify_case_matrix()
    cc = find_cc()
    tmp = Path(tempfile.mkdtemp(prefix="pcodelift-test-", dir="build"))
    try:
        lifted, harness = emit_batch_tu()
        lifted_p = tmp / "batch_lifted.c"
        harness_p = tmp / "batch_main.c"
        lifted_p.write_text(lifted, encoding="utf-8")
        harness_p.write_text(harness, encoding="utf-8")
        compile_and_run(cc, tmp, "batch", [lifted_p, harness_p])

        for kind, why in TRAP_CASES:
            tu, tmain = emit_trap_binary(kind)
            p1 = tmp / f"trap_{kind.replace('-', '_')}_lifted.c"
            p2 = tmp / f"trap_{kind.replace('-', '_')}_main.c"
            p1.write_text(tu, encoding="utf-8")
            p2.write_text(tmain, encoding="utf-8")
            compile_and_run(cc, tmp, f"trap_{kind}", [p1, p2],
                            expect_trap=why)

        jsonl_load_check(tmp)
        relocatable_check(cc, tmp)
        fib_e2e(cc, tmp)
        print(f"test_pcodelift: PASS ({len(_CASES)} semantic cases + "
              f"{len(TRAP_CASES)} trap binaries + JSONL load + fib end-to-end)")
        return 0
    except SystemExit:
        raise
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
