#!/usr/bin/env python3
"""repros.py — minimal synthetic P-code repros for the difftest triage.

Every root cause found by the differential tester (DIFFTEST.md, "Triage") is
pinned here as a tiny hand-written raw-P-code function — same JSON schema as
tools/ghidra/export_pcode_jsonl.py, synthetic addresses, no game bytes. Each
repro is lifted by the CURRENT tools/recomp/pcodelift.py, compiled against the
real runtime (cpu.c with d2r_dispatch/d2r_call_extern renamed so transfers
out of the function can be observed), run, and checked against the expected
architectural result derived from the P-code spec.

    python3 tools/recomp/difftest/repros.py            # all
    python3 tools/recomp/difftest/repros.py DT-001a DT-002 -v   # some, show C

Exit status is 0 only when every repro passes, so the lifter owner can use
it as an acceptance test. Python stdlib only.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))

import pcodelift as pl                                      # noqa: E402
from paths import destination                              # noqa: E402

SP = {"space": "const", "offset": 0x1A1, "size": 4}        # LOAD/STORE space id
REGS = {"EAX": (0, 4), "ECX": (4, 4), "EDX": (8, 4), "EBX": (12, 4),
        "ESP": (16, 4), "CL": (4, 1), "EIP": (0x284, 4), "ZF": (0x206, 1),
        "FPUStatusWord": (0x10A2, 2), "FPUInstructionPointer": (0x10AC, 4),
        "ST0": (0x1100, 10), "XMM0": (0x1200, 16), "ESI": (0x18, 4),
        "CF": (0x200, 1), "AF": (0x204, 1), "OF": (0x20B, 1), "IF": (0x209, 1),
        "eflags": (0x280, 4)}
REGS.update({f"ST{i}": (0x1100 + 16 * i, 10) for i in range(8)})
STACK_TOP = 0x9000
RET_SENTINEL = 0xDEAD0000


def r(name):
    off, size = REGS[name]
    return {"space": "register", "offset": off, "size": size, "reg": name}


def c(v, size=4):
    return {"space": "const", "offset": v & ((1 << (8 * size)) - 1), "size": size}


def u(off, size=4):
    return {"space": "unique", "offset": off, "size": size}


def ram(a, size=4):
    return {"space": "ram", "offset": a, "size": size}


class Fn:
    """Builder: instructions in order, ops numbered globally (`seq`)."""

    def __init__(self, entry):
        self.entry = entry
        self.ops = []
        self.extra = {}
        self.code = {}          # va -> bytes the lifter may read (code_reader)

    def read(self, va, n):
        for a, b in self.code.items():
            if a <= va and va + n <= a + len(b):
                return b[va - a:va - a + n]
        return None

    def insn(self, pc, nxt, *ops):
        for op, ins, out in ops:
            self.ops.append({"pc": pc, "next": nxt, "seq": len(self.ops),
                             "op": op, "inputs": ins,
                             "out": [out] if out else []})
        return self

    def ret(self, pc):
        # raw x86 `ret`: EIP = [ESP]; ESP += 4; RETURN EIP
        return self.insn(pc, pc + 1,
                         ("LOAD", [SP, r("ESP")], r("EIP")),
                         ("INT_ADD", [r("ESP"), c(4)], r("ESP")),
                         ("RETURN", [r("EIP")], None))

    def doc(self):
        d = {"name": f"repro_{self.entry:x}", "entry": self.entry,
             "size": 0x40, "ops": self.ops, "calls": []}
        d.update(self.extra)
        return d


# ---------------------------------------------------------------------------
# the repros: (id, title, function, initial regs, expectation)
#   ids match docs/reversing/DIFFTEST.md ("Open lifter bugs" DT-xxx; REG-xxx
#   are regression guards for fixed ones).
#   expectation: {"regs": {...}} and/or {"transfer": addr} (a dispatch /
#   call_extern to that address must happen) and/or {"transfer_seq": [...]}
#   and/or {"no_transfer": True}; a trap always fails the repro.
# ---------------------------------------------------------------------------

def repros():
    out = []

    # DT-001: const-space (p-code-relative) branch target = op index + offset
    # (Ghidra: the constant is relative to the branch op itself).
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("COPY", [c(0)], u(0x10)),                 # idx 0
                        ("CBRANCH", [c(2), c(1, 1)], None),        # idx 1 -> idx 3
                        ("COPY", [c(0xBAD)], r("EAX")),            # idx 2 (skipped)
                        ("COPY", [c(0x600D)], r("EBX"))).ret(0x1002)  # idx 3
    out.append(("DT-001a", "relative CBRANCH #2 at op 1 must land on op 3 "
                "(index + offset), not op 4", f, {},
                {"regs": {"EAX": 0, "EBX": 0x600D}}))

    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("COPY", [c(3)], r("ECX")),                       # idx 0
                        ("INT_ADD", [r("EAX"), c(1)], r("EAX")),          # idx 1
                        ("INT_SUB", [r("ECX"), c(1)], r("ECX")),          # idx 2
                        ("INT_NOTEQUAL", [r("ECX"), c(0)], u(0x10, 1)),   # idx 3
                        ("CBRANCH", [c(-3), u(0x10, 1)], None)            # -> idx 1
                        ).ret(0x1002)
    out.append(("DT-001b", "relative CBRANCH #0xfffffffd must loop back 3 ops "
                "(sign-extended const)", f, {}, {"regs": {"EAX": 3, "ECX": 0}}))

    # if/else inside one instruction (the cmpxchg8b / bsf / cpuid shape):
    # `if (c) goto L; A; B; goto end; L: C; end:` — `end` is one past the
    # last op = the next instruction.
    f = Fn(0x1000).insn(0x1000, 0x1003,
                        ("INT_EQUAL", [r("ECX"), c(0)], u(0x10, 1)),      # 0
                        ("CBRANCH", [c(4), u(0x10, 1)], None),            # 1 -> 5
                        ("COPY", [c(0xA)], r("EAX")),                     # 2
                        ("COPY", [c(0xB)], r("EBX")),                     # 3
                        ("BRANCH", [c(2)], None),                         # 4 -> 6 = next insn
                        ("COPY", [c(0xC)], r("EAX")),                     # 5
                        ).insn(0x1003, 0x1005,
                               ("INT_ADD", [r("EDX"), c(1)], r("EDX"))
                               ).ret(0x1005)
    out.append(("DT-001c", "relative if/else in one instruction: taken arm "
                "is op 5, `goto end` (one past the last op) is the next "
                "instruction", f, {"ECX": 0, "EBX": 7},
                {"regs": {"EAX": 0xC, "EBX": 7, "EDX": 1}}))

    # DT-002: the entry is not the lowest address of the body.
    f = Fn(0x1010)
    f.insn(0x1000, 0x1003, ("COPY", [c(0x1111)], r("EAX")))
    f.ret(0x1003)
    f.insn(0x1010, 0x1015, ("COPY", [c(0x2222)], r("EAX"))
           ).insn(0x1015, 0x1017, ("BRANCH", [ram(0x1003)], None))
    out.append(("DT-002", "entry 0x1010 above a chunk at 0x1000: execution "
                "must start at the entry", f, {}, {"regs": {"EAX": 0x2222}}))

    # DT-003: an instruction whose fall-through successor is not in the
    # body (Ghidra split the function / the body ends mid-flow). The lifted
    # code must transfer to `next`, not run the next listed instruction.
    f = Fn(0x1000).insn(0x1000, 0x1002, ("BRANCH", [ram(0x1008)], None)
                        ).ret(0x1002).insn(0x1008, 0x100B,
                                           ("COPY", [c(1)], r("EAX")))
    out.append(("DT-003a", "fall-through past the body: last insn @0x1008 "
                "(next 0x100b, beyond the body) must transfer to 0x100b", f,
                {}, {"transfer": 0x100B}))

    f = Fn(0x1000).insn(0x1000, 0x1005,
                        ("INT_SUB", [r("ESP"), c(4)], r("ESP")),
                        ("STORE", [SP, r("ESP"), c(0x1005)], None),
                        ("CALL", [ram(0x2000)], None))
    out.append(("DT-003b", "body ends in CALL (noreturn guess): if the call "
                "returns, control must go to 0x1005, not fall off the C "
                "function", f, {}, {"transfer_seq": [0x2000, 0x1005]}))

    # guard against over-correcting: a 1-byte NOP hole Ghidra left out of
    # the body (250 Game.exe functions) is executed, not an exit
    f = Fn(0x1000).insn(0x1000, 0x1002, ("COPY", [c(1)], r("EAX"))
                        ).insn(0x1003, 0x1005, ("COPY", [c(2)], r("EBX"))
                               ).ret(0x1005)
    f.code = {0x1002: b"\x90"}
    out.append(("DT-003c", "interior hole 0x1002 holding a NOP (needs the "
                "image bytes): fall through to 0x1003, no transfer", f, {},
                {"regs": {"EAX": 1, "EBX": 2}, "no_transfer": True}))

    # DT-004: x87 / SSE registers live above reg-space 0x1000.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("COPY", [c(0x3800, 2)], r("FPUStatusWord")),
                        ("COPY", [r("FPUStatusWord")], u(0x10, 2)),
                        ("INT_ZEXT", [u(0x10, 2)], r("EAX")),
                        ("COPY", [c(0x1234, 4)], r("FPUInstructionPointer"))
                        ).ret(0x1002)
    out.append(("DT-004", "FPUStatusWord (0x10a2) round-trip, "
                "FPUInstructionPointer (0x10ac) write: register file must "
                "cover x87 (0x1090-0x11ff) and XMM (0x1200+)", f, {},
                {"regs": {"EAX": 0x3800}}))

    # DT-005: shift count operand narrower/wider than the shifted value.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("INT_AND", [r("CL"), c(0x1F, 1)], u(0x10, 1)),
                        ("INT_LEFT", [r("EAX"), u(0x10, 1)], r("EAX"))
                        ).insn(0x1002, 0x1004,
                               ("INT_ZEXT", [r("EDX")], u(0x20, 8)),
                               ("INT_LEFT", [u(0x20, 8), c(0x20)], u(0x28, 8)),
                               ("SUBPIECE", [u(0x28, 8), c(4)], r("EBX")),
                               ("INT_SRIGHT", [r("EDX"), r("CL")], r("EDX"))
                               ).insn(0x1004, 0x1006,
                                      ("INT_LEFT", [c(1, 1), c(3)], u(0x30, 1)),
                                      ("INT_ZEXT", [u(0x30, 1)], r("ESI"))
                                      ).ret(0x1006)
    out.append(("DT-005", "INT_LEFT/INT_SRIGHT with a 1-byte count, an "
                "8-byte value by a 4-byte const (div/idiv) and a 1-byte value "
                "by a 4-byte count (bts)", f,
                {"EAX": 1, "ECX": 4, "EDX": 0x80000000},
                {"regs": {"EAX": 16, "EBX": 0x80000000, "EDX": 0xF8000000,
                          "ESI": 8}}))

    # DT-006: LOCK/UNLOCK userops (xchg mem / lock prefix) are no-ops for
    # a single thread (or a global lock), never a trap.
    f = Fn(0x1000).insn(0x1000, 0x1003,
                        ("CALLOTHER", [c(17)], None),
                        ("COPY", [c(7)], r("EAX")),
                        ("CALLOTHER", [c(18)], None)).ret(0x1003)
    out.append(("DT-006", "CALLOTHER 17/18 (LOCK/UNLOCK) around an xchg must "
                "not trap (ids only: the dump has no userop table)", f, {},
                {"regs": {"EAX": 7}}))

    # DT-007: pushfd packs the flag bytes into `eflags` (0x280) and stores
    # it; Ghidra's pack never sets reserved bit 1, which the CPU always
    # pushes as 1 (Win32 user mode: also IF=1 -> 0x202 baseline).
    f = Fn(0x1000).insn(0x1000, 0x1001,
                        ("INT_ZEXT", [r("CF")], u(0x10)),
                        ("INT_ZEXT", [r("IF")], u(0x14)),
                        ("INT_MULT", [c(0x200), u(0x14)], u(0x18)),
                        ("INT_OR", [u(0x10), u(0x18)], r("eflags")),
                        ("INT_SUB", [r("ESP"), c(4)], r("ESP")),
                        ("STORE", [SP, r("ESP"), r("eflags")], None)
                        ).insn(0x1001, 0x1002,
                               ("LOAD", [SP, r("ESP")], r("EAX")),
                               ("INT_ADD", [r("ESP"), c(4)], r("ESP"))
                               ).ret(0x1002)
    out.append(("DT-007", "pushfd with CF=1, IF=1 must push 0x203 "
                "(reserved bit 1 set)", f, {"CF": 1, "IF": 1},
                {"regs": {"EAX": 0x203}}))

    # DT-008: x87 80-bit values: FLOAT2FLOAT 8->10->8 round trip + a
    # 10-byte FLOAT_MULT.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("FLOAT2FLOAT", [c(0x3FF8000000000000, 8)], r("ST0")),
                        ("FLOAT_MULT", [r("ST0"), r("ST0")], r("ST0")),
                        ("FLOAT2FLOAT", [r("ST0")], u(0x20, 8)),
                        ("SUBPIECE", [u(0x20, 8), c(0)], r("EAX")),
                        ("SUBPIECE", [u(0x20, 8), c(4)], r("EDX"))
                        ).ret(0x1002)
    out.append(("DT-008", "x87: double 1.5 -> ST0 (10 bytes), ST0*ST0, "
                "back to double = 2.25", f, {},
                {"regs": {"EAX": 0, "EDX": 0x40020000}}))

    # DT-009: host-dependent userops must be implemented (runtime hooks),
    # not trap: rdtsc (76) -> 8-byte value; cpuid_basic_info (46) -> a
    # pointer to {EAX, EBX, EDX, ECX} the p-code LOADs from.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("CALLOTHER", [c(76)], u(0x10, 8)),
                        ("SUBPIECE", [u(0x10, 8), c(0)], r("ESI"))
                        ).insn(0x1002, 0x1004,
                               ("CALLOTHER", [c(46), r("EAX")], u(0x20)),
                               ("LOAD", [SP, u(0x20)], r("EAX")),
                               ("INT_ADD", [u(0x20), c(4)], u(0x24)),
                               ("LOAD", [SP, u(0x24)], r("EBX"))
                               ).ret(0x1004)
    out.append(("DT-009", "CALLOTHER rdtsc / cpuid_basic_info(EAX=0) must "
                "not trap; leaf 0 reports a highest leaf >= 1", f, {"EAX": 0},
                {"no_trap": True, "regs_nonzero": ["EAX", "EBX"]}))

    # DT-010: Ghidra's x87 p-code keeps ST0..ST7 as fixed registers and a
    # push is a rotation (tmp=ST7; ST7=ST6 ... ST1=ST0; ST0=tmp; ST0=v); it
    # never updates TOP (FPUStatusWord bits 11-13), which fnstsw/fstsw
    # expose: after one push from the empty stack TOP = 7 -> 0x3800.
    rot = [("COPY", [r("ST7")], u(0x40, 10))]
    for i in range(7, 0, -1):
        rot.append(("COPY", [r(f"ST{i - 1}")], r(f"ST{i}")))
    rot += [("COPY", [u(0x40, 10)], r("ST0")),
            ("FLOAT2FLOAT", [c(0x3FF0000000000000, 8)], r("ST0"))]
    f = Fn(0x1000).insn(0x1000, 0x1002, *rot).insn(
        0x1002, 0x1004,
        ("COPY", [r("FPUStatusWord")], u(0x50, 2)),
        ("INT_ZEXT", [u(0x50, 2)], r("EAX"))).ret(0x1004)
    out.append(("DT-010", "fld (rotation push) then fnstsw ax: TOP must "
                "read 7 (AX & 0x3800 == 0x3800)", f, {},
                {"regs": {"EAX": 0x3800}}))

    # DT-011: an FP op that creates a NaN from non-NaN inputs yields the x86
    # "real indefinite" QNaN, which is NEGATIVE (float 0xFFC00000, double
    # 0xFFF8000000000000). arm64 hosts (the macOS/iOS target) produce the
    # positive default NaN, so the lifted C must fix the sign itself.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("FLOAT_DIV", [c(0, 4), c(0, 4)], u(0x10, 4)),
                        ("COPY", [u(0x10, 4)], r("EAX")),
                        ("FLOAT_SUB", [c(0x7FF0000000000000, 8),
                                       c(0x7FF0000000000000, 8)], u(0x20, 8)),
                        ("SUBPIECE", [u(0x20, 8), c(4)], r("EDX"))
                        ).ret(0x1002)
    out.append(("DT-011", "0.0f/0.0f and inf-inf must give the x86 "
                "indefinite NaN 0xFFC00000 / 0xFFF80000_00000000", f, {},
                {"regs": {"EAX": 0xFFC00000, "EDX": 0xFFF80000}}))

    # DT-012: Ghidra's x86 SLEIGH never writes AF. The CPU sets it on
    # add/adc/sub/sbb/cmp/inc/dec/neg to bit 4 of (a ^ b ^ result); pushfd
    # and lahf (and daa/das/aaa/aas) expose it. 8 + 8: carry out of bit 3.
    f = Fn(0x1000).insn(0x1000, 0x1003,
                        ("INT_CARRY", [r("EAX"), c(8)], r("CF")),
                        ("INT_SCARRY", [r("EAX"), c(8)], r("OF")),
                        ("INT_ADD", [r("EAX"), c(8)], r("EAX"))
                        ).insn(0x1003, 0x1005,
                               ("INT_ZEXT", [r("AF")], r("EBX"))
                               ).ret(0x1005)
    out.append(("DT-012", "add eax, 8 with EAX=8 must set AF (EBX = zext AF "
                "= 1); seeded AF=0", f, {"EAX": 8, "AF": 0},
                {"regs": {"EAX": 16, "EBX": 1}}))

    # REG-001 (fixed during the first difftest session): JSONL jumptables
    # entries carry int pcs.
    f = Fn(0x1000).insn(0x1000, 0x1002,
                        ("BRANCHIND", [r("ECX")], None)
                        ).insn(0x1002, 0x1004, ("COPY", [c(5)], r("EAX"))
                               ).ret(0x1004)
    f.extra["jumptables"] = [{"pc": 0x1000, "targets": [0x1002],
                              "resolved": True}]
    out.append(("REG-001", "BRANCHIND with JSONL jumptables [{pc:int,...}] "
                "lifts to a switch", f, {"ECX": 0x1002}, {"regs": {"EAX": 5}}))

    # REG-002: int3 is CALLOTHER swi(3) followed by a RETURN in the p-code;
    # the lifted code must stop loudly there (the harness pairs it with the
    # CPU's #BP), never run the RETURN.
    f = Fn(0x1000).insn(0x1000, 0x1001,
                        ("CALLOTHER", [c(16), c(3, 1)], None),
                        ("RETURN", [c(0)], None))
    out.append(("REG-002", "int3 (CALLOTHER swi + RETURN) must trap", f, {},
                {"trap": True}))
    return out


MAIN_C = r"""
#define _POSIX_C_SOURCE 200809L
#include "d2r/cpu.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
void ENTRY_FN(d2r_cpu *c);
static sigjmp_buf jb;
static int in_run;
static void ctrap(const char *w, uint32_t pc, void *u) {
    (void)u; printf("TRAP %08x %s\n", pc, w); if (in_run) siglongjmp(jb, 1);
}
static void mtrap(const d2r_trap_info *t, void *u) {
    (void)u; printf("TRAP %08x memory %08x\n", t->pc, t->addr);
    if (in_run) siglongjmp(jb, 1);
}
static void xfer(d2r_cpu *c, uint32_t target) {
    printf("XFER %08x\n", target);
    /* behave like a stub callee: pop the return address */
    uint32_t esp = (uint32_t)d2r_reg_get(c, 0x10u, 4u);
    d2r_reg_put(c, 0x284u, 4u, d2r_load(c->mem, esp, 4u, 0));
    d2r_reg_put(c, 0x10u, 4u, esp + 4u);
}
void d2r_dispatch(d2r_cpu *c, uint32_t t, uint32_t pc) { (void)pc; xfer(c, t); }
void d2r_call_extern(d2r_cpu *c, uint32_t t, uint32_t pc) { (void)pc; xfer(c, t); }
int main(void) {
    static d2r_cpu cpu;
    cpu.mem = d2r_mem_reserve();
    if (!cpu.mem || d2r_mem_map(cpu.mem, 0x8000u, 0x2000u,
                                D2R_PROT_READ | D2R_PROT_WRITE)) return 3;
    d2r_cpu_set_trap(ctrap, NULL);
    d2r_mem_set_trap(cpu.mem, mtrap, NULL);
    INIT_REGS
    d2r_store(cpu.mem, STACK_TOP - 4u, 4u, RET_SENTINEL, 0);
    d2r_reg_put(&cpu, 0x10u, 4u, STACK_TOP - 4u);
    if (sigsetjmp(jb, 1) == 0) { in_run = 1; ENTRY_FN(&cpu); }
    in_run = 0;
    printf("REGS");
    for (uint32_t i = 0; i < 8; i++)
        printf(" %08x", (uint32_t)d2r_reg_get(&cpu, 4u * i, 4u));
    printf("\n");
    return 0;
}
"""

GPR_ORDER = ["EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI"]


def run_one(rid, title, fn, init, expect, workdir: Path, verbose: bool):
    mod = pl.Module()
    mod.binary = "repro"
    mod.language_id = "x86:LE:32:default"
    doc = fn.doc()
    for k, v in (doc.get("userops") or {}).items():
        mod.userops[int(k)] = v
    mod.functions[fn.entry] = doc
    mod.code_reader = fn.read
    try:
        lf = pl.FuncLifter(doc, mod, {fn.entry})
        text = pl.emit_tu(mod, {fn.entry}, {fn.entry: lf})
    except Exception as exc:                                # noqa: BLE001
        return False, f"lift raised {type(exc).__name__}: {exc}", ""
    wd = destination(workdir / rid)
    wd.mkdir(parents=True, exist_ok=True)
    destination(wd / "lifted.c").write_text(text)
    init_c = "\n    ".join(
        f"d2r_reg_put(&cpu, {REGS[n][0]}u, {REGS[n][1]}u, {v:#x}u);"
        for n, v in init.items())
    main = (MAIN_C.replace("ENTRY_FN", pl.Module.cname_of(fn.entry))
            .replace("INIT_REGS", init_c)
            .replace("STACK_TOP", f"{STACK_TOP:#x}u")
            .replace("RET_SENTINEL", f"{RET_SENTINEL:#x}u"))
    destination(wd / "main.c").write_text(main)
    cc = shutil.which("cc") or shutil.which("gcc") or "clang"
    inc = ROOT / "runtime" / "include"
    for name in ("cpu.o", "repro"):
        destination(wd / name)
    cmd = [cc, "-std=c11", "-O1", "-w", "-fno-strict-aliasing", f"-I{inc}",
           "-Dd2r_dispatch=d2r_dispatch__orig",
           "-Dd2r_call_extern=d2r_call_extern__orig",
           "-c", str(ROOT / "runtime/src/cpu.c"), "-o", str(wd / "cpu.o")]
    p = subprocess.run(cmd, capture_output=True, text=True,
                       env={**os.environ, "TMPDIR": str(wd)})
    if p.returncode:
        return False, "runtime cpu.c failed to compile", p.stderr
    cmd = [cc, "-std=c11", "-O1", "-w", "-fno-strict-aliasing", f"-I{inc}",
           str(wd / "lifted.c"), str(wd / "main.c"), str(wd / "cpu.o"),
           str(ROOT / "runtime/src/address_space.c"), "-lm",
           "-o", str(wd / "repro")]
    p = subprocess.run(cmd, capture_output=True, text=True,
                       env={**os.environ, "TMPDIR": str(wd)})
    if p.returncode:
        return False, "lifted C failed to compile", p.stderr[-1500:]
    p = subprocess.run([str(wd / "repro")], capture_output=True, text=True,
                       timeout=20)
    if p.returncode:
        return False, f"repro binary failed rc={p.returncode}", p.stderr
    lines = p.stdout.splitlines()
    traps = [l for l in lines if l.startswith("TRAP")]
    xfers = [int(l.split()[1], 16) for l in lines if l.startswith("XFER")]
    regs_line = next((l for l in lines if l.startswith("REGS")), None)
    if regs_line is None:
        return False, f"repro binary died rc={p.returncode}", p.stderr
    regs = dict(zip(GPR_ORDER, (int(v, 16) for v in regs_line.split()[1:])))
    if set(regs) != set(GPR_ORDER):
        return False, "repro produced incomplete registers", p.stdout
    problems = []
    if expect.get("trap"):
        if not traps:
            problems.append("expected a trap, none happened")
    elif traps:
        problems.append("trapped: " + traps[0][5:])
    for n in expect.get("regs_nonzero", []):
        if regs[n] == 0:
            problems.append(f"{n}=0 expected nonzero")
    if expect.get("no_transfer") and xfers:
        problems.append(f"unexpected transfers {[hex(x) for x in xfers]}")
    for n, v in expect.get("regs", {}).items():
        if regs[n] != v:
            problems.append(f"{n}={regs[n]:#x} expected {v:#x}")
    if "transfer" in expect and expect["transfer"] not in xfers:
        problems.append(f"no transfer to {expect['transfer']:#x} "
                        f"(transfers: {[hex(x) for x in xfers]})")
    if "transfer_seq" in expect and xfers[:len(expect["transfer_seq"])] \
            != expect["transfer_seq"]:
        problems.append(f"transfers {[hex(x) for x in xfers]} expected "
                        f"{[hex(x) for x in expect['transfer_seq']]}")
    return (not problems), "; ".join(problems), text if verbose else ""


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ids", nargs="*")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args(argv)
    selected = [r for r in repros() if not a.ids or r[0] in a.ids]
    unknown = set(a.ids) - {r[0] for r in repros()}
    if unknown:
        ap.error("unknown repro id(s): " + ", ".join(sorted(unknown)))
    parent = destination(ROOT / "build/difftest/repros")
    parent.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="synthetic-", dir=parent))
    fails = 0
    try:
        for rid, title, fn, init, expect in selected:
            ok, why, extra = run_one(rid, title, fn, init, expect, work,
                                     a.verbose)
            fails += not ok
            print(f"{'PASS' if ok else 'FAIL'}  {rid:<8} {title}")
            if not ok:
                print(f"        -> {why}")
                if a.verbose and extra:
                    print(extra)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print(f"repros: {len(selected)} checked, {len(selected) - fails} pass, "
          f"{fails} failing")
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())
