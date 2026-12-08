#!/usr/bin/env python3
"""Authored translation/catalogue checks; no private game or launch acceptance."""
import copy
import hashlib
import contextlib
import io
import os
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PARENT = ROOT / 'build/w41-certificate-assembly'
PARENT.mkdir(parents=True, exist_ok=True)
RUN = Path(tempfile.mkdtemp(prefix='run-', dir=PARENT))
# Freeze the compiler closure, including the build/lifter Python imports.
FILES = list((ROOT / 'tools/recomp').glob('*.py')) + list(
    (ROOT / 'runtime/include/d2r').glob('*.h')) + [
    ROOT / 'runtime/src/cpu.c', ROOT / 'runtime/src/address_space.c',
    ROOT / 'metadata/win32-import-contracts.json', Path(__file__).resolve()]
MANIFEST = {}
for path in FILES:
    rel = path.relative_to(ROOT)
    dst = RUN / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(path, dst)
    MANIFEST[str(rel)] = hashlib.sha256(dst.read_bytes()).hexdigest()
(RUN / 'manifest.json').write_text(json.dumps(MANIFEST, indent=2))
sys.path.insert(0, str(RUN / 'tools/recomp'))
import build_game as build
import pcodelift as pl
# Frozen source roots, owned artifact destination; do not mutate global ROOT.
(RUN / 'build').mkdir()


def module():
    m = pl.Module()
    m.cooperative_exit = True
    m.binary = 'authored-certificate-test'
    m.language_id = 'x86:LE:32:default'
    reg = {'space': 'register', 'offset': 0, 'size': 4}
    def op(pc, name, ins, out=None):
        return {'pc': pc, 'next': pc + 1, 'seq': 0, 'op': name,
                'inputs': ins, 'out': [out] if out else []}
    for e in (0x1000, 0x2000):
        m.functions[e] = {'entry': e, 'name': 'authored', 'size': 2, 'ops': [
            op(e, 'COPY', [{'space': 'const', 'offset': 7, 'size': 4}], reg),
            op(e + 1, 'RETURN', [reg])]}
    m.alt_owner[0x1001] = 0x1000
    return m


