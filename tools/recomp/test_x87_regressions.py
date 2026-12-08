#!/usr/bin/env python3
"""Independent synthetic x87 bridge/static-emission acceptance tests.

Stdlib only; imports only the public pcodelift loader/emitter, never another
test's oracle. Expected raw bytes are authored constants or exact dyadics.
No game input, interpreter, JIT, host long-double oracle, or translator edits.
All generated artifacts/logs live under build/codex-x87-acceptance/.

    python3 tools/recomp/test_x87_regressions.py --ubsan on
    python3 tools/recomp/test_x87_regressions.py --ubsan on --negative-control

Supported-mode failures exit 1; environment/source changes exit 2. Known
approximation gaps are printed as GAP, separately from supported regressions.
Exit 0 with gaps does NOT establish original x87 equivalence. The mutation
control changes one synthetic FLOAT_SUB to FLOAT_ADD, retaining expectations.
"""
from __future__ import annotations

import argparse
import copy
from dataclasses import dataclass, field
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "build/codex-x87-acceptance"
SOURCE_FILES = (
    "tools/recomp/pcodelift.py", "tools/recomp/test_x87_regressions.py",
    "runtime/include/d2r/fp80.h", "runtime/src/fp80.c",
    "runtime/include/d2r/cpu.h", "runtime/src/cpu.c",
    "runtime/include/d2r/address_space.h", "runtime/src/address_space.c",
)
RAM = {"space": "const", "offset": 417, "size": 4}
ST0, ST1, OUT = 0x1100, 0x1110, 0x400
IN_ADDR, OUT_ADDR = 0x1FFB, 0x2FFC


def le(value: int, size: int) -> bytes:
    return (value % (1 << (8 * size))).to_bytes(size, "little")


def raw80(se: int, significand: int) -> bytes:
    """Literal extended fields, including the explicit integer bit."""
    return le(significand, 8) + le(se, 2)


def dyadic(numerator: int, power: int = 0, *, negative_zero: bool = False) -> bytes:
    """Exact small n * 2**power; no binary64 conversion or rounded oracle.

    Fixtures use <=64 significant bits and normal extended exponents. This
    mathematical encoder intentionally cannot compute the bridge's rounding.
    """
    if numerator == 0:
        return raw80(0x8000 if negative_zero else 0, 0)
    magnitude = abs(numerator)
    width = magnitude.bit_length()
    assert width <= 64
    exponent = width - 1 + power + 16383
    assert 0 < exponent < 0x7FFF
    return raw80(exponent | (0x8000 if numerator < 0 else 0),
                 magnitude * (1 << (64 - width)))


# name, binary64 bits, extended sign/exponent, extended significand.
# The signaling encoder preserves its input payload; decoding quiets it.
ENCODE = [
    ("positive_zero", 0x0000000000000000, 0x0000, 0x0000000000000000),
    ("negative_zero", 0x8000000000000000, 0x8000, 0x0000000000000000),
    ("one", 0x3FF0000000000000, 0x3FFF, 0x8000000000000000),
    ("negative_one", 0xBFF0000000000000, 0xBFFF, 0x8000000000000000),
    ("half", 0x3FE0000000000000, 0x3FFE, 0x8000000000000000),
    ("two", 0x4000000000000000, 0x4000, 0x8000000000000000),
    ("negative_2_5", 0xC004000000000000, 0xC000, 0xA000000000000000),
    ("pi", 0x400921FB54442D18, 0x4000, 0xC90FDAA22168C000),
    ("next_after_one", 0x3FF0000000000001, 0x3FFF, 0x8000000000000800),
    ("minimum_subnormal", 0x0000000000000001, 0x3BCD, 0x8000000000000000),
    ("negative_minimum_subnormal", 0x8000000000000001, 0xBBCD, 0x8000000000000000),
    ("second_subnormal", 0x0000000000000002, 0x3BCE, 0x8000000000000000),
    ("maximum_subnormal", 0x000FFFFFFFFFFFFF, 0x3C00, 0xFFFFFFFFFFFFF000),
    ("minimum_normal", 0x0010000000000000, 0x3C01, 0x8000000000000000),
    ("next_after_minimum_normal", 0x0010000000000001, 0x3C01, 0x8000000000000800),
    ("two_to_1023", 0x7FE0000000000000, 0x43FE, 0x8000000000000000),
    ("maximum_finite", 0x7FEFFFFFFFFFFFFF, 0x43FE, 0xFFFFFFFFFFFFF800),
    ("negative_maximum_finite", 0xFFEFFFFFFFFFFFFF, 0xC3FE, 0xFFFFFFFFFFFFF800),
    ("positive_infinity", 0x7FF0000000000000, 0x7FFF, 0x8000000000000000),
    ("negative_infinity", 0xFFF0000000000000, 0xFFFF, 0x8000000000000000),
    ("quiet_nan", 0x7FF8000000000000, 0x7FFF, 0xC000000000000000),
    ("quiet_nan_payload", 0x7FFC000000000001, 0x7FFF, 0xE000000000000800),
    ("negative_nan_payload", 0xFFF8000000000005, 0xFFFF, 0xC000000000002800),
    ("signaling_nan_payload", 0x7FF0000000000001, 0x7FFF, 0x8000000000000800),
]

