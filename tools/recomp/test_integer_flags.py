#!/usr/bin/env python3
"""Authored Ghidra-export -> native C integer regressions; no game input.

Use --export-ghidra with a PyGhidra Python to create the bounded in-memory
corpus; then run with ordinary Python (optionally --unicorn). All generated
files stay under the required --output directory, which must be under build/.
The test driver itself uses stdlib; Ghidra and Unicorn are optional oracles.
"""
from __future__ import annotations

import argparse
import copy
import ctypes
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
FLAGS = [(0x200, 0), (0x202, 2), (0x204, 4), (0x206, 6), (0x207, 7), (0x20B, 11)]


def authored_fixtures():
    fixtures = []
    for n in (1, 2, 4):
        for kind, opcode, modrm in [('adc', 0x10, 0xD8), ('sbb', 0x18, 0xD8),
                                    ('div', 0xF6, 0xF3), ('idiv', 0xF6, 0xFB)]:
            forms = ('reg', 'alias', 'memory')
            if kind in ('adc', 'sbb'):
                forms += ('immediate', 'accumulator', 'imm8', 'reverse')
            for form in forms:
                if kind in ('div', 'idiv'):
                    m = modrm if form == 'reg' else modrm - 3 if form == 'alias' else modrm - 0xC0
                else:
                    m = modrm if form == 'reg' else 0xC0 if form == 'alias' else 0x18
                code = (b'\x66' if n == 2 else b'') + bytes([opcode + (n != 1), m]) + b'\xc3'
                prefix = b'\x66' if n == 2 else b''
                if form == 'immediate':
                    code = prefix + bytes([0x80 + (n != 1), 0xD0 if kind == 'adc' else 0xD8]) + (15).to_bytes(n, 'little') + b'\xc3'
                elif form == 'accumulator':
                    code = prefix + bytes([opcode + 4 + (n != 1)]) + (15).to_bytes(n, 'little') + b'\xc3'
                elif form == 'imm8':
                    code = prefix + bytes([0x80 if n == 1 else 0x83, 0xD0 if kind == 'adc' else 0xD8, 0xFF, 0xC3])
                elif form == 'reverse':
                    code = prefix + bytes([opcode + 2 + (n != 1), 0xC3, 0xC3])
                fixtures.append(dict(name=f'{kind}{n}_{form}', kind=kind, width=n,
                                     form=form, entry=0x1000 + len(fixtures)*0x20, code=code.hex()))
    return fixtures


def export_ghidra(output):
    """Run the unchanged production exporter on a disposable ProgramDB."""
    import pyghidra
    pyghidra.start()
    from pyghidra.core import _get_language
    from ghidra.program.database import ProgramDB
    from ghidra.program.flatapi import FlatProgramAPI
    from java.lang import Object
    from jpype import JArray, JByte
    lang = _get_language('x86:LE:32:default')
    consumer = Object()
    program = ProgramDB('authored_integer', lang, lang.getDefaultCompilerSpec(), consumer)
    transaction = program.startTransaction('authored fixtures')
    api = FlatProgramAPI(program)
    fixtures = authored_fixtures()
    for f in fixtures:
        address = api.toAddr(f['entry'])
        api.createMemoryBlock(f['name'], address, JArray(JByte)(bytes.fromhex(f['code'])), False)
        assert api.disassemble(address)
        assert api.createFunction(address, f['name']) is not None
    program.endTransaction(transaction, True)

    class Proxy:
        def __getattr__(self, name):
            return getattr(program, name)

        def getDomainFile(self):
            class Domain:
                def getName(self):
                    return 'authored_integer'
            return Domain()

    exporter = ROOT / 'tools/ghidra/export_pcode.py'
    namespace = {'currentProgram': Proxy(), 'getScriptArgs': lambda: [str(output / 'authored.json')]}
    exec(compile(exporter.read_text(), str(exporter), 'exec'), namespace)
    (output / 'authored-fixtures.json').write_text(json.dumps(fixtures, indent=2) + '\n')
    program.release(consumer)
    print(f'Exported {len(fixtures)} authored functions; no persistent project.')


def signed(value, bits):
    return value - (1 << bits) if value & (1 << (bits-1)) else value


