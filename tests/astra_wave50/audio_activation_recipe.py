#!/usr/bin/env python3
"""Authored probe-entry prerequisite: frozen production C, sequential nice10.
No guest boot, game/archive build, private assets, or acoustic claims.
"""
import hashlib
import json
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TEST = "tests/astra_wave50/audio_activation_test.c"
SOURCES = ['platform/apple/apple_session.c', 'platform/apple/apple_audio.c', 'platform/apple/apple_lifecycle.c', 'platform/apple/apple_user32_input.c', 'platform/apple/apple_controls.c', 'platform/host/sdl_audio.c', 'platform/host/game_session.c', 'platform/host/user32_host_input.c', 'platform/host/sdl_input.c', 'runtime/src/dsound_adapters.c', 'runtime/src/mixer.c', 'runtime/src/winshim.c', 'runtime/src/dispatch.c', 'runtime/src/cpu.c', 'runtime/src/pe_image.c', 'runtime/src/address_space.c', 'runtime/src/user32shim.c', 'runtime/src/palette.c', 'platform/host/game_runtime.c', 'platform/host/game_runtime_session.c', 'platform/host/game_audio_binding.c', 'runtime/src/kernel32_memory_adapters.c', 'runtime/src/kernel32_process_adapters.c', 'runtime/src/kernel32_files_adapters.c', 'runtime/src/kernel32_sync_adapters.c', 'runtime/src/kernel32_text_adapters.c', 'runtime/src/advapi_adapters.c', 'runtime/src/user32_adapters.c', 'runtime/src/gdi32_adapters.c', 'runtime/src/misc_adapters.c', 'runtime/src/audio_stub_adapters.c', 'runtime/src/import_gap_adapters.c', 'runtime/src/kernel32_boot_adapters.c', 'runtime/src/socket_stub_adapters.c', 'runtime/src/winsock_adapters.c', 'platform/host/game_media_session.c', 'runtime/src/d2gfx_driver.c', 'runtime/src/raster.c', 'runtime/src/font_raster.c', 'runtime/src/font_tbl.c', 'runtime/src/dc6.c', 'runtime/src/tbl.c']


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def authored_pe():
    pe = bytearray(1536)
    def w16(o, v): struct.pack_into('<H', pe, o, v)
    def w32(o, v): struct.pack_into('<I', pe, o, v)
    pe[:2] = b'MZ'; w32(0x3c, 0x80); pe[0x80:0x84] = b'PE\0\0'
    for o, v in ((0x84, 0x14c), (0x86, 1), (0x94, 224), (0x96, 0x102),
                 (0x98, 0x10b), (0xc0, 4), (0xc8, 4), (0xdc, 3)):
        w16(o, v)
    for o, v in ((0xa8, 0x1000), (0xb4, 0x400000), (0xb8, 0x1000),
                 (0xbc, 0x200), (0xd0, 0x2000), (0xd4, 0x400), (0xf4, 16),
                 (0x180, 0x1000), (0x184, 0x1000), (0x188, 0x200),
                 (0x18c, 0x400), (0x19c, 0x60000020)):
        w32(o, v)
    pe[0x178:0x17d] = b'.text'
    pe[0x400] = 0xc3  # inert; never executed
    return pe


