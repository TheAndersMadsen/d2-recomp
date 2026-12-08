#!/usr/bin/env python3
"""Synthetic PE/P-code fixtures only; no proprietary input is needed."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import tomllib
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import indirect_targets as it
from pe import PEImage

BASE = 0x400000
CODE = BASE + 0x1000
DATA = BASE + 0x2000


def fixture(words=(), relocs=(), blobs=()):
    data = bytearray(0x2800)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 0x3c, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<HHIIIHH', data, 0x84, 0x14c, 3, 0, 0, 0, 224, 0x102)
    opt = 0x98
    struct.pack_into('<H', data, opt, 0x10b)
    for offset, value in [(16, 0x1000), (28, BASE), (32, 0x1000), (36, 0x200),
                          (56, 0x5000), (60, 0x400), (92, 16)]:
        struct.pack_into('<I', data, opt + offset, value)
    sections = [(b'.text', 0x400, 0x1000, 0x400, 0x400, 0x60000020),
                (b'.rdata', 0x1400, 0x2000, 0x1000, 0x800, 0x40000040),
                (b'.reloc', 0x1000, 0x4000, 0x1000, 0x1800, 0x42000040)]
    for i, (name, vs, va, rs, rp, flags) in enumerate(sections):
        s = opt + 224 + i * 40
        data[s:s+len(name)] = name
        struct.pack_into('<IIII', data, s + 8, vs, va, rs, rp)
        struct.pack_into('<I', data, s + 36, flags)
    def put(va, blob):
        for _, _, rva, size, raw, _ in sections:
            if BASE + rva <= va and va + len(blob) <= BASE + rva + size:
                off = raw + va - BASE - rva
                data[off:off + len(blob)] = blob
                return
        raise AssertionError('bad fixture write')
    for va, value in words:
        put(va, struct.pack('<I', value))
    for va, blob in blobs:
        put(va, blob)
    pages = {}
    for va in relocs:
        pages.setdefault((va - BASE) & ~4095, []).append(0x3000 | (va & 4095))
    raw = bytearray()
    for page, entries in sorted(pages.items()):
        if len(entries) % 2:
            entries.append(0)
        raw += struct.pack('<II', page, 8 + len(entries) * 2)
        raw += struct.pack('<' + 'H' * len(entries), *entries)
    if raw:
        put(BASE + 0x4000, raw)
        struct.pack_into('<II', data, opt + 96 + 5 * 8, 0x4000, len(raw))
    return it.Image(PEImage(bytes(data)))


def vn(space, offset, size=4, reg=None):
    d = dict(space=space, offset=offset, size=size)
    if reg:
        d['reg'] = reg
    return d


def c(n, size=4):
    return vn('const', n, size)


def r(n):
    return vn('register', {'EAX': 0, 'ECX': 4, 'ESP': 16}[n], reg=n)


def u(n, size=4):
    return vn('unique', n, size)


def op(pc, kind, inputs=(), out=None, length=1):
    return dict(pc=pc, next=pc + length, seq=0, op=kind,
                inputs=list(inputs), out=[] if out is None else [out])


def function(ops, entry=CODE, jumptables=()):
    for i, o in enumerate(ops):
        o['seq'] = i
    return dict(entry=entry, name='fixture', ops=ops, jumptables=list(jumptables))


def push(ops, pc, value):
    ops.extend([op(pc, 'INT_SUB', [r('ESP'), c(4)], r('ESP')),
                op(pc, 'STORE', [c(0), r('ESP'), value])])


def callback_ops(name, target, consumer=DATA + 0x300):
    args = [c(0)] * (it.CALLBACKS[name] + 1)
    args[it.CALLBACKS[name]] = c(target)
    ops = []
    pc = CODE
    for arg in reversed(args):
        push(ops, pc, arg)
        pc += 1
    push(ops, pc, c(pc + 1))
    ops.append(op(pc, 'CALLIND', [vn('ram', consumer)]))
    return ops


class IndirectTests(unittest.TestCase):
    def census(self, image, funcs=(), dispatch=(), meta=None):
        obj = it.Census(image, meta, dispatch)
        obj.pointers()
        for f in funcs:
            obj.scan_function(f)
        obj.classify_tables()
        return obj

    def test_known_coverage_is_scoped_and_preserves_missing(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p/'known.toml').write_text('complete=false\nknown_entries=[4198400,4198404]\n')
            (p/'targets.c').write_text('{ 0x00401000u, f_00401000 },\n')
            (p/'report.json').write_text('{"functions":1,"thunks":0}')
            result = it.known_coverage(p/'known.toml', p/'targets.c', p/'report.json')
            self.assertFalse(result['complete'])
            self.assertEqual(result['covered_entries'], [CODE])
            self.assertEqual(result['missing_entries'], [CODE + 4])
            self.assertEqual(len(result['inputs']), 3)
            (p/'targets.c').write_text('{ 0x00401004u, f_00401004 },\n')
            changed = it.known_coverage(p/'known.toml', p/'targets.c', p/'report.json')
            self.assertEqual(changed['missing_entries'], [CODE])
            self.assertNotEqual(result['inputs'], changed['inputs'])

    def test_known_coverage_rejects_invalid_inventory(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p/'targets.c').write_text('{ 0x00401000u, f_00401000 },\n')
            (p/'report.json').write_text('{"functions":1,"thunks":0}')
            for contents in ['complete=true\nknown_entries=[1]',
                             'complete=false\nknown_entries=[1,1]',
                             'complete=false\nknown_entries=[-1]',
                             'complete=false\nknown_entries=[true]',
                             'complete=false\nknown_entries=[]']:
                with self.subTest(contents=contents):
                    (p/'known.toml').write_text(contents)
                    with self.assertRaises(ValueError):
                        it.known_coverage(p/'known.toml', p/'targets.c', p/'report.json')


    def test_strict_section_and_bss_bounds(self):
        img = fixture()
        self.assertIsNone(img.read(CODE + 0x3ff, 4))
        self.assertIsNone(img.word(DATA + 0x1000))
        self.assertFalse(img.executable(CODE + 0x400))
        self.assertIsNone(img.read(-1, 4))

    def test_bad_relocation_block_rejected(self):
        img = fixture(relocs=[DATA])
        raw = bytearray(img.pe.data)
        struct.pack_into('<I', raw, 0x1804, 6)
        with self.assertRaisesRegex(ValueError, 'block size'):
            it.Image(PEImage(bytes(raw))).relocations()

    def test_bad_relocation_slot_rejected(self):
        img = fixture(relocs=[DATA + 0xffe])
        with self.assertRaisesRegex(ValueError, 'not file-backed'):
            img.relocations()

    def test_unaligned_unrelocated_pointer(self):
        obj = self.census(fixture(words=[(DATA + 1, CODE + 4)]),
                          [function([op(CODE + 4, 'RETURN')])])
        row = obj.results()['targets'][0]
        self.assertEqual(row['confidence'], 'low')
        self.assertEqual(row['coverage'], 'missing_dispatch')
        self.assertEqual(obj.results()['alt_seeds'], [])

    def test_relocated_owned_pointer_seed(self):
        obj = self.census(fixture(words=[(DATA, CODE + 4)], relocs=[DATA]),
                          [function([op(CODE, 'COPY', [c(0)], r('EAX')),
                                     op(CODE + 4, 'RETURN')])], [CODE])
        self.assertEqual(obj.results()['alt_seeds'], [CODE + 4])

    def test_mid_instruction_never_seeded(self):
        obj = self.census(fixture(words=[(DATA, CODE + 1)], relocs=[DATA]),
                          [function([op(CODE, 'RETURN', length=4)])])
        self.assertEqual(obj.results()['targets'][0]['coverage'], 'mid_instruction_or_ambiguous')
        self.assertEqual(obj.results()['alt_seeds'], [])
        self.assertEqual(obj.results()['decode_seeds'], {})

    def test_ambiguous_owner_never_seeded(self):
        f1 = function([op(CODE + 4, 'RETURN')])
        f2 = function([op(CODE + 4, 'RETURN')], CODE + 2)
        obj = self.census(fixture(words=[(DATA, CODE + 4)], relocs=[DATA]), [f1, f2])
        self.assertEqual(obj.results()['alt_seeds'], [])

    def test_local_switch_does_not_require_dispatch(self):
        f = function([op(CODE, 'BRANCHIND', [r('EAX')]), op(CODE + 4, 'RETURN')],
                     jumptables=[dict(pc=CODE, targets=[CODE + 4])])
        obj = self.census(fixture(words=[(CODE + 0x100, CODE + 4)], relocs=[CODE + 0x100]), [f], [CODE])
        self.assertEqual(obj.results()['targets'][0]['coverage'], 'local_switch')
        self.assertEqual(obj.results()['missing_entries'], [])

    def test_local_case_also_data_callback_needs_dispatch(self):
        f = function([op(CODE, 'BRANCHIND', [r('EAX')]), op(CODE + 4, 'RETURN')],
                     jumptables=[dict(pc=CODE, targets=[CODE + 4])])
        obj = self.census(fixture(words=[(DATA, CODE + 4)], relocs=[DATA]), [f], [CODE])
        self.assertEqual(obj.results()['alt_seeds'], [CODE + 4])

    def test_dispatch_is_authoritative(self):
        obj = self.census(fixture(words=[(DATA, CODE)], relocs=[DATA]), dispatch=[CODE])
        self.assertEqual(obj.results()['targets'][0]['coverage'], 'dispatch')

    def test_decode_seeds_have_evidence_slots(self):
        obj = self.census(fixture(words=[(DATA, CODE)], relocs=[DATA]))
        self.assertEqual(obj.results()['decode_seeds'], {it.hx(CODE): [it.hx(DATA)]})

    def test_code_operand_not_automatically_callable(self):
        obj = self.census(fixture(words=[(CODE + 1, CODE + 0x100)], relocs=[CODE + 1]),
                          [function([op(CODE, 'INT_ADD', [r('EAX'), c(CODE + 0x100)], r('EAX'), 5),
                                     op(CODE + 0x100, 'RETURN')])])
        self.assertEqual(obj.results()['alt_seeds'], [])

    def test_two_level_switch(self):
        ops = [op(CODE, 'INT_ADD', [r('EAX'), c(DATA + 0x100)], u(1)),
               op(CODE, 'LOAD', [c(0), u(1)], u(2, 1)),
               op(CODE, 'INT_ZEXT', [u(2, 1)], r('EAX')),
               op(CODE + 1, 'INT_MULT', [r('EAX'), c(4)], u(3)),
               op(CODE + 1, 'INT_ADD', [u(3), c(DATA)], u(4)),
               op(CODE + 1, 'LOAD', [c(0), u(4)], u(5)),
               op(CODE + 1, 'BRANCHIND', [u(5)])]
        obj = self.census(fixture(words=[(DATA, CODE + 10), (DATA + 4, CODE + 12)], relocs=[DATA, DATA + 4]), [function(ops)])
        table = next(t for t in obj.tables if t['kind'] == 'two_level_switch')
        self.assertEqual(table['index_base'], DATA + 0x100)
        self.assertEqual(table['count'], 2)
        self.assertFalse(table['bound_proven'])

    def test_sparse_strided_callback_table(self):
        ops = [op(CODE, 'INT_MULT', [r('EAX'), c(12)], u(1)),
               op(CODE, 'INT_ADD', [u(1), c(DATA)], u(2)),
               op(CODE, 'LOAD', [c(0), u(2)], u(3)),
               op(CODE, 'CALLIND', [u(3)])]
        obj = self.census(fixture(words=[(DATA, CODE + 10), (DATA + 24, CODE + 12)]), [function(ops)])
        table = next(t for t in obj.tables if t['kind'] == 'indexed_callback')
        self.assertEqual(table['stride'], 12)
        self.assertEqual(table['count'], 3)

    def test_callback_argument_positions(self):
        for name in ['CreateThread', 'qsort', 'bsearch', 'atexit', 'onexit', 'SetTimer', 'SetUnhandledExceptionFilter']:
            with self.subTest(name=name):
                slot = DATA + 0x300
                meta = {'imports': [dict(iat=slot, name=name)]}
                obj = self.census(fixture(), [function(callback_ops(name, CODE + 0x80))], meta=meta)
                self.assertEqual(obj.callbacks[0]['target'], CODE + 0x80)

    def test_null_callback_not_a_missing_entry(self):
        meta = {'imports': [dict(iat=DATA + 0x300, name='SetUnhandledExceptionFilter')]}
        obj = self.census(fixture(), [function(callback_ops('SetUnhandledExceptionFilter', 0))], meta=meta)
        self.assertEqual(obj.callbacks[0]['status'], 'null')
        self.assertEqual(obj.results()['missing_entries'], [])

    def test_join_invalidates_stack_arguments(self):
        ops = callback_ops('CreateThread', CODE + 0x80)
        ops.insert(-3, op(CODE + 4, 'CBRANCH', [vn('ram', CODE + 5), c(1)]))
        meta = {'imports': [dict(iat=DATA + 0x300, name='CreateThread')]}
        obj = self.census(fixture(), [function(ops)], meta=meta)
        self.assertEqual(obj.callbacks[0]['status'], 'unresolved')

    def test_registerclass_structure_field(self):
        ops = [op(CODE, 'INT_SUB', [r('ESP'), c(48)], r('ESP')),
               op(CODE, 'COPY', [r('ESP')], r('ECX')),
               op(CODE, 'INT_ADD', [r('ESP'), c(4)], u(1)),
               op(CODE, 'STORE', [c(0), u(1), c(CODE + 0x80)])]
        push(ops, CODE + 1, r('ECX'))
        push(ops, CODE + 2, c(CODE + 3))
        ops.append(op(CODE + 2, 'CALLIND', [vn('ram', DATA + 0x300)]))
        meta = {'imports': [dict(iat=DATA + 0x300, name='RegisterClassA')]}
        obj = self.census(fixture(), [function(ops)], meta=meta)
        self.assertEqual(obj.callbacks[0]['target'], CODE + 0x80)

    def test_rtti_validated_vtable(self):
        col, td, ch, array = DATA + 0x200, DATA + 0x240, DATA + 0x280, DATA + 0x300
        words = [(DATA - 0 + 0x1c, col), (DATA + 0x20, CODE), (DATA + 0x24, CODE + 4)]
        blobs = [(col, struct.pack('<IIIII', 0, 0, 0, td, ch)),
                 (td + 8, b'.?AVSynthetic@@\0'), (ch, struct.pack('<IIII', 0, 0, 1, array))]
        obj = self.census(fixture(words, [DATA + 0x20, DATA + 0x24], blobs))
        self.assertEqual(obj.tables[0]['kind'], 'msvc_rtti_vtable')

    def test_pointer_run_not_assumed_vtable(self):
        obj = self.census(fixture([(DATA, CODE), (DATA + 4, CODE + 4)], [DATA, DATA + 4]))
        self.assertEqual(obj.tables[0]['confidence'], 'candidate')
        self.assertNotEqual(obj.tables[0]['kind'], 'msvc_rtti_vtable')

    def test_menu_and_runtime_crosschecks(self):
        with tempfile.TemporaryDirectory(prefix='crosscheck-') as d:
            p = Path(d)
            menu = p/'menu.toml'
            menu.write_text('[[hazard]]\nid="MP-1"\nkind="missing_control_target"\naddress=4198400\ntarget=4198404\n')
            (p/'probe.stderr.txt').write_text('unresolved control transfer to 0x00401004 from 0x00401000\n')
            obj = self.census(fixture(), dispatch=[CODE + 4])
            obj.add_crosschecks(menu, p)
            result = obj.results()
            self.assertEqual(len(result['crosschecks']), 2)
            self.assertTrue(all(c['coverage'] == 'dispatch' for c in result['crosschecks']))

    def test_toml_roundtrip_and_existing_lifter_seed_schema(self):
        import pcodelift
        obj = self.census(fixture([(DATA, CODE + 4)], [DATA]), [function([op(CODE + 4, 'RETURN')])])
        report = obj.results()
        report.update(inputs={}, limitations=['test'])
        with tempfile.TemporaryDirectory(prefix='schema-') as d:
            p = Path(d)
            it.write_toml(p/'targets.toml', report)
            parsed = tomllib.loads((p/'targets.toml').read_text())
            self.assertEqual(parsed['alt_seeds'], [CODE + 4])
            (p/'seed.jsonl').write_text(json.dumps({'alt_seeds': report['alt_seeds']}) + '\n')
            mod = pcodelift._load_module(str(p/'seed.jsonl'), allow_empty=True)
            self.assertEqual(mod.alt_seeds, {CODE + 4})

    def test_report_filtered_entries_never_used_as_full_inventory(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)/'targets.c'
            p.write_text('{ 0x00401000u, f_00401000 },\n')
            report = p.with_suffix('.json')
            report.write_text(json.dumps(dict(functions=2, thunks=0)))
            with self.assertRaisesRegex(ValueError, 'mismatch'):
                it.dispatch_entries(p, report)

    def test_build_test_logs_are_not_runtime_evidence(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p/'make_runtime.txt').write_text('unresolved control transfer to 0x00401004 from 0x00401000\n')
            obj = self.census(fixture())
            obj.add_crosschecks(logs=p)
            self.assertEqual(obj.crosschecks, [])
            self.assertEqual(obj.probe_inputs, {})

    def test_reviewed_switch_supplements_missing_case_only(self):
        ops = [op(CODE, 'INT_MULT', [r('EAX'), c(4)], u(1)),
               op(CODE, 'INT_ADD', [u(1), c(DATA)], u(2)),
               op(CODE, 'LOAD', [c(0), u(2)], u(3)),
               op(CODE, 'BRANCHIND', [u(3)]),
               op(CODE + 4, 'RETURN'), op(CODE + 8, 'RETURN')]
        # Tables embedded in code do not imply an external callback use.
        table = CODE + 0x100
        ops[1]['inputs'][1] = c(table)
        obj = self.census(fixture([(table, CODE + 4), (table + 4, CODE + 8)], [table, table + 4]),
                          [function(ops, jumptables=[dict(pc=CODE, targets=[CODE + 4])])], [CODE])
        obj.review({'table': [dict(base=table, count=2, stride=4, kind='switch', sites=[CODE])]})
        result = obj.results()
        self.assertEqual(result['missing_entries'], [CODE + 8])
        self.assertEqual(result['alt_seeds'], [CODE + 8])
        self.assertEqual(result['recovered_jumps'], {it.hx(CODE): [CODE + 4, CODE + 8]})

    def test_reviewed_table_retains_entries_after_long_null_run(self):
        obj = self.census(fixture([(DATA, CODE), (DATA + 120, CODE + 4)], [DATA, DATA + 120]), dispatch=[CODE])
        obj.review({'table': [dict(base=DATA, count=31, stride=4, kind='callback')]})
        self.assertEqual(obj.tables[-1]['targets'], [CODE, CODE + 4])
        self.assertEqual(len(obj.tables[-1]['slots']), 31)

    def test_reviewed_table_invalid_pointer_rejected(self):
        obj = self.census(fixture([(DATA, DATA)]))
        with self.assertRaisesRegex(ValueError, 'invalid pointer'):
            obj.review({'table': [dict(base=DATA, count=1, stride=4, kind='callback')]})

    def test_reviewed_switch_wrong_site_rejected(self):
        obj = self.census(fixture([(DATA, CODE)]))
        with self.assertRaisesRegex(ValueError, 'absent or base disagrees'):
            obj.review({'table': [dict(base=DATA, count=1, stride=4, kind='switch', sites=[CODE])]})

    def test_custom_state_callback_consumer(self):
        meta = {'functions': [dict(entry=CODE + 0x100, name='setter')]}
        obj = it.Census(fixture(), meta, consumers=[dict(address=CODE + 0x100, name='state_remove', argument=1)])
        ops = []
        push(ops, CODE, c(CODE + 0x80))
        push(ops, CODE + 1, c(DATA))
        push(ops, CODE + 2, c(CODE + 3))
        ops.append(op(CODE + 2, 'CALL', [vn('ram', CODE + 0x100)]))
        obj.scan_function(function(ops))
        self.assertEqual(obj.callbacks[0]['consumer'], 'state_remove')
        self.assertEqual(obj.callbacks[0]['target'], CODE + 0x80)

    def test_supplement_merges_with_empty_export_jumptable(self):
        import pcodelift
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            f = function([op(CODE, 'BRANCHIND', [r('EAX')]), op(CODE + 4, 'RETURN')],
                         jumptables=[dict(pc=CODE, targets=[])])
            (p/'base.jsonl').write_text(json.dumps(f) + '\n')
            (p/'seed.jsonl').write_text(json.dumps({'alt_seeds': [CODE + 4],
                                                    'jumptables': {it.hx(CODE): [CODE + 4]}}) + '\n')
            module = pcodelift.load_module(str(p/'base.jsonl'), [str(p/'seed.jsonl')])
            lifter = pcodelift.FuncLifter(module.functions[CODE], module, {CODE})
            self.assertEqual(lifter.jt_targets[CODE], [CODE + 4])
            self.assertEqual(module.alt_owner[CODE + 4], CODE)


if __name__ == '__main__':
    unittest.main(verbosity=2)
