#!/usr/bin/env python3
"""Private real monmode registration -> monseq differential, no embedded assets.

Requires retained W46 oracle and W45 schema evidence plus existing TXT/bin
extractions. No extraction, installs, guest boot, or production modifications.
"""
import ctypes as C
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ORIGINAL = Path('build/w46-linker_semantics/run-1791442414908450899')
SCHEMAS = Path('build/astra-d2common-schema/schemas.json')
TXT = Path('build/glm2-txt-census/run-001/extract')
BIN = Path('build/glm2-txt-bin/run-001/bins/monseq.bin')
SLOTS = (0x96BC5C, 0x96C7AC)


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def save(p, value):
    p.write_text(json.dumps(value, indent=2) + '\n')


def schemas(frozen):
    # Registration pass in 00612750, NOT the distinct 52-byte full loader.
    mode = {'stride': 4, 'fields': [
        {'name': 'code', 'type': 10, 'aux': 0, 'offset': 0, 'link': SLOTS[0]}]}
    sequence = json.loads((frozen / SCHEMAS).read_text())['monseq']
    assert sequence['stride'] == 6
    fields = [f for f in sequence['fields'] if f['type']]
    assert [(f['name'], f['type'], f['offset'], f['link']) for f in fields] == [
        ('sequence', 17, 0, SLOTS[1]), ('mode', 13, 2, SLOTS[0]),
        ('frame', 4, 3, 0), ('dir', 4, 4, 0), ('event', 4, 5, 0)]
    return [mode, {'stride': 6, 'fields': fields}]


def oracle(run):
    """Execute original parser, mapper, compiler and real linker algorithms."""
    sys.dont_write_bytecode = True
    frozen = run / 'frozen'
    orig = frozen / ORIGINAL
    sys.path.insert(0, str(orig))
    sys.argv = [sys.argv[0], str(orig)]
    import probe
    from base import p32, u32
    from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP

    class Engine(probe.Engine):
        def hook(self, u, a, s, d):
            if a == 0x40B430:
                from unicorn.x86_const import UC_X86_REG_EDX
                if u.reg_read(UC_X86_REG_EDX) == 16:
                    self.ret(12, 0x1000000)
                    return
            super().hook(u, a, s, d)

        def bounded(self, va, args):
            sp = 0x20FF000
            self.u.mem_write(sp, p32(self.stop, *args))
            self.u.reg_write(UC_X86_REG_ESP, sp)
            before = self.steps
            self.u.emu_start(va, self.stop, count=5_000_000)
            assert self.u.reg_read(UC_X86_REG_EIP) == self.stop, 'instruction bound'
            return self.u.reg_read(UC_X86_REG_ESP) - sp, self.steps - before

    e = Engine()
    u = e.u
    # Distinct objects, original slot VAs, bounded numeric capacity (no growth).
    u.mem_write(SLOTS[0], p32(0x1006000))
    u.mem_write(SLOTS[1], p32(0x1006100))
    u.mem_write(0x1006000, p32(0, 64, 0x1020000, 0))
    results = []
    for table, schema in zip(('monmode', 'monseq'), schemas(frozen)):
        raw = (frozen / TXT / ('data__global__excel__' + table + '.txt')).read_bytes()
        assert len(raw) < 0x10000
        u.mem_write(0x1080000, raw + b'\0' * 64)
        parser_stack, parser_steps = e.bounded(0x6BD640, (0x1080000, len(raw)))
        from unicorn.x86_const import UC_X86_REG_EAX
        parsed = u.reg_read(UC_X86_REG_EAX)
        assert parsed == 0x1000000
        count = u32(u.mem_read(parsed + 8, 4))
        assert 0 < count <= 1100
        descriptors = b''
        for i, f in enumerate(schema['fields']):
            name = 0x1002000 + 64 * i
            u.mem_write(name, f['name'].encode() + b'\0')
            descriptors += p32(name, f['type'], f['aux'], f['offset'], f['link'])
        u.mem_write(0x1001000, descriptors + p32(0, 0, 0, 0, 0))
        size = count * schema['stride']
        u.mem_write(0x1030000, b'\0' * size)
        stack, steps = e.bounded(0x6BD780, (parsed, 0x1001000, 0x1030000, count, schema['stride']))
        assert stack == 24 and parser_stack == 12
        (run / (table + '-oracle.bin')).write_bytes(p32(count) + bytes(u.mem_read(0x1030000, size)))
        results.append({'table': table, 'rows': count, 'bytes': size + 4,
                        'parser_steps': parser_steps, 'compiler_steps': steps,
                        'parser_stack': parser_stack, 'compiler_stack': stack,
                        'counts': [u32(u.mem_read(a, 4)) for a in (0x1006000, 0x1006100)]})
    assert [u32(u.mem_read(s, 4)) for s in SLOTS] == [0x1006000, 0x1006100]
    save(run / 'oracle.json', results)
    print('ORACLE: original parser/compiler/linkers; retained real slots; bounded calls returned')