# Extra decode boundaries are authored independently of d2r_f80_to_d.
# Equal-distance normal/subnormal/overflow boundaries all select even.
DECODE = [(name, raw80(se, mant), bits | (0x0008000000000000
           if (bits & 0x7FF0000000000000) == 0x7FF0000000000000
           and bits & 0x000FFFFFFFFFFFFF else 0))
          for name, bits, se, mant in ENCODE] + [
    ("one_midpoint_even", raw80(0x3FFF, 0x8000000000000400), 0x3FF0000000000000),
    ("one_midpoint_above", raw80(0x3FFF, 0x8000000000000401), 0x3FF0000000000001),
    ("one_midpoint_below", raw80(0x3FFF, 0x80000000000003FF), 0x3FF0000000000000),
    ("odd_midpoint_even", raw80(0x3FFF, 0x8000000000000C00), 0x3FF0000000000002),
    ("odd_midpoint_below", raw80(0x3FFF, 0x8000000000000BFF), 0x3FF0000000000001),
    ("negative_midpoint_even", raw80(0xBFFF, 0x8000000000000400), 0xBFF0000000000000),
    ("negative_midpoint_above", raw80(0xBFFF, 0x8000000000000401), 0xBFF0000000000001),
    ("significand_carry_tie", raw80(0x3FFF, 0xFFFFFFFFFFFFFC00), 0x4000000000000000),
    ("significand_carry_below", raw80(0x3FFF, 0xFFFFFFFFFFFFFBFF), 0x3FFFFFFFFFFFFFFF),
    ("overflow_tie", raw80(0x43FE, 0xFFFFFFFFFFFFFC00), 0x7FF0000000000000),
    ("overflow_below", raw80(0x43FE, 0xFFFFFFFFFFFFFBFF), 0x7FEFFFFFFFFFFFFF),
    ("normal_boundary_tie", raw80(0x3C00, 0xFFFFFFFFFFFFF800), 0x0010000000000000),
    ("normal_boundary_below", raw80(0x3C00, 0xFFFFFFFFFFFFF7FF), 0x000FFFFFFFFFFFFF),
    ("normal_boundary_above", raw80(0x3C00, 0xFFFFFFFFFFFFF801), 0x0010000000000000),
    ("zero_boundary_tie", raw80(0x3BCC, 0x8000000000000000), 0x0000000000000000),
    ("zero_boundary_above", raw80(0x3BCC, 0x8000000000000001), 0x0000000000000001),
    ("negative_zero_boundary_tie", raw80(0xBBCC, 0x8000000000000000), 0x8000000000000000),
    ("subnormal_odd_midpoint", raw80(0x3BCD, 0xC000000000000000), 0x0000000000000002),
    ("extended_minimum_normal", raw80(0x0001, 0x8000000000000000), 0x0000000000000000),
    ("extended_minimum_subnormal", raw80(0x0000, 0x0000000000000001), 0x0000000000000000),
    ("extended_maximum_finite", raw80(0x7FFE, 0xFFFFFFFFFFFFFFFF), 0x7FF0000000000000),
    ("nan_discarded_low_payload", raw80(0x7FFF, 0xC000000000000001), 0x7FF8000000000000),
    ("signaling_low_payload_quieted", raw80(0x7FFF, 0x8000000000000001), 0x7FF8000000000000),
]


def vn(space: str, offset: int, size: int = 4) -> dict:
    return {"space": space, "offset": offset, "size": size}


def reg(offset: int, size: int = 10) -> dict:
    return vn("register", offset, size)


def const(value: int, size: int = 4) -> dict:
    return vn("const", value % (1 << (size * 8)), size)


@dataclass
class Function:
    entry: int
    ops: list[dict] = field(default_factory=list)

    def add(self, mnemonic: str, inputs: list[dict], output: dict | None = None) -> Function:
        pc = self.entry + len(self.ops)
        self.ops.append({"pc": pc, "next": pc + 1, "seq": len(self.ops),
                         "op": mnemonic, "inputs": inputs,
                         "out": [output] if output else []})
        return self

    def finish(self) -> Function:
        return self.add("RETURN", [])

    def document(self) -> dict:
        return {"entry": self.entry, "name": f"synthetic_x87_{self.entry:x}",
                "size": len(self.ops), "ops": self.ops}


@dataclass
class Patch:
    space: str
    offset: int
    data: bytes
    label: str = ""


@dataclass
class Sample:
    group: str
    name: str
    action: str
    initial: list[Patch]
    checks: list[Patch]
    gap: bool = False


def invoke(entry: int) -> str:
    return f"f_{entry:08x}(&cpu);"


def checked(offset: int, data: bytes, label: str = "result") -> Patch:
    # Include untouched bytes in each 16-byte register slot.
    return Patch("reg", offset, data + bytes([0xA5]) * (16 - len(data)), label)