def main():
    parent = ROOT / 'build/w51-audio-activation'
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=parent))
    frozen = run / 'source'
    print('RUN=' + str(run), flush=True)
    paths = {Path(TEST), *(Path(p) for p in SOURCES),
             Path('platform/host/boot_probe.c'), Path('tools/recomp/run_boot.py'),
             Path('tests/astra_wave50/audio_activation_recipe.py')}
    # Runner discovers the actual adapter set from this same snapshot.
    paths.update(p.relative_to(ROOT) for p in (ROOT / 'runtime/src').glob('*_adapters.c'))
    for directory in ('runtime/include', 'platform/host', 'platform/apple'):
        paths.update(p.relative_to(ROOT) for p in (ROOT / directory).rglob('*.h'))
    manifest = {}
    for p in sorted(paths):
        data = (ROOT / p).read_bytes()
        manifest[str(p)] = hashlib.sha256(data).hexdigest()
        dest = frozen / p; dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (run / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    closure_hash = digest(run / 'inputs.json')
    pe = run / 'Authored.exe'; pe.write_bytes(authored_pe())
    sandbox = run / 'sandbox'; sandbox.mkdir()
    pkg = shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','sdl3'], text=True))
    env = dict(os.environ, ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1')

    def command(name, argv, timeout=180, expected=0):
        (run / (name + '-command.json')).write_text(json.dumps(argv, indent=2) + '\n')
        p = subprocess.run(['nice','-n','10',*argv], cwd=frozen, env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, timeout=timeout)
        (run / (name + '.log')).write_text(p.stdout)
        if p.returncode != expected:
            print(p.stdout, flush=True)
            raise SystemExit(f'{name}: exit {p.returncode}, expected {expected}')
        return p.stdout

    wrappers = ('pthread_create','pthread_join','d2r_d2gfx_install','d2r_mem_unmap','d2r_register_shim_ordinal',
                'd2r_dispatch_add_image','d2r_game_audio_try_close',
                'd2r_d2gfx_uninstall','d2r_pe_destroy','d2r_mem_destroy')
    for lane, cc, flags in (
        ('gcc', 'gcc', []), ('clang', 'clang', []),
        ('asan-ubsan', 'clang', ['-fsanitize=address,undefined',
         '-fno-sanitize-recover=all','-fno-omit-frame-pointer'])):
        exe = run / lane
        command(lane + '-compile', [cc, '-std=c11','-O1','-g','-Wall','-Wextra',
            '-Werror','-fno-strict-aliasing', *flags, '-Iruntime/include',
            '-Iplatform/host','-Iplatform/apple',TEST,*SOURCES,*pkg,
            *['-Wl,--wrap='+w for w in wrappers], '-pthread','-lm','-o',str(exe)])
        result = command(lane, [str(exe),str(pe),digest(pe),closure_hash,str(sandbox)], 25)
        print(lane + ':\n' + result, flush=True)

    # Real runner integration: pass an authored object as its link input; no
    # archive is produced or read. Nothing here is a game function/model.
    symbols = run / 'symbols.c'
    symbols.write_text('''#include "d2r/dispatch.h"
static void forbidden(d2r_cpu *c) { (void)c; __builtin_trap(); }
const d2r_target g_d2r_targets[]={{0x401000,forbidden}};
const uint32_t g_d2r_target_count=1;
const d2r_import_contract g_d2r_import_contracts[]={
{"kernel32.dll","GetCurrentProcessId",0,D2R_CONTRACT_STDCALL,0}};
const uint32_t g_d2r_import_contract_count=1;
''')
    obj = run / 'symbols.o'
    command('symbols', ['gcc','-std=c11','-Wall','-Wextra','-Werror',
                        '-Iruntime/include','-c',str(symbols),'-o',str(obj)])
    runner = frozen / 'tools/recomp/run_boot.py'
    for name, options in (('runner-media',['--media-preflight']),('runner-default',[])):
        out = frozen / 'build' / name
        result = command(name, ['python3',str(runner),'--image',str(pe),'--lib',str(obj),
            '--out',str(out),'--no-run','--strict',*options], 180)
        report = json.loads((out / 'report.json').read_text())
        stdout = (out / 'preflight.stdout.txt').read_text()
        assert report['strict']['pass'] and report['provenance']['complete']
        if options:
            assert 'MEDIA retired;' in stdout and 'LANE ' not in stdout
            identity = report['media_preflight']
            assert identity['pe_sha256'] == digest(pe) and not identity['guest_start']
            assert identity['closure_sha256'] == hashlib.sha256(json.dumps(
                identity['identity_inputs'], sort_keys=True).encode()).hexdigest()
        else:
            assert 'MEDIA ' not in stdout and 'LANE ' in stdout and 'PREFLIGHT ' in stdout
            assert '--media-preflight' not in report.get('cmdline','')
        print(name + ': PASS frozen runner identity/link closure and exclusive/default path', flush=True)
    command('runner-reject-activation', ['python3',str(runner),'--media-preflight'], expected=2)
    drift = [p for p,h in manifest.items() if digest(ROOT / p) != h]
    (run / 'drift.json').write_text(json.dumps(drift) + '\n')
    print('LIVE_DRIFT=' + json.dumps(drift), flush=True)
    size = sum(p.stat().st_size for p in run.rglob('*') if p.is_file())
    assert size < 1024**3, size
    print('BYTES=' + str(size), flush=True)
    outputs = {str(p.relative_to(run)): digest(p) for p in run.rglob('*')
               if p.is_file() and frozen not in p.parents}
    (run / 'outputs.json').write_text(json.dumps(outputs, indent=2) + '\n')
    if drift:
        raise SystemExit('Live inputs changed; results certify only frozen closure')


if __name__ == '__main__':
    main()
