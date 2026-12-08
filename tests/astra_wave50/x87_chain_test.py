#!/usr/bin/env python3
"""Authored x86 only: actual callee returns, missing returns, and empty tags.

Uses the repository's existing Unicorn environment; installs nothing. The
empty-stack observation is diagnostic, not an architectural acceptance test.
"""
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/recomp/difftest'))
import emu

X = emu.X
ENTRY, CALLEE, DATA, STACK, STOP = 0x100000, 0x101000, 0x200000, 0x301000, 0x400000


def machine():
    uc = emu.Uc(emu.UC_ARCH_X86, emu.UC_MODE_32)
    for address, size in ((ENTRY, 8192), (DATA, 4096),
                          (STACK-4096, 8192), (STOP, 4096)):
        uc.mem_map(address, size)
    uc.mem_write(STACK, struct.pack('<I', STOP))
    uc.reg_write(X.UC_X86_REG_ESP, STACK)
    uc.reg_write(X.UC_X86_REG_FPCW, 0x37f)
    uc.reg_write(X.UC_X86_REG_FPSW, 0)
    uc.reg_write(X.UC_X86_REG_FPTAG, 0xffff)
    return uc


def authored_chain(missing=False):
    uc = machine()
    # Keep an older one underneath twelve independently returned integers.
    code = bytearray.fromhex('d9e8')  # FLD1
    pops = set()
    for index in range(12):
        code += b'\x6a\x07'  # PUSH 7
        next_pc = ENTRY + len(code) + 5
        code += b'\xe8' + struct.pack('<i', CALLEE-next_pc)
        pops.add(ENTRY+len(code))
        code += b'\xdb\x1d' + struct.pack('<I', DATA+4*index)
    code += b'\xdb\x1d' + struct.pack('<I', DATA+64) + b'\xc3'
    uc.mem_write(ENTRY, bytes(code))
    # FILD dword [ESP+4]; RET 4. Omitting FILD is a deliberate bad callee.
    uc.mem_write(CALLEE, (b'' if missing else bytes.fromhex('db442404'))
                 + bytes.fromhex('c20400'))
    calls, empty = [], []

    def observe(u, pc, size, _):
        if pc == CALLEE:
            calls.append(u.reg_read(X.UC_X86_REG_ESP))
        if pc in pops:
            top = (u.reg_read(X.UC_X86_REG_FPSW) >> 11) & 7
            if (u.reg_read(X.UC_X86_REG_FPTAG) >> (2*top)) & 3 == 3:
                empty.append(pc)

    uc.hook_add(emu.UC_HOOK_CODE, observe)
    uc.emu_start(ENTRY, STOP, count=1000)
    return uc, calls, empty


class X87ChainTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        base = ROOT/'build/w50-x87-chain'
        base.mkdir(parents=True, exist_ok=True)
        cls.evidence = Path(tempfile.mkdtemp(prefix='authored-', dir=base))

    def test_actual_callee_returns_and_cleans_argument_twelve_times(self):
        uc, calls, empty = authored_chain()
        self.assertEqual(uc.reg_read(X.UC_X86_REG_EIP), STOP)
        self.assertEqual(calls, [STACK-8]*12)
        self.assertEqual(empty, [])
        self.assertEqual(struct.unpack('<12i', uc.mem_read(DATA, 48)), (7,)*12)
        self.assertEqual(struct.unpack('<i', uc.mem_read(DATA+64, 4)), (1,))
        self.assertEqual(uc.reg_read(X.UC_X86_REG_ESP), STACK+4)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_FPTAG), 0xffff)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_FPSW) & 0x3841, 0)

    def test_cleanup_without_return_consumes_empty_slots(self):
        uc, calls, empty = authored_chain(missing=True)
        self.assertEqual(calls, [STACK-8]*12)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_ESP), STACK+4)
        self.assertEqual(len(empty), 11)
        self.assertNotEqual(struct.unpack('<12i', uc.mem_read(DATA, 48)), (7,)*12)

    def test_empty_tag_with_retained_physical_value_is_recorded(self):
        uc = machine()
        # Authored sequence leaves physical 1 after a pop, then explicitly
        # selects that EMPTY slot before a second FISTP. No game instructions.
        code = (bytes.fromhex('d9e8db1d') + struct.pack('<I', DATA)
                + bytes.fromhex('db1d') + struct.pack('<I', DATA+4) + b'\xc3')
        uc.mem_write(ENTRY, code)
        uc.emu_start(ENTRY, ENTRY+8, count=2)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_FPTAG), 0xffff)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_FP7), (1 << 63, 0x3fff))
        uc.reg_write(X.UC_X86_REG_FPSW, 7 << 11)
        uc.emu_start(ENTRY+8, STOP, count=10)
        observation = {
            'empty_tag_before': '0xffff', 'retained_physical_value': 1,
            'stored_i32': struct.unpack('<i', uc.mem_read(DATA+4, 4))[0],
            'status_after': uc.reg_read(X.UC_X86_REG_FPSW),
            'tags_after': uc.reg_read(X.UC_X86_REG_FPTAG),
            'architectural_acceptance': False,
        }
        (self.evidence/'empty-stack.json').write_text(json.dumps(observation, indent=2))
        print('OBSERVATION empty-stack ' + json.dumps(observation), flush=True)
        self.assertEqual(uc.reg_read(X.UC_X86_REG_EIP), STOP)


if __name__ == '__main__':
    base = ROOT/'build/w50-x87-chain'
    base.mkdir(parents=True, exist_ok=True)
    evidence = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    inputs = [Path(__file__), ROOT/'tools/recomp/difftest/emu.py',
              ROOT/'tools/recomp/difftest/state.py']
    hashes = {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in inputs}
    (evidence/'input-hashes.json').write_text(json.dumps(hashes, indent=2))
    result = unittest.main(exit=False)
    stable = all(hashlib.sha256((ROOT/p).read_bytes()).hexdigest() == value
                 for p, value in hashes.items())
    print('inputs_stable=' + str(stable) + '; evidence=' + str(X87ChainTest.evidence.relative_to(ROOT)))
    sys.exit(0 if result.result.wasSuccessful() and stable else 1)
