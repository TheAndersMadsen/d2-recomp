#!/usr/bin/env python3
"""Authored-only composed preflight checks; serial nice-10 frozen source builds."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PATHS = [
    'runtime/include/d2r/excel_compile.h',
    'runtime/src/excel_compile.c',
    'tests/astra_wave71/preflight_test.c',
    'tests/astra_wave71/recipe.py',
    'docs/FLEET.md', 'docs/fleet/README.md',
    'docs/fleet/D2COMMON_SCHEMA.md',
]


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def save(p, value):
    p.write_text(json.dumps(value, indent=2) + '\n')


def main():
    base = Path(os.environ.get('D2R_EXCEL_PREFLIGHT_OUT')
                or ROOT / 'build/w71-excel-preflight').resolve()
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=base))
    frozen = run / 'source'
    manifest = {}
    for name in PATHS:
        data = (ROOT / name).read_bytes()
        manifest[name] = hashlib.sha256(data).hexdigest()
        target = frozen / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    save(run / 'inputs.json', manifest)
    try:
        shown = str(run.relative_to(ROOT))
    except ValueError:
        shown = str(run)
    print('EVIDENCE: ' + shown, flush=True)
    commands = []
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')

    def call(args, timeout=60):
        argv = ['nice', '-n', str(max(0, 10 - os.getpriority(os.PRIO_PROCESS, 0))),
                *map(str, args)]
        result = subprocess.run(argv, cwd=frozen, env=env, capture_output=True,
                                text=True, timeout=timeout)
        commands.append(dict(argv=argv, returncode=result.returncode,
                             stdout=result.stdout, stderr=result.stderr))
        save(run / 'commands.json', commands)
        if result.returncode:
            print(result.stdout + result.stderr, flush=True)
            raise RuntimeError('Command failed: ' + str(argv))
        return result.stdout

    try:
        for cc in ('gcc', 'clang'):
            call([cc, '--version'])
            for san in (False, True):
                lane = cc + ('-san' if san else '')
                flags = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                         '-fno-omit-frame-pointer'] if san else []
                exe = run / lane
                call([cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                      *flags, '-Iruntime/include',
                      'runtime/src/excel_compile.c',
                      'tests/astra_wave71/preflight_test.c', '-Wl,--wrap=calloc',
                      '-Wl,--wrap=malloc', '-Wl,--wrap=free',
                      '-o', exe])
                print(lane + ':\n' + call([exe]), end='', flush=True)
        print('PASS: GCC/Clang and both ASan+UBSan runs; authored only')
    finally:
        drift = [name for name, sha in manifest.items()
                 if not (ROOT / name).exists() or digest(ROOT / name) != sha]
        frozen_drift = [name for name, sha in manifest.items()
                        if digest(frozen / name) != sha]
        save(run / 'drift.json', dict(live=drift, frozen=frozen_drift))
        save(run / 'outputs.json', {str(p.relative_to(run)): digest(p)
             for p in run.rglob('*') if p.is_file() and frozen not in p.parents
             and p.name != 'outputs.json'})
        print('INPUTS_SHA256=' + digest(run / 'inputs.json'))
        print('FROZEN: %d inputs; live drift %d; frozen drift %d' %
              (len(manifest), len(drift), len(frozen_drift)), flush=True)
        assert not drift and not frozen_drift, 'Evidence applies only to frozen closure'


if __name__ == '__main__':
    main()
