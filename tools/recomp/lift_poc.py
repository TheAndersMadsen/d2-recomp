#!/usr/bin/env python3
"""lift_poc.py — d2-recomp M0 spike: x86-32 machine code → C11 → native binary.

This is the *emit-model* proof for the production pipeline. It contains a tiny
hand-rolled decoder for a documented x86 subset (see DECODER SCOPE below), a
recursive-descent function-recovery pass, and a C emitter whose output shape is
exactly what the Ghidra-P-code-based production lifter (`pcodelift.py`, M1)
will produce:

  * flat byte-addressed arena standing in for the 4 GiB linear address space,
  * emulated stack in the arena (ESP), native C call mirroring each emulated call,
  * registers and materialized flags in shared state,
  * static function boundaries; `ret` pops the return address, and each call
    site asserts it (no computed control flow in the POC subset).

The built-in test program (recursive fibonacci, hand-assembled bytes) is
compiled to a native binary — on this aarch64 machine — and must print
`fib(10) = 55` / PASS. That demonstrates real x86 code running as portable C.

DECODER SCOPE (intentionally minimal; production uses Ghidra P-code):
    B8 imm32        mov eax, imm32
    A3 moffs32      mov [moffs32], eax
    E8 rel32        call rel32
    E9 rel32        jmp rel32
    C3              ret
    7C rel8         jl rel8       (signed, SF != OF)
    50–57 / 58–5F   push / pop r32
    40–47 / 48–4F   inc / dec r32  (one-byte forms, 32-bit mode only)
    83 /0|/5|/7 ib  add|sub|cmp r/m32, imm8   (register operands only)
    01 /r           add r/m32, r32            (register operands only)
    89 /r           mov r/m32, r32            (register operands only)

Usage:
    python3 lift_poc.py --self-test      # lift → cc → run → assert PASS
    python3 lift_poc.py --out poc.c      # just emit the C
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import sys
from dataclasses import dataclass, field

BASE = 0x00400000          # image base of the POC program
STACK_TOP = 0x00090000     # emulated stack grows down from here
RESULT_ADDR = 0x00400200   # where the program stores its result
MEM_SIZE = 0x00500000     # covers image @0x400000 + result slot + stack
ENTRY_RET_SENTINEL = 0xDEADBEEF

REG_NAMES = ("EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI")


class LiftError(Exception):
    pass


# --------------------------------------------------------------------------
# Input program: hand-assembled x86-32 bytes (recursive fib, cdecl-free
# convention: arg in EAX, result in EAX, EBX/ECX caller-volatile, callee saves
# EBX when it uses it).
# --------------------------------------------------------------------------

def program_bytes() -> tuple[bytes, int]:
    """Returns (image bytes, entry address)."""
    _start = [
        (0xB8, 10),                       # mov eax, 10        ; 5 bytes
        ("call", 0x00400010),             # call fib           ; 5 bytes
        (0xA3, RESULT_ADDR),              # mov [result], eax  ; 5 bytes
        (0xC3,),                          # ret                ; 1 byte
    ]
    fib = [
        (0x83, 7, 0, 2),                  # cmp eax, 2         ; 3 bytes
        ("jl", 0x0040002D),               # jl .ret1           ; 2 bytes
        (0x50 | 3,),                      # push ebx
        (0x89, 3, 0),                     # mov ebx, eax
        (0x48 | 0,),                      # dec eax
        ("call", 0x00400010),             # call fib
        (0x50 | 0,),                      # push eax           ; fib(n-1)
        (0x48 | 3,),                      # dec ebx            ; ebx = n-1
        (0x48 | 3,),                      # dec ebx            ; ebx = n-2
        (0x89, 0, 3),                     # mov eax, ebx
        ("call", 0x00400010),             # call fib
        (0x58 | 1,),                      # pop ecx
        (0x01, 0, 1),                     # add eax, ecx
        (0x58 | 3,),                      # pop ebx
        (0xC3,),                          # ret
        (0xC3,),                          # .ret1: ret
    ]

    def enc(entry: list[tuple], addr: int) -> bytearray:
        out = bytearray()
        for ins in entry:
            op = ins[0]
            if op == 0xB8:
                out += b"\xB8" + struct.pack("<I", ins[1])
            elif op == 0xA3:
                out += b"\xA3" + struct.pack("<I", ins[1])
            elif op == 0xC3:
                out += b"\xC3"
            elif op == "call":
                rel = ins[1] - (addr + len(out) + 5)
                out += b"\xE8" + struct.pack("<i", rel)
            elif op == "jl":
                rel = ins[1] - (addr + len(out) + 2)
                assert -128 <= rel <= 127, "jl out of range"
                out += b"\x7C" + struct.pack("<b", rel)
            elif 0x50 <= op <= 0x57 or 0x58 <= op <= 0x5F:
                out.append(op)
            elif 0x48 <= op <= 0x4F:
                out.append(op)
            elif op == 0x83:
                _, ext, rm, imm = ins
                out += b"\x83" + bytes([0xC0 | (ext << 3) | rm]) + struct.pack("<b", imm)
            elif op == 0x89:
                _, dst, src = ins
                out += b"\x89" + bytes([0xC0 | (src << 3) | dst])
            elif op == 0x01:
                _, dst, src = ins
                out += b"\x01" + bytes([0xC0 | (src << 3) | dst])
            else:
                raise AssertionError(f"bad assembler op {op!r}")
        return out

    code = bytearray()
    code += enc(_start, BASE)
    assert BASE + len(code) == 0x00400010, hex(BASE + len(code))
    code += enc(fib, 0x00400010)
    assert len(code) == 0x2E, hex(len(code))  # .ret1 lands exactly at 0x0040002D
    return bytes(code), BASE


# --------------------------------------------------------------------------
# Decoder
# --------------------------------------------------------------------------

@dataclass
class Instr:
    addr: int
    mnem: str
    args: tuple = ()
    length: int = 0

    @property
    def next(self) -> int:
        return self.addr + self.length


def s8(v: int) -> int:
    return v - 0x100 if v & 0x80 else v


def decode(mem: memoryview, addr: int) -> Instr:
    """Decode one instruction of the POC subset at `addr` (absolute address)."""
    off = addr - BASE
    if off < 0 or off >= len(mem):
        raise LiftError(f"address {addr:#010x} outside image")
    b0 = mem[off]

    def imm32(o: int) -> int:
        return struct.unpack_from("<I", mem, off + o)[0]

    def rel32(o: int) -> int:
        return struct.unpack_from("<i", mem, off + o)[0]

    def modrm(o: int) -> tuple[int, int]:
        b = mem[off + o]
        return b >> 6, (b >> 3) & 7, b & 7  # mod, reg, rm

    if b0 == 0xB8:
        return Instr(addr, "mov", ("EAX", imm32(1), None), 5)
    if b0 == 0xA3:
        return Instr(addr, "mov", ("moffs", imm32(1), "EAX"), 5)
    if b0 == 0xE8:
        return Instr(addr, "call", (addr + 5 + rel32(1),), 5)
    if b0 == 0xE9:
        return Instr(addr, "jmp", (addr + 5 + rel32(1),), 5)
    if b0 == 0xC3:
        return Instr(addr, "ret", (), 1)
    if b0 == 0x7C:
        return Instr(addr, "jl", (addr + 2 + s8(mem[off + 1]),), 2)
    if 0x50 <= b0 <= 0x57:
        return Instr(addr, "push", (REG_NAMES[b0 & 7],), 1)
    if 0x58 <= b0 <= 0x5F:
        return Instr(addr, "pop", (REG_NAMES[b0 & 7],), 1)
    if 0x48 <= b0 <= 0x4F:
        return Instr(addr, "dec", (REG_NAMES[b0 & 7],), 1)
    if 0x40 <= b0 <= 0x47:
        return Instr(addr, "inc", (REG_NAMES[b0 & 7],), 1)
    if b0 == 0x83:
        mod, reg, rm = modrm(1)
        if mod != 3:
            raise LiftError(f"{addr:#010x}: 0x83 with memory operand unsupported")
        mnem = {0: "add", 5: "sub", 7: "cmp"}.get(reg)
        if mnem is None:
            raise LiftError(f"{addr:#010x}: 0x83 /{reg} unsupported")
        return Instr(addr, mnem, (REG_NAMES[rm], s8(mem[off + 2])), 3)
    if b0 in (0x01, 0x89):
        mod, reg, rm = modrm(1)
        if mod != 3:
            raise LiftError(f"{addr:#010x}: opcode {b0:#04x} with memory operand unsupported")
        mnem = "add" if b0 == 0x01 else "mov"
        return Instr(addr, mnem, (REG_NAMES[rm], REG_NAMES[reg]), 2)
    raise LiftError(f"{addr:#010x}: opcode {b0:#04x} outside POC subset")


# --------------------------------------------------------------------------
# Function recovery (recursive descent, static boundaries)
# --------------------------------------------------------------------------

@dataclass
class Function:
    addr: int
    instrs: list[Instr] = field(default_factory=list)
    callees: set[int] = field(default_factory=set)

    @property
    def name(self) -> str:
        return f"f_{self.addr:08x}"


def recover_functions(mem: memoryview, entry: int) -> dict[int, Function]:
    funcs: dict[int, Function] = {}
    pending = [entry]
    while pending:
        faddr = pending.pop()
        if faddr in funcs:
            continue
        fn = Function(faddr)
        funcs[faddr] = fn
        todo = [faddr]
        seen: set[int] = set()
        while todo:
            a = todo.pop()
            if a in seen:
                continue
            seen.add(a)
            ins = decode(mem, a)
            fn.instrs.append(ins)
            if ins.mnem == "call":
                target = ins.args[0]
                fn.callees.add(target)
                if target not in funcs and target != faddr:
                    pending.append(target)
                todo.append(ins.next)
            elif ins.mnem == "jl":
                todo.append(ins.args[0])   # branch target: same function
                todo.append(ins.next)      # fallthrough
            elif ins.mnem == "jmp":
                todo.append(ins.args[0])
            elif ins.mnem == "ret":
                pass                        # no fallthrough
            else:
                todo.append(ins.next)
        fn.instrs.sort(key=lambda i: i.addr)
    return funcs


# --------------------------------------------------------------------------
# C emission
# --------------------------------------------------------------------------

RUNTIME_C = """\
/* ---- recomp runtime (POC) -------------------------------------------- */
static uint8_t g_mem[%(mem_size)u];
static uint32_t EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP;
static uint32_t g_last_ret;
static struct { uint8_t cf, zf, sf, of; } FL;

