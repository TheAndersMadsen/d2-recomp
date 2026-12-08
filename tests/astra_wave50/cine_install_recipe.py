#!/usr/bin/env python3
"""Frozen, authored RAW2/IAT installer checks; no assets, SDL, boot or installs."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ('game_cine_session', 'cine_graphics_lock', 'cine_surface_owner',
        'cine_surface_provider_bridge', 'cine_playback_provider', 'cine_binding',
        'cine_decoder_bridge', 'cine_frame_session', 'cine_frame_copy')
RUNTIME = ('audio_stub_adapters', 'bink_smack_register', 'dispatch', 'cpu',
           'pe_image', 'address_space', 'winshim')
TEST = Path('tests/astra_wave50/cine_install_test.c')
SOURCES = [TEST] + [Path(f'platform/host/{n}.c') for n in HOST]
SOURCES += [Path(f'runtime/src/{n}.c') for n in RUNTIME]


def main():
    base = ROOT / 'build/w58-bink-apply'
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='run-', dir=base))
    frozen = out / 'src'
    paths = SOURCES + [Path('tests/claude_wave4/audio_stub_test.c'),
                       Path(__file__).relative_to(ROOT)]
    paths += [p.relative_to(ROOT) for directory in ('runtime/include', 'platform/host')
              for p in (ROOT / directory).rglob('*.h')]
    manifest = {}
    for p in sorted(set(paths)):
        data = (ROOT / p).read_bytes()
        dest = frozen / p
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        manifest[str(p)] = hashlib.sha256(data).hexdigest()
    (out / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f'FROZEN {out.relative_to(ROOT)} ({len(manifest)} inputs)', flush=True)
    commands = []

    def run(cmd, label, timeout):
        commands.append(cmd)
        (out / 'commands.json').write_text(json.dumps(commands, indent=2) + '\n')
        proc = subprocess.run(cmd, cwd=frozen, text=True, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, timeout=timeout,
                              env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=1'})
        (out / f'{label}.log').write_text(proc.stdout)
        print(f'{label}: exit {proc.returncode}', flush=True)
        print(proc.stdout, end='', flush=True)
        if proc.returncode:
            raise RuntimeError(f'{label} failed: {proc.returncode}')

    ok = False
    try:
        for label, cc, sanitizer in (
            ('gcc', 'gcc', []), ('clang', 'clang', []),
            ('san', 'clang', ['-fsanitize=address,undefined',
                              '-fno-sanitize-recover=all', '-fno-omit-frame-pointer'])):
            exe = out / label
            data_dir = out / f'{label}-data'
            data_dir.mkdir()
            run(['nice', '-n', '10', cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
                 '-O1', '-g', '-DD2R_CINE_BINDING_PLAYBACK', '-Iruntime/include',
                 '-Iplatform/host', '-ffunction-sections', '-fdata-sections',
                 *sanitizer, *map(str, SOURCES), '-Wl,--gc-sections',
                 '-Wl,--wrap=d2r_mem_unmap', '-Wl,--wrap=d2r_audio_set_bink_playback',
                 '-Wl,--wrap=d2r_register_shim', '-Wl,--wrap=d2r_register_shim_ex',
                 '-pthread', '-lm',
                 '-o', str(exe)], f'{label}-compile', 120)
            run(['nice', '-n', '10', str(exe), str(data_dir)], label, 30)
            legacy = out / f'{label}-default'
            run(['nice', '-n', '10', cc, '-std=c11', '-Wall', '-Wextra', '-Werror',
                 '-O1', '-g', '-Iruntime/include', *sanitizer,
                 'tests/claude_wave4/audio_stub_test.c',
                 *[f'runtime/src/{n}.c' for n in
                   ('audio_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'address_space')],
                 '-pthread', '-lm', '-o', str(legacy)], f'{label}-default-compile', 120)
            run(['nice', '-n', '10', str(legacy)], f'{label}-default', 30)
        ok = True
    finally:
        drift = [p for p, h in manifest.items() if not (ROOT / p).exists()
                 or hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != h]
        (out / 'drift.json').write_text(json.dumps(drift, indent=2) + '\n')
        print(f'DRIFT {drift}', flush=True)
        (out / 'result.json').write_text(json.dumps(
            {'pass': ok and not drift, 'drift': drift}, indent=2) + '\n')
    if drift:
        raise RuntimeError('live inputs drifted during frozen verification')
    print('PASS GCC + Clang + ASan/UBSan; authored installer + legacy default regression')


if __name__ == '__main__':
    main()