class Column(C.Structure):
    _fields_ = [('name', C.c_char_p)] + [(n, C.c_uint32) for n in ('type', 'auxiliary', 'offset', 'link')]


class Schema(C.Structure):
    _fields_ = [('columns', C.POINTER(Column)), ('column_count', C.c_size_t), ('stride', C.c_uint32)]


class Callbacks(C.Structure):
    _fields_ = [(n, C.c_void_p) for n in ('context', 'register_link', 'resolve_link', 'missing', 'filter_row')]


class Bin(C.Structure):
    _fields_ = [('data', C.c_void_p), ('size', C.c_size_t), ('count', C.c_uint32)]


class Error(C.Structure):
    _fields_ = [('status', C.c_int), ('row', C.c_size_t), ('column', C.c_size_t)]


def native(run):
    lib = C.CDLL(str(run / 'excel.so'))
    lib.d2r_excel_linkers_create.restype = C.c_void_p
    lib.d2r_excel_linkers_free.argtypes = [C.c_void_p]
    lib.d2r_excel_bin_free.argtypes = [C.POINTER(Bin)]
    lib.d2r_excel_linkers_count.argtypes = [C.c_void_p, C.c_uint32, C.POINTER(C.c_uint32)]
    compile_fn = lib.d2r_excel_compile_source_order
    compile_fn.argtypes = [C.POINTER(Schema), C.c_void_p, C.c_size_t, C.POINTER(Callbacks), C.POINTER(Bin), C.POINTER(Error)]
    def compile_one(state, table, schema):
        fields = schema['fields']
        cols = (Column * len(fields))(*(Column(f['name'].encode(), f['type'], f['aux'], f['offset'], f['link']) for f in fields))
        desc = Schema(cols, len(cols), schema['stride'])
        cb = Callbacks(state, C.cast(lib.d2r_excel_linkers_register, C.c_void_p), C.cast(lib.d2r_excel_linkers_resolve, C.c_void_p), None, None)
        raw = (run / 'frozen' / TXT / ('data__global__excel__' + table + '.txt')).read_bytes()
        out, error = Bin(), Error()
        rc = compile_fn(C.byref(desc), raw, len(raw), C.byref(cb), C.byref(out), C.byref(error))
        assert rc == 0, (table, rc, error.row, error.column)
        try:
            return C.string_at(out.data, out.size)
        finally:
            lib.d2r_excel_bin_free(C.byref(out))
    state = lib.d2r_excel_linkers_create()
    assert state
    sc = schemas(run / 'frozen')
    try:
        for table, schema in zip(('monmode', 'monseq'), sc):
            result = compile_one(state, table, schema)
            (run / (table + '-native.bin')).write_bytes(result)
            expected = (run / (table + '-oracle.bin')).read_bytes()
            differences = sum(a != b for a, b in zip(result, expected)) + abs(len(result) - len(expected))
            assert result == expected, (table, differences)
            print(f'EXACT: {table} original oracle rows={int.from_bytes(result[:4], "little")} bytes={len(result)} differing_bytes={differences}')
        counts = []
        for slot in SLOTS:
            count = C.c_uint32()
            assert lib.d2r_excel_linkers_count(state, slot, C.byref(count)) == 0
            counts.append(count.value)
        assert counts == json.loads((run / 'oracle.json').read_text())[-1]['counts']
        print(f'SLOTS: 0x0096BC5C={counts[0]} 0x0096C7AC={counts[1]}; native/original counts equal')
    finally:
        lib.d2r_excel_linkers_free(state)
    reference = (run / 'frozen' / BIN).read_bytes()
    result = (run / 'monseq-native.bin').read_bytes()
    assert result == reference, 'retained 1.14b monseq reference mismatch'
    print(f'EXACT: monseq retained reference bytes={len(reference)} differing_bytes=0')
    state = lib.d2r_excel_linkers_create()
    assert state
    try:
        reset = compile_one(state, 'monseq', sc[1])
        expected = (run / 'monseq-oracle.bin').read_bytes()
        changed = [i for i, (a, b) in enumerate(zip(reset, expected)) if a != b]
        assert changed and all(i >= 4 and (i - 4) % 6 == 2 and reset[i] == 255 for i in changed)
        print(f'NEGATIVE: fresh collection loses monmode IDs in {len(changed)} mode fields')
        save(run / 'comparison.json', {
            'oracle_exact': ['monmode_registration', 'monseq'],
            'reference_exact': ['monseq'], 'slot_counts': counts,
            'reset_mode_differences': len(changed)})
    finally:
        lib.d2r_excel_linkers_free(state)


