#!/usr/bin/env python3
"""Composed host consumer of external W50 fixtures; never executes an engine.

Exit 0 = acceptance, 77 = SKIP (missing corpus), 1 = failure (including drift).
Only hashes/schema facts are embedded. Derived bytes stay in ignored build/.
"""
import ctypes as C
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LANE = Path('build/w74-excel-composed-corpus')
W50 = Path('build/w50-excel-real/run-cqiyc_13')
TXT = Path('build/glm2-txt-census/run-001/extract')
SCHEMAS = Path('build/astra-d2common-schema/schemas.json')
REFERENCE = Path('build/glm2-txt-bin/run-001/bins/monseq.bin')
SLOTS = (0x96BC5C, 0x96C7AC)
PINS = dict(line.split()[::-1] for line in '''
9404ee8bc708047e26feb6cc9029c8429198bea056efeed4949d85a546cf4f82 runtime/include/d2r/excel_preflight.h
87e977f461b665f05b8b5d7bba79f52fd25752240cc147eddde232c74e0cdf96 runtime/src/excel_preflight.c
7dd724182d8550ffca1fdd33930be887c2d56ed728581af319b218d9d5a5a4a3 runtime/include/d2r/excel_parsed_input.h
b11c654cb43b0e7540231792c2c02a97fceb36d5578138d1bb26ba74303dd5f6 runtime/src/excel_parsed_input.c
30aa9b51a7b4938738a3a31636755a6f3dd0ec5b2826e1fba22eb6fa8ddd4bb2 runtime/include/d2r/excel_schema_input.h
88860ce36e7c6804e275481aafb99f6ec7a726fafb671931d7d65d4353d78b77 runtime/src/excel_schema_input.c
8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2 runtime/include/d2r/excel_compile.h
beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324 runtime/src/excel_compile.c
2be1ed01aa0dc32e9c1c271db2a008ab0fddec281e5d92c741c2d29194fcf8bf build/w50-excel-real/run-cqiyc_13/manifest.json
'''.strip().splitlines())


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n')


class Column(C.Structure):
    _fields_ = [('name', C.c_char_p)] + [(n, C.c_uint32) for n in ('type', 'auxiliary', 'offset', 'link')]


class Schema(C.Structure):
    _fields_ = [('columns', C.POINTER(Column)), ('column_count', C.c_size_t), ('stride', C.c_uint32)]


class SchemaInput(C.Structure):
    _fields_ = [('schema', Schema), ('owned_columns', C.c_void_p), ('owned_names', C.c_void_p)]


class Parsed(C.Structure):
    _fields_ = [('data', C.c_void_p), ('size', C.c_size_t), ('rows', C.c_uint32), ('columns', C.c_uint32)]


class Arena(C.Structure):
    _fields_ = [('data', C.c_void_p), ('size', C.c_size_t), ('guest_base', C.c_uint32)]


class Bin(C.Structure):
    _fields_ = [('data', C.c_void_p), ('size', C.c_size_t), ('count', C.c_uint32)]


class Error(C.Structure):
    _fields_ = [('status', C.c_int), ('row', C.c_size_t), ('column', C.c_size_t)]


class Callbacks(C.Structure):
    _fields_ = [(n, C.c_void_p) for n in ('context', 'register_link', 'resolve_link', 'missing', 'filter_row')]


def bind(path):
    lib = C.CDLL(str(path))
    p = C.POINTER
    signatures = {
        'parsed_to_input': ([p(Arena), C.c_uint32, p(Parsed)], C.c_int),
        'schema_to_input': ([p(Arena), C.c_uint32, C.c_uint32, p(SchemaInput)], C.c_int),
        'parsed_input_free': ([p(Parsed)], None), 'schema_input_free': ([p(SchemaInput)], None),
        'bin_free': ([p(Bin)], None), 'linkers_create': ([], C.c_void_p),
        'linkers_free': ([C.c_void_p], None),
        'linkers_count': ([C.c_void_p, C.c_uint32, p(C.c_uint32)], C.c_int),
        'compile_source_order': ([p(Schema), C.c_void_p, C.c_size_t, p(Callbacks), p(Bin), p(Error)], C.c_int),
        'preflight': ([p(Parsed), p(SchemaInput), p(Bin), p(Error)], C.c_int),
    }
    for name, (args, result) in signatures.items():
        fn = getattr(lib, 'd2r_excel_' + name)
        fn.argtypes, fn.restype = args, result
    return lib


