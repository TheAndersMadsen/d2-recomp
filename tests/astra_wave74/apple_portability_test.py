#!/usr/bin/env python3
"""Bounded source/configure review of 93c51dc; no game build or execution.

Optional --socket-header accepts a local Apple OSS socket.h, not an SDK.
Only its conditional preprocessing is tested, with includes removed and
__DARWIN_C_LEVEL explicitly set to the POSIX.1-2008 level under review.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--socket-header', type=Path)
    args = parser.parse_args()
    base = ROOT / 'build/w74-apple-portability'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='review-', dir=base))
    print('RUN=' + str(run.relative_to(ROOT)), flush=True)
    records = []

    def call(name, argv):
        result = subprocess.run(argv, cwd=ROOT, capture_output=True, text=True, timeout=45)
        records.append(dict(name=name, argv=list(map(str, argv)), returncode=result.returncode,
                            stdout=result.stdout, stderr=result.stderr))
        (run / 'commands.json').write_text(json.dumps(records, indent=2) + '\n')
        assert result.returncode == 0, name + ': ' + result.stdout + result.stderr
        return result.stdout

    cmake = (ROOT / 'platform/apple/CMakeLists.txt').read_text()
    committed = call('committed-cmake', ['git', 'show', '93c51dc:platform/apple/CMakeLists.txt'])
    assert cmake == committed, 'CMake differs from reviewed commit'
    frozen = run / 'source'
    paths = set()
    for directory in ('runtime/include', 'platform/host', 'platform/apple'):
        paths.update(p for p in (ROOT / directory).rglob('*.h'))
    paths.update(p for p in (ROOT / 'platform/apple').rglob('*') if p.is_file()
                 and (p.suffix in ('.cmake', '.in') or p.name == 'CMakeLists.txt'))
    for var, rel in re.findall(r'\$\{(D2R_ROOT|D2R_APPLE_DIR)\}/([^"\s]+)', cmake):
        p = ROOT / (rel if var == 'D2R_ROOT' else 'platform/apple/' + rel)
        if p.is_file():
            paths.add(p)
    manifest = {}
    for path in sorted(paths):
        relative = path.relative_to(ROOT)
        data = path.read_bytes()
        manifest[str(relative)] = hashlib.sha256(data).hexdigest()
        dest = frozen / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (run / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    # Syntactically empty authored placeholders satisfy inventory checks only.
    fixture = frozen / 'build/authored'
    fixture.mkdir(parents=True)
    (frozen / 'priv').mkdir()
    for name in ('game_000.c', 'game_thunks.c', 'targets.c', 'contracts.c'):
        (fixture / name).write_text('/* W74 authored configure-only placeholder. */\n')
    identity = fixture / 'identity.txt'
    identity.write_text('W74 authored identity input, not a PE or game asset.\n')
    models = {}
    for game in (False, True):
        build = frozen / 'build' / ('coexist' if game else 'libraries')
        query = build / '.cmake/api/v1/query'
        query.mkdir(parents=True)
        (query / 'codemodel-v2').touch()
        argv = ['cmake', '-S', str(frozen / 'platform/apple'), '-B', str(build),
                '-DCMAKE_C_COMPILER=clang', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                '-DD2R_APPLE_CORE_ONLY=ON', '-DD2R_APPLE_BUILD_CHECKS=OFF',
                '-DD2R_APPLE_BUILD_SHELL_CHECK=OFF', '-DD2R_APPLE_FFMPEG=OFF',
                '-DD2R_APPLE_BUILD_PRIMARY_HOST=ON', '-DD2R_APPLE_BUILD_RESOURCES=ON',
                '-DD2R_APPLE_BUILD_MPQ=ON', '-DD2R_SDL3_PROVIDER=find_package',
                '-DD2R_APPLE_GAME=' + ('ON' if game else 'OFF')]
        if game:
            argv += ['-DD2R_GAME_SOURCE_DIR=' + str(fixture), '-DD2R_GAME_IMAGE=' + str(identity)]
        call(build.name, argv)
        reply = build / '.cmake/api/v1/reply'
        index = json.loads(next(reply.glob('index-*.json')).read_text())
        model = json.loads((reply / index['reply']['codemodel-v2']['jsonFile']).read_text())
        targets = {t['name']: json.loads((reply / t['jsonFile']).read_text())
                   for t in model['configurations'][0]['targets']}
        ids = {v['id']: k for k, v in targets.items()}
        closure = set()

        def visit(name):
            if name in closure:
                return
            closure.add(name)
            for dep in targets[name].get('dependencies', []):
                visit(ids[dep['id']])

        visit('d2rapple_primary_host')
        owners = {}
        for name, target in targets.items():
            assert target['type'] in ('STATIC_LIBRARY', 'UTILITY'), name
            for source in target.get('sources', []):
                p = Path(source['path'])
                if not p.is_absolute():
                    p = (frozen / 'platform/apple' / p).resolve()
                if p.suffix == '.c':
                    owners.setdefault(str(p.relative_to(frozen)), []).append(name)
        assert all(len(v) == 1 for v in owners.values()), owners
        assert 'game114b' not in closure
        assert 'd2rapple_arena' not in closure
        models[build.name] = dict(closure=sorted(closure), owners=owners,
                                 targets=sorted(targets))
        print('PASS ' + build.name + ': ' + str(len(closure)) + ' primary closure targets; unique C source ownership')
    closure_paths = [p for p, owners in models['libraries']['owners'].items()
                     if owners[0] in models['libraries']['closure']]
    closure_paths += ['platform/apple/CMakeLists.txt',
                      *[str(p.relative_to(ROOT)) for p in (ROOT / 'platform/apple/cmake').glob('*.cmake')]]
    for path in closure_paths:
        original = call('commit:' + path, ['git', 'show', '93c51dc:' + path])
        assert hashlib.sha256(original.encode()).hexdigest() == manifest[path], path
    print('PASS ' + str(len(closure_paths)) + ' closure sources/build descriptions match 93c51dc')
    assert models['libraries']['closure'] == models['coexist']['closure']
    (run / 'graphs.json').write_text(json.dumps(models, indent=2) + '\n')
    print('PASS game114b remains separate; no executable or app target registered')
    if args.socket_header:
        data = args.socket_header.read_bytes()
        # These are macro visibility probes, deliberately NOT SDK compilation.
        text = re.sub(r'^\s*#\s*include[^\n]*', '', data.decode(), flags=re.M)
        header = run / 'socket-conditions.h'
        header.write_text(text)
        (run / 'socket-source.json').write_text(json.dumps(dict(
            path=str(args.socket_header), sha256=hashlib.sha256(data).hexdigest()), indent=2) + '\n')
        for extended in (False, True):
            argv = ['clang', '-E', '-dM', '-x', 'c', '-std=c11', '-D__APPLE__=1',
                    '-D_POSIX_C_SOURCE=200809L', '-D_DEFAULT_SOURCE=1',
                    '-D__DARWIN_C_LEVEL=200809L']
            if extended:
                argv += ['-D_DARWIN_C_SOURCE=1']
            macros = call('socket-' + str(extended), argv + [str(header)])
            assert '#define MSG_NOSIGNAL 0x80000' in macros
            assert ('#define SO_NOSIGPIPE 0x1022' in macros) == extended
            assert '#define SO_LINGER ' + ('0x0080' if extended else '0x1080') in macros
        print('PASS Apple socket conditionals: POSIX exposes MSG_NOSIGNAL; Darwin extensions change SO_LINGER units')
    compiler_probe = run / 'compiler-assumptions.c'
    compiler_probe.write_text("""/* Authored language-only probe; no SDK headers or linking. */
