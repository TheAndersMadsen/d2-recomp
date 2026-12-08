#!/usr/bin/env python3
"""Synthetic tests: Rich bounds/ambiguity and facts-only catalogue integrity."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import struct
import shutil
import subprocess
import sys
import tempfile
import tomllib
import unittest
from unittest.mock import patch
import crt_match as crt


def image(records=((109, 50727, 164), (110, 50727, 506))):
    data = bytearray(512); data[:2] = b"MZ"; struct.pack_into("<I", data, 60, 0x180)
    data[0x180:0x184] = b"PE\0\0"; data[0x19a:0x19c] = bytes([8, 0])
    key = 0x31415926; words = [0x536e6144, 0, 0, 0]
    for product, build, count in records: words += [(product << 16) | build, count]
    for i, word in enumerate(words): struct.pack_into("<I", data, 0x80+i*4, word ^ key)
    end = 0x80 + len(words)*4; data[end:end+4] = b"Rich"; struct.pack_into("<I", data, end+4, key)
    return bytes(data)


class RichTests(unittest.TestCase):
    def test_decode(self):
        r = crt.rich_header(image()); self.assertEqual((r['linker_major'], r['linker_minor']), (8, 0))
        self.assertEqual(r['records'][0], {'product':109,'build':50727,'count':164,'name':'Utc1400_C'})

    def test_unknown_product(self):
        self.assertEqual(crt.rich_header(image(((60000, 100, 1),)))['records'][0]['name'], 'unknown')

    def test_no_rich(self):
        data = bytearray(image()); data[0x80:0x100] = bytes(128)
        self.assertEqual(crt.rich_header(data)['records'], [])

    def test_bad_layout(self):
        for index in (0, 60, 0x80, 0x84, 0x180):
            data = bytearray(image()); data[index] ^= 127
            with self.assertRaises(ValueError): crt.rich_header(data)

    def test_every_truncation(self):
        data = image()
        for n in range(0x19c):
            with self.assertRaises(ValueError): crt.rich_header(data[:n])


class InventoryTests(unittest.TestCase):
    def fixture(self):
        fs = [{'entry':crt.CRT_START+i*16,'name':name,'size':16,'is_thunk':False}
              for i,name in enumerate(('__security_check_cookie','FUN_00684a5a','FID_conflict:x','_rand'))]
        return {'functions':fs}

    def test_wrong_image_rejected(self):
        with self.assertRaises(ValueError): crt.inventory(image(), self.fixture(), {}, {})

    def test_unresolved_and_roundtrip(self):
        data = image()
        with patch.object(crt, 'IMAGE_SHA256', hashlib.sha256(data).hexdigest()):
            inv = crt.inventory(data,self.fixture(),{}, {})
        crt.validate(inv); self.assertFalse(inv['complete_identification'])
        self.assertFalse(inv['functions'][1]['identified']); self.assertFalse(inv['functions'][2]['identified'])
        self.assertEqual(inv['functions'][3]['classification'], 'keep-lifted')
        parsed = tomllib.loads(crt.toml_text(inv)); crt.validate(parsed)
        self.assertEqual(parsed['functions'], inv['functions'])
        for key in ('code =', 'bytes =', 'disassembly ='): self.assertNotIn(key, crt.toml_text(inv))

    def test_conflicting_fid_is_not_promoted(self):
        data = image(); addr = crt.CRT_START
        ev = {addr:{'fid':True,'single':False,'name':'FID_conflict:one','libraries':['Visual Studio 2005 Release']}}
        with patch.object(crt,'IMAGE_SHA256',hashlib.sha256(data).hexdigest()):
            inv = crt.inventory(data,self.fixture(),ev,{})
        self.assertFalse(inv['functions'][0]['identified'])
        inv['functions'][0]['classification']='replace-native'
        with self.assertRaises(ValueError): crt.validate(inv)

    def test_validation_rejects_duplicates_and_prng_override(self):
        with patch.object(crt,'IMAGE_SHA256',hashlib.sha256(image()).hexdigest()):
            inv = crt.inventory(image(),self.fixture(),{},{})
        duplicate=copy.deepcopy(inv);duplicate['functions'].append(duplicate['functions'][0])
        with self.assertRaises(ValueError): crt.validate(duplicate)
        inv['functions'][3]['classification']='replace-native'
        with self.assertRaises(ValueError): crt.validate(inv)

    def test_evidence_retains_only_facts(self):
        with tempfile.TemporaryDirectory(prefix='crt-match-') as folder:
            path=Path(folder)/'one.json'
            path.write_text(json.dumps({'result':[{'name':'_test-00684a4a','error':None,
                'code':'/* Library Function - Single Match\n Library: Visual Studio 2005 Release */\nPRIVATE_SENTINEL'}]}))
            ev=crt.evidence_files(Path(folder));self.assertTrue(ev[crt.CRT_START]['single'])
            self.assertNotIn('PRIVATE_SENTINEL',repr(ev))


class OverrideReviewTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = Path(__file__).resolve().parents[2]
        cls.source = cls.root / 'runtime/src/crt_native.c'
        cls.header = cls.root / 'runtime/include/d2r/crt_native.h'
        cls.rows = json.loads((cls.root / 'metadata/crt/overrides.json').read_text())
        cls.catalog = tomllib.loads((cls.root / 'metadata/crt/crt_functions.toml').read_text())

    def check(self, rows=None, catalog=None):
        crt.validate_overrides(self.rows if rows is None else rows, self.source,
                               self.header, self.catalog if catalog is None else catalog)

    def test_reviewed_table_matches_runtime_header_and_catalogue(self):
        self.check()
        self.assertEqual(len(self.rows), 34)
        self.assertEqual(sum(row['enabled'] for row in self.rows), 33)

    def test_reject_duplicate_missing_unknown_and_unsorted_entries(self):
        for rows in (self.rows + [self.rows[0]], self.rows[:-1], self.rows[::-1]):
            with self.subTest(rows=len(rows)), self.assertRaises(ValueError):
                self.check(rows)
        rows = copy.deepcopy(self.rows); rows[0]['va'] = '0x00000001'
        with self.assertRaises(ValueError): self.check(rows)

    def test_reject_image_abi_operation_and_symbol_drift(self):
        for key, value in (('image_sha256', '0' * 64), ('abi', 'stdcall'),
                           ('stack_args', 99), ('operation', 'D2R_CRT_MEMSET'),
                           ('name', 'unreviewed'), ('try_symbol', 'd2r_crtn_memset'),
                           ('enabled', 'true'), ('review_status', 'accepted'),
                           ('services', ['call_guest']), ('guard', '')):
            rows = copy.deepcopy(self.rows); rows[0][key] = value
            with self.subTest(key=key), self.assertRaises(ValueError): self.check(rows)

    def test_bsearch_requires_service_aware_dispatch(self):
        for key, value in (('enabled', True), ('try_symbol', 'd2r_crtn_atol'), ('services', [])):
            rows = copy.deepcopy(self.rows)
            row = next(row for row in rows if row['operation'] == 'D2R_CRT_BSEARCH')
            row[key] = value
            with self.subTest(key=key), self.assertRaises(ValueError): self.check(rows)

    def test_reject_catalogue_drift_and_unresolved_identity(self):
        for key, value in (('classification', 'keep-lifted'), ('confidence', 'low'), ('identified', False)):
            catalog = copy.deepcopy(self.catalog)
            next(f for f in catalog['functions'] if f['address'] == int(self.rows[0]['va'], 16))[key] = value
            with self.subTest(key=key), self.assertRaises(ValueError): self.check(catalog=catalog)
        catalog = copy.deepcopy(self.catalog); catalog['image_sha256'] = '0' * 64
        with self.assertRaises(ValueError): self.check(catalog=catalog)

    def test_reject_missing_header_declaration(self):
        with tempfile.TemporaryDirectory(prefix='crt-header-') as folder:
            header = Path(folder) / 'crt_native.h'
            header.write_text(self.header.read_text().replace('int d2r_crtn_atol(d2r_cpu *c);', ''))
            with self.assertRaises(ValueError):
                crt.validate_overrides(self.rows, self.source, header, self.catalog)


def verify_lifted(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument('--lifted', action='store_true')
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--bench', action='store_true')
    args = parser.parse_args(argv)
    root = Path(__file__).resolve().parents[2]
    out = args.out.resolve()
    if not out.is_relative_to((root / 'build').resolve()) or out.exists():
        parser.error('--out must be a fresh directory below build/')
    if hashlib.sha256((root/'priv/game/1.14b/PC/Game.exe').read_bytes()).hexdigest()!=crt.IMAGE_SHA256:
        parser.error('private image does not match the 1.14b inventory')
    out.mkdir(parents=True)
    sources = ['runtime/src/crt_native_test.c', 'runtime/src/crt_native.c',
               'runtime/src/address_space.c', 'runtime/src/cpu.c',
               'runtime/src/dispatch.c', 'runtime/src/pe_image.c']
    inputs = sources + [str(p.relative_to(root)) for p in sorted((root/'runtime/include').rglob('*.h'))]
    inputs += ['build/game/libgame114b.a', 'priv/game/1.14b/PC/Game.exe',
               'tools/recomp/test_crt_match.py', 'tools/recomp/crt_match.py',
               'metadata/crt/crt_functions.toml', 'metadata/crt/overrides.json']
    provenance = {}
    for rel in inputs:
        dest = out / 'snapshot' / rel; dest.parent.mkdir(parents=True, exist_ok=True)
        data = (root / rel).read_bytes(); dest.write_bytes(data)
        provenance[rel] = hashlib.sha256(data).hexdigest()
    cc = shutil.which(args.cc)
    if not cc: raise RuntimeError('compiler unavailable')
    flags = ['-std=c11', '-O2', '-g', '-Wall', '-Wextra', '-Werror', '-DD2R_CRT_LIFTED_TEST']
    cmd = ['nice', '-n', '10', cc, *flags, '-I'+str(out/'snapshot/runtime/include')]
    cmd += [str(out/'snapshot'/p) for p in sources]
    cmd += [str(out/'snapshot/build/game/libgame114b.a'), '-lm', '-pthread', '-o', str(out/'test-lifted')]
    built = subprocess.run(cmd, text=True, capture_output=True)
    (out/'build.log').write_text(built.stdout+built.stderr)
    report = {'inputs': provenance, 'compile_command': cmd, 'build_rc': built.returncode,
              'compiler': subprocess.run([cc,'--version'],text=True,capture_output=True).stdout,
              'comparison': 'EAX bits, return/ESP, nonvolatile GPRs, scratch/TLS memory, comparator sequence',
              'excludes': 'volatile registers/flags, stack scratch, production TLS allocation, unmapped-error fidelity'}
    rc = built.returncode
    if not rc:
        run_cmd = [str(out/'test-lifted'), str(out/'snapshot/priv/game/1.14b/PC/Game.exe')]
        if args.bench: run_cmd.append('--bench')
        ran = subprocess.run(run_cmd,text=True,capture_output=True,timeout=240)
        (out/'run.log').write_text(ran.stdout+ran.stderr)
        report.update(run_command=run_cmd, run_rc=ran.returncode, output=ran.stdout+ran.stderr)
        rc = ran.returncode
        if not rc and not args.bench and 'proposed overrides PASS' not in ran.stdout:
            rc = 1
        print(ran.stdout+ran.stderr, end='')
    else:
        print(built.stdout+built.stderr, end='')
    report['live_changed'] = [p for p,h in provenance.items() if hashlib.sha256((root/p).read_bytes()).hexdigest()!=h]
    report['status'] = 'pass' if not rc else 'fail'
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(f"CRT proof: {report['status']}; frozen inputs; live_changed={len(report['live_changed'])}; {out/'report.json'}")
    return 0 if not rc else 1


if __name__ == '__main__':
    if '--lifted' in sys.argv:
        raise SystemExit(verify_lifted(sys.argv[1:]))
    unittest.main(verbosity=2)
