#!/usr/bin/env python3
"""Bounded serial authored-only integration; frozen private evidence, no boots."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
TEST = 'tests/astra_wave66/apple_primary_host_test.c'
ACCEPTED = {
    'platform/apple/apple_resources.c': '2f5f3806f6641839c06a9f8c94d4bad4f800aaa013d98dc66b759d84cd8ae415',
    'platform/apple/apple_resources.h': '89d65555c76dfcb0cddbe9ec6f5b02242f63992c4f3637bc2c7176b168ff3156',
    'platform/host/game_primary_host.c': 'adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713',
    'platform/host/game_primary_host.h': '0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048',
    'tests/astra_wave62/primary_host_recipe.py': '4db5d989acf491acb1a682bffca2672d5866f42e1e8418feb36ba4909247c143',
}


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def save(p, value):
    p.write_text(json.dumps(value, indent=2) + '\n')


def load(p):
    spec = importlib.util.spec_from_file_location('fixture_recipe', p)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    base = ROOT / 'build/w66-apple-host-owner'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    frozen = run / 'source'
    print('RUN=' + str(run.relative_to(ROOT)), flush=True)
    for p, sha in ACCEPTED.items():
        assert digest(ROOT / p) == sha, 'Accepted dependency drift: ' + p
    baseline = load(ROOT / 'tests/astra_wave62/primary_host_recipe.py')
    sources = baseline.SOURCES + ['platform/apple/apple_primary_host.c',
        'platform/apple/apple_resources.c', 'platform/apple/apple_assets.c', 'runtime/src/mpq.c']
    paths = {Path(TEST), Path('tests/astra_wave66/recipe.py'),
        Path('tests/astra_wave62/primary_host_recipe.py'),
        Path('platform/apple/checks/resources_test.c'),
        Path('docs/fleet/W63_RESOURCE_TRANSFER_REVIEW.md'),
        Path('docs/fleet/W65_PRIMARY_ORIGIN_REVIEW.md'),
        Path('platform/apple/app_main.c'), Path('platform/apple/CMakeLists.txt'),
        *(Path(p) for p in sources)}
    for directory in ('runtime/include', 'platform/host', 'platform/apple'):
        paths.update(p.relative_to(ROOT) for p in (ROOT / directory).rglob('*.h'))
    manifest = {}
    for p in sorted(paths):
        data = (ROOT / p).read_bytes()
        manifest[str(p)] = hashlib.sha256(data).hexdigest()
        target = frozen / p
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    save(run / 'inputs.json', manifest)
    for p, sha in ACCEPTED.items():
        assert manifest[p] == sha
    baseline = load(frozen / 'tests/astra_wave62/primary_host_recipe.py')
    pe, header = baseline.fixture_header(digest(run / 'inputs.json'))
    generated = frozen / 'tests/astra_wave66/apple_primary_host_fixture.h'
    generated.write_text(header)
    # Same empty authored archive used by the existing resource checks.
    fixture = (frozen / 'platform/apple/checks/resources_test.c').read_text()
    raw = re.search(r'archive\[\] = \{([^}]+)\}', fixture).group(1)
    archive = bytes(int(x.strip(), 0) for x in raw.split(','))
    assets_c = (frozen / 'platform/apple/apple_assets.c').read_text()
    asset_names = re.findall(r'\{\s*"([^"]+)"\s*,\s*1\s*\}', assets_c)
    assert 'Game.exe' in asset_names and len(asset_names) > 1
    assets = run / 'assets'
    assets.mkdir()
    for name in asset_names:
        (assets / name).write_bytes(pe if name in ('Game.exe', 'D2.LNG') else archive)
    save(run / 'generated.json', {str(p.relative_to(run)): digest(p)
        for p in [generated, *assets.iterdir()]})
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')
    commands = []

    def call(name, args, timeout=180):
        args = ['nice', '-n', '10', *map(str, args)]
        cp = subprocess.run(args, cwd=frozen, env=env, capture_output=True,
                            text=True, timeout=timeout)
        commands.append(dict(name=name, argv=args, returncode=cp.returncode,
                             stdout=cp.stdout, stderr=cp.stderr))
        save(run / 'commands.json', commands)
        if cp.returncode:
            print(cp.stdout + cp.stderr, flush=True)
            raise RuntimeError(name + ': ' + str(cp.returncode))
        return cp.stdout

    try:
        pkg = shlex.split(call('pkg-config', ['pkg-config', '--cflags', '--libs', 'sdl3'], 10))
        for cc in ('gcc', 'clang'):
            call(cc + '-version', [cc, '--version'], 10)
            for san in (False, True):
                lane = cc + ('-asan-ubsan' if san else '')
                flags = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                         '-fno-omit-frame-pointer'] if san else []
                exe = run / lane
                wraps = ['calloc', 'free', 'munmap', 'pthread_join',
                         'd2r_u32_host_create', 'd2r_game_runtime_destroy']
                call(lane + '-compile', [cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                    '-Werror', '-fno-strict-aliasing', *flags, '-Iruntime/include',
                    '-Iplatform/host', '-Iplatform/apple', TEST, *sources, *pkg,
                    *['-Wl,--wrap=' + w for w in wraps], '-pthread', '-lm', '-lz', '-lbz2',
                    '-o', exe])
                print(lane + ':\n' + call(lane, [exe, assets], 35), flush=True)
        print('PASS GCC/Clang and both ASan+UBSan lanes', flush=True)
    finally:
        drift = [p for p, h in manifest.items()
                 if not (ROOT / p).exists() or digest(ROOT / p) != h]
        assert all(digest(frozen / p) == h for p, h in manifest.items())
        save(run / 'drift.json', drift)
        save(run / 'outputs.json', {str(p.relative_to(run)): digest(p)
            for p in run.rglob('*') if p.is_file() and frozen not in p.parents
            and p.name != 'outputs.json'})
        print('INPUTS_SHA256=' + digest(run / 'inputs.json'))
        print('OUTPUTS_SHA256=' + digest(run / 'outputs.json'))
        print('FROZEN_INPUT_HASHES=OK\nLIVE_DRIFT=' + json.dumps(drift), flush=True)
        assert not drift, 'Live drift: evidence applies only to frozen closure'


if __name__ == '__main__':
    main()
