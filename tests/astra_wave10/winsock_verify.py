#!/usr/bin/env python3
"""Compile/run native and retained offline socket tests in a private directory."""
import argparse
import os
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', choices=('gcc', 'clang'), default='gcc')
    parser.add_argument('--sanitize', action='store_true')
    args = parser.parse_args()
    parent = ROOT / 'build/w16-network-memory'
    parent.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix=args.cc + ('-san-' if args.sanitize else '-'), dir=parent))
    flags = ['-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fno-strict-aliasing', '-Iruntime/include']
    if args.sanitize:
        flags += ['-fno-omit-frame-pointer', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    core = ['runtime/src/' + f + '.c' for f in ('socket_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'winshim', 'address_space')]
    tests = [('winsock_test', 'tests/astra_wave10/winsock_test.c', ['runtime/src/winsock_adapters.c']),
             ('socket_stub_test', 'tests/claude_wave4/socket_stub_test.c', []),
             ('socket_adapter_test', 'tests/glm_wave1/socket_adapter_test.c', [])]
    # Freeze every compilation input before starting any compiler. Peer edits
    # after this point cannot change the tested executable.
    paths = sorted(set([p.relative_to(ROOT) for p in (ROOT / 'runtime/include').rglob('*.h')]
                       + [Path(p) for p in core]
                       + [Path(p) for _, src, extra in tests for p in [src, *extra]]))
    snapshot = out / 'snapshot'
    hashes = {}
    for path in paths:
        data = (ROOT / path).read_bytes()
        target = snapshot / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        hashes[str(path)] = hashlib.sha256(data).hexdigest()
    (out / 'inputs.json').write_text(json.dumps(hashes, indent=2) + '\n')
    env = dict(os.environ, D2R_WINSOCK_MODE='offline', ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1')
    for name, src, extra in tests:
        command = ['nice', '-n', '10', args.cc, *flags, src, *extra, *core, '-pthread', '-lm', '-o', str(out / name)]
        with (out / (name + '.build.log')).open('w') as log:
            subprocess.run(command, cwd=snapshot, env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
        result = subprocess.run([str(out / name)], cwd=snapshot, env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        (out / (name + '.run.log')).write_text(result.stdout)
        print(result.stdout, end='', flush=True)
        result.check_returncode()
    drift = [p for p, digest in hashes.items()
             if not (ROOT / p).exists() or hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != digest]
    (out / 'drift.json').write_text(json.dumps(drift, indent=2) + '\n')
    print('winsock_verify: source hash drift: ' + (', '.join(drift) if drift else 'none'))
    print(f'winsock_verify: 3/3 PASS ({args.cc}, sanitizer={args.sanitize}); logs: {out}')


if __name__ == '__main__':
    main()
