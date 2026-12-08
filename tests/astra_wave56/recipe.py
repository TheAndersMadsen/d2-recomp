#!/usr/bin/env python3
"""Bounded W56 bridge verification; all private bytes stay in ignored build/.

Default: recover two real snapshots and one authored Expansion fixture with the retained original parser harness.
--parsed-run PATH: reuse PATH/parsed after checking its source and content hashes.
No original compiler/linker/loader execution; comparison inherits sealed W50 bins.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
W50 = Path('build/w50-excel-real/run-cqiyc_13')
ORIGINAL = Path('build/w46-linker_semantics/run-1791442414908450899')
TXT = Path('build/glm2-txt-census/run-001/extract')
REF = Path('build/glm2-txt-bin/run-001/bins/monseq.bin')
SCHEMAS = Path('build/astra-d2common-schema/schemas.json')
SOURCE = [Path(p) for p in (
    'runtime/src/excel_parsed_input.c', 'runtime/include/d2r/excel_parsed_input.h',
    'runtime/src/excel_compile.c', 'runtime/include/d2r/excel_compile.h',
    'tests/astra_wave56/excel_parsed_input_test.c', 'tests/astra_wave56/recipe.py',
    'build/astra-d2common-schema/pass3.json')]
RETAINED = [Path('frozen') / ORIGINAL / n for n in ('Game.exe', 'base.py', 'probe.py')]
RETAINED += [Path('frozen') / TXT / f'data__global__excel__{t}.txt' for t in ('monmode', 'monseq')]
RETAINED += [Path('frozen') / REF, Path('frozen') / SCHEMAS]
RETAINED += [Path(n) for n in ('monmode-oracle.bin', 'monseq-oracle.bin', 'oracle.json')]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n')


def parser_sources(frozen):
    return {**{str(p): digest(frozen / W50 / p) for p in RETAINED[:5]},
            'recipe.py': digest(frozen / SOURCE[5])}


def recover(run):
    # Existing W46 Engine and W50's bounded 16-byte parser allocation substitute.
    # No new binary export, disassembly, recompilation or broad emulation.
    sys.dont_write_bytecode = True
    frozen = run / 'frozen'
    orig = frozen / W50 / 'frozen' / ORIGINAL
    sys.path.insert(0, str(orig))
    sys.argv = [sys.argv[0], str(orig)]
    import probe
    from base import p32
    from unicorn.x86_const import UC_X86_REG_EDX, UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

    class Parser(probe.Engine):
        def hook(self, u, address, size, data):
            if address == 0x40B430:
                assert u.reg_read(UC_X86_REG_EDX) == 16
                self.steps += 1
                self.ret(12, 0x1000000)
                return
            super().hook(u, address, size, data)

    captures = run / 'parsed'
    captures.mkdir()
    results = []
    for table, rows in (('monmode', 16), ('monseq', 1010), ('filtered', 2)):
        raw = (b'x\ty\r\nA\t1\r\nExpansion\t0\r\nB\t2\r\nExpansion\t0\r\n'
               if table == 'filtered' else
               (frozen / W50 / 'frozen' / TXT / f'data__global__excel__{table}.txt').read_bytes())
        assert len(raw) < 0x10000
        e = Parser()
        u = e.u
        u.mem_write(0x1080000, raw + b'\0' * 64)
        sp = 0x20FF000
        u.mem_write(sp, p32(e.stop, 0x1080000, len(raw)))
        u.reg_write(UC_X86_REG_ESP, sp)
        u.emu_start(0x6BD640, e.stop, count=5_000_000)
        assert u.reg_read(UC_X86_REG_EIP) == e.stop, 'parser instruction bound'
        assert u.reg_read(UC_X86_REG_ESP) - sp == 12
        assert u.reg_read(UC_X86_REG_EAX) == 0x1000000
        obj = bytes(u.mem_read(0x1000000, 16))
        header, rowptr, count, columns = [int.from_bytes(obj[i:i+4], 'little') for i in range(0, 16, 4)]
        assert header == 0x1080000 and header < rowptr < header + len(raw)
        assert count == rows and 0 < columns <= 280
        # Preserve addresses/bytes; don't synthesize or canonicalize parsed cells.
        # Include original allocation tail (possibly stale after Expansion removal).
        arena = bytes(u.mem_read(0x1000000, 0x80000 + len(raw)))
        (captures / f'{table}.arena').write_bytes(arena)
        results.append({'table': table, 'base': 0x1000000, 'object': 0x1000000,
                        'header': header, 'rowptr': rowptr, 'rows': count, 'columns': columns,
                        'parser_steps': e.steps, 'stack_movement': 12, 'arena_bytes': len(arena),
                        'raw_rows': raw.count(b'\r\n') - 1})
    save(captures / 'manifest.json', {
        'sources': parser_sources(frozen), 'parser_address': 0x6BD640,
        'instruction_limit': 5_000_000, 'results': results,
        'files': {f'{t}.arena': digest(captures / f'{t}.arena') for t in ('monmode', 'monseq', 'filtered')}})
    print('RECOVERED: two real + one authored original parser snapshots; bounded calls returned; no original compiler rerun')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--parsed-run', type=Path)
    args = parser.parse_args()
    base = ROOT / 'build/w56-excel-parsed-input'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=base))
    frozen = run / 'frozen'
    manifest = json.loads((ROOT / W50 / 'manifest.json').read_text())
    for p in RETAINED:
        assert digest(ROOT / W50 / p) == manifest[str(p)], f'W50 drift: {p}'
    for p in SOURCE[2:4]:
        assert digest(ROOT / p) == manifest[str(Path('frozen') / p)], f'compiler drift: {p}'
    inputs = SOURCE + [W50 / 'manifest.json'] + [W50 / p for p in RETAINED]
    hashes = {}
    for p in inputs:
        hashes[str(p)] = digest(ROOT / p)
        target = frozen / p
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / p, target)
        assert digest(target) == hashes[str(p)]
    save(run / 'inputs.json', hashes)
    seq = json.loads((frozen / W50 / 'frozen' / SCHEMAS).read_text())['monseq']
    assert seq['stride'] == 6
    assert [(f['name'], f['type'], f['aux'], f['offset'], f['link']) for f in seq['fields'] if f['type']] == [
        ('sequence', 17, 0, 0, 0x96C7AC), ('mode', 13, 0, 2, 0x96BC5C),
        ('frame', 4, 0, 3, 0), ('dir', 4, 0, 4, 0), ('event', 4, 0, 5, 0)]
    commands = []

    def call(argv, env=None):
        argv = list(map(str, argv))
        cp = subprocess.run(argv, cwd=ROOT, env=env, capture_output=True, text=True, timeout=120)
        commands.append({'argv': argv, 'returncode': cp.returncode,
                         'stdout': cp.stdout, 'stderr': cp.stderr})
        save(run / 'commands.json', commands)
        print(cp.stdout, end='')
        print(cp.stderr, end='', file=sys.stderr)
        assert cp.returncode == 0, argv

    try:
        if args.parsed_run:
            source = args.parsed_run.resolve() / 'parsed'
            retained = json.loads((source / 'manifest.json').read_text())
            assert retained['sources'] == parser_sources(frozen)
            for p, h in retained['files'].items():
                assert p in ('monmode.arena', 'monseq.arena', 'filtered.arena') and digest(source / p) == h
            assert set(retained['files']) == {'monmode.arena', 'monseq.arena', 'filtered.arena'}
            shutil.copytree(source, run / 'parsed')
            print('RETAINED: two real + one authored parsed snapshots; source/content hashes match')
        else:
            python = ROOT / 'build/venv/bin/python'
            assert python.is_file(), 'existing Unicorn environment missing; no installation attempted'
            call(['nice', '-n', '10', python, frozen / SOURCE[5], '--recover', run])
        parsed = run / 'parsed'
        capture_hashes = {p.name: digest(p) for p in parsed.iterdir() if p.is_file()}
        save(run / 'capture-hashes.json', capture_hashes)
        real = [parsed / 'monmode.arena', frozen / W50 / 'monmode-oracle.bin',
                parsed / 'monseq.arena', frozen / W50 / 'monseq-oracle.bin', frozen / W50 / 'frozen' / REF, parsed / 'filtered.arena']
        for cc in ('gcc', 'clang'):
            call([cc, '--version'])
            for sanitized in (False, True):
                label = cc + ('-san' if sanitized else '')
                flags = ['-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if sanitized else ['-O2']
                call(['nice', '-n', '10', cc, '-std=c11', '-Wall', '-Wextra', '-Werror', *flags,
                      '-I' + str(frozen / 'runtime/include'), frozen / SOURCE[4],
                      frozen / SOURCE[0], frozen / SOURCE[2], '-o', run / label])
                env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
                call(['nice', '-n', '10', run / label, *real], env)
                print(f'VERIFIED: {label}')
        assert all(digest(parsed / p) == h for p, h in capture_hashes.items())
        print('PASS: GCC/Clang and both ASan+UBSan runs; authored + real pair')
    finally:
        drift = [p for p, h in hashes.items() if digest(ROOT / p) != h or digest(frozen / p) != h]
        save(run / 'drift.json', drift)
        print(f'FROZEN: {len(hashes)} inputs; drift {len(drift)}')
        print('EVIDENCE:', run.relative_to(ROOT))
        assert not drift
    return 0


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--recover':
        recover(Path(sys.argv[2]))
    else:
        sys.exit(main())
