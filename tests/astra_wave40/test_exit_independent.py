#!/usr/bin/env python3
"""Independent frozen thunk-cache review probe; no game data or shared builds.

Normal runs establish the contended cold-cache path, not race freedom. Optional
TSan diagnoses the non-atomic payload access when supported by the host.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SELF = 'tests/astra_wave40/test_exit_independent.py'
C = r'''
#define main inherited_dispatch_main
#include "runtime/src/dispatch_test.c"
#undef main
#include "runtime/src/dispatch.c"
#include <assert.h>
#include <sched.h>
#include <time.h>

static atomic_int entrants, ready, late, active;
static pthread_barrier_t gate;
static uint32_t thunk;
int __real_pthread_mutex_lock(pthread_mutex_t *);
int __wrap_pthread_mutex_lock(pthread_mutex_t *mu) {
    if (mu != &g_mu || !atomic_load(&active))
        return __real_pthread_mutex_lock(mu);
    int ticket = atomic_fetch_add(&entrants, 1);
    assert(ticket < 2);
    int rc = pthread_barrier_wait(&gate);
    assert(rc == 0 || rc == PTHREAD_BARRIER_SERIAL_THREAD);
    if (ticket == 1) {
        while (!atomic_load(&ready)) sched_yield();
        struct timespec delay = {0, 1000000};
        nanosleep(&delay, NULL);
    }
    int result = __real_pthread_mutex_lock(mu);
    uint32_t idx = (thunk - D2R_PE_THUNK_BASE) / D2R_PE_THUNK_STRIDE;
    if (atomic_load(&g_bind[idx])) atomic_fetch_add(&late, 1);
    return result;
}
static void *reader(void *unused) {
    (void)unused;
    const d2r_pe_thunk *t;
    uint32_t pop;
    char why[160];
    const shim_entry *e = bind_thunk(thunk, &t, &pop, why, sizeof why);
    assert(e && pop == 12);
    atomic_store(&ready, 1);
    for (int i = 0; i < 200000; ++i) {
        assert(bind_thunk(thunk, &t, &pop, why, sizeof why) == e);
        assert(pop == 12);
    }
    return NULL;
}
int main(void) {
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    d2r_pe_image *img = NULL;
    assert(!d2r_pe_load(mem, pe, build_pe(), 0, &img));
    d2r_dispatch_init(mem, NULL, 0);
    assert(!d2r_dispatch_add_image(img));
    assert(!d2r_register_cooperative_shim("KERNEL32.dll", "MulDiv",
        shim_muldiv, 3, D2R_CONV_STDCALL, D2R_COOPERATIVE_ABI));
    thunk = d2r_load32(mem, IAT_K32 + 4, 0);
    assert(!pthread_barrier_init(&gate, NULL, 2));
    atomic_store(&active, 1);
    pthread_t a, b;
    assert(!pthread_create(&a, NULL, reader, NULL));
    assert(!pthread_create(&b, NULL, reader, NULL));
    assert(!pthread_join(a, NULL));
    assert(!pthread_join(b, NULL));
    atomic_store(&active, 0);
    assert(atomic_load(&entrants) == 2 && atomic_load(&late) == 1);
    puts("PATH CONFIRMED: two cold misses; one enters slow path after publication; 400000 warm reads");
    pthread_barrier_destroy(&gate);
    d2r_dispatch_shutdown();
    assert(!d2r_pe_destroy(img));
    assert(!d2r_mem_destroy(mem));
    return 0;
}
'''


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(run):
    manifest = json.loads((run / 'manifest.json').read_text())
    broken = [p for p, h in manifest.items() if sha(run / p) != h]
    drift = [p for p, h in manifest.items() if not (ROOT / p).exists() or sha(ROOT / p) != h]
    print('FROZEN_HASH_CHECK', 'FAIL' if broken else 'PASS', broken)
    print('LIVE_DRIFT', json.dumps(drift))
    return bool(broken)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tsan', action='store_true')
    parser.add_argument('--check-snapshot', type=Path)
    args = parser.parse_args()
    if args.check_snapshot:
        return check(args.check_snapshot)
    parent = ROOT / 'build/w40-exit-independent-review'
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='frozen-', dir=parent))
    paths = [SELF, 'tools/recomp/pcodelift.py']
    paths += ['runtime/src/' + n + '.c' for n in
              ('cpu', 'dispatch', 'dispatch_test', 'address_space', 'pe_image', 'kernel32_process_adapters')]
    paths += [str(p.relative_to(ROOT)) for p in sorted((ROOT / 'runtime/include').rglob('*.h'))]
    manifest = {}
    for name in paths:
        data = (ROOT / name).read_bytes()
        dest = run / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
        manifest[name] = hashlib.sha256(data).hexdigest()
    (run / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    (run / 'probe.c').write_text(C)
    print('FROZEN_RUN', run.relative_to(ROOT), flush=True)
    commands = []
    result_code = 0
    for compiler in (('gcc',) if args.tsan else ('gcc', 'clang')):
        if not shutil.which(compiler):
            raise RuntimeError('missing compiler: ' + compiler)
        command = ['nice', '-n', '10', compiler, '-std=c11', '-O1', '-g',
                   '-Wall', '-Wextra', '-Werror', '-Iruntime/include',
                   'probe.c', 'runtime/src/address_space.c', '-pthread', '-lm',
                   '-Wl,--wrap=pthread_mutex_lock', '-o', 'probe-' + compiler]
        if args.tsan:
            command += ['-fsanitize=thread']
        commands.append(command)
        (run / 'commands.json').write_text(json.dumps(commands, indent=2) + '\n')
        subprocess.run(command, cwd=run, check=True, timeout=120)
        result = subprocess.run(['./probe-' + compiler], cwd=run,
                                capture_output=True, text=True, timeout=30)
        (run / (compiler + '.log')).write_text(result.stdout + result.stderr)
        print(compiler, 'EXIT', result.returncode, flush=True)
        print(result.stdout + result.stderr, end='', flush=True)
        result_code = result_code or result.returncode
    integrity = check(run)
    return int(bool(result_code or integrity))


if __name__ == '__main__':
    raise SystemExit(main())
