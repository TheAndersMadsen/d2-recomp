#!/usr/bin/env python3
"""Serial, bounded, authored-only resource transfer checks; no shared builds."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = [
    'tests/astra_wave62/resource_transfer_test.c',
    'platform/apple/apple_resources.c', 'platform/apple/apple_assets.c',
    'runtime/src/address_space.c', 'runtime/src/pe_image.c', 'runtime/src/mpq.c',
]
INPUTS = SOURCES + [
    'tests/astra_wave62/resource_transfer_recipe.py',
    'platform/apple/checks/resources_test.c',
    'platform/apple/apple_resources.h', 'platform/apple/apple_assets.h',
    'runtime/include/d2r/address_space.h', 'runtime/include/d2r/pe_image.h',
    'runtime/include/d2r/mpq.h',
]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n')


def main():
    base = ROOT / 'build/w62-apple-resource-transfer'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    frozen = run / 'frozen'
    hashes = {}
    for name in INPUTS:
        data = (ROOT / name).read_bytes()
        target = frozen / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        hashes[name] = hashlib.sha256(data).hexdigest()
    save(run / 'inputs.json', hashes)
    commands = []

    def call(argv, timeout=90):
        env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
                   UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
        command = ['nice', '-n', '10', *map(str, argv)]
        cp = subprocess.run(command, cwd=frozen, env=env, capture_output=True,
                            text=True, timeout=timeout)
        commands.append(dict(argv=command, returncode=cp.returncode,
                             stdout=cp.stdout, stderr=cp.stderr))
        save(run / 'commands.json', commands)
        if cp.stdout:
            print(cp.stdout, end='')
        if cp.stderr:
            print(cp.stderr, end='')
        if cp.returncode:
            raise RuntimeError(f'Command failed: {command}')

    print('EVIDENCE=' + str(run.relative_to(ROOT)), flush=True)
    try:
        for cc in ('gcc', 'clang'):
            call([cc, '--version'])
            for sanitized in (False, True):
                label = cc + ('-asan-ubsan' if sanitized else '')
                flags = ['-O1', '-g', '-fsanitize=address,undefined',
                         '-fno-omit-frame-pointer'] if sanitized else ['-O2']
                call([cc, '-std=c11', '-Wall', '-Wextra', '-Werror', *flags,
                      '-DD2R_RESOURCE_TEST_WRAP=1', '-Iruntime/include',
                      '-Iplatform/apple', *SOURCES,
                      '-Wl,--wrap=d2r_mem_reserve', '-Wl,--wrap=d2r_mem_destroy',
                      '-Wl,--wrap=d2r_mem_failed', '-Wl,--wrap=free',
                      '-lz', '-lbz2', '-pthread', '-o', run / label])
                call([run / label, run], timeout=40)
                print('VERIFIED=' + label, flush=True)
        print('PASS: GCC/Clang, both ASan+UBSan, legacy and transfer fixtures')
    finally:
        drift = [name for name, sha in hashes.items()
                 if not (ROOT / name).exists() or digest(ROOT / name) != sha
                 or digest(frozen / name) != sha]
        save(run / 'drift.json', drift)
        save(run / 'outputs.json', {p.name: digest(p) for p in run.iterdir()
                                   if p.is_file() and p.name != 'outputs.json'})
        print('INPUTS_SHA256=' + digest(run / 'inputs.json'))
        print('LIVE_DRIFT=' + json.dumps(drift))
        if drift:
            raise RuntimeError('Live or frozen source drift; review required')


if __name__ == '__main__':
    main()
