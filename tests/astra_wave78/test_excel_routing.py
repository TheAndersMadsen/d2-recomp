#!/usr/bin/env python3
"""Authored routing only; no game image, engine invocation or wrapper admission."""
import contextlib
import copy
import importlib.util
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/recomp'))
import build_game as build
import pcodelift as pl

PARENT = ROOT / 'build/w78-excel-routing'
PARENT.mkdir(parents=True, exist_ok=True)
E = build.EXCEL_ENTRY


def node(space, value):
    return {'space': space, 'offset': value, 'size': 4}


def module():
    m = pl.Module()
    m.binary = 'authored-w78'
    m.language_id = 'x86:LE:32:default'
    def op(pc, kind, inputs, output=None):
        return {'pc': pc, 'next': pc + 1, 'seq': 0, 'op': kind,
                'inputs': inputs, 'out': [output] if output else []}
    # The authored fallback increments EAX and simulates RET20's ESP advance.
    m.functions[E] = {'entry': E, 'name': 'authored_original', 'ops': [
        op(E, 'INT_ADD', [node('register', 0), node('const', 7)], node('register', 0)),
        op(E+1, 'INT_ADD', [node('register', 16), node('const', 24)], node('register', 16)),
        op(E+2, 'RETURN', [])]}
    for entry, dest in [(0x1000, node('ram', E)), (0x2000, node('register', 8))]:
        m.functions[entry] = {'entry': entry, 'name': 'authored_caller', 'ops': [
            op(entry, 'CALL' if entry == 0x1000 else 'CALLIND', [dest]),
            op(entry+1, 'RETURN', [])]}
    return m


WRAPPER = '''#include "game_protos.h"
unsigned d2r_fixture_calls;
void d2r_excel_game_compile(d2r_cpu *c) {
    ++d2r_fixture_calls;
    if (d2r_reg_get(c, D2R_REG_ECX, 4) == 1) {
        d2r_reg_put(c, D2R_REG_EAX, 4, 99);
        d2r_reg_put(c, D2R_REG_ESP, 4, d2r_reg_get(c, D2R_REG_ESP, 4) + 24);
        return;
    }
    d2r_excel_original_006bee20(c);
}
'''
HARNESS = '''#include "game_protos.h"
#include <assert.h>
#include <stdio.h>
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern unsigned d2r_fixture_calls;
static unsigned traps;
static void trap(const char *what, uint32_t pc, void *user) {
    (void)what; (void)pc; (void)user; ++traps;
}
static void reset(d2r_cpu *c, unsigned handled) {
    d2r_cpu_init(c, NULL);
    d2r_reg_put(c, D2R_REG_EAX, 4, 10);
    d2r_reg_put(c, D2R_REG_ECX, 4, handled);
    d2r_reg_put(c, D2R_REG_EDX, 4, 0x006bee20);
    d2r_reg_put(c, D2R_REG_ESP, 4, 0x8000);
    d2r_reg_put(c, D2R_REG_EBX, 4, 0x12345678);
}
int main(void) {
    d2r_cpu c, original;
    d2r_set_targets(g_d2r_targets, g_d2r_target_count);
    assert(d2r_find_target(0x006bee20)->fn == f_006bee20);
    for (unsigned handled = 0; handled < 2; ++handled) {
        for (unsigned route = 0; route < 3; ++route) {
            reset(&c, handled);
            original = c;
            unsigned before = d2r_fixture_calls;
            if (route == 0) f_00001000(&c);
            else if (route == 1) f_00002000(&c);
            else d2r_dispatch(&c, 0x006bee20, 0);
            assert(d2r_fixture_calls == before + 1);
            assert(d2r_reg_get(&c, D2R_REG_EAX, 4) == (handled ? 99 : 17));
            assert(d2r_reg_get(&c, D2R_REG_ESP, 4) == 0x8018);
            assert(d2r_reg_get(&c, D2R_REG_EBX, 4) == 0x12345678);
            if (!handled) {
                d2r_excel_original_006bee20(&original);
                assert(memcmp(&original, &c, sizeof c) == 0);
                assert(d2r_fixture_calls == before + 1);
            }
        }
    }
    /* Even a forged public certificate cannot make this candidate cooperative. */
    d2r_guest_certificate cert = {f_006bee20, D2R_COOPERATIVE_ABI};
    const d2r_guest_certificate *certs[] = {&cert};
    d2r_guest_session *s = d2r_guest_session_create(certs, 1);
    assert(s);
    reset(&c, 1);
    d2r_cpu_bind_session(&c, s);
    unsigned before = d2r_fixture_calls;
    d2r_cpu_set_trap(trap, NULL);
    f_006bee20(&c);
    assert(traps == 1 && d2r_fixture_calls == before);
    d2r_guest_session_destroy(s);
    puts("PASS authored direct + CALLIND + dispatch: handled/fallback, CPU/ESP parity, no recursion, session rejected");
}
'''


