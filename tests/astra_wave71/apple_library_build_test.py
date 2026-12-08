#!/usr/bin/env python3
"""Serial frozen CMake/library regression; authored W66 consumer, no app/boot.

Requires Linux, CMake >= 3.24, GCC, Clang, SDL3, zlib and bzip2 development
packages. System tools/libraries are recorded, not frozen. All commands and
outputs remain in a unique build/w71-apple-library-build/ directory.
"""
import hashlib
import importlib.util
import json
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parents[2]
TEST = 'tests/astra_wave66/apple_primary_host_test.c'
ACCEPTED = {
    'platform/apple/apple_primary_host.c': '165a1807dacc09dbbcda73a3bbeb1480b35bbe2c34da72382da42531062d9dde',
    'platform/apple/apple_primary_host.h': '60e2a1a43aa9971557b37bffae9edc41a545d7e8bf480494646ea87b14f71a0e',
    'platform/host/game_primary_host.c': 'adc1084c6eafd33da1ea30c7ac6704d2abfc6e4133e6c96667826955e51fc713',
    'platform/host/game_primary_host.h': '0f4fe92cb102a15b600d5f1121885d4a92cd1a8f95e0a26bb4289a14e02f0048',
    TEST: 'a055550ee7dac95e3cb7e8c15b856027c72731a358fdf7ac7b5d6849e8067865',
    'platform/apple/apple_resources.c': '2f5f3806f6641839c06a9f8c94d4bad4f800aaa013d98dc66b759d84cd8ae415',
    'platform/apple/apple_resources.h': '89d65555c76dfcb0cddbe9ec6f5b02242f63992c4f3637bc2c7176b168ff3156',
    'tests/astra_wave62/primary_host_recipe.py': '4db5d989acf491acb1a682bffca2672d5866f42e1e8418feb36ba4909247c143',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + '\n')


def model(build):
    reply = build / '.cmake/api/v1/reply'
    index = json.loads(next(reply.glob('index-*.json')).read_text())
    obj = index['reply']['codemodel-v2']['jsonFile']
    config = json.loads((reply / obj).read_text())['configurations'][0]
    return {t['name']: json.loads((reply / t['jsonFile']).read_text())
            for t in config['targets']}


def main():
    if platform.system() != 'Linux':
        raise SystemExit('This GNU-wrap authored regression requires Linux; use documented native library commands on Apple.')
    base = ROOT / 'build/w71-apple-library-build'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    frozen = run / 'source'
    print('RUN=' + str(run.relative_to(ROOT)), flush=True)
    paths = {Path(p) for p in ACCEPTED}
    paths.update((Path('tests/astra_wave71/apple_library_build_test.py'),
                  Path('docs/fleet/W68_APPLE_HOST_REVIEW.md')))
    # Freeze all Apple build descriptions/headers, and only source files named
    # by that explicit build inventory. No generated/private game input is read.
    for directory in ('runtime/include', 'platform/host', 'platform/apple'):
        paths.update(p.relative_to(ROOT) for p in (ROOT / directory).rglob('*.h'))
    for p in (ROOT / 'platform/apple').rglob('*'):
        if p.is_file() and (p.suffix in ('.cmake', '.in') or p.name == 'CMakeLists.txt'):
            paths.add(p.relative_to(ROOT))
    cmake = (ROOT / 'platform/apple/CMakeLists.txt').read_text()
    for var, rel in re.findall(r'\$\{(D2R_ROOT|D2R_APPLE_DIR)\}/([^"\s]+)', cmake):
        p = Path(rel) if var == 'D2R_ROOT' else Path('platform/apple') / rel
        if (ROOT / p).is_file():
            paths.add(p)
    manifest = {}
    for p in sorted(paths):
        data = (ROOT / p).read_bytes()
        manifest[str(p)] = hashlib.sha256(data).hexdigest()
        dest = frozen / p
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    save(run / 'inputs.json', manifest)
    for p, sha in ACCEPTED.items():
        assert manifest[p] == sha, 'Accepted source drift: ' + p
    commands = []

    def call(name, args, timeout=180, error=None):
        argv = ['nice', '-n', '10', *map(str, args)]
        result = subprocess.run(argv, cwd=frozen, text=True,
                                capture_output=True, timeout=timeout)
        commands.append(dict(name=name, argv=argv, returncode=result.returncode,
                             stdout=result.stdout, stderr=result.stderr))
        save(run / 'commands.json', commands)
        (run / (name + '.log')).write_text(result.stdout + result.stderr)
        if error:
            assert result.returncode and error in result.stdout + result.stderr, name
        elif result.returncode:
            raise RuntimeError(name + ':\n' + result.stdout + result.stderr)
        return result.stdout

    def configure(name, source, cc, flags, error=None):
        build = run / name
        query = build / '.cmake/api/v1/query'
        query.mkdir(parents=True)
        (query / 'codemodel-v2').touch()
        call(name, ['cmake', '-S', source, '-B', build, '-G', 'Unix Makefiles',
                    '-DCMAKE_C_COMPILER=' + cc, '-DCMAKE_BUILD_TYPE=Debug',
                    '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                    '-DD2R_APPLE_CORE_ONLY=ON', '-DD2R_APPLE_BUILD_CHECKS=OFF',
                    '-DD2R_APPLE_BUILD_SHELL_CHECK=OFF', '-DD2R_APPLE_GAME=OFF',
                    '-DD2R_APPLE_FFMPEG=OFF', *flags], error=error)
        return build

    try:
        call('cmake-version', ['cmake', '--version'], 10)
        call('sdl-version', ['pkg-config', '--modversion', 'sdl3'], 10)
        apple = frozen / 'platform/apple'
        default = configure('default', apple, 'gcc', ['-DD2R_APPLE_BUILD_MPQ=OFF'])
        targets = model(default)
        assert not any('primary_host' in t for t in targets)
        assert all(t['type'] == 'STATIC_LIBRARY' for t in targets.values())
        call('default-build', ['cmake', '--build', default, '--parallel', '1'])
        configure('missing-resources', apple, 'gcc',
                  ['-DD2R_APPLE_BUILD_PRIMARY_HOST=ON'],
                  'Primary host libraries require D2R_APPLE_BUILD_RESOURCES=ON')
        configure('missing-mpq', apple, 'gcc',
                  ['-DD2R_APPLE_BUILD_PRIMARY_HOST=ON', '-DD2R_APPLE_BUILD_RESOURCES=ON',
                   '-DD2R_APPLE_BUILD_MPQ=OFF'],
                  'Resource preparation requires D2R_APPLE_BUILD_MPQ=ON')
        print('PASS default-off core libraries; missing resources/MPQ rejected', flush=True)
        # Use the existing authored fixture unchanged as a downstream consumer;
        # no manually repeated production source list or library link list.
        spec = importlib.util.spec_from_file_location('baseline', frozen / 'tests/astra_wave62/primary_host_recipe.py')
        baseline = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(baseline)
        pe, header = baseline.fixture_header(digest(run / 'inputs.json'))
        generated_header = frozen / 'tests/astra_wave66/apple_primary_host_fixture.h'
        generated_header.write_text(header)
        raw = re.search(r'archive\[\] = \{([^}]+)\}',
                        (frozen / 'platform/apple/checks/resources_test.c').read_text()).group(1)
        archive = bytes(int(x.strip(), 0) for x in raw.split(','))
        assets = run / 'assets'
        assets.mkdir()
        for name in re.findall(r'\{\s*"([^"]+)"\s*,\s*1\s*\}',
                               (frozen / 'platform/apple/apple_assets.c').read_text()):
            (assets / name).write_bytes(pe if name in ('Game.exe', 'D2.LNG') else archive)
        consumer = frozen / 'consumer'
        consumer.mkdir()
        wraps = ['calloc', 'free', 'munmap', 'pthread_join',
                 'd2r_u32_host_create', 'd2r_game_runtime_destroy']
        (consumer / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.24)
