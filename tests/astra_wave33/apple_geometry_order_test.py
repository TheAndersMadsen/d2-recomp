#!/usr/bin/env python3
"""Frozen Linux caller-order, shell compile and real-SDL resize verification.

The caller harness executes the queue loop extracted from app_main.c with a
scripted video getter/handler and real SDL mutexes + controls. The wave32 fixture
separately exercises real SDL resize and real input mapping. No Apple/device claim.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def block(source, start):
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[opening:end]


def main():
    base = ROOT / 'build/w33-apple-geometry'
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    frozen = run / 'frozen'
    names = {'platform/apple/app_main.c',
             'platform/apple/apple_controls.c',
             'platform/apple/apple_input_sdl.c', 'platform/host/sdl_input.c',
             'tests/astra_wave32/apple_input_wiring_test.c',
             'tests/astra_wave33/apple_geometry_order_test.py'}
    for directory in ('platform/apple', 'platform/host', 'runtime/include'):
        names.update(str(p.relative_to(ROOT)) for p in (ROOT / directory).rglob('*.h'))
    manifest = {}
    for name in sorted(names):
        dest = frozen / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, dest)
        manifest[name] = hashlib.sha256(dest.read_bytes()).hexdigest()
    (run / 'manifest.json').write_text(json.dumps(manifest, indent=2))
    results = {}

    def execute(label, argv, expected=0):
        (run / (label + '.command')).write_text(shlex.join(argv) + '\n')
        env = dict(os.environ, SDL_VIDEODRIVER='dummy')
        proc = subprocess.run(argv, cwd=frozen, env=env, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (run / (label + '.log')).write_text(proc.stdout)
        results[label] = {'exit': proc.returncode, 'expected': expected}
        print(f'{label}: exit {proc.returncode} (expected {expected})', flush=True)
        if proc.stdout:
            print(proc.stdout.rstrip(), flush=True)
        return proc.returncode == expected

    try:
        source = (frozen / 'platform/apple/app_main.c').read_text()
        iterate = block(source, source.index('SDL_AppResult SDL_AppIterate('))
        loop = block(iterate, iterate.index('for (;;)'))
        plain = re.sub(r'/\*.*?\*/|//[^\n]*', '', loop, flags=re.S)
        # The publication must be on the normal dequeue path, after unlock,
        # inside the loop and immediately before delivery (no success guard).
        publication = re.search(
            r'd2r_host_view\s+(\w+)\s*=\s*\{0\};\s*'
            r'd2r_sdl_video_get_view\(app->video,\s*&\1\);\s*'
            r'd2r_apple_controls_view\(&app->controls,\s*&\1\);\s*'
            r'handle_event\(app,\s*&queued.event\);', plain)
        assert publication, 'missing unconditional zero-initialized per-event publication'
        assert plain.rfind('SDL_UnlockMutex(', 0, publication.start()) > plain.index('--app->event_count;')
        tail = iterate[iterate.index(loop) + len(loop):]
        assert tail.index('d2r_apple_session_pump(app->session, !app->background)') < tail.index('d2r_sdl_video_get_view(') < tail.index('d2r_apple_controls_view(') < tail.index('d2r_apple_sdl_input_tick(')
        print('source order: PASS (unlocked per-event publication; post-pump publication retained)')
        prefix = source[:source.index('static void set_message(')]
        # Harness supplies its own main; production callback macros remain intact.
        prefix = prefix.replace('#define SDL_MAIN_USE_CALLBACKS 1', '#define SDL_MAIN_HANDLED 1').replace('#include <SDL3/SDL_main.h>', '')
        harness = prefix + r'''
static int gets, deliveries, cancels, failed;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL: %s\n", #x); failed = 1; } } while (0)
void d2r_sdl_video_get_view(d2r_sdl_video *video, d2r_host_view *out) {
    (void)video;
    CHECK(out->game_w == 0 && out->game_h == 0 && out->dst_w == 0 && out->dst_h == 0);
    ++gets;
    /* Third query models the real getter's null-video no-write path. */
    if (gets == 3) return;
    out->game_w = 800 + gets; out->game_h = 600;
    out->dst_w = 800 + gets; out->dst_h = 600;
}
void d2r_apple_user32_input_cancel(d2r_apple_user32_input *input) {
    (void)input; ++cancels;
}
static void handle_event(d2r_apple_app *app, SDL_Event *event) {
    ++deliveries;
    CHECK(gets == deliveries);
    CHECK(app->controls.view.game_w == 800 + (deliveries < 3 ? deliveries : 2));
    if (event->type == SDL_EVENT_TEXT_INPUT) CHECK(strcmp(event->text.text, "owned text") == 0);
}
static void drain(d2r_apple_app *app) {
    for (;;) LOOP
}
int main(void) {
    d2r_apple_app app = {0};
    app.events_lock = SDL_CreateMutex();
    if (!app.events_lock) return 2;
    app.event_head = D2R_APP_EVENT_CAPACITY - 1;
    app.event_count = 3;
    app.events[0].event.type = SDL_EVENT_TEXT_INPUT;
    strcpy(app.events[0].text, "owned text");
    drain(&app);
    CHECK(gets == 3 && deliveries == 3 && app.event_count == 0 && app.event_head == 2);
    drain(&app);
    CHECK(gets == 3 && deliveries == 3);
    app.event_overflow = 1; app.event_count = 1;
    drain(&app);
    CHECK(cancels == 1 && gets == 3 && deliveries == 3);
    SDL_DestroyMutex(app.events_lock);
    if (failed) return 1;
    puts("caller queue: PASS (first/every event, no-write view, text, wrap, empty, overflow)");
    return 0;
}
'''
        harness = harness.replace('LOOP', loop)
        (frozen / 'caller.c').write_text(harness)
        # Negative control removes only the new publication from the same loop.
        baseline = re.sub(r'd2r_host_view event_view = \{0\};\s*'
                          r'd2r_sdl_video_get_view\(app->video, &event_view\);\s*'
                          r'd2r_apple_controls_view\(&app->controls, &event_view\);', '', harness)
        assert baseline != harness
        (frozen / 'caller-before.c').write_text(baseline)
        cflags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', 'sdl3'], text=True))
        libs = shlex.split(subprocess.check_output(['pkg-config', '--libs', 'sdl3'], text=True))
        common = ['-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror'] + cflags + ['-Iplatform/apple', '-Iplatform/host', '-Iruntime/include']
        deps = ['platform/apple/apple_controls.c', 'platform/host/sdl_input.c']
        for cc in ('gcc', 'clang'):
            compiler = ['nice', '-n', '10', cc] + common
            execute(cc + '-shell', compiler + ['-c', 'platform/apple/app_main.c', '-o', str(run / (cc + '-app.o'))])
            for name in ('caller-before', 'caller', 'resize'):
                inputs = ([name + '.c'] + deps if name != 'resize' else
                          ['tests/astra_wave32/apple_input_wiring_test.c', 'platform/apple/apple_input_sdl.c'] + deps)
                target = run / (cc + '-' + name)
                if execute(cc + '-' + name + '-build', compiler + inputs + libs + ['-lm', '-pthread', '-o', str(target)]):
                    execute(cc + '-' + name, [str(target)], 1 if name == 'caller-before' else 0)
    finally:
        drift = [n for n, digest in manifest.items() if not (ROOT / n).exists() or hashlib.sha256((ROOT / n).read_bytes()).hexdigest() != digest]
        (run / 'drift.json').write_text(json.dumps(drift))
        (run / 'results.json').write_text(json.dumps(results, indent=2))
        print('live input drift:', drift)
        print('run:', run)
    return int(bool(drift) or any(r['exit'] != r['expected'] for r in results.values()))


if __name__ == '__main__':
    raise SystemExit(main())
