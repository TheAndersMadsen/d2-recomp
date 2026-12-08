#!/usr/bin/env python3
"""Sequential nice10 authored production primary adapter regression.
Pins repository sources/headers, not system headers or external library bytes.
No game inputs, guest boot, aggregate build or archive construction.
"""
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = 'tests/astra_wave62/primary_host_test.c'
SOURCES = ['platform/host/game_primary_host.c', 'platform/host/game_primary.c', 'platform/apple/apple_session.c', 'platform/apple/apple_audio.c', 'platform/apple/apple_lifecycle.c', 'platform/apple/apple_user32_input.c', 'platform/apple/apple_controls.c', 'platform/host/sdl_audio.c', 'platform/host/game_session.c', 'platform/host/user32_host_input.c', 'platform/host/sdl_input.c', 'runtime/src/dsound_adapters.c', 'runtime/src/mixer.c', 'runtime/src/winshim.c', 'runtime/src/dispatch.c', 'runtime/src/cpu.c', 'runtime/src/pe_image.c', 'runtime/src/address_space.c', 'runtime/src/user32shim.c', 'runtime/src/palette.c', 'platform/host/game_runtime.c', 'platform/host/game_runtime_session.c', 'platform/host/game_audio_binding.c', 'runtime/src/kernel32_memory_adapters.c', 'runtime/src/kernel32_process_adapters.c', 'runtime/src/kernel32_files_adapters.c', 'runtime/src/kernel32_sync_adapters.c', 'runtime/src/kernel32_text_adapters.c', 'runtime/src/advapi_adapters.c', 'runtime/src/user32_adapters.c', 'runtime/src/gdi32_adapters.c', 'runtime/src/misc_adapters.c', 'runtime/src/kernel32_rsrc_adapters.c', 'runtime/src/audio_stub_adapters.c', 'runtime/src/import_gap_adapters.c', 'runtime/src/kernel32_boot_adapters.c', 'runtime/src/socket_stub_adapters.c', 'runtime/src/winsock_adapters.c']


def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def fixture_header(closure_digest):
    # Authored PE, matching the admitted fixed entry and sole ExitProcess import.
    pe = bytearray(0x600)
    def put16(off, value):
        struct.pack_into('<H', pe, off, value)
    def put32(off, value):
        struct.pack_into('<I', pe, off, value)
    pe[:2] = b'MZ'; put32(0x3c, 0x80); pe[0x80:0x84] = b'PE\0\0'
    for off, value in [(0x84,0x14c),(0x86,1),(0x94,224),(0x96,0x102),
                       (0x98,0x10b),(0xc0,4),(0xc8,4),(0xdc,3)]:
        put16(off, value)
    for off, value in [(0xa8,0x1000),(0xb4,0x400000),(0xb8,0x1000),(0xbc,0x200),
                       (0xd0,0x2000),(0xd4,0x400),(0xf4,16),(0x180,0x1000),
                       (0x184,0x1000),(0x188,0x200),(0x18c,0x400),(0x19c,0x60000020),
                       (0x100,0x1040),(0x104,40),(0x440,0x1080),(0x44c,0x10a0),
                       (0x450,0x1090),(0x480,0x10c0),(0x490,0x10c0)]:
        put32(off, value)
    pe[0x178:0x17d] = b'.text'
    pe[0x4a0:0x4ad] = b'KERNEL32.dll\0'
    pe[0x4c2:0x4ce] = b'ExitProcess\0'
    pe[0x400] = 0xc3
    header = ('#define D2R_TEST_PE_SHA256 "' + hashlib.sha256(pe).hexdigest() + '"\n'
              '#define D2R_TEST_CLOSURE_SHA256 "' + closure_digest + '"\n'
              'static const unsigned char pe[] = {' +
              ','.join(str(b) for b in pe) + '};\n')
    return pe, header