def main():
    run = Path(tempfile.mkdtemp(prefix='run-', dir=ROOT / 'build/w50-excel-real')).resolve()
    if not (ROOT / ORIGINAL / 'manifest.json').is_file():
        print('BLOCKED: missing retained W46 manifest')
        return 3
    if not (ROOT / 'build/venv/bin/python').is_file():
        print('BLOCKED: existing oracle Python environment unavailable')
        return 3
    manifest = json.loads((ROOT / ORIGINAL / 'manifest.json').read_text())
    inputs = [ORIGINAL / n for n in manifest] + [ORIGINAL / 'manifest.json', SCHEMAS,
        Path('build/astra-d2common-schema/pass2.json'), Path('build/astra-d2common-schema/pass5.json'),
        Path('runtime/src/excel_compile.c'), Path('runtime/include/d2r/excel_compile.h'),
        Path('tests/astra_wave50/excel_real_pair_test.py'), BIN]
    inputs += [TXT / ('data__global__excel__' + t + '.txt') for t in ('monmode', 'monseq')]
    inputs += [Path('build/w50-excel-real') / (s + '.json') for s in ('ownership', 'slot-xrefs', 'cleanup')]
    missing = [str(p) for p in inputs if not (ROOT / p).is_file()]
    if missing:
        print('BLOCKED: missing retained inputs: ' + ', '.join(missing))
        return 3
    for p, expected in manifest.items():
        assert digest(ROOT / ORIGINAL / p) == expected, p
    frozen = {}
    for p in inputs:
        frozen[str(p)] = digest(ROOT / p)
        target = run / 'frozen' / p
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / p, target)
        assert digest(target) == frozen[str(p)], 'copy drift'
    save(run / 'inputs.json', frozen)
    commands = []
    def call(argv):
        cp = subprocess.run(list(map(str, argv)), cwd=ROOT, capture_output=True, text=True, timeout=120)
        commands.append({'argv': list(map(str, argv)), 'returncode': cp.returncode, 'stdout': cp.stdout, 'stderr': cp.stderr})
        save(run / 'commands.json', commands)
        print(cp.stdout, end='')
        print(cp.stderr, end='', file=sys.stderr)
        assert cp.returncode == 0, argv
    try:
        call(['nice', '-n', '10', ROOT / 'build/venv/bin/python', run / 'frozen/tests/astra_wave50/excel_real_pair_test.py', '--oracle', run])
        call(['nice', '-n', '10', 'gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
              '-I' + str(run / 'frozen/runtime/include'), run / 'frozen/runtime/src/excel_compile.c', '-o', run / 'excel.so'])
        native(run)
    finally:
        drift = [p for p, v in frozen.items() if digest(ROOT / p) != v]
        save(run / 'drift.json', drift)
        print(f'FROZEN: {len(frozen)} inputs; input drift: {len(drift)}')
        print('EVIDENCE:', run.relative_to(ROOT))
        assert not drift, drift
    return 0


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--oracle':
        oracle(Path(sys.argv[2]))
    else:
        sys.exit(main())
