#!/usr/bin/env python3
"""Frozen serial authored bridge tests; no real PE, aggregate build or installation."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HERE = Path('tests/astra_wave77')
TEST = HERE / 'excel_guest_callbacks_test.c'
RECIPE = HERE / 'excel_guest_callbacks_recipe.py'
SOURCES = [Path('runtime/src') / (s + '.c') for s in (
    'excel_guest_callbacks', 'excel_compile', 'dispatch', 'cpu',
    'address_space', 'pe_image', 'winshim')]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parent = ROOT / 'build/w77-excel-guest-callbacks'
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='run-', dir=parent))
    frozen = run / 'frozen'
    paths = {TEST, RECIPE, *SOURCES}
    pending = list(paths - {RECIPE})
    while pending:
        source = pending.pop()
        for include in re.findall(r'^\s*#include "([^"]+)"', (ROOT / source).read_text(), re.M):
            path = Path('runtime/include') / include
            if path not in paths:
                paths.add(path)
                pending.append(path)
    manifest = {}
    for path in sorted(paths):
        dest = frozen / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / path, dest)
        manifest[str(path)] = sha(dest)
    (run / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
    results = []

    def command(name, args, timeout=90, required=True):
        argv = ['nice', '-n', '10', *map(str, args)]
        try:
            p = subprocess.run(argv, cwd=frozen, env=env, text=True,
                               capture_output=True, timeout=timeout)
            result = {'name': name, 'argv': argv, 'returncode': p.returncode,
                      'stdout': p.stdout, 'stderr': p.stderr}
        except subprocess.TimeoutExpired as error:
            raise SystemExit(f'FAIL timeout {name}: {error}')
        results.append(result)
        (run / 'commands.json').write_text(json.dumps(results, indent=2) + '\n')
        if required and p.returncode:
            print(p.stdout + p.stderr, flush=True)
            raise SystemExit(f'FAIL {name} exit={p.returncode}; evidence={run}')
        return p

    for cc in ('gcc', 'clang'):
        command(cc + '-version', [cc, '--version'])
        for sanitize in (False, True):
            name = cc + ('-asan-ubsan' if sanitize else '')
            flags = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                     '-fno-omit-frame-pointer'] if sanitize else []
            if sanitize:
                probe = run / (name + '-probe.c')
                probe.write_text('int main(void) { return 0; }\n')
                exe = run / (name + '-probe')
                p = command(name + '-probe-build', [cc, *flags, probe, '-o', exe], required=False)
                if p.returncode or command(name + '-probe-run', [exe], 20, False).returncode:
                    print(f'SKIP {name}: sanitizer toolchain/runtime unsupported; not acceptance', flush=True)
                    continue
            exe = run / name
            command(name + '-build', [cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                '-Werror', *flags, '-Iruntime/include', TEST, *SOURCES,
                '-pthread', '-lm', '-o', exe])
            result = command(name + '-run', [exe], 20)
            print(name + ':\n' + result.stdout, end='', flush=True)
    live = [p for p, h in manifest.items() if sha(ROOT / p) != h]
    drift = [p for p, h in manifest.items() if sha(frozen / p) != h]
    (run / 'drift.json').write_text(json.dumps({'live': live, 'frozen': drift}) + '\n')
    evidence = {str(p.relative_to(run)): sha(p) for p in sorted(run.rglob('*')) if p.is_file()}
    (run / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
    print(f'FROZEN: {len(manifest)} inputs; live drift {len(live)}; frozen drift {len(drift)}')
    print('INPUTS_SHA256=' + sha(run / 'inputs.json'))
    print('EVIDENCE_SHA256=' + sha(run / 'evidence.json'))
    print('EVIDENCE=' + str(run.relative_to(ROOT)))
    if live or drift:
        raise SystemExit('FAIL: source drift; acceptance applies only to frozen closure')


if __name__ == '__main__':
    main()