def fixtures(x87: str = "binary64") -> tuple[list[Function], list[Sample]]:
    functions, samples = [], []
    encode = Function(0x1000).add("LOAD", [RAM, const(IN_ADDR)], reg(ST0, 8))
    encode.add("FLOAT2FLOAT", [reg(ST0, 8)], vn("unique", 0x80000, 10))
    encode.add("COPY", [vn("unique", 0x80000, 10)], reg(ST1))
    encode.add("STORE", [RAM, const(OUT_ADDR), reg(ST1)]).finish()
    decode = Function(0x1100).add("LOAD", [RAM, const(IN_ADDR)], reg(ST0))
    decode.add("FLOAT2FLOAT", [reg(ST0)], vn("unique", 0x90000, 8))
    decode.add("COPY", [vn("unique", 0x90000, 8)], reg(OUT, 8)).finish()
    functions += [encode, decode]
    for name, bits, se, mant in ENCODE:
        data = raw80(se, mant)
        initial = [Patch("mem", IN_ADDR, le(bits, 8))]
        samples.append(Sample("bridge_encode", name,
            "uint64_t b; double v; memcpy(&b, mem + IN_ADDR, 8); "
            "memcpy(&v, &b, 8); d2r_u128 r = d2r_d_to_f80(v); "
            "memcpy(cpu.reg + OUT, &r, 10);", initial, [checked(OUT, data)]))
        if x87 == "fp80" and name == "signaling_nan_payload":
            data = raw80(se, mant | (1 << 62))
        exact_snan = x87 == "fp80" and name == "signaling_nan_payload"
        samples.append(Sample("emitted_encode", name, invoke(encode.entry),
            initial + ([Patch("reg", 0x1f02, b"\0")] if exact_snan else []),
            [checked(ST1, data), Patch("mem", OUT_ADDR - 1,
             b"\xA5" + data + b"\xA5", "unaligned_cross_page_store_guards")]
            + ([Patch("reg", 0x1f02, b"\1", "SNaN_IE")] if exact_snan else [])))
    for name, data, bits in DECODE:
        initial = [Patch("mem", IN_ADDR, data)]
        samples.append(Sample("bridge_decode", name,
            "d2r_u128 b = 0; memcpy(&b, mem + IN_ADDR, 10); "
            "double r = d2r_f80_to_d(b); memcpy(cpu.reg + OUT, &r, 8);",
            initial, [checked(OUT, le(bits, 8))]))
        samples.append(Sample("emitted_decode", name, invoke(decode.entry), initial,
                              [checked(OUT, le(bits, 8))]))

    # Both input signs and halfway parities, zero signs and large integral
    # values. Each row lists RC=nearest/down/up/chop, never derives them from
    # the implementation. n,p describes the exact input n * 2**p.
    rounding = [
        ("positive_half", 1, -1, [0, 0, 1, 0]),
        ("negative_half", -1, -1, [0, -1, 0, 0]),
        ("positive_1_5", 3, -1, [2, 1, 2, 1]),
        ("negative_1_5", -3, -1, [-2, -2, -1, -1]),
        ("positive_2_5", 5, -1, [2, 2, 3, 2]),
        ("negative_2_5", -5, -1, [-2, -3, -2, -2]),
        ("positive_3_5", 7, -1, [4, 3, 4, 3]),
        ("negative_3_5", -7, -1, [-4, -4, -3, -3]),
        ("below_half", 1, -2, [0, 0, 1, 0]),
        ("negative_below_half", -1, -2, [0, -1, 0, 0]),
        ("above_half", 3, -2, [1, 0, 1, 0]),
        ("negative_above_half", -3, -2, [-1, -1, 0, 0]),
        ("large_half_even", 9007199254740991, -1,
         [4503599627370496, 4503599627370495, 4503599627370496, 4503599627370495]),
        ("already_integral", 9007199254740992, 0, [9007199254740992] * 4),
        ("positive_zero", 0, 0, [0] * 4),
        ("negative_zero", 0, 0, [0] * 4),
    ]
    for i, mnemonic in enumerate(("ROUND", "FLOAT_ROUND")):
        fn = Function(0x1200 + i * 0x100)
        fn.add(mnemonic, [reg(ST0)], reg(OUT))
        fn.add("TRUNC", [reg(OUT)], reg(OUT + 16, 8))
        fn.add("TRUNC", [reg(ST0)], reg(OUT + 32, 8)).finish()
        functions.append(fn)
        for name, n, p, results in rounding:
            negative = n < 0 or name == "negative_zero"
            data = dyadic(n, p, negative_zero=negative)
            truncated = n if p >= 0 else (abs(n) // (1 << -p)) * (-1 if n < 0 else 1)
            for mode, result in enumerate(results):
                initial = [Patch("reg", ST0, data),
                           Patch("reg", 0x10A0, le(0x027F | mode << 10, 2)),
                           # Set opposite MXCSR.RC to catch use of wrong control.
                           Patch("reg", 0x1094, le(0x1F80 | (3 - mode) << 13, 4))]
                checks = [checked(OUT, dyadic(result, negative_zero=negative)),
                          checked(OUT + 16, le(result, 8), "ROUND_then_TRUNC"),
                          checked(OUT + 32, le(truncated, 8), "TRUNC_always_toward_zero")]
                samples.append(Sample("emitted_round", f"{mnemonic}_{name}_RC{mode}",
                                      invoke(fn.entry), initial, checks))
                if i == 0:
                    samples.append(Sample("bridge_round", f"{name}_RC{mode}",
                        "d2r_u128 b = 0; memcpy(&b, cpu.reg + ST0, 10); "
                        "double v = d2r_f80_to_d(b); "
                        f"double r = d2r_round_mode(v, {mode}u); "
                        "d2r_u128 x = d2r_d_to_f80(r); memcpy(cpu.reg + OUT, &x, 10); "
                        "r = d2r_x87_round(&cpu, v); x = d2r_d_to_f80(r); "
                        "memcpy(cpu.reg + OUT + 16, &x, 10);",
                        initial, [checked(OUT, dyadic(result, negative_zero=negative)),
                                  checked(OUT + 16, dyadic(result, negative_zero=negative))]))
    # Non-finite rounding passes through. NaN bits are quiet on decode.
    for name, data, bits in DECODE[:24]:
        if (bits & 0x7FF0000000000000) != 0x7FF0000000000000:
            continue
        for mode in range(4):
            want = raw80(0xFFFF if bits >> 63 else 0x7FFF,
                         0x8000000000000000 | ((bits & ((1 << 52) - 1)) << 11))
            samples.append(Sample("bridge_round_nonfinite", f"{name}_RC{mode}",
                "d2r_u128 b = 0; memcpy(&b, mem + IN_ADDR, 10); "
                "double v = d2r_f80_to_d(b); "
                "double r = d2r_x87_round(&cpu, v); "
                "d2r_u128 x = d2r_d_to_f80(r); memcpy(cpu.reg + OUT, &x, 10);",
                [Patch("mem", IN_ADDR, data),
                 Patch("reg", 0x10A0, le(0x027F | mode << 10, 2))], [checked(OUT, want)]))

    # Exact finite chain covers load, integer conversion, all four arithmetic
    # operations, unique/register aliases, store, narrowing and comparisons.
    chain = Function(0x1400)
    chain.add("LOAD", [RAM, const(IN_ADDR)], reg(ST0))
    chain.add("INT2FLOAT", [reg(0x40, 4)], vn("unique", 0xA0000, 10))
    chain.add("FLOAT_ADD", [reg(ST0), vn("unique", 0xA0000, 10)], reg(ST0))
    chain.add("FLOAT_SUB", [reg(ST0), reg(ST1)], reg(ST0))
    chain.add("FLOAT_MULT", [reg(ST0), reg(0x1120)], reg(ST0))
    chain.add("FLOAT_DIV", [reg(ST0), reg(0x1130)], reg(OUT))
    chain.add("FLOAT2FLOAT", [reg(OUT)], reg(OUT + 16, 8))
    chain.add("STORE", [RAM, const(OUT_ADDR), reg(OUT)])
    for i, mnemonic in enumerate(("FLOAT_EQUAL", "FLOAT_NOTEQUAL", "FLOAT_LESS", "FLOAT_LESSEQUAL")):
        chain.add(mnemonic, [reg(OUT), reg(0x1140)], reg(OUT + 32 + i * 16, 1))
    chain.finish()
    functions.append(chain)
    for name, start, integer, subtract, multiply, divide, answer, bits in [
        ("positive", dyadic(3, -1), 7, dyadic(1, -1), dyadic(3), dyadic(2), 12, 0x4028000000000000),
        ("negative", dyadic(-3, -1), -7, dyadic(-1, -1), dyadic(3), dyadic(2), -12, 0xC028000000000000),
    ]:
        samples.append(Sample("emitted_chain", name, invoke(chain.entry),
            [Patch("mem", IN_ADDR, start), Patch("reg", 0x40, le(integer, 4)),
             Patch("reg", ST1, subtract), Patch("reg", 0x1120, multiply),
             Patch("reg", 0x1130, divide), Patch("reg", 0x1140, dyadic(answer))],
            [checked(OUT, dyadic(answer)), checked(OUT + 16, le(bits, 8)),
             Patch("mem", OUT_ADDR - 1, b"\xA5" + dyadic(answer) + b"\xA5", "store_guards")] +
            [checked(OUT + 32 + i * 16, bytes([r]), mnemonic)
             for i, (r, mnemonic) in enumerate(zip([1, 0, 0, 1],
                ["equal", "not_equal", "less", "less_equal"]))]))

    binary = Function(0x1500)
    for i, mnemonic in enumerate(("FLOAT_ADD", "FLOAT_SUB", "FLOAT_MULT", "FLOAT_DIV")):
        binary.add(mnemonic, [reg(ST0), reg(ST1)], reg(OUT + 16 * i))
    binary.finish()
    functions.append(binary)
    for name, a, b, results in [
        ("exact", dyadic(3), dyadic(2), [dyadic(5), dyadic(1), dyadic(6), dyadic(3, -1)]),
        ("mixed_sign", dyadic(-3), dyadic(2), [dyadic(-1), dyadic(-5), dyadic(-6), dyadic(-3, -1)]),
        ("infinity", raw80(0x7FFF, 1 << 63), dyadic(2), [raw80(0x7FFF, 1 << 63)] * 4),
        ("signed_zero", dyadic(0, negative_zero=True), dyadic(2),
         [dyadic(2), dyadic(-2), dyadic(0, negative_zero=True), dyadic(0, negative_zero=True)]),
    ]:
        samples.append(Sample("emitted_binary", name, invoke(binary.entry),
            [Patch("reg", ST0, a), Patch("reg", ST1, b)],
            [checked(OUT + i * 16, r, mnemonic) for i, (r, mnemonic) in
             enumerate(zip(results, ["add", "subtract", "multiply", "divide"]))]))

    compare = Function(0x1600)
    for i, mnemonic in enumerate(("FLOAT_EQUAL", "FLOAT_NOTEQUAL", "FLOAT_LESS", "FLOAT_LESSEQUAL")):
        compare.add(mnemonic, [reg(ST0), reg(ST1)], reg(OUT + i * 16, 1))
    compare.add("FLOAT_NAN", [reg(ST0)], reg(OUT + 64, 1)).finish()
    functions.append(compare)
    for name, a, b, results in [
        ("less", dyadic(-2), dyadic(1), [0, 1, 1, 1, 0]),
        ("greater", dyadic(2), dyadic(1), [0, 1, 0, 0, 0]),
        ("signed_zero_equal", raw80(0x8000, 0), raw80(0, 0), [1, 0, 0, 1, 0]),
        ("nan_left", raw80(0x7FFF, 0xC000000000000001), dyadic(1), [0, 1, 0, 0, 1]),
        ("nan_right", dyadic(1), raw80(0xFFFF, 0xC000000000000000), [0, 1, 0, 0, 0]),
        ("same_infinity", raw80(0x7FFF, 1 << 63), raw80(0x7FFF, 1 << 63), [1, 0, 0, 1, 0]),
    ]:
        samples.append(Sample("emitted_compare", name, invoke(compare.entry),
            [Patch("reg", ST0, a), Patch("reg", ST1, b)],
            [checked(OUT + i * 16, bytes([r])) for i, r in enumerate(results)]))

    # Integer sign extension at every supported input width, including a
    # 64-bit exactly representable value. Loss of FILD low bits is a GAP below.
    for size in (1, 2, 4, 8):
        fn = Function(0x1700 + size * 0x10).add("INT2FLOAT", [reg(0x40, size)], reg(OUT)).finish()
        functions.append(fn)
        for value in (-(1 << (size * 8 - 1)), -7, 0, 7, 1 << (size * 8 - 2)):
            samples.append(Sample("emitted_int2float", f"width{size}_{value}", invoke(fn.entry),
                [Patch("reg", 0x40, le(value, size))], [checked(OUT, dyadic(value))]))

    unary = Function(0x1800)
    for i, mnemonic in enumerate(("FLOAT_NEG", "FLOAT_ABS", "FLOAT_SQRT", "FLOAT_CEIL", "FLOAT_FLOOR")):
        unary.add(mnemonic, [reg(ST0)], reg(OUT + i * 16))
    unary.finish()
    functions.append(unary)
    samples.append(Sample("emitted_unary", "2_25", invoke(unary.entry),
        [Patch("reg", ST0, dyadic(9, -2))], [checked(OUT + i * 16, r)
         for i, r in enumerate([dyadic(-9, -2), dyadic(9, -2), dyadic(3, -1), dyadic(3), dyadic(2)])]))
    scale = Function(0x1900).add("CALLOTHER", [const(113), reg(ST0), reg(ST1)], reg(OUT)).finish()
    functions.append(scale)
    for name, n, p, sn, sp, expected in [
        ("truncate_positive_scale", 3, -1, 15, -2, dyadic(12)),
        ("truncate_negative_scale", 3, 0, -15, -2, dyadic(3, -3)),
        ("exact_minimum_subnormal", 1, 0, -1074, 0, dyadic(1, -1074)),
        ("negative_zero", 0, 0, 100, 0, dyadic(0, negative_zero=True)),
    ]:
        samples.append(Sample("emitted_fscale", name, invoke(scale.entry),
            [Patch("reg", ST0, dyadic(n, p, negative_zero=name == "negative_zero")),
             Patch("reg", ST1, dyadic(sn, sp))], [checked(OUT, expected)]))
        samples.append(Sample("bridge_fscale", name,
            "d2r_u128 a = 0, b = 0; memcpy(&a, cpu.reg + ST0, 10); "
            "memcpy(&b, cpu.reg + ST1, 10); "
            "double r = d2r_fscale(d2r_f80_to_d(a), d2r_f80_to_d(b)); "
            "d2r_u128 x = d2r_d_to_f80(r); memcpy(cpu.reg + OUT, &x, 10);",
            [Patch("reg", ST0, dyadic(n, p, negative_zero=name == "negative_zero")),
             Patch("reg", ST1, dyadic(sn, sp))], [checked(OUT, expected)]))

    single = Function(0x1A00).add("LOAD", [RAM, const(IN_ADDR)], reg(ST0, 4))
    single.add("FLOAT2FLOAT", [reg(ST0, 4)], reg(OUT))
    single.add("FLOAT2FLOAT", [reg(OUT)], reg(OUT + 16, 4)).finish()
    functions.append(single)
    for name, bits, expected in [
        ("positive_zero", 0x00000000, raw80(0, 0)),
        ("negative_zero", 0x80000000, raw80(0x8000, 0)),
        ("one", 0x3F800000, dyadic(1)),
        ("negative_2_5", 0xC0200000, dyadic(-5, -1)),
        ("minimum_subnormal", 0x00000001, dyadic(1, -149)),
        ("maximum_subnormal", 0x007FFFFF, dyadic(8388607, -149)),
        ("minimum_normal", 0x00800000, dyadic(1, -126)),
        ("maximum_finite", 0x7F7FFFFF, dyadic(16777215, 104)),
        ("infinity", 0x7F800000, raw80(0x7FFF, 0x8000000000000000)),
        ("quiet_nan_payload", 0x7FC00001, raw80(0x7FFF, 0xC000010000000000)),
    ]:
        samples.append(Sample("emitted_single_roundtrip", name, invoke(single.entry),
            [Patch("mem", IN_ADDR, le(bits, 4))],
            [checked(OUT, expected), checked(OUT + 16, le(bits, 4))]))

    subnormal = Function(0x1B00).add("FLOAT_ADD", [reg(ST0), reg(ST1)], reg(OUT))
    subnormal.add("FLOAT_SUB", [reg(ST0), reg(ST1)], reg(OUT + 16)).finish()
    functions.append(subnormal)
    for name, a, b, total, difference in [
        ("minimum_subnormal", dyadic(1, -1074), dyadic(1, -1074), dyadic(1, -1073), dyadic(0)),
        ("normal_boundary", dyadic(4503599627370495, -1074), dyadic(1, -1074),
         dyadic(1, -1022), dyadic(4503599627370494, -1074)),
    ]:
        samples.append(Sample("emitted_subnormal_add_sub", name, invoke(subnormal.entry),
            [Patch("reg", ST0, a), Patch("reg", ST1, b)],
            [checked(OUT, total), checked(OUT + 16, difference)]))

    # Expected *original* values, retained as explicit known approximation
    # probes. These are never counted as supported-mode passes.
    gap_specs = [
        ("extended_exponent_add", "FLOAT_ADD", dyadic(1, 1024), dyadic(0), dyadic(1, 1024), 0),
        ("extended_input_cancellation", "FLOAT_SUB", raw80(0x3FFF, 0x8000000000000001),
         dyadic(1), dyadic(1, -63), 0),
        ("guest_RC_upward_add_PC53", "FLOAT_ADD", dyadic(1), dyadic(1, -53),
         raw80(0x3FFF, 0x8000000000000800), 2),
        ("comparison_low_significand", "FLOAT_EQUAL", raw80(0x3FFF, 0x8000000000000001),
         dyadic(1), b"\x00", 0),
        ("double_round_extended_to_single", "FLOAT2FLOAT", raw80(0x3FFF, 0x8000008000000001),
         None, le(0x3F800001, 4), 0),
        ("FILD_int64_low_significand", "INT2FLOAT", le(9007199254740993, 8),
         None, raw80(0x4034, 0x8000000000000400), 0),
        ("FRNDINT_low_significand", "ROUND", raw80(0x4000, 0xA000000000000001),
         None, dyadic(3), 0),
        ("FSCALE_extended_underflow", "CALLOTHER", dyadic(1), dyadic(-1075), dyadic(1, -1075), 0),
    ]
    for i, (name, mnemonic, a, b, expected, mode) in enumerate(gap_specs):
        fn = Function(0x2000 + i * 0x100)
        inputs = [reg(ST0, len(a))] + ([reg(ST1, len(b))] if b else [])
        if mnemonic == "CALLOTHER":
            inputs.insert(0, const(113))
        fn.add(mnemonic, inputs, reg(OUT, len(expected))).finish()
        functions.append(fn)
        initial = [Patch("reg", ST0, a), Patch("reg", 0x10A0, le(0x027F | mode << 10, 2))]
        if b:
            initial.append(Patch("reg", ST1, b))
        samples.append(Sample("approximation", name, invoke(fn.entry), initial,
                              [Patch("reg", OUT, expected, "original_x87_expected")], gap=True))
    return functions, samples


HARNESS = r'''
#include "d2r/cpu.h"
#include <fenv.h>
#include <float.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#define IN_ADDR 0x1FFBu
#define ST0 0x1100u
#define ST1 0x1110u
#define OUT 0x400u
_Static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "tests require IEEE binary64 double");
static jmp_buf escape;
static const char *current;
static void trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    printf("TRAP %s pc=%08x %s\n", current, pc, what);
    longjmp(escape, 1);
}
static void memory_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    printf("MEMORY-TRAP %s pc=%08x addr=%08x %s\n", current, info->pc, info->addr, info->what);
    longjmp(escape, 1);
}
static void hex(const uint8_t *bytes, size_t size) {
    for (size_t i = 0; i < size; ++i) printf("%02x", bytes[i]);
}
static int check(const uint8_t *got, const uint8_t *want, size_t size,
                 const char *label, int gap) {
    int differs = memcmp(got, want, size) != 0;
    if (differs || gap) {
        printf("%s %s %s expected_le=", gap ? (differs ? "GAP" : "GAP-NOT-OBSERVED") : "MISMATCH",
               current, label);
        hex(want, size); printf(" actual_le="); hex(got, size); puts("");
    }
    return differs;
}
'''


def carray(data: bytes) -> str:
    return "{" + ",".join(f"0x{x:02x}" for x in data) + "}"


def harness(functions: list[Function], samples: list[Sample]) -> str:
    lines = [HARNESS]
    lines.extend(f"void f_{fn.entry:08x}(d2r_cpu *c);" for fn in functions)
    for i, sample in enumerate(samples):
        lines += [f"static int sample_{i}(void) {{", "    static d2r_cpu cpu;",
                  "    d2r_cpu_init(&cpu, NULL);", "    memset(cpu.reg, 0xA5, sizeof cpu.reg);",
                  "    cpu.mem = d2r_mem_create(0x10000u);", "    if (!cpu.mem) return -1;",
                  "    uint8_t *mem = d2r_mem_host_ptr(cpu.mem, 0, 0x10000u);",
                  "    if (!mem) { d2r_mem_destroy(cpu.mem); return -1; }",
                  "    memset(mem, 0xA5, 0x10000u);",
                  "    d2r_reg_put(&cpu, D2R_REG_FPUCW, 2, 0x027Fu);",
                  "    d2r_reg_put(&cpu, D2R_REG_MXCSR, 4, 0x1F80u);",
                  "    d2r_mem_set_trap(cpu.mem, memory_trap, NULL);",
                  f"    current = {json.dumps(sample.group + '/' + sample.name)};",
                  "    if (setjmp(escape)) { d2r_mem_destroy(cpu.mem); return -1; }"]
        for j, patch in enumerate(sample.initial):
            dst = "cpu.reg" if patch.space == "reg" else "mem"
            lines += [f"    static const uint8_t init_{j}[] = {carray(patch.data)};",
                      f"    memcpy({dst} + {patch.offset}u, init_{j}, sizeof init_{j});"]
        lines += ["    " + sample.action, "    int mismatches = 0;"]
        for j, patch in enumerate(sample.checks):
            src = "cpu.reg" if patch.space == "reg" else "mem"
            lines += [f"    static const uint8_t want_{j}[] = {carray(patch.data)};",
                      f"    mismatches += check({src} + {patch.offset}u, want_{j}, sizeof want_{j}, "
                      f"{json.dumps(patch.label or 'result')}, {int(sample.gap)});"]
        lines += ["    d2r_mem_destroy(cpu.mem);", "    return mismatches != 0;", "}"]
    groups = dict.fromkeys(s.group for s in samples if not s.gap)
    lines += ["int main(void) {", "    if (fesetround(FE_TONEAREST)) return 2;",
              "    d2r_cpu_set_trap(trap, NULL);", "    int failures = 0, gaps = 0, traps = 0;"]
    for group in groups:
        lines.append("    { int failed = 0;")
        indices = [i for i, s in enumerate(samples) if s.group == group]
        for i in indices:
            lines.append(f"      failed += sample_{i}() != 0;")
        lines += [f'      printf("SUPPORTED {group}: samples={len(indices)} failed=%d\\n", failed);',
                  "      failures += failed; }"]
    for i, sample in enumerate(samples):
        if sample.gap:
            lines += [f"    {{ int r = sample_{i}(); if (r < 0) ++traps; else gaps += r; }}"]
    supported = sum(not s.gap for s in samples)
    gap_count = sum(s.gap for s in samples)
    lines += [f'    printf("SUMMARY supported={supported} failed=%d approximation_probes={gap_count} "',
              '           "observed_gaps=%d unexpected_traps=%d\\n", failures, gaps, traps);',
              "    return failures || traps ? 1 : 0;", "}"]
    return "\n".join(lines) + "\n"


def source_hashes() -> dict[str, str]:
    return {p: hashlib.sha256((ROOT / p).read_bytes()).hexdigest() for p in SOURCE_FILES}


def command(argv: list[str], directory: Path, name: str, timeout: int = 60) -> subprocess.CompletedProcess:
    result = subprocess.run(argv, cwd=ROOT, capture_output=True, text=True, timeout=timeout,
                            env=dict(os.environ, UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1"))
    (directory / (name + ".json")).write_text(json.dumps({"argv": argv,
        "returncode": result.returncode, "stdout": result.stdout, "stderr": result.stderr}, indent=2) + "\n")
    return result


def load_lifter():
    # Compile the exact hashed file rather than trusting stale import bytecode.
    path = ROOT / "tools/recomp/pcodelift.py"
    spec = importlib.util.spec_from_file_location("x87_acceptance_pcodelift", path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    sys.path.insert(0, str(path.parent))
    exec(compile(path.read_bytes(), str(path), "exec"), module.__dict__)
    return module


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--x87", choices=("binary64", "fp80"), default="binary64")
    parser.add_argument("--ubsan", choices=("on", "off"), default="on")
    parser.add_argument("--negative-control", action="store_true")
    parser.add_argument("--run-label", default="", help="separate artifact namespace, e.g. clang")
    args = parser.parse_args(argv)
    if args.run_label and (not args.run_label.isascii() or
                          any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"
                              for c in args.run_label)):
        parser.error("--run-label must contain ASCII letters, digits, underscores or hyphens")
    directory = OUTPUT / ((args.run_label + "-" if args.run_label else "") +
                          ("negative-control" if args.negative_control else "acceptance"))
    directory.mkdir(parents=True, exist_ok=True)
    report = {"source_hashes_before": source_hashes(), "results": [],
              "negative_control": args.negative_control,
              "x87": args.x87,
              "contract": "bounded emitted fp80" if args.x87 == "fp80" else "binary64; gaps separate"}
    exit_status = 0
    try:
        pl = load_lifter()
        functions, samples = fixtures(args.x87)
        if args.x87 == "fp80":
            for sample in samples:
                sample.gap = False
        if args.negative_control:
            functions = copy.deepcopy([fn for fn in functions if fn.entry == 0x1400])
            samples = copy.deepcopy([s for s in samples if s.group == "emitted_chain"])
            for operation in functions[0].ops:
                if operation["op"] == "FLOAT_SUB":
                    operation["op"] = "FLOAT_ADD"
        document = {"binary": "independently_authored_x87_synthetic", "language_id": "x86:LE:32:default",
                    "spaces": {"417": "ram"}, "functions": [fn.document() for fn in functions]}
        fixture_path = directory / "fixture.json"
        fixture_path.write_text(json.dumps(document, indent=2) + "\n")
        (directory / "expectations.json").write_text(json.dumps([
            {**vars(s), "initial": [{**vars(p), "data": p.data.hex()} for p in s.initial],
             "checks": [{**vars(p), "data": p.data.hex()} for p in s.checks]} for s in samples], indent=2) + "\n")
        module = pl.load_module(str(fixture_path))
        selected = set(module.functions)
        lifters = {e: pl.FuncLifter(fn, module, selected, x87=args.x87) for e, fn in module.functions.items()}
        emitted = pl.emit_tu(module, selected, lifters)
        lifted = directory / "lifted.c"
        driver = directory / "main.c"
        lifted.write_text(emitted)
        driver.write_text(harness(functions, samples))
        traps = {hex(e): dict(lf.trapped) for e, lf in lifters.items() if lf.trapped}
        hooks = sum(lf.hooked for lf in lifters.values())
        todos = emitted.count("d2r_x87_todo(")
        report.update(static_traps=traps, hooks=hooks, todo_calls=todos,
                      function_count=len(functions), samples=len(samples))
        print(f"emission: functions={len(functions)} static_traps={len(traps)} hooks={hooks} x87_todo_calls={todos}")
        if traps or hooks or todos:
            raise RuntimeError("selected synthetic operations did not all emit supported native paths")
        cc = shlex.split(os.environ.get("CC", "cc"))
        if not cc or not shutil.which(cc[0]):
            raise RuntimeError("C compiler unavailable")
        print("compiler: " + shlex.join(cc))
        version = command(cc + ["--version"], directory, "compiler_version")
        report["compiler_version"] = version.stdout.splitlines()[0]
        for mode, opt, sanitize in [("O0", "-O0", False),
                                     ("O1_ubsan" if args.ubsan == "on" else "O1", "-O1", args.ubsan == "on")]:
            flags = ["-std=c11", opt, "-g", "-Wall", "-Wextra", "-Werror", "-fno-strict-aliasing",
                     "-fno-fast-math", "-ffp-contract=off", "-Iruntime/include"]
            if sanitize:
                flags += ["-fsanitize=undefined", "-fno-sanitize-recover=all"]
            exe = directory / ("regression_" + mode)
            cmd = cc + flags + [str(lifted), str(driver), "runtime/src/cpu.c",
                               *(["runtime/src/fp80.c"] if args.x87 == "fp80" else []),
                               "runtime/src/address_space.c", "-lm", "-o", str(exe)]
            compiled = command(cmd, directory, "compile_" + mode)
            if compiled.returncode or compiled.stderr.strip():
                report["results"].append({"mode": mode, "status": "compile-fail",
                    "detail": compiled.stdout + compiled.stderr})
                print(f"FAIL {mode} compile\n{compiled.stdout}{compiled.stderr}")
                exit_status = 1
                continue
            run = command([str(exe)], directory, "run_" + mode, timeout=30)
            detected = args.negative_control and run.returncode == 1 and "MISMATCH emitted_chain/" in run.stdout
            ok = detected if args.negative_control else run.returncode == 0
            ok = ok and not run.stderr.strip()
            status = "mutation-detected" if detected and ok else "supported-pass" if ok else "fail"
            report["results"].append({"mode": mode, "status": status, "returncode": run.returncode,
                                      "stdout": run.stdout, "stderr": run.stderr})
            print(f"mode: {mode} [{status}]")
            print(run.stdout, end="")
            if run.stderr:
                print(run.stderr, end="")
            if not ok:
                exit_status = 1
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as exc:
        report["driver_error"] = str(exc)
        print(f"DRIVER-ERROR: {exc}")
        exit_status = 2
    report["source_hashes_after"] = source_hashes()
    changed = [p for p, digest in report["source_hashes_before"].items()
               if report["source_hashes_after"][p] != digest]
    if changed:
        report["source_changed"] = changed
        print("SOURCE-CHANGED: " + ", ".join(changed) + "; snapshot invalid, rerun")
        exit_status = 2
    else:
        print(f"source snapshot: stable ({len(SOURCE_FILES)} SHA-256 hashes)")
    report["exit_status"] = exit_status
    (directory / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"exit={exit_status}; report: {(directory / 'report.json').relative_to(ROOT)}")
    return exit_status


if __name__ == "__main__":
    raise SystemExit(main())