class Routing(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix='routing-', dir=PARENT))
        self.image = self.root / 'authored-image'
        self.image.write_bytes(b'W78 authored identity fixture; not a PE or game')
        self.wrapper = self.root / 'wrapper.c'
        self.wrapper.write_text(WRAPPER)

    def lift(self, name, m=None, enabled=True, builder=build):
        with contextlib.redirect_stdout(io.StringIO()):
            return builder.lift_all(m or module(), {}, self.root / name, 1, 1,
                **({'excel_wrapper': self.wrapper, 'image': self.image} if enabled else {}))

    def pinned(self):
        # Test-only substitution; the production CLI has no hash override.
        return patch.object(build, 'EXCEL_IMAGE_SHA256', build.file_sha256(self.image))

    def test_actual_pin_and_rejected_configurations(self):
        self.assertEqual(build.EXCEL_IMAGE_SHA256,
            '0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178')
        with self.assertRaisesRegex(ValueError, 'SHA256'):
            self.lift('wrong-image')
        for options in ([], ['--proof'], ['--proof-only'], ['--oracle-run', 'unused'],
                        ['--lift-only', '--cooperative-certificates'],
                        ['--lift-only', '--cooperative-native-audits', 'unused'],
                        ['--lift-only', '--supplement-manifest', 'unused']):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as e:
                build.main(['--excel-wrapper-source', str(self.wrapper), *options])
            self.assertEqual(e.exception.code, 2)
        self.assertFalse((self.root / 'wrong-image').exists())
        with contextlib.redirect_stderr(io.StringIO()) as err:
            rc = build.main(['--excel-wrapper-source', str(self.wrapper),
                             '--image', str(self.image), '--lift-only',
                             '--out', str(self.root/'wrong-cli')])
        self.assertEqual(rc, 1)
        self.assertIn('SHA256', err.getvalue())
        self.assertFalse((self.root/'wrong-cli').exists())

    def test_cli_candidate_is_lift_only(self):
        from make_fib_pe import build_pe
        self.image.write_bytes(build_pe(b"\xc3"))
        pcode = self.root/'authored.jsonl'
        pcode.write_text(''.join(json.dumps(f)+'\n' for f in module().functions.values()))
        meta = self.root/'meta.json'
        meta.write_text('{"functions": []}')
        out = self.root/'cli'
        with self.pinned(), contextlib.redirect_stdout(io.StringIO()), \
                patch.object(build, 'compile_all') as compile_all:
            rc = build.main(['--image', str(self.image), '--pcode', str(pcode),
                             '--meta', str(meta), '--out', str(out), '-j', '1',
                             '--lift-only', '--excel-wrapper-source', str(self.wrapper)])
        self.assertEqual(rc, 0)
        compile_all.assert_not_called()
        self.assertFalse((out/build.LIBNAME).exists())
        report = json.loads((out/'build_report.json').read_text())
        self.assertEqual(report['status'], 'lifted')
        self.assertEqual(report['provenance']['excel_routing']['sha256'],
                         build.file_sha256(out/'excel_routing.json'))
        with contextlib.redirect_stdout(io.StringIO()), \
                patch.object(build.subprocess, 'run') as run:
            self.assertEqual(build.run_proof('unused', out, out/build.LIBNAME, self.image), 1)
        run.assert_not_called()
        self.assertIn('proof integration is unsupported',
                      json.loads((out/'proof_report.json').read_text())['reason'])

    def test_shape_and_duplicate_guards(self):
        with self.pinned():
            for kind in ('missing', 'alt', 'crt', 'cooperative', 'trapped'):
                m = module()
                if kind == 'missing': del m.functions[E]
                if kind == 'alt': m.alt_owner[E+1] = E
                if kind == 'crt': m.crt_overrides[E] = 'other'
                if kind == 'cooperative': m.cooperative_exit = True
                if kind == 'trapped': m.functions[E]['ops'][0]['op'] = 'BOGUS'
                with self.subTest(kind=kind), self.assertRaises(ValueError):
                    self.lift(kind, m)
            with self.assertRaisesRegex(ValueError, 'duplicate generated/native'):
                build.lift_all(module(), {E: 'duplicate'}, self.root/'duplicate', 1, 1,
                               excel_wrapper=self.wrapper, image=self.image)

    def test_deterministic_source_identity_and_stale_output(self):
        with self.pinned():
            self.lift('a')
            self.lift('b')
            a = (self.root/'a/excel_routing.json').read_bytes()
            self.assertEqual(a, (self.root/'b/excel_routing.json').read_bytes())
            self.assertFalse((self.root/'a/cooperative_certificates.json').exists())
            self.wrapper.write_text(WRAPPER + '\n/* changed authored source */\n')
            self.lift('changed')
            self.assertNotEqual(a, (self.root/'changed/excel_routing.json').read_bytes())
            with self.assertRaisesRegex(ValueError, 'fresh output'):
                self.lift('a')
            with self.assertRaisesRegex(ValueError, 'cannot reuse'):
                self.lift('a', enabled=False)
            with contextlib.redirect_stderr(io.StringIO()) as err:
                rc = build.main(['--proof-only', '--out', str(self.root/'a')])
            self.assertEqual(rc, 1)
            self.assertIn('cannot reuse', err.getvalue())
            self.lift('default', enabled=False)  # worker option must reset
            self.assertNotIn('d2r_excel_', (self.root/'default/src/game_protos.h').read_text())

    def test_default_matches_committed_builder_and_certificates(self):
        baseline = self.root / 'baseline.py'
        baseline.write_bytes(subprocess.check_output(
            ['git', 'show', '60335ed:tools/recomp/build_game.py'], cwd=ROOT))
        spec = importlib.util.spec_from_file_location('w78_baseline', baseline)
        old = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(old)
        old.ROOT, old.CONTRACTS = build.ROOT, build.CONTRACTS
        # Fork workers resolve their defining module by name.
        sys.modules[old.__name__] = old
        for cooperative in (False, True):
            m = module()
            m.cooperative_exit = cooperative
            name = str(cooperative)
            for builder, suffix in ((build, 'new'), (old, 'old')):
                self.lift(name+suffix, copy.deepcopy(m), enabled=False, builder=builder)
            for p in (self.root/(name+'new')/'src').iterdir():
                self.assertEqual(p.read_bytes(),
                    (self.root/(name+'old')/'src'/p.name).read_bytes(), p.name)
            if cooperative:
                self.assertEqual((self.root/(name+'new')/'cooperative_certificates.json').read_bytes(),
                    (self.root/(name+'old')/'cooperative_certificates.json').read_bytes())

    def test_native_routing_gcc_and_clang(self):
        with self.pinned():
            sources, _ = self.lift('native')
        harness = self.root / 'harness.c'
        harness.write_text(HARNESS)
        for cc in ('gcc', 'clang'):
            self.assertIsNotNone(shutil.which(cc))
            exe = self.root / cc
            result = subprocess.run([cc, '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                '-I', str(ROOT/'runtime/include'), '-I', str(self.root/'native/src'),
                *map(str, sources), str(harness), str(ROOT/'runtime/src/cpu.c'),
                str(ROOT/'runtime/src/address_space.c'), '-lm', '-o', str(exe)],
                capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout+run.stderr)
            print(cc + ': ' + run.stdout.strip())


if __name__ == '__main__':
    unittest.main(verbosity=2)