def main():
    parent = ROOT / 'build/w64-primary-stop-origin-fix'
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=parent))
    frozen = run / 'source'
    print('RUN=' + str(run), flush=True)
    paths = {Path(TEST), Path('docs/fleet/W60_PRIMARY_TERMINAL_REVIEW.md'),
             Path('docs/fleet/W61_PRIMARY_HOST_INTEGRATION.md'),
             Path('docs/fleet/W62_PRIMARY_HOST.md'), Path('docs/fleet/W63_PRIMARY_HOST_REVIEW.md'), Path('docs/fleet/W56_PRIMARY_REVIEW.md'),
             Path('tests/astra_wave62/primary_host_recipe.py'), *(Path(p) for p in SOURCES)}
    for directory in ('runtime/include', 'platform/host', 'platform/apple'):
        paths.update(p.relative_to(ROOT) for p in (ROOT / directory).rglob('*.h'))
    manifest = {}
    for p in sorted(paths):
        data = (ROOT / p).read_bytes()
        manifest[str(p)] = hashlib.sha256(data).hexdigest()
        dest = frozen / p
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (run / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('INPUTS_SHA256=' + digest(run / 'inputs.json'), flush=True)
    # Pin exact loaded authored bytes and repository closure manifest separately
    # from system/compiler libraries. This is reproducibility, not code signing.
    pe, header = fixture_header(digest(run / 'inputs.json'))
    generated = frozen / 'tests/astra_wave62/primary_host_fixture.h'
    generated.write_text(header)
    (run / 'authored.pe').write_bytes(pe)
    (run / 'generated.json').write_text(json.dumps({
        str(generated.relative_to(frozen)): digest(generated)}, indent=2) + '\n')
    pkg = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'sdl3'], text=True))
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')

    def command(name, argv, timeout=180):
        argv = ['nice', '-n', '10', *argv]
        (run / (name + '-command.json')).write_text(json.dumps(argv, indent=2) + '\n')
        result = subprocess.run(argv, cwd=frozen, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, timeout=timeout)
        (run / (name + '.log')).write_text(result.stdout)
        if result.returncode:
            print(result.stdout, flush=True)
            raise SystemExit(f'{name}: exit {result.returncode}')
        return result.stdout

    for lane, cc, flags in (
        ('gcc', 'gcc', []), ('clang', 'clang', []),
        ('san', 'clang', ['-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                          '-fno-omit-frame-pointer'])):
        for label, test in (('primary', TEST),):
            name = lane + '-' + label
            exe = run / name
            wraps = ['calloc', 'pthread_create', 'pthread_join', 'munmap', 'mprotect',
                     'd2r_guest_exit_code', 'd2r_mem_map', 'd2r_mem_unmap', 'd2r_guest_session_destroy',
                     'd2r_dispatch_add_image', 'd2r_game_primary_create',
                     'd2r_game_runtime_session_adopt', 'd2r_game_runtime_destroy',
                     'd2r_apple_session_destroy', 'd2r_apple_session_create',
                     'd2r_u32_host_create', 'd2r_u32_host_destroy',
                     'd2r_game_primary_run', 'd2r_game_primary_result_read',
                     'd2r_game_primary_take_arena', 'd2r_apple_session_pump']
            command(name + '-compile', [cc, '-std=c11', '-O1', '-g', '-Wall', '-Wextra',
                '-Werror', '-fno-strict-aliasing', *flags, '-Iruntime/include',
                '-Iplatform/host', '-Iplatform/apple', test, *SOURCES, *pkg,
                *['-Wl,--wrap=' + w for w in wraps], '-pthread', '-lm', '-o', str(exe)])
            print(name + ':\n' + command(name, [str(exe)], 25), flush=True)
    assert all(digest(frozen / p) == h for p, h in manifest.items())
    print('FROZEN_INPUT_HASHES=OK', flush=True)
    drift = [p for p, h in manifest.items() if digest(ROOT / p) != h]
    (run / 'drift.json').write_text(json.dumps(drift) + '\n')
    print('LIVE_DRIFT=' + json.dumps(drift), flush=True)
    outputs = {str(p.relative_to(run)): digest(p) for p in run.rglob('*')
               if p.is_file() and frozen not in p.parents}
    (run / 'outputs.json').write_text(json.dumps(outputs, indent=2) + '\n')
    if drift:
        raise SystemExit('Live drift: evidence applies only to frozen closure')


if __name__ == '__main__':
    main()