def encodings(raw, fields):
    # This is an authored encoding of this strict retained TSV, not execution
    # or emulation of the original parser. Refuse normalization beyond CRLF.
    text = raw.replace(b'\r\n', b'\n')
    require(not any(c in text for c in (b'\r', b'\0', b'"')), 'unsupported raw text')
    lines = text.split(b'\n')
    if lines[-1] == b'':
        lines.pop()  # terminal delimiter, not an extra blank row
    cells = [line.split(b'\t') for line in lines]
    require(all(len(row) == len(cells[0]) for row in cells), 'ragged corpus')
    require(all(row[0] != b'Expansion' for row in cells[1:]), 'unexpected filtered corpus row')
    packed = [b'\0'.join(row) + b'\0\n' for row in cells]
    base = 0x10000
    parsed = struct.pack('<4I', base + 16, base + 16 + len(packed[0]), len(cells) - 1, len(cells[0])) + b''.join(packed)
    all_fields = fields + [('end', 0, 0, 0, 0)]
    names = bytearray()
    records = bytearray()
    for name, kind, aux, offset, link in all_fields:
        records += struct.pack('<5I', base + 20 * len(all_fields) + len(names), kind, aux, offset, link)
        names += name.encode('ascii') + b'\0'
    return parsed, bytes(records + names), b'\n'.join(lines) + b'\n', len(cells) - 1, len(cells[0])


