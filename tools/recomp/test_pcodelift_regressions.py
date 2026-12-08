#!/usr/bin/env python3
"""Independent synthetic, native-behavior regressions for the public lifter.

Stdlib only. All fixtures, emitted C, executables and logs stay beneath
build/codex-translator_regressions/. No game input or oracle dependencies.
Expectations use Python integers and byte arrays, never lifter/CPU helpers.

    python3 tools/recomp/test_pcodelift_regressions.py
    python3 tools/recomp/test_pcodelift_regressions.py --case nested_stack
    python3 tools/recomp/test_pcodelift_regressions.py --negative-control

Exit 1 means a semantic/compile failure; exit 2 means a driver/environment
failure. A static lift trap is recorded separately as a coverage gap and
also fails the run. Default modes: plain -O0 and -O1 with UBSan if supported.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import os
from pathlib import Path
import random
import shlex
import shutil
import subprocess
import sys
from dataclasses import dataclass, field

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "build/codex-translator_regressions"
sys.path.insert(0, str(Path(__file__).resolve().parent))
LIFTER_HASH_AT_IMPORT = hashlib.sha256((ROOT / "tools/recomp/pcodelift.py").read_bytes()).hexdigest()
import pcodelift as pl  # noqa: E402

RAM_SPACE = {"space": "const", "offset": 417, "size": 4}
EAX, ECX, EDX, EBX, ESP, EBP, EIP = 0, 4, 8, 12, 16, 20, 0x284
MEM_SIZE, STACK_TOP, SENTINEL = 0x10000, 0x9000, 0xD00DFEED


def bits(value: int, size: int) -> int:
    return value % (1 << (8 * size))


def little(value: int, size: int) -> bytes:
    return bits(value, size).to_bytes(size, "little")


def signed(value: int, size: int) -> int:
    return int.from_bytes(little(value, size), "little", signed=True)


def node(space: str, offset: int, size: int = 4) -> dict:
    return {"space": space, "offset": offset, "size": size}


def const(value: int, size: int = 4) -> dict:
    return node("const", bits(value, size), size)


def reg(offset: int, size: int = 4) -> dict:
    return node("register", offset, size)


def unique(offset: int, size: int = 4) -> dict:
    return node("unique", offset, size)


def ram(offset: int, size: int = 4) -> dict:
    return node("ram", offset, size)


class Function:
    """Synthetic instructions with global op seq, matching the export schema."""

    def __init__(self, entry: int):
        self.entry = entry
        self.ops: list[dict] = []
        self.extra: dict = {}

    def insn(self, pc: int, nxt: int, *operations: tuple) -> Function:
        for mnemonic, inputs, out in operations:
            self.ops.append({"pc": pc, "next": nxt, "seq": len(self.ops),
                             "op": mnemonic, "inputs": inputs,
                             "out": [out] if out is not None else []})
        return self

    def linear(self, *operations: tuple) -> Function:
        pc = self.entry + len(self.ops)
        return self.insn(pc, pc + 1, *operations)

    def ret(self, pc: int, cleanup: int = 4) -> Function:
        return self.insn(pc, pc + 1,
                         ("LOAD", [RAM_SPACE, reg(ESP)], reg(EIP)),
                         ("INT_ADD", [reg(ESP), const(cleanup)], reg(ESP)),
                         ("RETURN", [reg(EIP)], None))

    def doc(self) -> dict:
        return {"name": f"synthetic_{self.entry:08x}", "entry": self.entry,
                "size": max(o["pc"] for o in self.ops) - self.entry + 1,
                "ops": self.ops, **self.extra}


@dataclass
class Patch:
    space: str
    offset: int
    data: bytes
    label: str = ""


def value(space: str, offset: int, number: int, size: int = 4,
          label: str = "") -> Patch:
    return Patch(space, offset, little(number, size), label)


@dataclass
class Sample:
    label: str
    entry: int
    initial: list[Patch] = field(default_factory=list)
    checks: list[Patch] = field(default_factory=list)


@dataclass
class Fixture:
    name: str
    functions: list[Function]
    samples: list[Sample]


def pair_inputs(size: int) -> list[tuple[int, int]]:
    modulus = 1 << (8 * size)
    sign = modulus // 2
    # Sparse corner cross-product plus reproducible inputs, including signs.
    edges = [0, 1, sign - 1, sign, modulus - 1]
    pairs = [(a, b) for a in edges for b in edges]
    rng = random.Random(0xD2C011 + size)
    pairs.extend((rng.randrange(modulus), rng.randrange(modulus))
                 for _ in range(24))
    return pairs


def arithmetic_fixture(size: int) -> Fixture:
    """Exercise flags/results together, both dynamic and all-const emission."""
    pairs = pair_inputs(size)
    operations = ["INT_ADD", "INT_SUB", "INT_MULT", "INT_CARRY",
                  "INT_SCARRY", "INT_SBORROW", "INT_LESS",
                  "INT_SEXT", "INT_ZEXT"]
    functions, samples = [], []
    modulus = 1 << (size * 8)
    bound = modulus // 2
    for index, (a, b) in enumerate(pairs):
        sa, sb = signed(a, size), signed(b, size)
        # Signed overflow follows mathematical range membership. Unsigned
        # carry/borrow follow integer bounds, independent of bitwise formulas.
        expected = [a + b, a - b, a * b, int(a + b >= modulus),
                    int(not -bound <= sa + sb < bound),
                    int(not -bound <= sa - sb < bound), int(a < b), sa, a]
        for folded in (False, True):
            entry = 0x1000 if not folded else 0x2000 + index * 0x100
            if folded or index == 0:
                fn = Function(entry)
                lhs = const(a, size) if folded else reg(0, size)
                rhs = const(b, size) if folded else reg(8, size)
                for i, mnemonic in enumerate(operations):
                    out_size = (1 if 3 <= i <= 6 else 8 if i >= 7 else size)
                    inputs = [lhs] if i >= 7 else [lhs, rhs]
                    fn.linear((mnemonic, inputs, reg(0x300 + 16 * i, out_size)))
                fn.linear(("RETURN", [], None))
                functions.append(fn)
            checks = []
            for i, result in enumerate(expected):
                out_size = (1 if 3 <= i <= 6 else 8 if i >= 7 else size)
                checks.append(Patch("reg", 0x300 + 16 * i,
                                    little(result, out_size) +
                                    bytes([0xA5]) * (16 - out_size), operations[i]))
            samples.append(Sample(f"{'const' if folded else 'dynamic'}_{index}"
                                  f"_a{a:x}_b{b:x}", entry,
                                  [value("reg", 0, a, size),
                                   value("reg", 8, b, size)], checks))
    return Fixture(f"arithmetic_w{size}", functions, samples)


def carry_chain_fixture(size: int) -> Fixture:
    """Two-limb addition and subtraction with flags consumed by later ops."""
    fn = Function(0x1000)
    a0, a1, b0, b1 = (reg(off, size) for off in (0x40, 0x50, 0x60, 0x70))
    addlo, addhi, sublo, subhi = (reg(off, size)
                                for off in (0x300, 0x310, 0x320, 0x330))
    c0, borrow = unique(0x18000, 1), unique(0x19000, 1)
    widec, wideb = unique(0x20000, size), unique(0x21000, size)
    fn.linear(("INT_CARRY", [a0, b0], c0),
              ("INT_ADD", [a0, b0], addlo),
              ("INT_ADD", [a1, b1], addhi),
              ("INT_ZEXT", [c0], widec),
              ("INT_ADD", [addhi, widec], addhi),
              ("INT_LESS", [a0, b0], borrow),
              ("INT_SUB", [a0, b0], sublo),
              ("INT_SUB", [a1, b1], subhi),
              ("INT_ZEXT", [borrow], wideb),
              ("INT_SUB", [subhi, wideb], subhi),
              ("COPY", [c0], reg(0x200, 1)),
              ("COPY", [borrow], reg(0x20B, 1)),
              ("RETURN", [], None))
    width = 8 * size
    mask = (1 << width) - 1
    samples = []
    for i, (a, b) in enumerate(pair_inputs(size * 2)):
        init = [value("reg", off, part, size) for off, part in
                ((0x40, a & mask), (0x50, a >> width),
                 (0x60, b & mask), (0x70, b >> width))]
        checks = [value("reg", 0x300, a + b, size, "sum_low"),
                  value("reg", 0x310, (a + b) >> width, size, "sum_high"),
                  value("reg", 0x320, a - b, size, "difference_low"),
                  value("reg", 0x330, (a - b) >> width, size, "difference_high"),
                  value("reg", 0x200, int((a & mask) + (b & mask) > mask),
                        1, "carry_consumed"),
                  value("reg", 0x20B, int((a & mask) < (b & mask)),
                        1, "borrow_consumed")]
        samples.append(Sample(f"limbs_{i}_a{a:x}_b{b:x}", fn.entry, init, checks))
    return Fixture(f"carry_chain_w{size}", [fn], samples)


def alias_fixture() -> Fixture:
    fn = Function(0x1000)
    fn.linear(("INT_ADD", [reg(0, 1), reg(1, 1)], reg(0, 1)),
              ("INT_SEXT", [reg(0, 1)], reg(8)),
              ("INT_SUB", [reg(1, 1), reg(0, 1)], reg(1, 1)),
              ("INT_SEXT", [reg(0, 2)], reg(0)),
              ("COPY", [reg(0)], unique(0x82000)),
              ("SUBPIECE", [unique(0x82000), const(1)], reg(1, 1)),
              ("INT_ADD", [reg(0, 2), const(0xF123, 2)], reg(0, 2)),
              ("RETURN", [], None))
    inputs = [0x12347F01, 0xAABB01FF, 0xDEAD8080, 0xFFFF00FF, 0, 0xFFFFFFFF]
    rng = random.Random(0xA11A5)
    inputs.extend(rng.getrandbits(32) for _ in range(32))
    samples = []
    for i, eax in enumerate(inputs):
        data = bytearray(little(eax, 4))
        data[0] = (data[0] + data[1]) % 256
        edx = int.from_bytes(data[:1], "little", signed=True)
        data[1] = (data[1] - data[0]) % 256
        data[:] = little(int.from_bytes(data[:2], "little", signed=True), 4)
        data[:2] = little(int.from_bytes(data[:2], "little") + 0xF123, 2)
        samples.append(Sample(f"alias_{i}_eax{eax:x}", fn.entry,
                              [value("reg", EAX, eax)],
                              [Patch("reg", 0, bytes(data) + bytes([0xA5]) * 4,
                                     "AL_AH_AX_EAX_and_ECX_guard"),
                               value("reg", EDX, edx, 4, "signed_AL")]))
    return Fixture("alias_pipeline", [fn], samples)


def shift_fixture(size: int) -> Fixture:
    fn = Function(0x1000)
    for i, mnemonic in enumerate(("INT_LEFT", "INT_RIGHT", "INT_SRIGHT")):
        fn.linear((mnemonic, [reg(0x40, size), reg(0x50, size)],
                   reg(0x300 + 16 * i, size)))
    fn.linear(("INT_SEXT", [reg(0x300, size)], reg(0x340, 8)),
              ("RETURN", [], None))
    width = 8 * size
    modulus = 1 << width
    values = [0, 1, modulus // 2 - 1, modulus // 2, modulus - 1]
    counts = sorted({0, 1, width - 1, width, width + 1, 255, modulus - 1})
    samples = []
    for a in values:
        for count in counts:
            left = bits(a << count, size) if count < width else 0
            right = a >> count if count < width else 0
            # Python's arithmetic shift is defined; cap enormous inputs only
            # after deciding their specified sign-filled result.
            sright = signed(a, size) >> count if count < width else \
                (-1 if signed(a, size) < 0 else 0)
            checks = [value("reg", 0x300, left, size, "logical_left"),
                      value("reg", 0x310, right, size, "logical_right"),
                      value("reg", 0x320, sright, size, "arithmetic_right"),
                      value("reg", 0x340, signed(left, size), 8, "shift_then_sext")]
            samples.append(Sample(f"shift_a{a:x}_count{count:x}", fn.entry,
                                  [value("reg", 0x40, a, size),
                                   value("reg", 0x50, count, size)], checks))
    return Fixture(f"shifts_w{size}", [fn], samples)


def memory_fixture() -> Fixture:
    fn = Function(0x1000)
    ptr = reg(ECX)
    fn.linear(("STORE", [RAM_SPACE, ptr, reg(0x40, 8)], None),
              ("INT_ADD", [ptr, const(1)], reg(EDX)),
              ("STORE", [RAM_SPACE, reg(EDX), reg(0x50, 2)], None),
              ("INT_ADD", [ptr, const(4)], reg(EDX)),
              ("STORE", [RAM_SPACE, reg(EDX), reg(0x60, 1)], None),
              ("LOAD", [RAM_SPACE, ptr], reg(0x300, 8)),
              ("INT_ADD", [ptr, const(1)], reg(EDX)),
              ("LOAD", [RAM_SPACE, reg(EDX)], reg(0x310, 4)),
              ("INT_ADD", [ptr, const(3)], reg(EDX)),
              ("LOAD", [RAM_SPACE, reg(EDX)], reg(0x320, 2)),
              ("LOAD", [RAM_SPACE, reg(EDX)], reg(0x330, 1)),
              ("COPY", [ram(0x2103, 8)], unique(0x38000, 8)),
              ("COPY", [unique(0x38000, 8)], ram(0x2105, 8)),
              ("RETURN", [], None))
    samples = []
    rng = random.Random(0x10AD5702)
    for i, address in enumerate((0x1FFD, 0x1FFF, 0x2000, 0x2001, 0x2003)):
        image = bytearray(rng.getrandbits(8) for _ in range(0x130))
        original = bytes(image)
        a, b, c = rng.getrandbits(64), rng.getrandbits(16), rng.getrandbits(8)
        base = 0x1FF0
        off = address - base
        image[off:off + 8] = little(a, 8)
        image[off + 1:off + 3] = little(b, 2)
        image[off + 4] = c
        # Snapshot semantics of a value COPY, including overlap at destination.
        src, dst = 0x2103 - base, 0x2105 - base
        image[dst:dst + 8] = bytes(image[src:src + 8])
        checks = [Patch("mem", base, bytes(image), "overlapping_stores_and_copy")]
        for output, start, size in ((0x300, off, 8), (0x310, off + 1, 4),
                                    (0x320, off + 3, 2), (0x330, off + 3, 1)):
            checks.append(Patch("reg", output, bytes(image[start:start + size]),
                                f"unaligned_load_w{size}"))
        samples.append(Sample(f"memory_{i}_ptr{address:x}", fn.entry,
                              [value("reg", ECX, address),
                               value("reg", 0x40, a, 8), value("reg", 0x50, b, 2),
                               value("reg", 0x60, c, 1), Patch("mem", base, original)],
                              checks))
    return Fixture("memory_overlap", [fn], samples)


def branch_fixture() -> Fixture:
    fn = Function(0x1000)
    fn.insn(0x1000, 0x1004,
            ("COPY", [const(0)], reg(EAX)),
            ("INT_EQUAL", [reg(ECX), const(0)], unique(0x18000, 1)),
            ("CBRANCH", [ram(0x1010), unique(0x18000, 1)], None))
    fn.insn(0x1004, 0x1008, ("INT_ADD", [reg(EAX), reg(ECX)], reg(EAX)))
    fn.insn(0x1008, 0x1010,
            ("INT_SUB", [reg(ECX), const(1)], reg(ECX)),
            ("INT_NOTEQUAL", [reg(ECX), const(0)], unique(0x19000, 1)),
            ("CBRANCH", [ram(0x1004), unique(0x19000, 1)], None))
    fn.insn(0x1010, 0x1014,
            ("CBRANCH", [ram(0x1020), reg(0x200, 1)], None))
    fn.insn(0x1014, 0x1018, ("COPY", [const(0x1111)], reg(EDX)))
    fn.insn(0x1018, 0x1020, ("BRANCH", [ram(0x1024)], None))
    fn.insn(0x1020, 0x1024, ("COPY", [const(0x2222)], reg(EDX)))
    fn.insn(0x1024, 0x1025, ("RETURN", [], None))
    # Exercise public JSON loading and sorted control-flow recovery rather
    # than relying on our builder's list order.
    fn.ops.reverse()
    samples = []
    for count in (0, 1, 2, 9, 31):
        for condition in (0, 1, 2, 255):
            samples.append(Sample(f"loop_n{count}_condition{condition}", fn.entry,
                                  [value("reg", ECX, count),
                                   value("reg", 0x200, condition, 1)],
                                  [value("reg", EAX, count * (count + 1) // 2),
                                   value("reg", ECX, 0),
                                   value("reg", EDX, 0x2222 if condition else 0x1111)]))
    return Fixture("branch_loop_diamond", [fn], samples)


def switch_fixture() -> Fixture:
    fn = Function(0x1000)
    fn.insn(0x1000, 0x1004, ("BRANCHIND", [reg(ECX)], None))
    targets = (0x1004, 0x1010, 0x1020)
    for pc, amount in zip(targets, (7, 19, 31)):
        fn.insn(pc, pc + 1, ("INT_ADD", [reg(EAX), const(amount)], reg(EAX)),
                ("RETURN", [], None))
    fn.extra["jumptables"] = [{"pc": 0x1000, "targets": list(targets),
                               "resolved": True}]
    samples = [Sample(f"switch_{pc:x}_eax{a:x}", fn.entry,
                      [value("reg", ECX, pc), value("reg", EAX, a)],
                      [value("reg", EAX, a + amount)])
               for pc, amount in zip(targets, (7, 19, 31))
               for a in (0, 0xFFFFFFF0)]
    return Fixture("switch_all_arms", [fn], samples)


def stack_fixture() -> Fixture:
    caller, middle, leaf = Function(0x1000), Function(0x2000), Function(0x3000)
    caller.insn(0x1000, 0x1004,
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), reg(EAX)], None))
    caller.insn(0x1004, 0x1009,
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), const(0x1009)], None),
                ("CALL", [ram(middle.entry)], None))
    caller.insn(0x1009, 0x100C,
                ("COPY", [reg(EIP)], reg(0x300)),
                ("COPY", [reg(ESP)], reg(0x310)))
    caller.ret(0x100C)
    middle.insn(0x2000, 0x2004,
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), reg(EBP)], None),
                ("COPY", [reg(ESP)], reg(EBP)),
                ("INT_ADD", [reg(ESP), const(8)], unique(0x28000)),
                ("LOAD", [RAM_SPACE, unique(0x28000)], reg(ECX)))
    middle.insn(0x2004, 0x2008,
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), const(0x10203040)], None),
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), reg(ECX)], None))
    middle.insn(0x2008, 0x200D,
                ("INT_SUB", [reg(ESP), const(4)], reg(ESP)),
                ("STORE", [RAM_SPACE, reg(ESP), const(0x200D)], None),
                ("CALLIND", [reg(EBX)], None))
    middle.insn(0x200D, 0x2010,
                ("COPY", [reg(EIP)], reg(0x320)),
                ("LOAD", [RAM_SPACE, reg(ESP)], reg(EBP)),
                ("INT_ADD", [reg(ESP), const(4)], reg(ESP)))
    middle.ret(0x2010, cleanup=8)
    leaf.insn(0x3000, 0x3004,
              ("COPY", [reg(ESP)], reg(0x330)),
              ("INT_ADD", [reg(ESP), const(4)], unique(0x78000)),
              ("LOAD", [RAM_SPACE, unique(0x78000)], reg(EAX)),
              ("INT_ADD", [reg(ESP), const(8)], unique(0x79000)),
              ("LOAD", [RAM_SPACE, unique(0x79000)], reg(EDX)),
              ("INT_ADD", [reg(EAX), reg(EDX)], reg(EAX)))
    leaf.ret(0x3004, cleanup=12)
    samples = []
    for arg in (0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF):
        ebp = 0xABCD0123
        stack = bytearray(bytes([0xA5]) * 40)
        base = STACK_TOP - 40
        # Byte-exact stack content includes all raw CALL pushes, parameters,
        # saved EBP and the original caller sentinel. RET never erases bytes.
        for address, number in ((STACK_TOP - 4, SENTINEL),
                                (STACK_TOP - 8, arg), (STACK_TOP - 12, 0x1009),
                                (STACK_TOP - 16, ebp),
                                (STACK_TOP - 20, 0x10203040),
                                (STACK_TOP - 24, arg), (STACK_TOP - 28, 0x200D)):
            stack[address - base:address - base + 4] = little(number, 4)
        samples.append(Sample(f"stack_arg{arg:x}", caller.entry,
                              [value("reg", EAX, arg), value("reg", EBX, leaf.entry),
                               value("reg", EBP, ebp),
                               value("reg", ESP, STACK_TOP - 4),
                               value("mem", STACK_TOP - 4, SENTINEL)],
                              [value("reg", EAX, arg + 0x10203040, label="result"),
                               value("reg", EBP, ebp, label="saved_EBP"),
                               value("reg", ESP, STACK_TOP, label="final_ESP"),
                               value("reg", EIP, SENTINEL, label="final_EIP"),
                               value("reg", 0x300, 0x1009, label="caller_resume_EIP"),
                               value("reg", 0x310, STACK_TOP - 4, label="caller_ESP"),
                               value("reg", 0x320, 0x200D, label="middle_resume_EIP"),
                               value("reg", 0x330, STACK_TOP - 28, label="leaf_ESP"),
                               Patch("mem", base, bytes(stack), "stack_bytes")]))
    return Fixture("nested_stack", [caller, middle, leaf], samples)


def fixtures() -> list[Fixture]:
    return ([arithmetic_fixture(size) for size in (1, 2, 4, 8)] +
            [carry_chain_fixture(size) for size in (1, 2, 4)] +
            [alias_fixture()] + [shift_fixture(size) for size in (1, 2, 4, 8)] +
            [memory_fixture(), branch_fixture(), switch_fixture(), stack_fixture()])


def array(data: bytes) -> str:
    return "{" + ",".join(f"0x{byte:02x}" for byte in data) + "}"


HARNESS = r'''
#include "d2r/cpu.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
static jmp_buf escape;
static const char *current_sample;
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    printf("TRAP %s pc=%08x %s\n", current_sample, pc, what);
    longjmp(escape, 1);
}
static void memory_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    printf("MEMORY-TRAP %s pc=%08x addr=%08x width=%u %s\n",
           current_sample, info->pc, info->addr, info->width, info->what);
    longjmp(escape, 1);
}
static int verify(const uint8_t *got, const uint8_t *want, size_t size,
                  const char *label) {
    for (size_t i = 0; i < size; ++i) {
        if (got[i] != want[i]) {
            printf("MISMATCH %s %s byte=%zu expected=%02x actual=%02x\n",
                   current_sample, label, i, want[i], got[i]);
            return 1;
        }
    }
    return 0;
}
'''


def harness(fixture: Fixture) -> str:
    out = [HARNESS]
    for fn in fixture.functions:
        out.append(f"void {pl.Module.cname_of(fn.entry)}(d2r_cpu *c);")
    for i, sample in enumerate(fixture.samples):
        out.append(f"static int sample_{i}(void) {{")
        # CPU is static because longjmp renders changed automatic objects
        # indeterminate. Counters are initialized only after setjmp returns.
        out.extend(["    static d2r_cpu cpu;", "    memset(&cpu, 0, sizeof cpu);",
                    "    memset(cpu.reg, 0xA5, sizeof cpu.reg);",
                    f"    cpu.mem = d2r_mem_create({MEM_SIZE}u);",
                    "    if (!cpu.mem) return 1;",
                    f"    uint8_t *mem = d2r_mem_host_ptr(cpu.mem, 0, {MEM_SIZE}u);",
                    "    if (!mem) { d2r_mem_destroy(cpu.mem); return 1; }",
                    f"    memset(mem, 0xA5, {MEM_SIZE}u);",
                    f"    current_sample = {json.dumps(sample.label)};",
                    "    d2r_mem_set_trap(cpu.mem, memory_trap, NULL);"])
        for j, patch in enumerate(sample.initial):
            out.append(f"    static const uint8_t initial_{j}[] = {array(patch.data)};")
            dst = "cpu.reg" if patch.space == "reg" else "mem"
            out.append(f"    memcpy({dst} + {patch.offset}, initial_{j}, "
                       f"sizeof initial_{j});")
        out.extend(["    if (setjmp(escape)) { d2r_mem_destroy(cpu.mem); return 1; }",
                    f"    {pl.Module.cname_of(sample.entry)}(&cpu);",
                    "    int failures = 0;"])
        for j, check in enumerate(sample.checks):
            out.append(f"    static const uint8_t expected_{j}[] = {array(check.data)};")
            src = "cpu.reg" if check.space == "reg" else "mem"
            label = check.label or f"{check.space}[{check.offset:#x}]"
            out.append(f"    failures += verify({src} + {check.offset}, expected_{j}, "
                       f"sizeof expected_{j}, {json.dumps(label)});")
        out.extend(["    d2r_mem_destroy(cpu.mem);", "    return failures;", "}"])
    out.extend(["int main(void) {", "    d2r_cpu_set_trap(cpu_trap, NULL);",
                "    d2r_set_targets(g_d2r_targets, g_d2r_target_count);",
                "    int failed_samples = 0;"])
    for i in range(len(fixture.samples)):
        out.append(f"    failed_samples += sample_{i}() != 0;")
    out.extend([f'    printf("samples={len(fixture.samples)} failed=%d\\n", failed_samples);',
                "    return failed_samples ? 1 : 0;", "}"])
    return "\n".join(out) + "\n"


def source_hashes() -> dict[str, str]:
    files = ("tools/recomp/pcodelift.py", "runtime/include/d2r/cpu.h",
             "runtime/src/cpu.c", "runtime/include/d2r/address_space.h",
             "runtime/src/address_space.c")
    return {name: hashlib.sha256((ROOT / name).read_bytes()).hexdigest()
            for name in files}


def command(argv: list[str], directory: Path, name: str,
            timeout: int = 60) -> subprocess.CompletedProcess:
    directory.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ, UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    proc = subprocess.run(argv, cwd=ROOT, capture_output=True, text=True,
                          timeout=timeout, env=environment)
    (directory / f"{name}.json").write_text(json.dumps(
        {"argv": argv, "returncode": proc.returncode, "stdout": proc.stdout,
         "stderr": proc.stderr}, indent=2) + "\n", encoding="utf-8")
    return proc


def compiler() -> list[str]:
    candidates = [shlex.split(os.environ["CC"])] if os.environ.get("CC") else []
    candidates += [[name] for name in ("cc", "gcc", "clang")]
    for candidate in candidates:
        if candidate and shutil.which(candidate[0]):
            return candidate
    raise RuntimeError("no C compiler found")


def flags(opt: str, sanitize: bool) -> list[str]:
    return (["-std=c11", opt, "-g", "-Wall", "-Wextra", "-Werror",
             "-fno-strict-aliasing", f"-I{ROOT / 'runtime/include'}"] +
            (["-fsanitize=undefined", "-fno-sanitize-recover=all"] if sanitize else []))


def sanitizer_probe(cc: list[str]) -> tuple[bool, str]:
    directory = OUTPUT / "ubsan_probe"
    directory.mkdir(parents=True, exist_ok=True)
    source, exe = directory / "probe.c", directory / "probe"
    source.write_text("int main(void) { return 0; }\n", encoding="utf-8")
    result = command(cc + flags("-O1", True) + [str(source), "-o", str(exe)],
                     directory, "compile")
    if result.returncode:
        return False, result.stderr.strip()
    result = command([str(exe)], directory, "run")
    return result.returncode == 0, result.stderr.strip()


def runtime_objects(cc: list[str], opt: str, sanitize: bool,
                    directory: Path) -> list[str]:
    objects = []
    for name in ("cpu", "address_space"):
        obj = directory / f"{name}.o"
        argv = cc + flags(opt, sanitize) + ["-c", str(ROOT / f"runtime/src/{name}.c"),
                                          "-o", str(obj)]
        result = command(argv, directory, f"compile_{name}")
        if result.returncode or result.stderr.strip():
            raise RuntimeError(f"runtime compile failed: {shlex.join(argv)}\n"
                               f"{result.stdout}{result.stderr}")
        objects.append(str(obj))
    return objects


def run_fixture(fixture: Fixture, cc: list[str], opt: str, sanitize: bool,
                objects: list[str], directory: Path) -> dict:
    directory.mkdir(parents=True, exist_ok=True)
    document = {"binary": "independently_authored_synthetic",
                "language_id": "x86:LE:32:default", "spaces": {"417": "ram"},
                "functions": [fn.doc() for fn in fixture.functions]}
    fixture_path = directory / "fixture.json"
    fixture_path.write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8")
    (directory / "expectations.json").write_text(json.dumps([
        {"label": sample.label, "entry": sample.entry,
         "initial": [{**vars(p), "data": p.data.hex()} for p in sample.initial],
         "checks": [{**vars(p), "data": p.data.hex()} for p in sample.checks]}
        for sample in fixture.samples], indent=2) + "\n", encoding="utf-8")
    # Public input loader and emitter, also used by production CLI.
    module = pl.load_module(str(fixture_path))
    selected = set(module.functions)
    lifted = {entry: pl.FuncLifter(fn, module, selected)
              for entry, fn in module.functions.items()}
    source = pl.emit_tu(module, selected, lifted)
    (directory / "lifted.c").write_text(source, encoding="utf-8")
    (directory / "targets.c").write_text(pl.emit_targets_tu(module, selected),
                                         encoding="utf-8")
    (directory / "main.c").write_text(harness(fixture), encoding="utf-8")
    traps = {f"{entry:#x}": dict(lifter.trapped) for entry, lifter in lifted.items()
             if lifter.trapped}
    hooks = sum(lifter.hooked for lifter in lifted.values())
    info = {"name": fixture.name, "samples": len(fixture.samples),
            "static_traps": traps, "hooks": hooks}
    exe = directory / "regression"
    argv = cc + flags(opt, sanitize) + [str(directory / name)
                                      for name in ("lifted.c", "targets.c", "main.c")]
    result = command(argv + objects + ["-lm", "-o", str(exe)], directory, "compile")
    if result.returncode or result.stderr.strip():
        return {**info, "status": "compile-error", "detail": result.stdout + result.stderr}
    result = command([str(exe)], directory, "run", timeout=20)
    if traps or hooks:
        status = "coverage-gap"
    elif result.returncode or result.stderr.strip():
        status = "semantic-fail" if "MISMATCH" in result.stdout else "runtime-fail"
    else:
        status = "pass"
    return {**info, "status": status, "returncode": result.returncode,
            "detail": result.stdout + result.stderr}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--case", action="append", help="exact fixture name; repeatable")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--ubsan", choices=("auto", "on", "off"), default="auto")
    parser.add_argument("--negative-control", action="store_true",
                        help="mutate synthetic INT_SEXT to INT_ZEXT; require rejection")
    args = parser.parse_args(argv)
    cases = fixtures()
    if args.list:
        for fixture in cases:
            print(f"{fixture.name}: {len(fixture.samples)} native samples")
        return 0
    if args.case:
        unknown = set(args.case) - {f.name for f in cases}
        if unknown:
            parser.error("unknown fixture(s): " + ", ".join(sorted(unknown)))
        cases = [f for f in cases if f.name in args.case]
    if args.negative_control:
        if args.case:
            parser.error("--negative-control selects alias_pipeline; omit --case")
        cases = [copy.deepcopy(alias_fixture())]
        cases[0].name = "negative_control_sext_to_zext"
        for fn in cases[0].functions:
            for operation in fn.ops:
                if operation["op"] == "INT_SEXT":
                    operation["op"] = "INT_ZEXT"
    OUTPUT.mkdir(parents=True, exist_ok=True)
    report = {"source_hashes_before": source_hashes(), "results": []}
    exit_status = 0
    try:
        if report["source_hashes_before"]["tools/recomp/pcodelift.py"] != LIFTER_HASH_AT_IMPORT:
            raise RuntimeError("lifter changed between import and verification; rerun")
        cc = compiler()
        use_ubsan, reason = sanitizer_probe(cc) if args.ubsan != "off" else (False, "disabled")
        if args.ubsan == "on" and not use_ubsan:
            raise RuntimeError("UBSan required but unavailable: " + reason)
        print(f"compiler: {shlex.join(cc)}")
        print(f"UBSan: {'enabled at -O1' if use_ubsan else 'SKIP: ' + reason}")
        report["compiler"] = cc
        report["ubsan"] = use_ubsan
        for opt, sanitize in (("-O0", False), ("-O1", use_ubsan)):
            mode = opt[1:] + ("_ubsan" if sanitize else "")
            directory = OUTPUT / mode
            objects = runtime_objects(cc, opt, sanitize, directory)
            for fixture in cases:
                result = run_fixture(fixture, cc, opt, sanitize, objects,
                                     directory / fixture.name)
                result["mode"] = mode
                report["results"].append(result)
                detected = (args.negative_control and result["status"] == "semantic-fail"
                            and "MISMATCH" in result["detail"])
                ok = detected if args.negative_control else result["status"] == "pass"
                prefix = "PASS negative-control" if detected else "PASS" if ok else "FAIL"
                print(f"{prefix} {mode} {fixture.name}: {result['samples']} samples "
                      f"[{result['status']}]")
                if not ok:
                    for line in result["detail"].splitlines()[:12]:
                        print("  " + line)
                    exit_status = 1
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired, pl.LiftError) as exc:
        report["driver_error"] = str(exc)
        print(f"DRIVER-ERROR: {exc}")
        exit_status = 2
    report["source_hashes_after"] = source_hashes()
    changed = [name for name, digest in report["source_hashes_before"].items()
               if report["source_hashes_after"][name] != digest]
    if changed:
        print("SOURCE-CHANGED: " + ", ".join(changed) + "; rerun against stable sources")
        report["source_changed"] = changed
        exit_status = 2
    report_name = "negative-control-report.json" if args.negative_control else "report.json"
    (OUTPUT / report_name).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    total_samples = sum(result["samples"] for result in report["results"])
    print(f"regressions: {len(report['results'])} fixture/mode results, "
          f"{total_samples} native samples; exit={exit_status}")
    print(f"report: {OUTPUT.relative_to(ROOT) / report_name}")
    return exit_status


if __name__ == "__main__":
    raise SystemExit(main())
