#!/usr/bin/env python3
"""Authored x86/p-code callee ABI regressions; no proprietary fixture bytes."""
import contextlib
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tools/recomp/difftest'), str(ROOT / 'tools/recomp')]
import compare
import emu
import image
import lifted
import repros as p
import run
from state import Plausible, SeedState, STACK_TOP

ENTRY, TARGET, OUT = 0x401000, 0x500000, 0x600000


def fixture():
    fn, code = p.Fn(ENTRY), bytearray()

    def emit(raw, *ops):
        pc = ENTRY + len(code)
        code.extend(raw)
        fn.insn(pc, ENTRY + len(code), *ops)

    # Keep an older value live below every stub return to check rotation.
    rot = [('COPY', [p.r('ST7')], p.u(0x40, 10))]
    rot += [('COPY', [p.r(f'ST{i-1}')], p.r(f'ST{i}')) for i in range(7, 0, -1)]
    rot += [('COPY', [p.u(0x40, 10)], p.r('ST0')),
            ('INT2FLOAT', [p.c(1)], p.r('ST0'))]
    emit(bytes.fromhex('d9e8'), *rot)  # FLD1
    for i in range(12):
        emit(b'\x6a\x07', ('INT_SUB', [p.r('ESP'), p.c(4)], p.r('ESP')),
             ('STORE', [p.SP, p.r('ESP'), p.c(7)], None))
        nxt = ENTRY + len(code) + 5
        emit(b'\xe8' + struct.pack('<i', TARGET - nxt),
             ('INT_SUB', [p.r('ESP'), p.c(4)], p.r('ESP')),
             ('STORE', [p.SP, p.r('ESP'), p.c(nxt)], None),
             ('CALL', [p.ram(TARGET)], None))
        emit(b'\xdd\x3d' + struct.pack('<I', OUT + 128 + 2*i),
             ('STORE', [p.SP, p.c(OUT + 128 + 2*i), p.r('FPUStatusWord')], None))
        # FIMUL dword [constant]; FISTP dword [output].
        emit(b'\xda\x0d' + struct.pack('<I', OUT + 256),
             ('LOAD', [p.SP, p.c(OUT + 256)], p.u(0, 4)),
             ('INT2FLOAT', [p.u(0, 4)], p.u(16, 10)),
             ('FLOAT_MULT', [p.r('ST0'), p.u(16, 10)], p.r('ST0')))
        pop = [('COPY', [p.r(f'ST{j+1}')], p.r(f'ST{j}')) for j in range(7)]
        emit(b'\xdb\x1d' + struct.pack('<I', OUT + 4*i),
             ('TRUNC', [p.r('ST0')], p.u(32, 4)),
             ('STORE', [p.SP, p.c(OUT + 4*i), p.u(32, 4)], None), *pop)
    emit(b'\xdb\x1d' + struct.pack('<I', OUT + 64),
         ('TRUNC', [p.r('ST0')], p.u(32, 4)),
         ('STORE', [p.SP, p.c(OUT + 64), p.u(32, 4)], None), *pop)
    emit(b'\xdd\x3d' + struct.pack('<I', OUT + 160),
         ('STORE', [p.SP, p.c(OUT + 160), p.r('FPUStatusWord')], None))
    fn.ret(ENTRY + len(code))
    code += b'\xc3'
    img = image.Image.__new__(image.Image)
    img.segments = [(ENTRY, bytearray(code).ljust(4096, b'\0'))]
    img.imports, img.ret_n = {}, {}
    img.read = lambda va, n: bytes(img.segments[0][1][va-ENTRY:va-ENTRY+n]) if ENTRY <= va < ENTRY+4096 else b''
    return fn, img, bytes(code)