def worker(run, compiler):
    frozen = run / 'frozen'
    corpus = frozen / W50
    lib = bind(run / (compiler + '.so'))
    exported = json.loads((corpus / 'frozen' / SCHEMAS).read_text())['monseq']
    fields = [(f['name'], f['type'], f['aux'], f['offset'], f['link']) for f in exported['fields'] if f['type']]
    require(exported['stride'] == 6 and fields == [
        ('sequence', 17, 0, 0, SLOTS[1]), ('mode', 13, 0, 2, SLOTS[0]),
        ('frame', 4, 0, 3, 0), ('dir', 4, 0, 4, 0), ('event', 4, 0, 5, 0)], 'schema facts changed')
    schemas = [[('code', 10, 0, 0, SLOTS[0])], fields]
    state = lib.d2r_excel_linkers_create()
    require(state, 'linker allocation')
    cb = Callbacks(state, C.cast(lib.d2r_excel_linkers_register, C.c_void_p),
                   C.cast(lib.d2r_excel_linkers_resolve, C.c_void_p), None, None)
    report = []
    try:
        for table, fields, stride, rows_expected, counts_expected in zip(
                ('monmode', 'monseq'), schemas, (4, 6), (16, 1010), ((16, 0), (16, 60))):
            raw = (corpus / 'frozen' / TXT / ('data__global__excel__' + table + '.txt')).read_bytes()
            pa, sa, canonical, rows, columns = encodings(raw, fields)
            (run / (compiler + '-' + table + '-parsed.arena')).write_bytes(pa)
            (run / (compiler + '-' + table + '-schema.arena')).write_bytes(sa)
            pb, sb = C.create_string_buffer(pa), C.create_string_buffer(sa)
            ap, ass = Arena(C.addressof(pb), len(pa), 0x10000), Arena(C.addressof(sb), len(sa), 0x10000)
            parsed, schema = Parsed(), SchemaInput()
            try:
                require(lib.d2r_excel_parsed_to_input(C.byref(ap), 0x10000, C.byref(parsed)) == 0, 'parsed bridge')
                require(lib.d2r_excel_schema_to_input(C.byref(ass), 0x10000, stride, C.byref(schema)) == 0, 'schema bridge')
                require((parsed.rows, parsed.columns) == (rows_expected, columns) and rows == rows_expected, 'bridge counts')
                require(C.string_at(parsed.data, parsed.size) == canonical, 'canonical bytes')
                def schema_values():
                    return [(c.name.decode('ascii'), c.type, c.auxiliary, c.offset, c.link)
                            for c in schema.schema.columns[:schema.schema.column_count]]
                require(schema_values() == fields and schema.schema.stride == stride, 'decoded descriptor operands')
                def compile_one(scratch):
                    out, error = Bin(), Error()
                    try:
                        if scratch:
                            rc = lib.d2r_excel_preflight(C.byref(parsed), C.byref(schema), C.byref(out), C.byref(error))
                        else:
                            rc = lib.d2r_excel_compile_source_order(C.byref(schema.schema), parsed.data, parsed.size,
                                                                   C.byref(cb), C.byref(out), C.byref(error))
                        require(rc == 0 and error.status == 0, f'{table} compiler status {rc}/{error.row}/{error.column}')
                        require(out.count == rows_expected and out.size == 4 + stride * rows_expected, 'output metadata')
                        result = C.string_at(out.data, out.size)
                        require(struct.unpack('<I', result[:4])[0] == rows_expected, 'bin count')
                        return result
                    finally:
                        lib.d2r_excel_bin_free(C.byref(out))
                # Preflight before and after the shared compile must be independent.
                scratch = compile_one(True)
                result = compile_one(False)
                require(compile_one(True) == scratch, 'scratch state retained')
                expected = (corpus / (table + '-oracle.bin')).read_bytes()
                require(result == expected, table + ' retained W50 mismatch')
                counts = []
                for slot in SLOTS:
                    count = C.c_uint32()
                    require(lib.d2r_excel_linkers_count(state, slot, C.byref(count)) == 0, 'slot count status')
                    counts.append(count.value)
                require(tuple(counts) == counts_expected, 'shared slot counts')
                changed = [i for i, (a, b) in enumerate(zip(scratch, expected)) if a != b]
                want_changed = [] if table == 'monmode' else list(range(6, len(expected), 6))
                require(changed == want_changed and all(scratch[i] == 255 for i in changed), 'fresh preflight semantics')
                if table == 'monseq':
                    require(result == (corpus / 'frozen' / REFERENCE).read_bytes(), 'retained reference mismatch')
                require(pb.raw[:-1] == pa and sb.raw[:-1] == sa, 'arena mutation')
                require(C.string_at(parsed.data, parsed.size) == canonical and schema_values() == fields,
                        'bridge input mutation')
                for kind, data in [('shared', result), ('preflight', scratch)]:
                    (run / f'{compiler}-{table}-{kind}.bin').write_bytes(data)
                report.append(dict(table=table, rows=rows, bytes=len(result), differing_bytes=0,
                                   slot_counts=counts, preflight_differences=len(changed)))
                print(f'EXACT {compiler}: {table} rows={rows} bytes={len(result)} differing_bytes=0 slots={counts}')
            finally:
                lib.d2r_excel_parsed_input_free(C.byref(parsed))
                lib.d2r_excel_schema_input_free(C.byref(schema))
    finally:
        lib.d2r_excel_linkers_free(state)
    save(run / (compiler + '-comparison.json'), report)
    print(f'PREFLIGHT {compiler}: independent fresh calls; monmode exact; monseq 1010 mode bytes=255; all other bytes exact')


