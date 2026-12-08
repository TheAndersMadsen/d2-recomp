#!/usr/bin/env python3
"""Focused Make wiring checks; --execute additionally runs accepted matrices.

All evidence and recipe output stays inside a unique private snapshot under
build/w61-build-registration. No assets, archives, aggregate builds or boots.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LANES = {
    'test-primary-adapter': ('tests/astra_wave55/recipe.py',
                             'tests/astra_wave55/primary_adapter_test.c'),
    'test-cine-install': ('tests/astra_wave50/cine_install_recipe.py',
                         'tests/astra_wave50/cine_install_test.c'),
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--execute', action='store_true',
                        help='run real GCC/Clang/sanitizer matrices serially')
    args = parser.parse_args()
    base = ROOT / 'build/w61-build-registration'
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    snapshot = out / 'source'
    print('RUN=' + str(out), flush=True)
    paths = {'Makefile', 'platform/host/host.mk',
             'tools/check_test_registration.py', '.github/workflows/ci.yml',
             'tests/astra_wave61/registration_test.py'}
    for recipe, test in LANES.values():
        paths.update((recipe, test))
    if args.execute:
        # Import only declarations; the accepted recipes guard main().
        for recipe, test in LANES.values():
            module = runpy.run_path(str(ROOT / recipe))
            paths.update(map(str, module['SOURCES']))
        paths.update(('tests/claude_wave4/audio_stub_test.c',
                      'docs/fleet/W54_COOPERATIVE_STOP_REVIEW.md',
                      'docs/fleet/W55_PRIMARY_ADAPTER.md',
                      'docs/fleet/W56_PRIMARY_REVIEW.md'))
        for directory in ('runtime/include', 'platform/host', 'platform/apple'):
            paths.update(str(p.relative_to(ROOT))
                         for p in (ROOT / directory).rglob('*.h'))
    manifest = {}
    for rel in sorted(paths):
        data = (ROOT / rel).read_bytes()
        manifest[rel] = hashlib.sha256(data).hexdigest()
        dest = snapshot / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (out / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    checks = []
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', MAKEFLAGS='', MFLAGS='')

    def run(label, command, expected=0, timeout=60, extra_env=None):
        command = ['nice', '-n', '10', *command]
        proc = subprocess.run(command, cwd=snapshot, env={**env, **(extra_env or {})},
                              text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=timeout)
        (out / (label + '.log')).write_text(proc.stdout)
        checks.append({'label': label, 'command': command, 'exit': proc.returncode})
        assert proc.returncode == expected, (label, proc.returncode, proc.stdout)
        print(f'{label}: exit {proc.returncode} (expected {expected})', flush=True)
        return proc.stdout

    make = ['make', '--no-print-directory', '-j1']
    ok = False
    try:
        text = (snapshot / 'Makefile').read_text()
        phony = set(' '.join(line.partition(':')[2] for line in text.splitlines()
                            if line.startswith('.PHONY:')).split())
        probe = out / 'probe.py'
        probe.write_text('import json, os, sys\n'
                         'print("PROBE=" + json.dumps(sys.argv[1:]))\n'
                         'raise SystemExit(int(os.environ.get("PROBE_EXIT", "0")))\n')
        python = 'PYTHON=' + shlex.join([sys.executable, '-B', str(probe)])
        for target, (recipe, test) in LANES.items():
            assert target in phony, target
            output = run(target + '-invoke', [*make, target, python])
            assert 'PROBE=' + json.dumps([recipe]) in output, output
            run(target + '-failure', [*make, target, python], expected=2,
                extra_env={'PROBE_EXIT': '23'})
            assert 'Error 23' in (out / (target + '-failure.log')).read_text()
        census = run('census', [sys.executable, '-B', 'tools/check_test_registration.py',
                               '--json', *[t for _, t in LANES.values()]])
        rows = {row['path']: row for row in json.loads(census)['candidates']}
        for target, (_, test) in LANES.items():
            assert rows[test]['status'] == 'REGISTERED', rows[test]
            assert rows[test]['targets'] == [target], rows[test]
        # GNU make -n executes recursive recipe lines: inspect wiring with
        # harmless probes for both Python and recursive make.
        ordinary = run('ordinary-test-wiring', [*make, '-n', 'test', python,
                                               'MAKE=true'])
        assert all(recipe not in ordinary for recipe, _ in LANES.values())
        if args.execute:
            for target in LANES:
                run(target + '-matrix', [*make, target,
                    'PYTHON=' + shlex.join([sys.executable, '-B'])], timeout=1200)
        ok = True
    finally:
        drift = [p for p, h in manifest.items()
                 if not (ROOT / p).is_file() or digest(ROOT / p) != h]
        result = {'pass': ok and not drift, 'execute': args.execute,
                  'checks': checks, 'drift': drift}
        (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
        print('LIVE_DRIFT=' + json.dumps(drift), flush=True)
        print('INPUTS_SHA256=' + digest(out / 'inputs.json'), flush=True)
        print('RESULT_SHA256=' + digest(out / 'result.json'), flush=True)
    assert not drift, drift
    print('PASS focused registration' + (' + accepted matrices' if args.execute else ''),
          flush=True)


if __name__ == '__main__':
    main()
