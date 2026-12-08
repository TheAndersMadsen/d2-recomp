#!/usr/bin/env python3
"""Run private, sequential portability checks; artifacts stay under build/ios-portability
or the wave12 owner directory build/w12-portability.

Native warnings are recorded, not silently promoted to errors. Apple checks use
minimal declarations, not an SDK: they cannot establish OS API availability,
linkability, signing, lifecycle correctness or device memory limits.
Optional fixtures (generated samples, SDL3, FFmpeg, the ABI handoff JSON) are
classified in the summary so a missing input is visible instead of silent.
"""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile

from scan import OUTPUT_PARENTS, ROOT, generated_sample, inventory, report

WARNINGS = ['-Wall', '-Wextra', '-Wshorten-64-to-32', '-Wcast-align', '-Wconversion', '-Wsign-conversion', '-Wpointer-to-int-cast', '-Wint-to-pointer-cast', '-Wframe-larger-than=32768']

ABI_HANDOFF = Path('build/glm-wave1/abi_contracts/verified_contracts.json')


def probe_pkg(*packages):
    """True when pkg-config knows every named package."""
    if not shutil.which('pkg-config'):
        return False
    p = subprocess.run(['pkg-config', *packages], capture_output=True, text=True)
    return p.returncode == 0


def fixture_status(root=ROOT, pkg_probe=probe_pkg):
    """Classify optional fixtures so missing inputs are reported, not assumed.

    A False entry means the affected checks were skipped or narrowed: the run
    stays honest about scope instead of passing silently.
    """
    # generated_sample() bounds by count; count the actual units directly.
    sample_paths = sorted((root / 'build/game/src').glob('game_[0-9]*.c'))
    return dict(
        generated_samples=len(sample_paths),
        sdl3=pkg_probe('sdl3'),
        ffmpeg=pkg_probe('libavcodec', 'libavformat', 'libavutil', 'libswresample', 'libswscale'),
        abi_handoff=(root / ABI_HANDOFF).is_file(),
    )


def fixture_line(status, requested_samples):
    covered = []
    if requested_samples > 0 and status['generated_samples'] == 0:
        covered.append('generated-samples:MISSING')
    else:
        covered.append(f"generated-samples:{status['generated_samples']}")
    for name in ('sdl3', 'ffmpeg', 'abi_handoff'):
        covered.append(f"{name}:{'ok' if status[name] else 'MISSING'}")
    return 'FIXTURES: ' + ' '.join(covered)


class Runner:
    def __init__(self, output):
        self.output = output
        self.records = []

    def run(self, name, command, env=None):
        dest = self.output / (name + '.log')
        try:
            result = subprocess.run(command, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, timeout=240)
            text, code = result.stdout, result.returncode
        except (OSError, subprocess.TimeoutExpired) as exc:
            text, code = str(exc), 125
        dest.write_text('$ ' + shlex.join(map(str, command)) + '\n' + text)
        warnings = collections.Counter(re.findall(r'\[(-W[^\]]+)\]', text))
        self.records.append(dict(name=name, command=list(map(str, command)), returncode=code,
                                 warnings=dict(warnings), log=str(dest.relative_to(ROOT))))
        print(f"{name}: {'PASS' if code == 0 else 'FAIL'} ({sum(warnings.values())} warnings)", flush=True)
        return code == 0


def pkg_flags(*packages, option='--cflags'):
    if not shutil.which('pkg-config'):
        return []
    p = subprocess.run(['pkg-config', option, *packages], capture_output=True, text=True)
    return shlex.split(p.stdout) if p.returncode == 0 else []


def native(runner, clang, samples):
    base = [clang, '-std=c11', '-D_DEFAULT_SOURCE=1', '-O1', '-g', '-fstack-usage', *WARNINGS,
            '-Iruntime/include', '-Iplatform/host', '-pthread']
    paths = sorted(p for p in (ROOT / 'runtime/src').glob('*.c') if not p.name.endswith('_test.c'))
    paths += sorted(p for p in (ROOT / 'platform/host').glob('*.c') if not p.name.endswith('_test.c'))
    paths += sorted((ROOT / 'platform/apple').glob('*.c')) + samples
    flags = pkg_flags('sdl3') + pkg_flags('libavcodec', 'libavformat', 'libavutil', 'libswresample', 'libswscale')
    for n, path in enumerate(paths):
        label = f'native-{n:03}-{path.stem}'
        runner.run(label, base + flags + ['-c', str(path.relative_to(ROOT)), '-o', str(runner.output / (label + '.o'))])


def apple(runner, clang, samples):
    resource = subprocess.check_output([clang, '-print-resource-dir'], text=True).strip()
    base = [clang, '--target=arm64-apple-ios16', '-std=c11', '-ffreestanding', '-nostdinc',
            '-isystem', resource + '/include', '-isystem', 'tools/portability/freestanding',
            '-Iruntime/include', '-fsyntax-only', '-Werror=implicit-function-declaration', *WARNINGS]
    paths = [Path('tests/portability/apple_abi.c'), Path('runtime/src/fp80.c'), Path('runtime/src/cpu.c')]
    paths += [p.relative_to(ROOT) for p in samples]
    # Compile every public runtime header together, for target layout/type coverage.
    header_tu = runner.output / 'all_headers.c'
    header_tu.write_text(''.join(f'#include "d2r/{p.name}"\n' for p in sorted((ROOT / 'runtime/include/d2r').glob('*.h'))))
    paths.append(header_tu)
    for path in paths:
        runner.run('apple-' + path.stem, base + [str(path)])


