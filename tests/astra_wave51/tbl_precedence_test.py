#!/usr/bin/env python3
"""Authored table precedence through actual key consumer, glyphs and pixels.

Reuses W50's exact extent/pixel assertions with explicit table-set calls.
Freezes the source closure; serial GCC/Clang ASan+UBSan; no game assets.
"""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def module(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def main():
    lane = ROOT / 'build/w51-tbl-precedence'
    lane.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=lane))
    frozen = run / 'frozen'
    sources = ['user32_text_adapters', 'tbl', 'font_tbl', 'font_raster',
               'dc6', 'raster', 'address_space', 'cpu', 'user32shim']
    paths = [ROOT / f'runtime/src/{s}.c' for s in sources]
    paths += list((ROOT / 'runtime/include').rglob('*.h'))
    paths += [ROOT / p for p in ['tests/astra_wave50/tbl_consumer_test.py',
              'tests/glm_wave45/tbl_real_test.py', 'runtime/src/tbl_test.c',
              'tests/glm_wave2/tbl_real_verify_test.py']]
    paths += [Path(__file__).resolve()]
    hashes = {}
    for p in paths:
        rel = str(p.relative_to(ROOT))
        hashes[rel] = sha(p)
        dest = frozen / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(p.read_bytes())
        assert sha(dest) == hashes[rel]
    w50 = module(frozen / 'tests/astra_wave50/tbl_consumer_test.py', 'w50')
    w45 = module(frozen / 'tests/glm_wave45/tbl_real_test.py', 'w45')
    harness = w50.HARNESS

    def replace(old, new):
        nonlocal harness
        assert old in harness, 'W50 harness interface changed'
        harness = harness.replace(old, new)

    replace('REQUIRE(argc == 5);', 'REQUIRE(argc == 8);')
    replace('ctx.strings = &strings;', '''ctx.strings = &strings;
    d2r_tbl expansion, patch;
    unsigned char *eb, *pb; size_t en, pn;
    eb=load(argv[5], &en); pb=load(argv[6], &pn);
    REQUIRE(d2r_tbl_open(&expansion, eb, en) == 0);
    REQUIRE(d2r_tbl_open(&patch, pb, pn) == 0);
    unsigned mask=(unsigned)atoi(argv[7]);
    d2r_user32_text_tables tables = {
        .base = (mask & 1) ? &strings : NULL,
        .expansion = (mask & 2) ? &expansion : NULL,
        .patch = (mask & 4) ? &patch : NULL
    };''')
    replace('d2r_user32_text_extent_key(&ctx,',
            'd2r_user32_text_extent_key_tables(&ctx, &tables,')
    replace('d2r_user32_text_out_key(&ctx,',
            'd2r_user32_text_out_key_tables(&ctx, &tables,')
    replace('ctx.strings=i ? &strings : NULL;',
            'if (!i) memset(&tables, 0, sizeof tables);')
    replace('d2r_dc6_free(&sheet);', '''
    int32_t cx=-77, cy=-88;
    REQUIRE(d2r_user32_text_extent_key_tables(&ctx, NULL, "shared", &cx, &cy)
            == D2R_USER32_TEXT_ERR_KEY);
    REQUIRE(cx == -77 && cy == -88);
    REQUIRE(d2r_user32_text_out_key_tables(&ctx, NULL, 2, 1, "shared", NULL)
            == D2R_USER32_TEXT_ERR_KEY);
    REQUIRE(memcmp(pixels, expected, sizeof pixels) == 0);
    free(eb); free(pb);
    d2r_dc6_free(&sheet);''')
    (run / 'consumer.c').write_text(harness)
    # Explicit expected values, distinct glyphs/advances at every layer.
    base = [(b'shared', b'A'), (b'lower', b'B'), (b'base', b'C'),
            (b'empty', b'D'), (b'long', b'E'), (b'nul', b'F'),
            (b'caf\xe9', b'G'), (b'', b'H')]
    expansion = [(b'shared', b'JK'), (b'lower', b'LM'), (b'exp', b'N')]
    patch = [(b'shared', b'PQR'), (b'patch', b'S'), (b'empty', b''),
             (b'long', b'T'*1024), (b'nul', b'U\0V'),
             (b'caf\xe9', b'\x80\xff'), (b'', b'W')]
    for name, records in [('base', base), ('expansion', expansion), ('patch', patch)]:
        (run / (name+'.tbl')).write_bytes(w45.build_tbl(records, 23, 23))
    jobs = []
    for mask in range(8):
        b, e, p = bool(mask & 1), bool(mask & 2), bool(mask & 4)
        queries = [(b'shared', b'PQR' if p else b'JK' if e else b'A' if b else None),
                   (b'lower', b'LM' if e else b'B' if b else None),
                   (b'base', b'C' if b else None), (b'exp', b'N' if e else None),
                   (b'patch', b'S' if p else None),
                   (b'empty', b'' if p else b'D' if b else None),
                   (b'long', b'T'*1024 if p else b'E' if b else None),
                   (b'nul', b'U\0V' if p else b'F' if b else None),
                   (b'caf\xe9', b'\x80\xff' if p else b'G' if b else None),
                   (b'', b'W' if p else b'H' if b else None),
                   (b'SHARED', None), (b'absent', None),
                   (b'#0', b'A' if b else None), (b'#0001', b'B' if b else None),
                   (b'#8', None), (b'#', None), (b'#x', None),
                   (b'#4294967296', None)]
        q = run / f'mask-{mask}.queries'
        q.write_bytes(b''.join(struct.pack('<II', len(k), 0xffffffff if v is None else len(v))
                               + k + (v or b'') for k, v in queries))
        jobs.append((mask, q, len(queries)))
    font = bytearray(b'Woo!' + struct.pack('<HIBB', 1, 1, 1, 3))
    for c in range(256):
        font += struct.pack('<HBBBBHHI', c, 0, 1+c%3, 1, 1, 0, 255-c, 0)
    (run / 'font.tbl').write_bytes(font)
    frames = b''.join(struct.pack('<8I', 1, 1, 1, 0, 0, 0, 0, 3)
                      + bytes([1, 1+(255-f)%254, 128]) + b'\0'*3 for f in range(256))
    (run / 'sheet.dc6').write_bytes(struct.pack('<6I', 6, 1, 1, 0, 1, 256)
        + struct.pack('<256I', *(1048+38*f for f in range(256))) + frames)
    manifest = {'inputs': hashes, 'commands': [], 'results': [],
                'fixtures': {p.name: sha(p) for p in run.iterdir() if p.is_file()}}
    try:
        for cc in ('gcc', 'clang'):
            exe = run / cc
            cmd = [cc, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
                   '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                   '-ffunction-sections', '-fdata-sections', '-I'+str(frozen/'runtime/include'),
                   str(run/'consumer.c')]
            cmd += [str(frozen/f'runtime/src/{s}.c') for s in sources]
            cmd += ['-Wl,--gc-sections', '-pthread', '-o', str(exe)]
            commands = [('compile', cmd)] + [(f'mask-{mask}', [str(exe),
                str(run/'base.tbl'), str(run/'font.tbl'), str(run/'sheet.dc6'),
                str(q), str(run/'expansion.tbl'), str(run/'patch.tbl'), str(mask)])
                for mask, q, _ in jobs]
            for name, cmd in commands:
                manifest['commands'].append(cmd)
                r = subprocess.run(cmd, capture_output=True, text=True, timeout=120,
                    env=dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
                             UBSAN_OPTIONS='halt_on_error=1'))
                (run/f'{cc}-{name}.log').write_text(r.stdout+r.stderr)
                manifest['results'].append({'compiler': cc, 'case': name,
                    'exit': r.returncode, 'output': r.stdout+r.stderr})
                assert r.returncode == 0, r.stdout+r.stderr
            print(f'{cc} ASan+UBSan: PASS (144 queries; 8 table-presence combinations)', flush=True)
        manifest['verdict'] = 'PASS'
    finally:
        manifest['drift'] = [rel for rel, digest in hashes.items() if sha(ROOT/rel) != digest]
        (run/'manifest.json').write_text(json.dumps(manifest, indent=2))
        print('ARTIFACTS:', run, flush=True)
        assert not manifest['drift'], manifest['drift']
    print('FROZEN: source closure; drift none')


if __name__ == '__main__':
    main()