def main():
    (ROOT / LANE).mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=ROOT / LANE))
    commands, inputs = [], {}
    def call(argv):
        argv = list(map(str, ['nice', '-n', '10', *argv]))
        try:
            cp = subprocess.run(argv, cwd=run, capture_output=True, text=True, timeout=60)
        except subprocess.TimeoutExpired:
            commands.append(dict(argv=argv, timeout_seconds=60))
            save(run / 'commands.json', commands)
            raise
        commands.append(dict(argv=argv, returncode=cp.returncode, stdout=cp.stdout, stderr=cp.stderr))
        save(run / 'commands.json', commands)
        print(cp.stdout, end='')
        print(cp.stderr, end='', file=sys.stderr)
        require(cp.returncode == 0, 'command failed: ' + str(argv))
    try:
        manifest = ROOT / W50 / 'manifest.json'
        if not manifest.is_file():
            save(run / 'result.json', {'status': 'skip', 'missing': [str(manifest)]})
            print('SKIP (not acceptance): missing ' + str(manifest))
            return 77
        require(digest(manifest) == PINS[str(W50 / 'manifest.json')], 'W50 manifest hash mismatch')
        retained = json.loads(manifest.read_text())
        selected = ['inputs.json', 'oracle.json', 'comparison.json', 'monmode-oracle.bin', 'monseq-oracle.bin',
                    'frozen/' + str(SCHEMAS), 'frozen/' + str(REFERENCE)]
        selected += ['frozen/' + str(TXT / ('data__global__excel__' + t + '.txt')) for t in ('monmode', 'monseq')]
        pins = {**PINS, **{str(W50 / n): retained[n] for n in selected}}
        recipe = Path('tests/astra_wave74/excel_composed_corpus_test.py')
        paths = [*map(Path, pins), recipe]
        missing = [str(ROOT / p) for p in paths if not (ROOT / p).is_file()]
        if missing:
            save(run / 'result.json', {'status': 'skip', 'missing': missing})
            print('SKIP (not acceptance): missing ' + ', '.join(missing))
            return 77
        for p in paths:
            h = digest(ROOT / p)
            require(str(p) not in pins or h == pins[str(p)], 'hash mismatch: ' + str(p))
            target = run / 'frozen' / p
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / p, target)
            inputs[str(p)] = h
            require(digest(target) == h, 'copy drift: ' + str(p))
        save(run / 'inputs.json', inputs)
        for compiler in ('gcc', 'clang'):
            call([compiler, '--version'])
            call([compiler, '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                  '-I' + str(run / 'frozen/runtime/include'),
                  *[run / 'frozen/runtime/src' / (n + '.c') for n in
                    ('excel_compile', 'excel_parsed_input', 'excel_schema_input', 'excel_preflight')],
                  '-o', run / (compiler + '.so')])
            call([sys.executable, '-B', run / 'frozen' / recipe, '--worker', run, compiler])
        save(run / 'result.json', {'status': 'accepted', 'scope': 'composed host corpus only'})
        print('PASS: GCC/Clang composed corpus; retained W50 bytes/counts; separate fresh preflight')
        return 0
    except Exception as exc:
        save(run / 'result.json', {'status': 'failed', 'error': str(exc)})
        print('FAIL: ' + str(exc), file=sys.stderr)
        return 1
    finally:
        drift = {kind: [p for p, h in inputs.items() if not (base / p).is_file() or digest(base / p) != h]
                 for kind, base in [('live', ROOT), ('frozen', run / 'frozen')]}
        save(run / 'drift.json', drift)
        save(run / 'outputs.json', {str(p.relative_to(run)): digest(p) for p in sorted(run.rglob('*'))
                                   if p.is_file() and 'frozen' not in p.relative_to(run).parts and p.name != 'outputs.json'})
        print(f'FROZEN: {len(inputs)} inputs; live drift {len(drift["live"])}; frozen drift {len(drift["frozen"])}')
        print('EVIDENCE: ' + str(run.relative_to(ROOT)))
        if any(drift.values()):
            save(run / 'result.json', {'status': 'failed', 'error': 'input drift'})
            raise RuntimeError('input drift; acceptance invalid')


if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--worker':
        worker(Path(sys.argv[2]), sys.argv[3])
    else:
        sys.exit(main())