project(w71_consumer LANGUAGES C)
add_subdirectory(../platform/apple apple)
add_executable(w71-authored ../tests/astra_wave66/apple_primary_host_test.c)
d2r_c11(w71-authored)
target_compile_options(w71-authored PRIVATE -UNDEBUG)
target_link_libraries(w71-authored PRIVATE d2rapple_primary_host)
''' + 'target_link_options(w71-authored PRIVATE ' +
            ' '.join('-Wl,--wrap=' + w for w in wraps) + ')\n')
        save(run / 'generated.json', {str(p.relative_to(run)): digest(p)
             for p in [generated_header, consumer / 'CMakeLists.txt', *assets.iterdir()]})
        for cc in ('gcc', 'clang'):
            call(cc + '-version', [cc, '--version'], 10)
            flags = ['-DD2R_APPLE_BUILD_PRIMARY_HOST=ON', '-DD2R_APPLE_BUILD_RESOURCES=ON',
                     '-DD2R_APPLE_BUILD_MPQ=ON', '-DD2R_SDL3_PROVIDER=find_package']
            # Standalone production graph contains libraries only.
            build = configure(cc + '-libraries', apple, cc, flags)
            targets = model(build)
            assert all(t['type'] == 'STATIC_LIBRARY' for t in targets.values())
            owners = {}
            for name, target in targets.items():
                for source in target.get('sources', []):
                    p = Path(source['path'])
                    if not p.is_absolute():
                        p = (apple / p).resolve()
                    if p.suffix == '.c':
                        owners.setdefault(str(p), []).append(name)
            assert all(len(v) == 1 for v in owners.values()), owners
            for rel, name in [('platform/apple/apple_primary_host.c', 'd2rapple_primary_host'),
                              ('platform/host/game_primary_host.c', 'd2rgame_primary_host')]:
                assert owners[str(frozen / rel)] == [name]
            save(run / (cc + '-source-owners.json'), owners)
            call(cc + '-library-build', ['cmake', '--build', build, '--target',
                                        'd2rapple_primary_host', '--parallel', '1'])
            build = configure(cc + '-consumer', consumer, cc, flags)
            call(cc + '-consumer-build', ['cmake', '--build', build, '--target',
                                         'w71-authored', '--parallel', '1'])
            output = call(cc + '-authored', [build / 'w71-authored', assets], 35)
            assert 'PASS 14 Apple move/primary host scenarios' in output
            print(cc + ': PASS library-only graph, unique source ownership, transitive consumer link\n' + output, flush=True)
        print('PASS Apple SDK/device builds unavailable on Linux; no app/game targets built or launched', flush=True)
    finally:
        drift = [p for p, h in manifest.items()
                 if not (ROOT / p).is_file() or digest(ROOT / p) != h]
        assert all(digest(frozen / p) == h for p, h in manifest.items())
        save(run / 'drift.json', drift)
        save(run / 'outputs.json', {str(p.relative_to(run)): digest(p)
             for p in run.rglob('*.log')})
        print('INPUTS_SHA256=' + digest(run / 'inputs.json'))
        print('FROZEN_INPUT_HASHES=OK\nLIVE_DRIFT=' + json.dumps(drift), flush=True)
        assert not drift, 'Evidence applies only to frozen inputs'


if __name__ == '__main__':
    main()
