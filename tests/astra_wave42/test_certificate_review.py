#!/usr/bin/env python3
"""Independent authored certificate review; no game inputs or launch claim."""
import copy
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PARENT = ROOT / 'build/w42-certificate-review'
PARENT.mkdir(parents=True, exist_ok=True)
RUN = Path(tempfile.mkdtemp(prefix='run-', dir=PARENT))
INPUTS = (list((ROOT / 'tools/recomp').glob('*.py')) +
          list((ROOT / 'runtime/include/d2r').glob('*.h')) +
          [ROOT / 'runtime/src/cpu.c', ROOT / 'runtime/src/address_space.c',
           ROOT / 'metadata/win32-import-contracts.json', Path(__file__).resolve()])
MANIFEST = {}
for path in INPUTS:
    rel = path.relative_to(ROOT)
    dest = RUN / rel
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(path, dest)
    MANIFEST[str(rel)] = hashlib.sha256(dest.read_bytes()).hexdigest()
(RUN / 'manifest.json').write_text(json.dumps(MANIFEST, indent=2) + '\n')
(RUN / 'build').mkdir()
(RUN / 'tmp').mkdir()
os.environ['TMPDIR'] = str(RUN / 'tmp')
sys.dont_write_bytecode = True
sys.path.insert(0, str(RUN / 'tools/recomp'))
import build_game as build
import pcodelift as pl


def module():
    m = pl.Module()
    m.cooperative_exit = True
    m.binary = 'authored-wave42'
    m.language_id = 'x86:LE:32:default'
    reg = {'space': 'register', 'offset': 0, 'size': 4}
    for entry in (0x1000, 0x2000):
        m.functions[entry] = {'entry': entry, 'name': 'authored', 'size': 2,
            'ops': [
                {'pc': entry, 'next': entry + 1, 'seq': 0, 'op': 'COPY',
                 'inputs': [{'space': 'const', 'offset': 7, 'size': 4}], 'out': [reg]},
                {'pc': entry + 1, 'next': entry + 2, 'seq': 0, 'op': 'RETURN',
                 'inputs': [reg], 'out': []}]}
    m.alt_owner[0x1001] = 0x1000
    return m