class ContractsTest(unittest.TestCase):
    def setUp(self):
        base = ROOT / 'build/w47-difftest-x87'
        base.mkdir(parents=True, exist_ok=True)
        self.tmp = tempfile.TemporaryDirectory(dir=base, prefix='authored-')
        self.addCleanup(self.tmp.cleanup)
        self.out = Path(self.tmp.name)
        self.fn, self.img, self.code = fixture()
        self.st = SeedState(ENTRY, 0, Plausible(OUT, OUT+4096))
        self.st.overrides[OUT] = bytes(4096)
        self.st.overrides[OUT+256] = struct.pack('<I', 3)

    def execute(self, value=1, lifted_contracts=None, exact=False):
        contracts = {TARGET: (4, value)}
        oracle = emu.Oracle(self.img, {'entry': ENTRY}, self.fn.ops,
                            stubs={TARGET: 0}, contracts=contracts)
        machine = emu.Uc(emu.UC_ARCH_X86, emu.UC_MODE_32)
        with patch.object(emu, 'Uc', return_value=machine):
            er = oracle.run(self.st, trace=True)
        self.oracle_tags = machine.reg_read(emu.X.UC_X86_REG_FPTAG)
        image.Image.dump(self.img, self.out/'image.bin', self.out/'stubs.bin', [(TARGET, 0)])
        run.append_callee_contracts(self.out/'stubs.bin', contracts if lifted_contracts is None else lifted_contracts)
        if not hasattr(self, 'objs'):
            self.objs = lifted.build_runtime(self.out/'obj', '-O1')
        import pcodelift
        base = pcodelift.FuncLifter
        class Exact(base):
            def __init__(self, *args, **kwargs):
                super().__init__(*args, **kwargs, x87='fp80-standalone')
        with patch.object(pcodelift, 'FuncLifter', Exact if exact else base):
            text, _ = lifted.lift(self.fn.doc(), set(), code_reader=self.img.read)
        ok, err, exe = lifted.compile_function(text, self.out/'fn', self.objs, '-O1')
        self.assertTrue(ok, err)
        lifted.write_cases(self.out/'cases.bin', ENTRY, oracle.pcs, 1000,
                           [(self.st, er.pages, True)], noret=oracle.noret_next)
        got, err = lifted.run_harness(exe, str(self.out/'image.bin'), str(self.out/'stubs.bin'), self.out/'cases.bin', 60)
        self.assertEqual(err, '')
        return er, got[0]

    def test_exact_outputs_stack_balance_top_and_preserved_older_value(self):
        for exact in (False, True):
            for value in (1, -7, 0, -(1 << 31), (1 << 31)-1):
                # Large values would overflow the fixture's FISTP after *3.
                if abs(value) > 100:
                    self.st.overrides[OUT+256] = struct.pack('<I', 1)
                else:
                    self.st.overrides[OUT+256] = struct.pack('<I', 3)
                with self.subTest(exact=exact, value=value):
                    er, lr = self.execute(value, exact=exact)
                    self.assertEqual(compare.classify(er, lr), ('pass', ''))
                    self.assertEqual(er.status, 'ok')
                    self.assertEqual(self.oracle_tags, 0xffff)
                    self.assertEqual(er.regs['ESP'], STACK_TOP+4)
                    self.assertEqual(len(er.calls), 12)
                    self.assertTrue(all(t == TARGET and esp == STACK_TOP-8 for t, esp, _ in er.calls))
                    expected = value * (1 if abs(value) > 100 else 3)
                    stores = {addr: v for _, addr, _, v in er.writes}
                    for i in range(12):
                        self.assertEqual(stores[OUT+4*i], expected & 0xffffffff)
                        self.assertEqual(stores[OUT+128+2*i] & 0x3800, 6 << 11)
                    self.assertEqual(stores[OUT+64], 1)
                    self.assertEqual(stores[OUT+160] & 0x3800, 0)

    def test_missing_push_wrong_return_and_wrong_cleanup_are_not_equivalent(self):
        for bad in ({TARGET: (4, None)}, {TARGET: (0, 1)}, {TARGET: (4, 2)}):
            with self.subTest(contract=bad):
                er, lr = self.execute(lifted_contracts=bad)
                self.assertEqual(compare.classify(er, lr)[0], 'fail')

    def test_cli_reports_explicit_contract_and_hits_compared_outputs(self):
        from make_fib_pe import build_pe
        (self.out/'input.exe').write_bytes(build_pe(self.code))
        (self.out/'input.jsonl').write_text(json.dumps(self.fn.doc())+'\n')
        (self.out/'meta.json').write_text('{"imports": []}')
        cases = {"cases": [{"mem": {str(OUT): bytes(4096).hex(),
                                    str(OUT+256): "03000000"}}]}
        (self.out/'cases.json').write_text(json.dumps(cases))
        src, mod, cwd = dict(lifted.SRC), sys.modules.get('pcodelift'), Path.cwd()
        self.addCleanup(os.chdir, cwd)
        self.addCleanup(lambda: (lifted.SRC.clear(), lifted.SRC.update(src)))
        self.addCleanup(lambda: sys.modules.__setitem__('pcodelift', mod))
        args = ['--pcode', str(self.out/'input.jsonl'), '--meta', str(self.out/'meta.json'),
                '--pe', str(self.out/'input.exe'), '--workdir', str(self.out/'cli'),
                '--funcs', 'all', '--seeds', '1', '--jobs', '1', '--no-context',
                '--cache-dir', '', '--cases', str(self.out/'cases.json'),
                '--stub', f'{TARGET:#x}=0', '--callee-contract', f'{TARGET:#x}=4=1']
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            rc = run.main(args)
        report = json.loads((self.out/'cli/report.json').read_text())
        self.assertEqual(rc, 0, report['functions'])
        self.assertEqual(report['meta']['callee_contracts'],
                         [{'addr': '0x00500000', 'cleanup': 4, 'x87_int': 1}])
        self.assertEqual(report['functions'][0]['verdict'], 'pass')

    def test_parser_bounds_and_duplicates(self):
        self.assertEqual(run.parse_callee_contracts(['0x500000=4=-7', '16=0']),
                         {TARGET: (4, -7), 16: (0, None)})
        for spec in ('1', '1=2=3=4', '-1=4', '1=65536', '1=-1', '1=4=2147483648', '1=4=nan'):
            with self.subTest(spec=spec), self.assertRaises(ValueError):
                run.parse_callee_contracts([spec])
        self.assertRaises(ValueError, run.parse_callee_contracts, ['1=4', '1=0'])

    def test_reject_malformed_contract_trailers(self):
        self.execute()
        path = self.out/'stubs.bin'
        raw = path.read_bytes()[:-24]
        for trailer in (b'D2', b'D2DX', b'D2DX'+struct.pack('<I', 1),
                        b'D2DX'+struct.pack('<5I', 1, TARGET, 65536, 1, 1),
                        b'D2DX'+struct.pack('<5I', 1, TARGET, 4, 2, 1),
                        b'D2DX'+struct.pack('<9I', 2, TARGET, 4, 1, 1, TARGET, 4, 1, 1)):
            path.write_bytes(raw+trailer)
            got, err = lifted.run_harness(self.out/'fn/harness', str(self.out/'image.bin'), str(path), self.out/'cases.bin', 60)
            self.assertFalse(got)
            self.assertIn('harness failed', err)


if __name__ == '__main__':
    unittest.main()
