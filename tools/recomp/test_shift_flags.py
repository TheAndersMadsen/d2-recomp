#!/usr/bin/env python3
"""DT-013: independently authored x86 shift flag and alias regressions.

Fixtures are hand-written raw P-code, with independently encoded instructions
and Python integer expectations. No game/Ghidra input is read. Emitted C runs
against the real CPU/address-space runtime at -O2 and with ASan/UBSan at -O1.
The optional --unicorn check additionally executes the actual instructions.
All generated fixtures, C, binaries and reports stay in build/codex-shift-fix.

    python3 tools/recomp/test_shift_flags.py
    build/venv/bin/python tools/recomp/test_shift_flags.py --unicorn
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "build/codex-shift-fix"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pcodelift as pl                                      # noqa: E402

FLAGS = [("CF", 0x200, 0), ("PF", 0x202, 2), ("AF", 0x204, 4),
         ("ZF", 0x206, 6), ("SF", 0x207, 7), ("DF", 0x20A, 10),
         ("OF", 0x20B, 11)]
FLAG_MASK = sum(1 << bit for _, _, bit in FLAGS)
RAM = {"space": "const", "offset": 417, "size": 4}
COUNTS = [0, 1, 2, 7, 8, 15, 16, 31, 32, 33, 64, 65, 128, 129, 255]
MODES = [("cl", None), ("one", 1), ("imm0", 0), ("imm1", 1),
         ("imm2", 2), ("imm32", 32), ("imm33", 33)]


def node(space, offset, size):
    return {"space": space, "offset": offset, "size": size}


def reg(offset, size=1):
    return node("register", offset, size)


def const(value, size=1):
    return node("const", value & ((1 << (size * 8)) - 1), size)


class Shift:
    """Self-authored scalar shift and boolean muxes, not exported P-code."""

    def __init__(self, entry, kind, width, location, mode, count, *, fixed=False,
                 no_image=False):
        self.entry, self.kind, self.width = entry, kind, width
        self.location, self.mode, self.count = location, mode, count
        self.fixed, self.no_image = fixed, no_image
        self.size = width // 8
        self.offset = 4 if location == "alias" else 1 if location == "high" else 0
        group = {"shl": 4, "shr": 5, "sar": 7}[kind]
        opcode = {"cl": 0xD2, "one": 0xD0}.get(mode, 0xC0) + int(width != 8)
        rm = 3 if location == "memory" else 1 if location == "alias" else \
            4 if location == "high" else 0
        modrm = (0 if location == "memory" else 0xC0) | (group << 3) | rm
        self.code = (b"\x66" if width == 16 else b"") + bytes([opcode, modrm])
        if mode.startswith("imm"):
            self.code += bytes([count])
        self.next = entry + len(self.code)
        self.ops = []
        self.temp_offset = 0x100
        self.destination = reg(self.offset, self.size)
        self.loaded = node("unique", 0x40, self.size)
        self.pointer = reg(12, 4)
        self.assemble()

    def add(self, opcode, inputs, out=None):
        self.ops.append({"pc": self.entry, "next": self.next, "seq": len(self.ops),
                         "op": opcode, "inputs": inputs,
                         "out": [out] if out is not None else []})
        return out

    def temporary(self, opcode, inputs, size=1):
        out = node("unique", self.temp_offset, size)
        self.temp_offset += 16
        return self.add(opcode, inputs, out)

    def mux(self, destination, condition, yes, no, opcode="INT_MULT"):
        # Deliberately reuse scratch slots, exercising def/use versioning.
        q, a, nq, b = [node("unique", n, 1) for n in (0, 8, 16, 24)]
        self.add("COPY", [condition], q)
        self.add(opcode, [q, yes], a)
        self.add("BOOL_NEGATE", [condition], nq)
        self.add(opcode, [nq, no], b)
        self.add("INT_OR", [a, b], destination)

    def operand(self):
        if self.location == "memory":
            return self.add("LOAD", [RAM, self.pointer], self.loaded)
        return self.destination

    def assemble(self):
        source_count = reg(4) if self.mode == "cl" else const(self.count)
        count = self.temporary("INT_AND", [source_count, const(31)])
        original = self.temporary("COPY", [self.operand()], self.size)
        target = self.operand()
        self.add({"shl": "INT_LEFT", "shr": "INT_RIGHT", "sar": "INT_SRIGHT"}[self.kind],
                 [target, count], target)
        if self.location == "memory":
            self.add("STORE", [RAM, self.pointer, target])
        zero = self.temporary("INT_EQUAL", [count, const(0)])
        previous_count = self.temporary("INT_SUB", [count, const(1)])
        if self.kind == "shl":
            shifted = self.temporary("INT_LEFT", [original, previous_count], self.size)
            carry = self.temporary("INT_SLESS", [shifted, const(0, self.size)])
        else:
            shifted = self.temporary("INT_SRIGHT" if self.kind == "sar" else "INT_RIGHT",
                                     [original, previous_count], self.size)
            lowbit = self.temporary("INT_AND", [shifted, const(1, self.size)], self.size)
            carry = self.temporary("INT_NOTEQUAL", [lowbit, const(0, self.size)])
        self.mux(reg(0x200), zero, reg(0x200), carry)
        one = self.temporary("INT_EQUAL", [count, const(1)])
        sign = self.temporary("INT_SLESS", [original, const(0, self.size)])
        if self.kind == "shr" and not self.fixed and self.mode != "one":
            # The independently reproduced defective macro; DT-013 must
            # override its defined cases, leaving count>1's choice alone.
            self.mux(reg(0x20B), one, const(0), sign)
        elif self.kind == "shr":
            self.mux(reg(0x20B), one, sign, reg(0x20B))
        elif self.kind == "sar":
            self.mux(reg(0x20B), one, const(0), reg(0x20B))
        else:
            result_sign = self.temporary("INT_SLESS", [self.operand(), const(0, self.size)])
            overflow = self.temporary("INT_XOR", [reg(0x200), result_sign])
            self.mux(reg(0x20B), one, overflow, reg(0x20B))
        nonzero = self.temporary("INT_NOTEQUAL", [count, const(0)])
        sf = self.temporary("INT_SLESS", [self.operand(), const(0, self.size)])
        self.mux(reg(0x207), nonzero, sf, reg(0x207), "INT_AND")
        zf = self.temporary("INT_EQUAL", [self.operand(), const(0, self.size)])
        self.mux(reg(0x206), nonzero, zf, reg(0x206), "INT_AND")
        lowbyte = self.temporary("INT_AND", [self.operand(), const(255, self.size)], self.size)
        population = self.temporary("POPCOUNT", [lowbyte])
        parity = self.temporary("INT_AND", [population, const(1)])
        pf = self.temporary("INT_EQUAL", [parity, const(0)])
        self.mux(reg(0x202), nonzero, pf, reg(0x202), "INT_AND")
        self.ops.append({"pc": self.next, "next": self.next + 1,
                         "seq": len(self.ops), "op": "RETURN", "inputs": [], "out": []})

    def document(self):
        return {"name": f"synthetic_{self.entry:x}", "entry": self.entry,
                "size": len(self.code), "ops": self.ops}

    def expect_correction(self):
        return self.kind in ("shr", "shl") and self.mode != "one"


def lift(fixture):
    module = pl.Module()
    module.language_id = "x86:LE:32:default"
    module.code_reader = None if fixture.no_image else getattr(fixture, "reader_override", (
        lambda address, size: fixture.code if address == fixture.entry
        and size == len(fixture.code) else None))
    function = fixture.document()
    lifter = pl.FuncLifter(function, module, {fixture.entry})
    return lifter.emit(), lifter


def recognition_guards():
    base = Shift(0x1000, "shr", 32, "register", "cl", None)
    guards = []

    def replace_code(fixture, code):
        fixture.code = code
        fixture.next = fixture.entry + len(code)
        for operation in fixture.ops:
            if operation["op"] == "RETURN":
                operation["pc"], operation["next"] = fixture.next, fixture.next + 1
            else:
                operation["next"] = fixture.next

    def append_write(fixture, output):
        fixture.ops.insert(-1, {"pc": fixture.entry, "next": fixture.next,
                               "seq": fixture.ops[-2]["seq"] + 1,
                               "op": "COPY", "inputs": [const(1, output["size"])],
                               "out": [output]})

    def raising_reader(address, size):
        raise OSError("independently injected read failure")

    for name, mutate in [
            ("different opcode", lambda f: replace_code(f, bytes([0xD3, 0xE0]))),
            ("truncated encoding", lambda f: setattr(f, "code", bytes([0xD3]))),
            ("wrong count mode", lambda f: replace_code(f, bytes([0xC1, 0xE8, 1]))),
            ("different destination", lambda f: replace_code(f, bytes([0xD3, 0xEB]))),
            ("unproved bytes", lambda f: setattr(f, "code", b"")),
            ("reader exception", lambda f: setattr(f, "reader_override", raising_reader)),
            ("reader returns short data", lambda f: setattr(f, "reader_override", lambda a, n: f.code[:-1])),
            ("repeated operand prefix", lambda f: replace_code(f, bytes([0x66, 0x66, 0xD3, 0xE8]))),
            ("repeated address prefix", lambda f: replace_code(f, bytes([0x67, 0x67, 0xD3, 0xE8]))),
            ("unexpected AF write", lambda f: append_write(f, reg(0x204))),
            ("duplicate flag write", lambda f: append_write(f, reg(0x200))),
            ("unrelated register write", lambda f: append_write(f, reg(24, 4))),
            ("wrong flag width", lambda f: next(o for o in f.ops if o["out"] and o["out"][0] == reg(0x200))
                ["out"].__setitem__(0, reg(0x200, 2))),
            ("missing flag", lambda f: f.ops.pop(next(i for i, o in enumerate(f.ops)
                if o["out"] and o["out"][0] == reg(0x202)))),
            ("unrelated operand sign", lambda f: next(o for o in f.ops if o["op"] == "INT_SLESS")
                ["inputs"].__setitem__(0, reg(8, 4))),
            ("count is not CL", lambda f: f.ops[0]["inputs"].__setitem__(0, reg(8))),
            ("control flow in instruction", lambda f: f.ops.insert(1, {
                "pc": f.entry, "next": f.next, "seq": -1, "op": "CBRANCH",
                "inputs": [const(1, 4), const(0)], "out": []})),
    ]:
        fixture = copy.deepcopy(base)
        mutate(fixture)
        _, lifter = lift(fixture)
        assert not lifter.shr_of_fixes, name
        guards.append(name)
    fixture = copy.deepcopy(base)
    module = pl.Module()
    module.language_id = "AARCH64:LE:64:v8A"
    lifter = pl.FuncLifter(fixture.document(), module, {fixture.entry})
    lifter.emit()
    assert not lifter.shr_of_fixes, "different language"
    guards.append("different language")
    fixture = Shift(0x1000, "shr", 16, "memory", "cl", None)
    store = next(o for o in fixture.ops if o["op"] == "STORE")
    store["inputs"][1] = const(0x2004, 4)
    _, lifter = lift(fixture)
    assert not lifter.shr_of_fixes, "different store address"
    guards.append("different store address")
    fixture = Shift(0x1000, "shr", 16, "memory", "cl", None)
    sign = next(o for o in fixture.ops if o["op"] == "INT_SLESS")
    index = fixture.ops.index(sign)
    fixture.ops.insert(index, {"pc": fixture.entry, "next": fixture.next, "seq": 0,
                              "op": "LOAD", "inputs": [RAM, fixture.pointer],
                              "out": [sign["inputs"][0]]})
    for i, operation in enumerate(fixture.ops):
        operation["seq"] = i
    _, lifter = lift(fixture)
    assert not lifter.shr_of_fixes, "post-store LOAD is not original operand"
    guards.append("post-store LOAD is not original operand")
    # P-code-only loading, the standalone CLI path, must also recognize it.
    path = OUTPUT / "standalone.json"
    path.write_text(json.dumps({"functions": [base.document()]}))
    module = pl.load_module(str(path))
    lifter = pl.FuncLifter(module.functions[base.entry], module, {base.entry})
    lifter.emit()
    assert len(lifter.shr_of_snapshots) == 1 and len(lifter.shr_of_fixes) == 4, "standalone loader"
    guards.append("standalone loader")
    return guards


def reference(kind, width, operand, count, old_flags):
    """Architectural expectations using Python integers, no lifter helpers."""
    mask = (1 << width) - 1
    original, n = operand & mask, count & 31
    if n == 0:
        return original, old_flags, FLAG_MASK
    if kind == "shl":
        result = original * (1 << n) & mask
        carry = original // (1 << (width - n)) & 1 if n < width else 0
    elif kind == "shr":
        result = original // (1 << n)
        carry = original // (1 << (n - 1)) & 1 if n < width else 0
    else:
        signed = original - (1 << width) if original & (1 << (width - 1)) else original
        result = (signed // (1 << n)) & mask
        carry = (signed // (1 << (n - 1))) & 1
    flags = old_flags & (1 << 10)
    flags |= carry | (int((result & 255).bit_count() % 2 == 0) << 2)
    flags |= (int(result == 0) << 6) | (((result >> (width - 1)) & 1) << 7)
    defined = FLAG_MASK & ~(1 << 4)  # AF undefined for every nonzero shift.
    if kind in {"shl", "shr"} and n >= width:
        defined &= ~1
    if n != 1:
        defined &= ~(1 << 11)
    else:
        overflow = ((original ^ result) >> (width - 1)) & 1 if kind == "shl" else \
            (original >> (width - 1)) & 1 if kind == "shr" else 0
        flags |= overflow << 11
    return result, flags, defined


def samples(fixtures):
    result = []
    for fixture_id, fixture in enumerate(fixtures):
        mask = (1 << fixture.width) - 1
        values = [0, 1, 1 << (fixture.width - 1), (1 << (fixture.width - 1)) | 1,
                  1 << (fixture.width - 2), mask]
        counts = COUNTS if fixture.mode == "cl" else [fixture.count]
        for value in values:
            for count in counts:
                for pattern in [0, 127, 42, 85]:
                    old_flags = sum(((pattern >> i) & 1) << bit
                                    for i, (_, _, bit) in enumerate(FLAGS))
                    eax, ecx, ebx = 0xA5B6C7D8, 0x92A3B400 | count, 0x2000
                    value = value & mask
                    if fixture.location == "alias" and fixture.mode == "cl":
                        value = (value & ~255) | count
                    if fixture.location != "memory":
                        offset, size = fixture.offset, fixture.width
                        register_mask = mask << (8 * (offset % 4))
                        bits = (value & mask) << (8 * (offset % 4))
                        if offset < 4:
                            eax = (eax & ~register_mask) | bits
                        else:
                            ecx = (ecx & ~register_mask) | bits
                    actual_count = ecx & 255 if fixture.mode == "cl" else count
                    operand = value & mask if fixture.location == "memory" else \
                        ((eax if fixture.offset < 4 else ecx) >> (8 * (fixture.offset % 4))) & mask
                    output, flags, defined = reference(fixture.kind, fixture.width,
                                                       operand, actual_count, old_flags)
                    expected_eax, expected_ecx = eax, ecx
                    if fixture.location != "memory":
                        register_mask = mask << (8 * (fixture.offset % 4))
                        bits = output << (8 * (fixture.offset % 4))
                        if fixture.offset < 4:
                            expected_eax = (eax & ~register_mask) | bits
                        else:
                            expected_ecx = (ecx & ~register_mask) | bits
                    result.append({"fixture": fixture_id, "eax": eax, "ecx": ecx, "ebx": ebx,
                                   "operand": operand, "old_flags": old_flags, "expected_eax": expected_eax,
                                   "expected_ecx": expected_ecx, "expected_operand": output,
                                   "expected_flags": flags, "defined_flags": defined})
    return result


def unicorn_check(fixtures, cases):
    import unicorn
    from unicorn import x86_const as x
    machine = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_32)
    machine.mem_map(0x1000, 0x2000)
    previous = None
    for i, case in enumerate(cases):
        fixture = fixtures[case["fixture"]]
        if previous != case["fixture"]:
            machine.mem_write(0x1000, fixture.code)
            machine.ctl_remove_cache(0x1000, 0x100F)
            previous = case["fixture"]
        for name in ("EAX", "ECX", "EBX"):
            machine.reg_write(getattr(x, "UC_X86_REG_" + name), case[name.lower()])
        machine.reg_write(x.UC_X86_REG_EFLAGS, case["old_flags"] | 0x202)
        machine.mem_write(0x2000, case["operand"].to_bytes(fixture.size, "little"))
        machine.emu_start(0x1000, 0x1000 + len(fixture.code), count=1)
        actual = [machine.reg_read(x.UC_X86_REG_EAX), machine.reg_read(x.UC_X86_REG_ECX),
                  machine.reg_read(x.UC_X86_REG_EFLAGS) & case["defined_flags"]]
        expected = [case["expected_eax"], case["expected_ecx"],
                    case["expected_flags"] & case["defined_flags"]]
        assert actual == expected, ("Unicorn/reference", i, actual, expected)
        if fixture.location == "memory":
            assert int.from_bytes(machine.mem_read(0x2000, fixture.size), "little") == case["expected_operand"]
    return len(cases)


def harness(fixtures, cases, bodies):
    prelude = r'''
#include "d2r/cpu.h"
#include <stdio.h>
static uint32_t reads, writes;
static uint64_t observed_load(d2r_memory *mem, uint32_t address, uint32_t size, uint32_t pc) {
    ++reads; return d2r_load(mem, address, size, pc);
}
static void observed_store(d2r_memory *mem, uint32_t address, uint32_t size, uint64_t value, uint32_t pc) {
    ++writes; d2r_store(mem, address, size, value, pc);
}
#define d2r_load observed_load
#define d2r_store observed_store
'''
    functions = "\n".join(bodies)
    entries = ",\n".join("{%s,%du,%du,%du,%du}" % (pl.Module.cname_of(f.entry), f.width,
                         f.offset, int(f.location == "memory"), 6 if f.kind == "shl" else 5)
                         for f in fixtures)
    rows = ",\n".join("{%du,%su,%su,%su,%su,%su,%su,%su,%su,%su}" % (
        c["fixture"], hex(c["eax"]), hex(c["ecx"]), hex(c["ebx"]), hex(c["operand"]),
        hex(c["old_flags"]), hex(c["expected_eax"]), hex(c["expected_ecx"]),
        hex(c["expected_flags"]), hex(c["defined_flags"])) for c in cases)
    operands = ",".join(hex(c["expected_operand"]) + "u" for c in cases)
    flag_init = "\n".join("        d2r_reg_put(&cpu,%du,1u,(sample->flags >> %du)&1u);" % (offset, bit)
                          for _, offset, bit in FLAGS)
    flag_read = " | ".join("((uint32_t)d2r_reg_get(&cpu,%du,1u)<<%du)" % (offset, bit)
                           for _, offset, bit in FLAGS)
    return prelude + functions + r'''
#undef d2r_load
#undef d2r_store
typedef struct { void (*run)(d2r_cpu *); uint32_t width, offset, memory, reads; } fixture;
typedef struct { uint32_t fixture, eax, ecx, ebx, operand, flags, out_eax, out_ecx, out_flags, defined; } sample;
static const fixture fixtures[] = {
''' + entries + "\n};\nstatic const sample cases[] = {\n" + rows + \
        "\n};\nstatic const uint32_t operands[] = {" + operands + r'''};
int main(void) {
    d2r_memory *memory = d2r_mem_create_flat(0x4000u);
    if (!memory) return 2;
    uint32_t failures = 0;
    for (size_t i=0; i<sizeof(cases)/sizeof(cases[0]); ++i) {
        const sample *sample = &cases[i];
        const fixture *fixture = &fixtures[sample->fixture];
        d2r_cpu cpu;
        d2r_cpu_init(&cpu,memory);
        d2r_reg_put(&cpu,0u,4u,sample->eax);
        d2r_reg_put(&cpu,4u,4u,sample->ecx);
        d2r_reg_put(&cpu,12u,4u,sample->ebx);
''' + flag_init + r'''
        for (uint32_t j=0; j<12u; ++j) d2r_store8(memory,0x1ffcu+j,(uint8_t)(0xa0u+j),0);
        d2r_store(memory,0x2000u,fixture->width/8u,sample->operand,0);
        reads = writes = 0;
        fixture->run(&cpu);
        uint32_t eax=(uint32_t)d2r_reg_get(&cpu,0u,4u);
        uint32_t ecx=(uint32_t)d2r_reg_get(&cpu,4u,4u);
        uint32_t flags=''' + flag_read + r''';
        int bad = eax!=sample->out_eax || ecx!=sample->out_ecx ||
                  (flags&sample->defined)!=(sample->out_flags&sample->defined);
        if (fixture->memory) {
            uint32_t expected_reads = fixture->reads;
            if (reads!=expected_reads || writes!=1u ||
                d2r_load(memory,0x2000u,fixture->width/8u,0)!=operands[i]) bad=1;
            for (uint32_t j=0; j<12u; ++j) {
                if (j>=4u && j<4u+fixture->width/8u) continue;
                if (d2r_load8(memory,0x1ffcu+j,0)!=(uint8_t)(0xa0u+j)) bad=1;
            }
        } else if (reads || writes) bad=1;
        if (d2r_reg_get(&cpu,12u,4u)!=sample->ebx) bad=1;
        if (bad) {
            if (failures<8u) printf("MISMATCH sample=%zu fixture=%u flags=%x/%x mask=%x reads=%u writes=%u\n",
                i,sample->fixture,flags,sample->out_flags,sample->defined,reads,writes);
            ++failures;
        }
    }
    d2r_mem_destroy(memory);
    printf("samples=%zu failures=%u\n",sizeof(cases)/sizeof(cases[0]),failures);
    return failures ? 1 : 0;
}
'''


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--unicorn", action="store_true", help="require the actual-instruction oracle")
    parser.add_argument("--cc", default=os.environ.get("CC", "cc"))
    parser.add_argument("--no-sanitize", action="store_true", help="run the normal build only")
    args = parser.parse_args(argv)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    initial_hash = hashlib.sha256((ROOT / "tools/recomp/pcodelift.py").read_bytes()).hexdigest()
    fixtures = []
    for kind in ["shr", "shl", "sar"]:
        for width in [8, 16, 32]:
            for location in ["register", "alias", "memory"] + (["high"] if width == 8 else []):
                for mode, count in MODES:
                    fixtures.append(Shift(0x1000 + 0x100 * len(fixtures), kind, width,
                                          location, mode, count))
    for width in [8, 16, 32]:
        fixtures.append(Shift(0x1000 + 0x100 * len(fixtures), "shr", width,
                              "register", "cl", None, no_image=True))
        fixtures.append(Shift(0x1000 + 0x100 * len(fixtures), "shr", width,
                              "memory", "cl", None, fixed=True))
    guards = recognition_guards()
    bodies, corrected = [], 0
    for fixture in fixtures:
        body, lifter = lift(fixture)
        assert not lifter.trapped and not lifter.hooked, (fixture.entry, lifter.trapped)
        assert len(lifter.shr_of_snapshots) == int(fixture.expect_correction()), (
            "recognition", fixture.kind, fixture.width, fixture.location, fixture.mode,
            fixture.fixed, len(lifter.shr_of_snapshots), len(lifter.shr_of_fixes))
        corrected += len(lifter.shr_of_snapshots)
        bodies.append(body)
    cases = samples(fixtures)
    oracle_samples = unicorn_check(fixtures, cases) if args.unicorn else None
    source = OUTPUT / "synthetic_shift_flags.c"
    source.write_text(harness(fixtures, cases, bodies))
    (OUTPUT / "synthetic_shift_flags.json").write_text(json.dumps({
        "fixtures": [f.document() for f in fixtures], "samples": cases}, indent=1))
    report = {"fixtures": len(fixtures), "samples": len(cases), "corrected_instructions": corrected,
              "recognition_guards": guards, "unicorn_samples": oracle_samples,
              "lifter_sha256": initial_hash, "builds": []}
    configurations = [("normal", ["-O2"])]
    if not args.no_sanitize:
        configurations.append(("sanitized", ["-O1", "-fsanitize=address,undefined",
                                             "-fno-omit-frame-pointer", "-fno-sanitize-recover=all"]))
    for name, extra in configurations:
        executable = OUTPUT / ("shift_flags_" + name)
        command = shlex.split(args.cc) + ["-std=c11", "-Wall", "-Wextra", "-Werror",
                  "-fno-strict-aliasing", "-Iruntime/include", *extra, str(source),
                  "runtime/src/cpu.c", "runtime/src/address_space.c", "-lm", "-o", str(executable)]
        compile_result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=120)
        (OUTPUT / (name + "_compile.log")).write_text(compile_result.stdout + compile_result.stderr)
        if compile_result.returncode or compile_result.stderr.strip():
            raise RuntimeError("compile failed: " + " ".join(command) + "\n" + compile_result.stderr)
        environment = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
                           UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
        result = subprocess.run([str(executable)], cwd=ROOT, capture_output=True, text=True,
                                env=environment, timeout=30)
        (OUTPUT / (name + "_run.log")).write_text(result.stdout + result.stderr)
        report["builds"].append({"name": name, "command": command, "returncode": result.returncode,
                                  "output": result.stdout + result.stderr})
        print(name + ": " + result.stdout.strip())
        if result.returncode or result.stderr.strip():
            raise RuntimeError("runtime failed: " + result.stdout + result.stderr)
    final_hash = hashlib.sha256((ROOT / "tools/recomp/pcodelift.py").read_bytes()).hexdigest()
    report["inputs_stable"] = initial_hash == final_hash
    if not report["inputs_stable"]:
        raise RuntimeError("lifter changed during verification")
    (OUTPUT / "shift_flags_report.json").write_text(json.dumps(report, indent=2))
    print(f"fixtures={len(fixtures)} corrected={corrected} recognition_guards={len(guards)} "
          f"unicorn_samples={oracle_samples if oracle_samples is not None else 'not-requested'}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (AssertionError, ImportError, OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        print("FAIL: " + str(error), file=sys.stderr)
        raise SystemExit(1)