_Static_assert(sizeof(void *) == 8, "64-bit host required");
_Static_assert(sizeof(unsigned __int128) == 16, "128-bit integer required");
_Thread_local unsigned thread_value;
_Atomic(unsigned) shared_value;
unsigned probe(unsigned long long x) {
    return __c11_atomic_fetch_add(&shared_value, 1, __ATOMIC_SEQ_CST)
           + __builtin_popcountll(x) + thread_value;
}
""")
    for triple in ('arm64-apple-macos13', 'arm64-apple-ios16',
                   'arm64-apple-ios16-simulator', 'x86_64-apple-macos13'):
        call(triple, ['clang', '-target', triple, '-std=c11', '-Wall', '-Wextra',
                      '-Werror', '-ffreestanding', '-fsyntax-only', str(compiler_probe)])
    print('PASS local Clang Apple target language probes: 64-bit pointers, int128, TLS, atomics, builtin')
    sdk = dict(environment={k: os.environ.get(k) for k in ('SDKROOT', 'DEVELOPER_DIR', 'OSXCROSS_ROOT')},
               conventional_paths={k: Path(k).exists() for k in (
                   '/Applications/Xcode.app', '/Library/Developer/CommandLineTools/SDKs',
                   '/Library/Developer/SDKs', '/opt/osxcross', '/usr/local/osxcross')})
    (run / 'sdk-discovery.json').write_text(json.dumps(sdk, indent=2) + '\n')
    print('SDK_DISCOVERY=' + json.dumps(sdk))
    print('TOOLS=' + json.dumps({k: shutil.which(k) for k in ('clang', 'cmake', 'xcrun', 'xcodebuild')}))
    drift = [p for p, sha in manifest.items()
             if hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != sha]
    print('LIVE_DRIFT=' + json.dumps(drift))
    assert not drift
    print('PASS source/configure review only; no Apple SDK build, game build, or execution')


if __name__ == '__main__':
    main()