def arithmetic(kind, n, a, b, cf):
    w, mask = n*8, (1 << (n*8))-1
    if kind in ('div', 'idiv'):
        aa, bb = (signed(a, 2*w), signed(b, w)) if kind == 'idiv' else (a, b)
        q = abs(aa)//abs(bb) * (-1 if (aa < 0) != (bb < 0) else 1) if bb else 0
        trap = not bb or (not -(1 << (w-1)) <= q < (1 << (w-1)) if kind == 'idiv' else q > mask)
        return trap, q & mask, (aa - q*bb) & mask, 0
    subtract = kind == 'sbb'
    wide = a-b-cf if subtract else a+b+cf
    result = wide & mask
    sa, sb = signed(a, w), signed(b, w)
    sr = sa-sb-cf if subtract else sa+sb+cf
    flags = int(wide < 0 if subtract else wide > mask)
    flags |= int((result & 255).bit_count() % 2 == 0) << 2
    nibble = (a & 15) - (b & 15) - cf if subtract else (a & 15) + (b & 15) + cf
    flags |= int(nibble < 0 if subtract else nibble > 15) << 4
    flags |= int(result == 0) << 6
    flags |= ((result >> (w-1)) & 1) << 7
    flags |= int(not -(1 << (w-1)) <= sr < (1 << (w-1))) << 11
    return False, result, 0, flags


def vectors(f):
    n, kind, form = f['width'], f['kind'], f['form']
    w, mask = n*8, (1 << (n*8))-1
    if kind in ('adc', 'sbb'):
        values = sorted({0, 1, 7, 8, 15, 16, mask, mask-1, (1 << (w-1))-1, 1 << (w-1)})
        if form in ('immediate', 'accumulator', 'imm8'):
            return [(a, mask if form == 'imm8' else 15, c) for a in values for c in (0, 1)]
        return [(a, a if form == 'alias' else b, c) for a in values
                for b in (values if form != 'alias' else [0]) for c in (0, 1)]
    cases = [(10, 3), (mask, 1), (mask+1, 1), (0, 0), (123, 0),
             (1 << (w-1), 1), ((1 << (2*w))-1, mask), (1 << (2*w-1), mask),
             ((1 << (w-1))-1, 1), ((1 << (2*w))-(1 << (w-1)), 1),
             ((1 << (2*w))-(1 << (w-1))-1, 1),
             ((1 << (2*w))-(1 << (w-1)), mask),
             ((1 << (2*w))-10, 3), ((1 << (2*w))-10, mask)]
    return [(a, a & mask if form == 'alias' else b, 0) for a, b in cases]


def recognition_controls(pl, function, fixture):
    """Negative controls must not acquire instruction-specific corrections."""
    def lift(f, language='x86:LE:32:default', code=None):
        m = pl.Module()
        m.language_id = language
        if code is not None:
            m.code_reader = lambda pc, size: code[:size]
        lifter = pl.FuncLifter(f, m, {f['entry']})
        lifter.emit()
        return bool(lifter.integer_af_fixes or lifter.integer_div_guards)
    checks = 0
    assert lift(function), fixture['name']  # complete pattern without image
    checks += 1
    for language in ('', 'ARM:LE:32:v8', 'x86:LE:64:default'):
        assert not lift(function, language)
        checks += 1
    for code in (b'\x90' * 15, b'', b'\xf7\xe3'):
        assert not lift(function, code=code)
        checks += 1
    changed = copy.deepcopy(function)
    if fixture['kind'] in ('div', 'idiv'):
        # Wrong architectural remainder destination: generic narrowing P-code.
        for op in changed['ops']:
            if op['op'] == 'SUBPIECE' and op['out'][0]['space'] == 'register':
                op['out'][0]['offset'] = 24
                break
    else:
        for op in changed['ops']:
            if op['op'] == 'BOOL_XOR':
                op['op'] = 'BOOL_OR'
                break
    assert not lift(changed)
    checks += 1
    return checks


