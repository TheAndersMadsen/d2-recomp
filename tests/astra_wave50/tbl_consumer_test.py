#!/usr/bin/env python3
"""Focused TBL -> existing USER32 key API -> font/DC6/raster integration.

Default is authored only; --real adds bounded queries from six hash-pinned
W45 tables, never extraction. Artifacts and frozen source closure live in
build/w50-tbl-consumer/run-*. Compilers run serially at nice 10. No engine,
UTF conversion, language loading or table-set precedence is claimed.
"""
import argparse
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
SOURCES = ['user32_text_adapters', 'tbl', 'font_tbl', 'font_raster', 'dc6', 'raster', 'address_space', 'cpu', 'user32shim']
HARNESS = r'''
#include "d2r/user32_text_adapters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define W (D2R_USER32_TEXT_MAX * 3u + 8u)
static unsigned char *load(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); long n; unsigned char *b;
    REQUIRE(f); REQUIRE(fseek(f, 0, SEEK_END) == 0); n = ftell(f);
    REQUIRE(n >= 0); rewind(f); b = malloc((size_t)n + 1); REQUIRE(b);
    REQUIRE(fread(b, 1, (size_t)n, f) == (size_t)n); REQUIRE(fclose(f) == 0);
    *len = (size_t)n; return b;
}
static unsigned u32(const unsigned char *p) {
    return (unsigned)p[0] | (unsigned)p[1]<<8 | (unsigned)p[2]<<16 | (unsigned)p[3]<<24;
}
int main(int argc, char **argv) {
    size_t tn, fn, dn, qn, pos = 0; unsigned cases = 0;
    unsigned char *tb, *fb, *db, *qb;
    unsigned char pixels[W*3], expected[W*3], scratch[1];
    d2r_tbl strings; d2r_font_tbl font; d2r_dc6 sheet;
    d2r_surface surface = { .w=W-2, .h=3, .pitch=W, .indices=pixels };
    d2r_user32_text_ctx ctx;
    REQUIRE(argc == 5);
    tb=load(argv[1], &tn); fb=load(argv[2], &fn);
    db=load(argv[3], &dn); qb=load(argv[4], &qn);
    REQUIRE(d2r_tbl_open(&strings, tb, tn) == 0);
    REQUIRE(d2r_font_tbl_open(&font, fb, fn) == 0);
    REQUIRE(d2r_dc6_parse(&sheet, db, dn) == 0);
    d2r_user32_text_ctx_init(&ctx, &font, &sheet, &surface, sizeof pixels, scratch, sizeof scratch);
    ctx.strings = &strings;
    while (pos < qn) {
        char key[2048]; unsigned kn, vn, width=0; int miss, erc, drc;
        int32_t cx=-77, cy=-88; d2r_font_raster_metrics m;
        REQUIRE(qn-pos >= 8); kn=u32(qb+pos); vn=u32(qb+pos+4); pos+=8;
        miss = vn == 0xffffffffu;
        REQUIRE(kn < sizeof key && kn <= qn-pos);
        memcpy(key, qb+pos, kn); key[kn]=0; pos+=kn;
        REQUIRE(miss || vn <= qn-pos);
        memset(pixels, 0xee, sizeof pixels); memset(expected, 0xee, sizeof expected);
        if (!miss && vn < D2R_USER32_TEXT_MAX) {
            for (unsigned i=0; i<vn; ++i) {
                unsigned c=qb[pos+i];
                expected[W+2+width]=(unsigned char)(1+c%254);
                width+=1+c%3;
            }
        }
        erc=d2r_user32_text_extent_key(&ctx, key, &cx, &cy);
        memset(&m, 0x7f, sizeof m);
        drc=d2r_user32_text_out_key(&ctx, 2, 1, key, &m);
        if (miss) {
            REQUIRE(erc == D2R_USER32_TEXT_ERR_KEY && drc == erc);
            REQUIRE(cx == -77 && cy == -88);
            REQUIRE(m.width == 0 && m.height == 0 && m.cells == 0);
        } else if (vn >= D2R_USER32_TEXT_MAX) {
            REQUIRE(erc == D2R_USER32_TEXT_ERR_TOO_LONG && drc == erc);
            REQUIRE(cx == -77 && cy == -88);
        } else {
            REQUIRE(erc == 0 && drc == 0);
            REQUIRE(cx == (int32_t)width && cy == (vn ? 1 : 0));
            REQUIRE(m.width == (long)width && m.height == (vn ? 1 : 0));
            REQUIRE(m.cells == vn && m.misses == 0);
        }
        REQUIRE(memcmp(pixels, expected, sizeof pixels) == 0);
        if (!miss) pos+=vn;
        cases++;
    }
    /* Missing table and NULL key: no raw-key fallback or pixel mutation. */
    for (unsigned i=0; i<2; ++i) {
        int32_t cx=-77, cy=-88; d2r_font_raster_metrics m;
        const char *key=i ? NULL : "aq";
        ctx.strings=i ? &strings : NULL;
        memset(pixels, 0xee, sizeof pixels); memset(expected, 0xee, sizeof expected);
        REQUIRE(d2r_user32_text_extent_key(&ctx, key, &cx, &cy) == D2R_USER32_TEXT_ERR_KEY);
        REQUIRE(cx == -77 && cy == -88);
        REQUIRE(d2r_user32_text_out_key(&ctx, 2, 1, key, &m) == D2R_USER32_TEXT_ERR_KEY);
        REQUIRE(memcmp(pixels, expected, sizeof pixels) == 0);
    }
    d2r_dc6_free(&sheet); free(tb); free(fb); free(db); free(qb);
    printf("PASS %u queries; exact extents, glyph frames, pixels, misses; absent-table/NULL-key\n", cases);
    return 0;
}
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--real', action='store_true')
    args = parser.parse_args()
    lane = ROOT / 'build/w50-tbl-consumer'
    lane.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=lane))
    frozen = run / 'frozen'
    paths = [ROOT / ('runtime/src/' + s + '.c') for s in SOURCES]
    paths += list((ROOT / 'runtime/include').rglob('*.h'))
    paths += [ROOT / 'tests/glm_wave45/tbl_real_test.py', Path(__file__).resolve()]
    hashes = {str(p.relative_to(ROOT)): sha(p) for p in paths}
    for p in paths:
        dst = frozen / p.relative_to(ROOT)
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(p.read_bytes())
        assert sha(dst) == hashes[str(p.relative_to(ROOT))], 'source changed during freeze'
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location('w50_frozen_builder', frozen / 'tests/glm_wave45/tbl_real_test.py')
    w45 = importlib.util.module_from_spec(spec)
    # Its import-time hash census needs two additional read-only source files.
    for rel in ['runtime/src/tbl_test.c', 'tests/glm_wave2/tbl_real_verify_test.py']:
        p = ROOT / rel
        hashes[rel] = sha(p)
        dst = frozen / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(p.read_bytes())
        assert sha(dst) == hashes[rel]
    spec.loader.exec_module(w45)
    assets = {}
    jobs = []
    manifest = {'inputs': hashes, 'assets': assets, 'commands': [], 'results': [], 'real': args.real}
    (run / 'manifest.json').write_text(json.dumps(manifest, indent=2))

    def add(name, data, queries):
        table = run / (name + '.tbl')
        query = run / (name + '.queries')
        table.write_bytes(data)
        query.write_bytes(b''.join(struct.pack('<II', len(k), 0xffffffff if v is None else len(v)) + k + (v or b'') for k, v in queries))
        jobs.append((name, table, query, len(queries)))

    # Independent, explicit expectations: equal ELF hashes aq/ba, first duplicate,
    # signed-byte names, exact case, embedded NUL value, empty value, legacy #N.
    records = [(b'aq', b'AB'), (b'ba', b'\xe9A'), (b'aq', b'wrong'),
               (b'empty', b''), (b'nul', b'A\0B'), (b'caf\xe9', b'\x80\xff'),
               (b'#0', b'literal'), (b'long', b'A'*1024)]
    authored = w45.build_tbl(records, 17, 17)
    queries = [(b'aq', b'AB'), (b'ba', b'\xe9A'), (b'AQ', None),
               (b'absent', None), (b'empty', b''), (b'nul', b'A\0B'),
               (b'caf\xe9', b'\x80\xff'), (b'#0', b'AB'), (b'#0001', b'\xe9A'),
               (b'#2', b'wrong'), (b'#6', b'literal'), (b'#', None),
               (b'#x', None), (b'#4294967296', None), (b'#8', None), (b'long', b'A'*1024)]
    add('authored', authored, queries)
    zero = bytearray(authored)
    struct.pack_into('<I', zero, 13, 0)
    add('zero-budget', zero, [(b'aq', None), (b'#0', b'AB')])
    if args.real:
        realroot = ROOT / 'build/w45-tbl_verify/run-20261008-090916-337425/real'
        for i, (src, name, digest) in enumerate(w45.WANT):
            p = realroot / (src + '__' + name.replace('\\', '__').lower())
            if os.environ.get('D2R_TBL_CONSUMER_FORCE_CORPUS_ABSENT') == '1' or not p.exists():
                manifest['verdict'] = 'REAL COVERAGE UNAVAILABLE'
                (run / 'manifest.json').write_text(json.dumps(manifest, indent=2))
                print('REAL COVERAGE: UNAVAILABLE; missing frozen corpus', flush=True)
                print('ARTIFACTS:', run)
                return 3
            assert sha(p) == digest, 'real asset identity mismatch'
            assets[str(p.relative_to(ROOT))] = digest
            data = p.read_bytes()
            parsed = w45.parse_tbl(data)
            named = [r for r in parsed['records'] if r.get('active') and r.get('key') not in (b'', b'x', b'X')]
            chosen = [named[0], named[len(named)//2], named[-1]]
            if src == 'patch_d2_114d':
                chosen += [r for r in named if r['index'] in (382, 660, 661, 959, 1005)]
            realqueries = []
            for r in chosen:
                rc, _, value = w45.ref_lookup(parsed, r['key'])
                assert rc == 0
                realqueries.append((r['key'], value))
            rc, _, value = w45.ref_lookup(parsed, b'#0')
            realqueries += [(b'#0', value if rc == 0 else None), (b'__w50_absent_named_key__', None)]
            assert w45.ref_lookup(parsed, realqueries[-1][0])[0] != 0
            add('real-' + str(i), data, realqueries)

    # All 256 byte codes have distinct frame indirection and varying advance.
    font = bytearray(b'Woo!' + struct.pack('<HIBB', 1, 1, 1, 3))
    for c in range(256):
        font += struct.pack('<HBBBBHHI', c, 0, 1+c%3, 1, 1, 0, 255-c, 0)
    (run / 'font.tbl').write_bytes(font)
    head = struct.pack('<6I', 6, 1, 1, 0, 1, 256)
    base = 24 + 4*256
    frames = b''.join(struct.pack('<8I', 1, 1, 1, 0, 0, 0, 0, 3) + bytes([1, 1+(255-f)%254, 128]) + b'\0'*3 for f in range(256))
    (run / 'sheet.dc6').write_bytes(head + struct.pack('<256I', *(base+38*f for f in range(256))) + frames)
    (run / 'consumer.c').write_text(HARNESS)
    manifest['fixtures'] = {p.name: sha(p) for p in run.iterdir() if p.suffix in ('.tbl', '.queries', '.dc6', '.c')}
    (run / 'manifest.json').write_text(json.dumps(manifest, indent=2))
    try:
        for compiler in ('gcc', 'clang'):
            exe = run / compiler
            cmd = ['nice', '-n', '10', compiler, '-std=c11', '-Wall', '-Wextra', '-Werror', '-O1', '-g',
                   '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-ffunction-sections', '-fdata-sections',
                   '-I'+str(frozen / 'runtime/include'), str(run / 'consumer.c')]
            cmd += [str(frozen / 'runtime/src' / (s+'.c')) for s in SOURCES]
            cmd += ['-Wl,--gc-sections', '-pthread', '-o', str(exe)]
            manifest['commands'].append(cmd)
            result = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
            (run / (compiler+'-compile.log')).write_text(result.stdout + result.stderr)
            assert result.returncode == 0, result.stderr
            for name, table, query, count in jobs:
                cmd = [str(exe), str(table), str(run/'font.tbl'), str(run/'sheet.dc6'), str(query)]
                manifest['commands'].append(cmd)
                env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
                result = subprocess.run(cmd, capture_output=True, text=True, timeout=30, env=env)
                (run / (compiler+'-'+name+'.log')).write_text(result.stdout + result.stderr)
                assert result.returncode == 0, name + ': ' + result.stdout + result.stderr
                manifest['results'].append({'compiler': compiler, 'case': name, 'queries': count, 'output': result.stdout.strip()})
            print(compiler + ' ASan+UBSan: PASS (' + str(sum(j[3] for j in jobs)) + ' queries; ' + str(len(jobs)) + ' tables)', flush=True)
        manifest['verdict'] = 'PASS'
    finally:
        drift = [rel for rel, digest in {**hashes, **assets}.items() if sha(ROOT / rel) != digest]
        manifest['drift'] = drift
        (run / 'manifest.json').write_text(json.dumps(manifest, indent=2))
        print('ARTIFACTS:', run, flush=True)
        assert not drift, 'input drift: ' + repr(drift)
    print('FROZEN: source closure and requested real-table hashes; drift none')
    print('REAL COVERAGE: ' + ('35 bounded queries / 6 frozen tables' if args.real else 'NOT REQUESTED'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