class Certificates(unittest.TestCase):
    def setUp(self):
        self.out = Path(tempfile.mkdtemp(prefix='case-', dir=RUN / 'build'))

    def test_collect_fail_closed(self):
        m = module()
        entries = m.entry_names(set(m.functions))
        text = pl.emit_tu(m, set(m.functions), {
            e: pl.FuncLifter(f, m, set(m.functions)) for e, f in m.functions.items()})
        self.assertEqual(len(build.collect_cooperative_certificates(m, entries, [text])), 3)
        cases = [[], [text, text], [text.replace(', 1u };', ', 0u };')],
                 [text.replace('{ f_00001000,', '{ f_00002000,')],
                 [text.replace('d2r_coop_f_00001000', 'd2r_coop_f_00003000')],
                 [text.replace('1u };', 'D2R_COOPERATIVE_ABI };')]]
        for texts in cases:
            with self.subTest(texts=len(texts)), self.assertRaises(ValueError):
                build.collect_cooperative_certificates(m, entries, texts)
        with self.assertRaises(ValueError):
            build.collect_cooperative_certificates(m, [], [])

    def test_lifter_rejections_and_legacy(self):
        for kind in ('CALLOTHER', 'BOGUS', 'crt'):
            m = module()
            if kind == 'crt':
                m.crt_overrides[0x1000] = 'unaudited'
            else:
                m.functions[0x1000]['ops'][0]['op'] = kind
            with self.subTest(kind=kind), self.assertRaises((ValueError, pl.LiftError)):
                build.lift_all(m, {}, self.out / kind, 1, 1)
        m = module()
        m.cooperative_exit = False
        paths, _ = build.lift_all(m, {}, self.out / 'legacy', 1, 1)
        self.assertFalse(any('cooperative_certificates' in p.name for p in paths))
        self.assertNotIn('d2r_coop_', ''.join(p.read_text() for p in paths))

    def test_explicit_native_audit(self):
        m = module()
        thunks = build.synthesize_thunks(m, lambda e, n: bytes.fromhex('e9fbefffff'),
            {'functions': [{'entry': 0x3000, 'is_thunk': True, 'name': 'authored'}]})
        with self.assertRaisesRegex(ValueError, 'missing'):
            build.lift_all(m, thunks, self.out / 'missing', 1, 1)
        row = {'entry': 0x3000, 'symbol': m.cname_of(0x3000),
               'source_sha256': hashlib.sha256(thunks[0x3000].encode()).hexdigest(),
               'audit': 'Authored tail forwarder to generated 0x2000; no post-call effects.'}
        doc = {'schema_version': 1, 'abi': 1, 'overrides': [row]}
        path = self.out / 'audits.json'
        path.write_text(json.dumps(doc))
        paths, _ = build.lift_all(m, thunks, self.out / 'valid', 1, 1, path)
        self.assertEqual(len(json.loads((self.out / 'valid/cooperative_certificates.json').read_text())['entries']), 4)
        _, results, _ = build.compile_all(
            shutil.which(os.environ.get('CC', 'cc')), paths, self.out / 'valid',
            ['-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter'], 1)
        self.assertTrue(all(r['rc'] == 0 for r in results), results)
        for change in ('duplicate', 'hash', 'abi', 'entry', 'audit', 'symbol', 'schema'):
            bad = copy.deepcopy(doc)
            if change == 'duplicate': bad['overrides'].append(row)
            elif change == 'abi': bad['abi'] = 0
            elif change == 'schema': bad['schema_version'] = True
            else: bad['overrides'][0][{'hash': 'source_sha256'}.get(change, change)] = ''
            path.write_text(json.dumps(bad))
            with self.subTest(change=change), self.assertRaises(ValueError):
                build.audited_native_certificates(m, thunks, path)
        path.write_text('{"schema_version":1,"schema_version":1,"abi":1,"overrides":[]}')
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            build.audited_native_certificates(m, {}, path)

    def test_cli_authored_image(self):
        from make_fib_pe import build_pe
        image = self.out / 'authored.exe'
        image.write_bytes(build_pe(bytes.fromhex('b807000000c3')))
        m = module()
        f = copy.deepcopy(m.functions[0x2000])
        f['entry'] = 0x401000
        for op in f['ops']:
            op['pc'] += 0x3ff000
            op['next'] += 0x3ff000
        pcode = self.out / 'authored.jsonl'
        pcode.write_text(json.dumps(f) + '\n')
        meta = self.out / 'meta.json'
        meta.write_text('{"functions": []}')
        output = self.out / 'cli'
        args = ['--pcode', str(pcode), '--meta', str(meta), '--image', str(image),
                '--no-supplement', '--out', str(output), '-j', '1',
                '--cooperative-certificates']
        with contextlib.redirect_stdout(io.StringIO()) as log:
            self.assertEqual(build.main(args), 0, log.getvalue())
        report = json.loads((output / 'build_report.json').read_text())
        self.assertEqual(report['status'], 'archived')
        self.assertIn('cooperative_certificates', report['provenance'])
        print('AUTHORED_CLI_ARCHIVE_PASS')

    def test_real_build_and_session(self):
        m = module()
        paths, stats = build.lift_all(m, {}, self.out, 1, 1)
        self.assertEqual(len(stats), 2)
        with self.assertRaisesRegex(ValueError, 'fresh'):
            build.lift_all(m, {}, self.out, 1, 1)
        cc = shutil.which(os.environ.get('CC', 'cc'))
        self.assertIsNotNone(cc)
        harness = self.out / 'harness.c'
        harness.write_text('''#include "game_protos.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    assert(d2r_game_validate_certificates());
    assert(g_d2r_game_certificate_count == 3);
    d2r_guest_session *s = d2r_game_create_guest_session();
    assert(s);
    d2r_cpu c; d2r_cpu_init(&c, NULL); d2r_cpu_bind_session(&c, s);
    assert(d2r_guest_admit(&c, f_00001000));
    assert(d2r_guest_admit(&c, f_00001001));
    assert(d2r_guest_admit(&c, f_00002000));
    f_00001000(&c); assert(d2r_reg_get(&c, 0, 4) == 7);
    assert(d2r_guest_request_stop(&c, 9));
    d2r_reg_put(&c, 0, 4, 42); f_00002000(&c);
    assert(d2r_reg_get(&c, 0, 4) == 42);
    assert(!d2r_guest_admit(&c, f_00001000));
    d2r_cpu_bind_session(&c, NULL); d2r_guest_session_destroy(s);
    puts("REAL_SESSION_PASS entries=3 stop_guard=1");
}
''')
        flags = ['-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                 '-Wno-unused-parameter', '-I' + str(self.out / 'src')]
        objs, results, _ = build.compile_all(cc, paths, self.out, flags, 1)
        self.assertTrue(all(r['rc'] == 0 for r in results), results)
        lib = self.out / build.LIBNAME
        build.archive(objs, lib)
        exe = self.out / 'session'
        cmd = ['nice', '-n', '10', cc, *flags, '-I' + str(RUN / 'runtime/include'),
               str(harness), str(lib), str(RUN / 'runtime/src/cpu.c'),
               str(RUN / 'runtime/src/address_space.c'), '-lm', '-lpthread', '-o', str(exe)]
        subprocess.run(cmd, check=True, capture_output=True, text=True)
        result = subprocess.run([str(exe)], check=True, capture_output=True, text=True)
        print(result.stdout.strip())
        # Corrupt actual linked certificate ABI, bypassing collection deliberately:
        # the exported launch constructor must still refuse it at runtime.
        source = self.out / 'src/game_000.c'
        original = source.read_text()
        source.write_text(original.replace(', 1u };', ', 0u };'))
        harness.write_text('#include "game_protos.h"\n#include <assert.h>\n'
                           'int main(void) { assert(!d2r_game_validate_certificates()); '
                           'assert(!d2r_game_create_guest_session()); }\n')
        cmd[cmd.index(str(lib))] = str(source)
        cmd.insert(cmd.index(str(source)) + 1, str(lib))
        subprocess.run(cmd, check=True, capture_output=True, text=True)
        subprocess.run([str(exe)], check=True)
        print('LINKED_OLD_ABI_REJECTED')
        source.write_text(original.replace('{ f_00001000, 1u };',
                                           '{ f_00002000, 1u };'))
        subprocess.run(cmd, check=True, capture_output=True, text=True)
        subprocess.run([str(exe)], check=True)
        print('LINKED_WRONG_FUNCTION_REJECTED')


if __name__ == '__main__':
    print('FROZEN_RUN', RUN, flush=True)
    result = unittest.main(exit=False)
    drift = [p for p, h in MANIFEST.items()
             if not (ROOT / p).exists() or hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != h]
    print('LIVE_DRIFT', json.dumps(drift))
    raise SystemExit(not result.result.wasSuccessful())