def sanitize(runner, clang):
    base = [clang, '-std=c11', '-D_DEFAULT_SOURCE=1', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
            '-fno-omit-frame-pointer', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
            '-Iruntime/include', '-Iplatform/host']
    jobs = [
        ('arena', ['tests/portability/arena_test.c', 'runtime/src/address_space.c', 'runtime/src/fp80.c'], []),
        ('cpu', ['runtime/src/cpu_test.c', 'runtime/src/cpu.c', 'runtime/src/address_space.c'], []),
        ('fp80', ['tests/claude_wave4/fp80_test.c', 'runtime/src/fp80.c'], []),
        ('fp80-policy', ['tests/glm_wave1/fp80_test.c', 'runtime/src/fp80.c'], []),
        ('winshim-layout', ['tests/glm_wave1/winshim_layout_test.c', 'runtime/src/winshim.c', 'runtime/src/address_space.c'], []),
        ('host-input', ['platform/host/host_input_test.c', 'platform/host/sdl_input.c'], pkg_flags('sdl3') + pkg_flags('sdl3', option='--libs')),
    ]
    jobs.append(('cine-alignment', ['tests/portability/cine_alignment_test.c', 'platform/host/cine_ffmpeg.c'],
                 pkg_flags('libavcodec', 'libavformat', 'libavutil', 'libswresample', 'libswscale') +
                 pkg_flags('libavcodec', 'libavformat', 'libavutil', 'libswresample', 'libswscale', option='--libs')))
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1', UBSAN_OPTIONS='halt_on_error=1', SDL_VIDEO_DRIVER='offscreen')
    for name, sources, extra in jobs:
        exe = runner.output / name
        if runner.run('sanitize-build-' + name, base + sources + extra + ['-pthread', '-lm', '-o', str(exe)]):
            runner.run('sanitize-run-' + name, [str(exe)], env)
    # New portable test must also compile warning-clean under gcc.
    exe = runner.output / 'arena-gcc'
    if runner.run('gcc-arena-build', ['gcc', '-std=c11', '-D_DEFAULT_SOURCE=1', '-Wall', '-Wextra', '-Werror',
                                    '-Iruntime/include', *jobs[0][1], '-o', str(exe)]):
        runner.run('gcc-arena-run', [str(exe)])


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--stage', choices=('all', 'native', 'apple', 'sanitize'), default='all')
    ap.add_argument('--clang', default='clang')
    ap.add_argument('--samples', type=int, default=3)
    ap.add_argument('--out', type=Path, help='A new, nonexistent directory under build/ios-portability or build/w12-portability')
    args = ap.parse_args()
    parent = ROOT / 'build/w12-portability'
    parent.mkdir(parents=True, exist_ok=True)
    if args.out:
        output = args.out.resolve()
        if not any(output.is_relative_to(ROOT / p) for p in OUTPUT_PARENTS) or output.exists():
            ap.error('--out must be new and under build/ios-portability/ or build/w12-portability/')
        output.mkdir(parents=True)
    else:
        output = Path(tempfile.mkdtemp(prefix='check-', dir=parent))
    # Reduce priority even if caller forgot nice. Sequential builds use one CPU.
    if hasattr(os, 'nice'):
        os.nice(10)
    runner = Runner(output)
    initial = report(inventory(samples=args.samples))
    (output / 'scan.json').write_text(json.dumps(initial, indent=2) + '\n')
    samples = generated_sample(count=args.samples)
    runner.run('compiler', [args.clang, '--version'])
    stages = {'native': native, 'apple': apple, 'sanitize': sanitize}
    for name, stage in stages.items():
        if args.stage in ('all', name):
            if name == 'sanitize':
                stage(runner, args.clang)
            else:
                stage(runner, args.clang, samples)
    changed = []
    for entry in initial['files']:
        p = ROOT / entry['path']
        if not p.exists() or hashlib.sha256(p.read_bytes()).hexdigest() != entry['sha256']:
            changed.append(entry['path'])
    initial_paths = {entry['path'] for entry in initial['files']}
    changed.extend(str(p.relative_to(ROOT)) for p in inventory(samples=args.samples)
                   if str(p.relative_to(ROOT)) not in initial_paths)
    failed = [r['name'] for r in runner.records if r['returncode']]
    fixtures = fixture_status()
    print(fixture_line(fixtures, args.samples), flush=True)
    summary = dict(records=runner.records, failed=failed, changed_during_run=changed,
                   fixtures=fixtures,
                   scope='Native Linux plus SDK-free Apple syntax only; no device certification.')
    (output / 'results.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(f"RESULT: {len(runner.records)} commands, {len(failed)} failed, {len(changed)} source files changed; {output}")
    return int(bool(failed or changed))


if __name__ == '__main__':
    raise SystemExit(main())