static void d2r_trap(const char *what, uint32_t pc) {
    fprintf(stderr, "RECOMP TRAP: %%s (at opcode 0x%%08x)\\n", what, pc);
    abort();
}
static void chk(uint32_t addr, uint32_t n, uint32_t pc) {
    if ((uint64_t)addr + n > %(mem_size)u) d2r_trap("out-of-bounds access", pc);
}
static uint32_t rd32(uint32_t a, uint32_t pc) {
    chk(a, 4, pc);
    uint32_t v; memcpy(&v, &g_mem[a], 4); return v;
}
static void wr32(uint32_t a, uint32_t v, uint32_t pc) {
    chk(a, 4, pc); memcpy(&g_mem[a], &v, 4);
}
static void push32(uint32_t v, uint32_t pc) { ESP -= 4; wr32(ESP, v, pc); }
static uint32_t pop32(void) { uint32_t v = rd32(ESP, ESP); ESP += 4; return v; }

static void flags_sub(uint32_t a, uint32_t b, uint32_t res) {
    FL.cf = a < b; FL.zf = res == 0; FL.sf = res >> 31;
    FL.of = (((a ^ b) & (a ^ res)) >> 31) & 1;
}
static void flags_add(uint32_t a, uint32_t b, uint32_t res) {
    FL.cf = res < a; FL.zf = res == 0; FL.sf = res >> 31;
    FL.of = ((~(a ^ b) & (a ^ res)) >> 31) & 1;
}
static void op_cmp(uint32_t a, uint32_t b) { flags_sub(a, b, (uint32_t)(a - b)); }
static void op_sub(uint32_t *r, uint32_t b) {
    uint32_t a = *r, res = (uint32_t)(a - b); flags_sub(a, b, res); *r = res;
}
static void op_add(uint32_t *r, uint32_t b) {
    uint32_t a = *r, res = (uint32_t)(a + b); flags_add(a, b, res); *r = res;
}
static int fl_jl(void) { return FL.sf != FL.of; }
"""

ASM_COMMENT = "/* {addr:#010x}: {text} */"


def disasm_text(ins: Instr) -> str:
    m = ins.mnem
    a = ins.args
    if m == "mov" and a[0] == "EAX" and len(a) == 3:
        return f"mov eax, {a[1]:#x}"
    if m == "mov" and a[0] == "moffs":
        return f"mov [{a[1]:#010x}], eax"
    if m in ("add", "sub", "cmp") and isinstance(a[1], int):
        return f"{m} {a[0].lower()}, {a[1]:#x}"
    if m in ("add", "sub", "cmp", "mov"):
        return f"{m} {a[0].lower()}, {a[1].lower()}"
    if m == "call":
        return f"call {a[0]:#010x}"
    if m in ("jmp", "jl"):
        return f"{m} {a[0]:#010x}"
    if m in ("push", "pop", "inc", "dec"):
        return f"{m} {a[0].lower()}"
    return m


def emit_c(funcs: dict[int, Function], entry: int) -> str:
    lines: list[str] = []
    lines.append("/* Generated by d2-recomp tools/recomp/lift_poc.py — do not edit. */")
    lines.append("/* Model: flat arena + emulated stack, native C calls, static   */")
    lines.append("/* function boundaries, materialized flags (see ARCHITECTURE).  */")
    lines.append("#include <stdint.h>")
    lines.append("#include <stdio.h>")
    lines.append("#include <stdlib.h>")
    lines.append("#include <string.h>")
    lines.append("")
    lines.append(RUNTIME_C % {"mem_size": MEM_SIZE})
    lines.append("")

    for fn in funcs.values():
        lines.append(f"static void {fn.name}(void);")
    lines.append("")

    for fn in sorted(funcs.values(), key=lambda f: f.addr):
        lines.append(f"/* ---- function {fn.addr:#010x} "
                     f"({len(fn.instrs)} instructions) ---- */")
        lines.append(f"static void {fn.name}(void) {{")
        for ins in fn.instrs:
            lines.append(f"{ASM_COMMENT.format(addr=ins.addr, text=disasm_text(ins))}")
            stmt = emit_insn(ins, fn)
            lines.append(f"L{ins.addr:08x}:; {stmt}")
        lines.append("}")
        lines.append("")

    lines.append("int main(void) {")
    lines.append(f"    ESP = {STACK_TOP:#x}u;")
    lines.append("    EAX = EBX = ECX = EDX = ESI = EDI = EBP = 0;")
    lines.append(f"    push32({ENTRY_RET_SENTINEL:#x}u, 0u);   /* sentinel for entry ret */")
    lines.append(f"    {funcs[entry].name}();")
    lines.append(f"    if (g_last_ret != {ENTRY_RET_SENTINEL:#x}u) "
                 "d2r_trap(\"entry return mismatch\", 0u);")
    lines.append(f"    uint32_t result = rd32({RESULT_ADDR:#x}u, 0u);")
    lines.append('    printf("fib(10) = %u\\n", result);')
    lines.append('    if (result == 55u) { puts("PASS: recompiled x86 matched expectation"); return 0; }')
    lines.append('    puts("FAIL"); return 1;')
    lines.append("}")
    return "\n".join(lines) + "\n"


def emit_insn(ins: Instr, fn: Function) -> str:
    m, a = ins.mnem, ins.args
    pc = f"{ins.addr:#x}u"
    if m == "mov" and a[0] == "EAX" and len(a) == 3:
        return f"EAX = {a[1]:#x}u;"
    if m == "mov" and a[0] == "moffs":
        return f"wr32({a[1]:#x}u, EAX, {pc});"
    if m == "mov":
        return f"{a[0]} = {a[1]};"
    if m == "add" and isinstance(a[1], int):
        return f"op_add(&{a[0]}, {a[1]:#x}u);"
    if m == "add":
        return f"op_add(&{a[0]}, {a[1]});"
    if m == "sub" and isinstance(a[1], int):
        return f"op_sub(&{a[0]}, {a[1]:#x}u);"
    if m == "sub":
        return f"op_sub(&{a[0]}, {a[1]});"
    if m == "cmp":
        imm = f"{a[1]:#x}u" if isinstance(a[1], int) else a[1]
        return f"op_cmp({a[0]}, {imm});"
    if m == "push":
        return f"push32({a[0]}, {pc});"
    if m == "pop":
        return f"{a[0]} = pop32();"
    if m == "inc":
        return f"op_add(&{a[0]}, 1u);"
    if m == "dec":
        return f"op_sub(&{a[0]}, 1u);"
    if m == "jl":
        return f"if (fl_jl()) goto L{a[0]:08x};"
    if m == "jmp":
        return f"goto L{a[0]:08x};"
    if m == "call":
        target = a[0]
        callee = f"f_{target:08x}"
        if target not in fn.callees:  # defensive; recovery guarantees this
            raise LiftError(f"call to unexpected {target:#x} at {ins.addr:#x}")
        return (f"push32({ins.next:#x}u, {pc}); {callee}(); "
                f"if (g_last_ret != {ins.next:#x}u) d2r_trap(\"ret mismatch\", {pc});")
    if m == "ret":
        return "{ g_last_ret = pop32(); return; }"
    raise LiftError(f"emitter: unhandled {m}")


# --------------------------------------------------------------------------
# Driver
# --------------------------------------------------------------------------

def find_cc() -> str:
    for cc in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if cc and shutil.which(cc):
            return cc
    raise LiftError("no C compiler found (tried $CC, cc, gcc, clang)")


def self_test() -> int:
    build = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
        os.path.abspath(__file__)))), "build")
    os.makedirs(build, exist_ok=True)
    c_path = os.path.join(build, "poc.c")
    bin_path = os.path.join(build, "poc")

    image, entry = program_bytes()
    funcs = recover_functions(memoryview(image), entry)
    order = ", ".join(f"{a:#x}({len(f.instrs)} insns)" for a, f in sorted(funcs.items()))
    print(f"lift: recovered {len(funcs)} functions: {order}")
    with open(c_path, "w", encoding="utf-8") as fh:
        fh.write(emit_c(funcs, entry))
    print(f"lift: emitted {c_path}")

    cc = find_cc()
    cmd = [cc, "-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Wno-unused-label",
           "-o", bin_path, c_path]
    print(f"cc  : {' '.join(cmd)}")
    proc = subprocess.run(cmd)
    if proc.returncode != 0:
        raise LiftError("compiled C failed to build")
    proc = subprocess.run([bin_path])
    if proc.returncode != 0:
        raise LiftError("recompiled binary failed")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="x86→C recompilation spike")
    ap.add_argument("--out", metavar="C_FILE", help="emit lifted C to file")
    ap.add_argument("--self-test", action="store_true",
                    help="lift, compile with $CC, run, and verify fib(10)=55")
    args = ap.parse_args(argv)

    if args.self_test:
        try:
            return self_test()
        except (LiftError, OSError) as exc:
            print(f"error: {exc}", file=sys.stderr)
            return 2

    image, entry = program_bytes()
    funcs = recover_functions(memoryview(image), entry)
    out = args.out or "/dev/stdout"
    with open(out, "w", encoding="utf-8") as fh:
        fh.write(emit_c(funcs, entry))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