class Review(unittest.TestCase):
    def setUp(self):
        self.out = Path(tempfile.mkdtemp(prefix='case-', dir=RUN / 'build'))

    def audit(self, m, thunks):
        return {'schema_version': 1, 'abi': 1, 'overrides': [
            {'entry': e, 'symbol': m.cname_of(e),
             'source_sha256': hashlib.sha256(body.encode()).hexdigest(),
             'audit': 'Authored direct tail forwarder; generated callee guards entry.'}
            for e, body in sorted(thunks.items())]}

    def write_audit(self, doc):
        path = self.out / 'audit.json'
        path.write_text(json.dumps(doc))
        return path

    def thunks(self, m):
        # Authored E9 -0x1005 at 0x3000 forwards to authored 0x2000.
        return build.synthesize_thunks(m, lambda e, n: bytes.fromhex('e9fbefffff'),
            {'functions': [{'entry': 0x3000, 'is_thunk': True, 'name': 'authored'}]})

    def test_certificate_coverage_matrix(self):
        m = module()
        entries = m.entry_names(set(m.functions))
        text = pl.emit_tu(m, set(m.functions), {
            e: pl.FuncLifter(f, m, set(m.functions)) for e, f in m.functions.items()})
        line = 'const d2r_guest_certificate d2r_coop_f_00001001 = { f_00001001, 1u };'
        self.assertIn(line, text)
        self.assertEqual(build.collect_cooperative_certificates(m, entries, [text]),
                         ['d2r_coop_' + m.cname_of(e) for e in entries])
        variants = {
            'missing-alt': text.replace(line, ''),
            'duplicate': text + '\n' + line,
            'old-abi': text.replace(line, line.replace('1u', '0u')),
            'future-abi': text.replace(line, line.replace('1u', '2u')),
            'malformed': text.replace(line, line.replace('1u', 'D2R_COOPERATIVE_ABI')),
            'wrong-function': text.replace(line, line.replace('{ f_00001001', '{ f_00002000')),
            'extra': text + '\n' + line.replace('00001001', '00003000'),
        }
        for name, source in variants.items():
            with self.subTest(name=name), self.assertRaises(ValueError):
                build.collect_cooperative_certificates(m, entries, [source])
        for targets in ([], entries + [0x1000]):
            with self.subTest(targets=targets), self.assertRaises(ValueError):
                build.collect_cooperative_certificates(m, targets, [text])
        print('COLLECTOR_REJECTIONS 9')

    def test_native_audit_matrix(self):
        m = module()
        thunks = self.thunks(m)
        valid = self.audit(m, thunks)
        path = self.write_audit(valid)
        self.assertEqual(len(build.audited_native_certificates(m, thunks, path)), 1)
        self.assertEqual(build.audited_native_certificates(m, {}, None), [])
        variants = []
        for field, value in [('entry', True), ('entry', 0x4000), ('symbol', 'f_00002000'),
                             ('source_sha256', '0' * 64), ('audit', ' \n\t'),
                             ('audit', 1)]:
            doc = copy.deepcopy(valid)
            doc['overrides'][0][field] = value
            variants.append(doc)
        for field, value in [('schema_version', True), ('abi', True), ('abi', 0),
                             ('overrides', {}), ('extra', 0)]:
            doc = copy.deepcopy(valid)
            doc[field] = value
            variants.append(doc)
        variants += [dict(valid, overrides=[]),
                     dict(valid, overrides=valid['overrides'] * 2), []]
        for i, doc in enumerate(variants):
            with self.subTest(case=i), self.assertRaises(ValueError):
                build.audited_native_certificates(m, thunks, self.write_audit(doc))
        path.write_text('{"schema_version":1,"abi":1,"overrides":[],"abi":1}')
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            build.audited_native_certificates(m, {}, path)
        with self.assertRaisesRegex(ValueError, 'missing'):
            build.lift_all(m, thunks, self.out / 'missing', 1, 1)
        path = self.write_audit(valid)
        with self.assertRaisesRegex(ValueError, 'mismatch'):
            build.lift_all(m, {0x3000: thunks[0x3000] + '\n'},
                           self.out / 'changed-body', 1, 1, path)
        with self.assertRaisesRegex(ValueError, 'mismatch'):
            build.audited_native_certificates(m, {}, path)
        print('NATIVE_REJECTIONS 18')

    def test_override_and_lifter_gates(self):
        for entry in (0x1000, 0x1001):
            m = module()
            thunks = {entry: 'void ' + m.cname_of(entry) + '(d2r_cpu *c) { (void)c; }'}
            with self.subTest(entry=entry), self.assertRaisesRegex(ValueError, 'duplicate'):
                build.lift_all(m, thunks, self.out / str(entry), 1, 1,
                               self.write_audit(self.audit(m, thunks)))
        for kind in ('crt', 'CALLOTHER', 'UNKNOWN_REVIEW_OPCODE'):
            m = module()
            thunks = self.thunks(m)
            if kind == 'crt':
                m.crt_overrides[0x1000] = 'unreviewed_override'
            else:
                m.functions[0x1000]['ops'][0]['op'] = kind
            with self.subTest(kind=kind), self.assertRaises((ValueError, pl.LiftError)):
                build.lift_all(m, thunks, self.out / kind, 1, 1,
                               self.write_audit(self.audit(m, thunks)))
        print('OVERRIDE_GATES_REJECTED 5')

    def test_linked_catalogue_and_override(self):
        m = module()
        thunks = self.thunks(m)
        paths, _ = build.lift_all(m, thunks, self.out, 1, 1,
                                 self.write_audit(self.audit(m, thunks)))
        doc = json.loads((self.out / 'cooperative_certificates.json').read_text())
        self.assertEqual(doc['entries'], [0x1000, 0x1001, 0x2000, 0x3000])
        self.assertEqual(len(doc['symbols']), 4)
        cc = shutil.which(os.environ.get('CC', 'cc'))
        self.assertIsNotNone(cc)
        flags = ['-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                 '-Wno-unused-parameter']
        objects, results, _ = build.compile_all(cc, paths, self.out, flags, 1)
        self.assertTrue(all(r['rc'] == 0 for r in results), results)
        lib = self.out / build.LIBNAME
        build.archive(objects, lib)
        harness = self.out / 'harness.c'
        harness.write_text('''#include "game_protos.h"
#include <assert.h>
int main(void) {
  assert(d2r_game_validate_certificates());
  assert(g_d2r_game_certificate_count == 4);
  d2r_guest_session *s = d2r_game_create_guest_session(); assert(s);
  d2r_cpu c; d2r_cpu_init(&c, NULL); d2r_cpu_bind_session(&c, s);
  for (unsigned i = 0; i < 4; ++i)
    assert(d2r_guest_admit(&c, g_d2r_game_certificates[i]->fn));
  f_00003000(&c); assert(d2r_reg_get(&c, 0, 4) == 7);
  assert(d2r_guest_request_stop(&c, 9));
  d2r_reg_put(&c, 0, 4, 42); f_00003000(&c);
  assert(d2r_reg_get(&c, 0, 4) == 42);
  d2r_cpu_bind_session(&c, NULL); d2r_guest_session_destroy(s);
}
''')
        exe = self.out / 'probe'
        base = ['nice', '-n', '10', cc, *flags, '-I' + str(RUN / 'runtime/include'),
                '-I' + str(self.out / 'src'), str(harness)]
        tail = [str(lib), str(RUN / 'runtime/src/cpu.c'),
                str(RUN / 'runtime/src/address_space.c'), '-lm', '-lpthread', '-o', str(exe)]

        def link(extra=(), succeeds=True):
            result = subprocess.run(base + list(extra) + tail, capture_output=True, text=True)
            (self.out / ('link-%02d.log' % len(list(self.out.glob('link-*.log'))))).write_text(
                result.stdout + result.stderr)
            if succeeds:
                self.assertEqual(result.returncode, 0, result.stderr)
                subprocess.run([str(exe)], check=True, capture_output=True, text=True)
            else:
                self.assertNotEqual(result.returncode, 0, result.stderr)
            return result.stderr

        link()
        print('LINKED_NATIVE_ALT_CATALOGUE_PASS entries=4 stop_guard=1')
        replacement = self.out / 'override.c'
        replacement.write_text('#include "game_protos.h"\nvoid f_00001000(d2r_cpu *c) '
                               '{ d2r_reg_put(c, 0, 4, 99); }\n')
        diagnostic = link([str(replacement)], succeeds=False)
        self.assertIn('f_00001000', diagnostic)
        self.assertTrue('multiple definition' in diagnostic or 'duplicate symbol' in diagnostic,
                        diagnostic)
        print('UNREVIEWED_FUNCTION_ONLY_OVERRIDE_LINK_REJECTED')
        harness.write_text('#include "game_protos.h"\n#include <assert.h>\n'
            'int main(void) { assert(!d2r_game_validate_certificates()); '
            'assert(!d2r_game_create_guest_session()); }\n')
        targets = (self.out / 'src/targets.c').read_text()
        variants = {
            'target-count': targets.replace('g_d2r_target_count = 4u', 'g_d2r_target_count = 3u'),
            'target-address': targets.replace('0x00001001u', '0x00001002u'),
            'target-function': targets.replace('0x00001001u, f_00001001', '0x00001001u, f_00002000'),
        }
        for name, source in variants.items():
            self.assertNotEqual(source, targets)
            path = self.out / (name + '.c')
            path.write_text(source)
            with self.subTest(name=name):
                link([str(path)])
        native = (self.out / 'src/game_thunks.c').read_text()
        for name, source in {
            'native-old-abi': native.replace('{ f_00003000, 1u }', '{ f_00003000, 0u }'),
            'native-wrong-function': native.replace('{ f_00003000, 1u }', '{ f_00002000, 1u }'),
        }.items():
            self.assertNotEqual(source, native)
            path = self.out / (name + '.c')
            path.write_text(source)
            with self.subTest(name=name):
                link([str(path)])
        print('LINKED_MISMATCH_REJECTIONS 5')
        # Remove one actual certificate and link objects directly: the catalogue's
        # strong reference must fail, rather than merely validating a JSON list.
        shard = self.out / 'src/game_000.c'
        missing = self.out / 'missing.c'
        original = shard.read_text()
        line = 'const d2r_guest_certificate d2r_coop_f_00001001 = { f_00001001, 1u };'
        self.assertIn(line, original)
        missing.write_text(original.replace(line, ''))
        selected_objects = [str(row['obj']) for row in results
                            if Path(row['src']) != shard.resolve()]
        tail[0:1] = selected_objects
        diagnostic = link([str(missing)], succeeds=False)
        self.assertIn('d2r_coop_f_00001001', diagnostic)
        self.assertTrue('undefined reference' in diagnostic or 'undefined symbol' in diagnostic,
                        diagnostic)
        print('MISSING_LINKED_CERTIFICATE_REJECTED')


if __name__ == '__main__':
    print('FROZEN_RUN', RUN, flush=True)
    result = unittest.main(exit=False)
    drift = [path for path, digest in MANIFEST.items()
             if not (ROOT / path).exists() or
             hashlib.sha256((ROOT / path).read_bytes()).hexdigest() != digest]
    (RUN / 'drift.json').write_text(json.dumps(drift, indent=2) + '\n')
    print('LIVE_DRIFT', json.dumps(drift), flush=True)
    raise SystemExit(not result.result.wasSuccessful())