def run(args, output):
    path = Path(args.lifter).resolve() if args.lifter else ROOT / 'tools/recomp/pcodelift.py'
    spec = importlib.util.spec_from_file_location('integer_lifter', path)
    pl = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = pl
    spec.loader.exec_module(pl)
    fixtures_path = Path(args.fixtures).resolve() if args.fixtures else output
    fixtures = json.loads((fixtures_path / 'authored-fixtures.json').read_text())
    doc = json.loads((fixtures_path / 'authored.json').read_text())
    functions = {f['entry']: f for f in doc['functions']}
    bodies, names, recognition, controls = [], [], [], 0
    for f in fixtures:
        # Test exactly the exported arithmetic instruction. RET stack behavior
        # belongs to other regressions; append a native return at its boundary.
        fn = copy.deepcopy(functions[f['entry']])
        fn['ops'] = [o for o in fn['ops'] if o['pc'] == f['entry']]
        nxt = fn['ops'][0]['next']
        fn['ops'].append(dict(pc=nxt, next=nxt+1, seq=len(fn['ops']), op='RETURN', inputs=[], out=[]))
        m = pl.Module()
        m.language_id = doc['language_id']
        code = bytes.fromhex(f['code'])
        m.code_reader = lambda pc, size, data=code, base=f['entry']: data[pc-base:pc-base+size]
        lifter = pl.FuncLifter(fn, m, {fn['entry']})
        bodies.append(lifter.emit())
        names.append(lifter.cname)
        if hasattr(lifter, 'integer_div_guards'):
            recognized = len(lifter.integer_af_fixes) + len(lifter.integer_div_guards)
            assert recognized == 1, f['name']
            controls += recognition_controls(pl, fn, f)
            recognition.append(f['name'])
    # Generic P-code is allowed to narrow a quotient or wrap signed MIN/-1.
    # Merely seeing INT_DIV/SDIV in the x86 language is not instruction proof.
    for signed_divide in (False, True):
        node = lambda space, off, size: dict(space=space, offset=off, size=size)
        entry = 0x3000 + int(signed_divide)*16
        operation = 'INT_SDIV' if signed_divide else 'INT_DIV'
        temporary = node('unique', 0, 8)
        ops = [dict(pc=entry, next=entry+1, seq=0, op=operation,
                    inputs=[node('register', 0, 8), node('register', 8, 8)], out=[temporary]),
               dict(pc=entry, next=entry+1, seq=1, op='SUBPIECE',
                    inputs=[temporary, node('const', 0, 4)], out=[node('register', 24, 1)]),
               dict(pc=entry+1, next=entry+2, seq=2, op='RETURN', inputs=[], out=[])]
        m = pl.Module()
        m.language_id = 'x86:LE:32:default'
        lifter = pl.FuncLifter(dict(entry=entry, ops=ops), m, {entry})
        bodies.append(lifter.emit())
        names.append(lifter.cname)
        if hasattr(lifter, 'integer_div_guards'):
            assert not lifter.integer_div_guards
    source = '#include "d2r/cpu.h"\n#include <setjmp.h>\n' + '\n'.join(bodies)
    source += '\nstatic jmp_buf jb; static unsigned trap_pc;\n'
    source += 'static void hook(const char*s,uint32_t p,void*u){(void)s;(void)u;trap_pc=p;longjmp(jb,1);}\n'
    source += 'static void (*fs[])(d2r_cpu*)={' + ','.join(names) + '};\n'
    source += '''int run(unsigned id, unsigned char*r,unsigned char*m,unsigned*pc){
static d2r_cpu c; static d2r_memory *mem;
if(!mem) mem=d2r_mem_create_flat(65536);
if(!mem) return 2;
memcpy(d2r_mem_host_ptr(mem,0,65536),m,65536);
d2r_cpu_init(&c,mem);memcpy(c.reg,r,8192);d2r_cpu_set_trap(hook,0);
if(setjmp(jb)){memcpy(r,c.reg,8192);memcpy(m,d2r_mem_host_ptr(mem,0,65536),65536);*pc=trap_pc;return 1;}
fs[id](&c);memcpy(r,c.reg,8192);memcpy(m,d2r_mem_host_ptr(mem,0,65536),65536);return 0;}
'''
    (output / 'emitted.c').write_text(source)
    runtime = Path(args.runtime_root).resolve() if args.runtime_root else ROOT
    command = ['cc', '-std=c11', '-D_GNU_SOURCE', '-O1', '-Wall', '-Wextra', '-Werror',
               '-fno-strict-aliasing', '-fsanitize=undefined', '-fno-sanitize-recover=all',
               '-shared', '-fPIC', '-I'+str(runtime / 'runtime/include'), str(output / 'emitted.c'),
               str(runtime / 'runtime/src/cpu.c'), str(runtime / 'runtime/src/address_space.c'),
               '-lm', '-o', str(output / 'integer.so')]
    proc = subprocess.run(command, text=True, capture_output=True)
    (output / 'compile.json').write_text(json.dumps(dict(command=command, returncode=proc.returncode,
                                                       stdout=proc.stdout, stderr=proc.stderr), indent=2))
    assert proc.returncode == 0, proc.stderr
    library = ctypes.CDLL(str(output / 'integer.so'))
    library.run.argtypes = [ctypes.c_uint, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    failures, count, unicorn_count, trap_count = [], 0, 0, 0
    for fid, f in enumerate(fixtures):
        n, kind, form = f['width'], f['kind'], f['form']
        mask = (1 << (8*n))-1
        for a, b, cf in vectors(f):
            regs = bytearray(8192)
            memory = bytearray(65536)
            def put(off, size, value):
                regs[off:off+size] = value.to_bytes(size, 'little')
            divide = kind in ('div', 'idiv')
            if divide:
                put(0, 4, a & (65535 if n == 1 else mask))
                put(8, 4, 0 if n == 1 else a >> (8*n))
            else:
                put(0, 4, 0x8000 if form == 'memory' else a)
            put(12, 4, 0x8000 if divide and form == 'memory' else b)
            memory[0x8000:0x8000+n] = (b if divide else a).to_bytes(n, 'little')
            put(0x200, 1, cf)
            put(0x204, 1, 1)  # also prove AF gets cleared when appropriate
            before = bytes(regs)
            expected_trap, q, rem, flags = arithmetic(kind, n, a, b, cf)
            expected = bytearray(regs)
            expected_mem = bytearray(memory)
            if not expected_trap:
                if divide:
                    expected[:n] = q.to_bytes(n, 'little')
                    off = 1 if n == 1 else 8
                    expected[off:off+n] = rem.to_bytes(n, 'little')
                else:
                    if form == 'memory':
                        expected_mem[0x8000:0x8000+n] = q.to_bytes(n, 'little')
                    else:
                        expected[:n] = q.to_bytes(n, 'little')
                    for off, bit in FLAGS:
                        expected[off] = (flags >> bit) & 1
            if args.unicorn:
                from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_ERR_EXCEPTION
                from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_EFLAGS
                uc = Uc(UC_ARCH_X86, UC_MODE_32)
                uc.mem_map(0x1000, 0x10000)
                code = bytes.fromhex(f['code'])[:-1]
                uc.mem_write(f['entry'], code)
                uc.mem_write(0x8000, bytes(memory[0x8000:0x8000+4]))
                for rid, off in ((UC_X86_REG_EAX, 0), (UC_X86_REG_EBX, 12), (UC_X86_REG_EDX, 8)):
                    uc.reg_write(rid, int.from_bytes(regs[off:off+4], 'little'))
                uc.reg_write(UC_X86_REG_EFLAGS, 2 | cf | 16)
                trapped = False
                try:
                    uc.emu_start(f['entry'], f['entry']+len(code), count=1)
                except UcError as exc:
                    assert exc.errno == UC_ERR_EXCEPTION
                    trapped = True
                assert trapped == expected_trap, (f, a, b, 'arithmetic vs Unicorn trap')
                for rid, off in ((UC_X86_REG_EAX, 0), (UC_X86_REG_EBX, 12), (UC_X86_REG_EDX, 8)):
                    assert uc.reg_read(rid) == int.from_bytes(expected[off:off+4], 'little'), (f, a, b)
                assert bytes(uc.mem_read(0x8000, 4)) == expected_mem[0x8000:0x8004]
                if not divide:
                    assert (uc.reg_read(UC_X86_REG_EFLAGS) & 0x8D5) == flags
                unicorn_count += 1
            buffer = (ctypes.c_ubyte*8192).from_buffer(regs)
            membuf = (ctypes.c_ubyte*65536).from_buffer(memory)
            pc = ctypes.c_uint()
            trapped = library.run(fid, buffer, membuf, ctypes.byref(pc))
            ok = bool(trapped) == expected_trap and regs == expected and memory == expected_mem
            if trapped:
                ok &= pc.value == f['entry'] and bytes(regs) == before
                trap_count += 1
            count += 1
            if not ok:
                failures.append(dict(fixture=f['name'], a=a, b=b, carry=cf,
                                     expected_trap=expected_trap, trap=trapped, trap_pc=pc.value))
    generic = 0
    for signed_divide in (False, True):
        regs = bytearray(8192)
        a, b = (1 << 63, (1 << 64)-1) if signed_divide else (256, 1)
        regs[:8], regs[8:16] = a.to_bytes(8, 'little'), b.to_bytes(8, 'little')
        regs[24] = 0xAB
        expected = bytearray(regs)
        expected[24] = 0
        memory = bytearray(65536)
        pc = ctypes.c_uint()
        trapped = library.run(len(fixtures)+int(signed_divide),
                              (ctypes.c_ubyte*8192).from_buffer(regs),
                              (ctypes.c_ubyte*65536).from_buffer(memory), ctypes.byref(pc))
        assert not trapped and regs == expected, 'generic division policy changed'
        generic += 1
    report = dict(vectors=count, unicorn=unicorn_count, traps=trap_count, failures=failures,
                  recognized=len(recognition), recognition_controls=controls, generic=generic,
                  lifter_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                  export_sha256=hashlib.sha256((fixtures_path / 'authored.json').read_bytes()).hexdigest())
    (output / 'results.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f"vectors={count} unicorn={unicorn_count} traps={trap_count} recognized={len(recognition)} controls={controls} generic={generic} failures={len(failures)}")
    return bool(failures)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True)
    parser.add_argument('--fixtures')
    parser.add_argument('--lifter')
    parser.add_argument('--runtime-root')
    parser.add_argument('--export-ghidra', action='store_true')
    parser.add_argument('--unicorn', action='store_true')
    args = parser.parse_args()
    output = Path(args.output).resolve()
    if not output.is_relative_to(ROOT / 'build'):
        parser.error('--output must be under this checkout build/')
    output.mkdir(parents=True, exist_ok=True)
    if args.export_ghidra:
        export_ghidra(output)
        return 0
    return run(args, output)


if __name__ == '__main__':
    raise SystemExit(main())
