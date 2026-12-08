# Audio asynchronous lifecycle verification

Wave 31 closes the asynchronous **fixture** gap left by
[AUDIO_COMPOSITION.md](AUDIO_COMPOSITION.md). The new authored test uses the
installed SDL3 dummy driver, production SDL streaming backend, DirectSound COM
adapter/mixer, Apple audio hooks, and Apple/game session implementations. Both
explicit stop and natural worker completion pass with an in-flight render call.
This is Linux host evidence, not production game or physical-device acceptance.

## What runs

`tests/astra_wave31/audio_async_lifecycle_test.c` creates looping authored mono
16-bit PCM through real DirectSound create/buffer/lock/unlock/play COM targets.
The mixer must return exactly 0.25 in both float stereo channels. No named or
ordinal import is registered by this test. Real dispatch executes the COM
methods; it is not replaced by a test stub.

The production `d2r_apple_audio_sdl_hooks()` open/start/close operations remain in
use. A test hook forwards them and inserts a renderer around the real callback:

1. SDL's own dummy playback thread enters the renderer, validates live adapter
   mapping and an arena sentinel, and renders the expected PCM. It then parks on
   a condition variable, outside the mixer lock. The test checks that this is
   not the main thread.
2. The main thread waits for that barrier. In the stop case it calls the real
   session stop while the callback remains active. In both cases the authored
   guest worker is separately held: try-join returns busy, destroy is refused,
   and output has not closed.
3. Main releases the worker and polls real session completion. The close hook
   requires worker completion, exactly one active render, and a live arena. It
   releases the render barrier and delegates to the production SDL close.
4. The held renderer calls the real mixer again: explicit stop must produce
   exact silence; natural completion must retain PCM. Production
   `d2r_sdl_audio_close` destroys the SDL stream before freeing its context.
   When it returns, active renders must be zero and entries equal exits.
5. Repeated completion/join, session destroy, explicit output-close, and adapter
   shutdown must leave the hook close count at exactly one. Only then are TEB,
   dispatch, and the guest arena retired. Entry/exit counts stay equal across
   arena destruction. A callback observing the closed/released state fails
   before reading the arena.

The condition-variable protocol establishes overlap at **output close entry**,
not a guaranteed scheduler position inside `SDL_DestroyAudioStream`. SDL close
first obtains stream properties, which may itself wait for the callback's stream
lock. The renderer can finish before the destroy call is reached. The proven
postcondition is callback quiescence on return from the complete real close
operation, before adapter/arena teardown. No sleep or elapsed quiet interval is
used as proof. Five-second condition/poll limits and a fifteen-second process
limit only bound failures. Stream destruction is the lifetime fence; the test
cannot prove arbitrary future callbacks by finite observation alone.

The `--skip-close` negative control deliberately leaves the held render blocked,
skips the real output close, and deterministically fails
`atomic_load(&p->active) == 0`. It exits immediately with status 1, so negative
runs supply assertion sensitivity evidence, not cleanup/leak acceptance.

## Actual checks and frozen closure

Executed from the repository root:

```sh
nice -n 10 python3 build/w31-audio-async/verify.py
python3 tools/repo_guard.py tree
```

Final immutable run: `build/w31-audio-async/run-i7t_0nvr/`.
The 38 project source/header inputs are copied under `source/` and SHA-256
recorded in `inputs.json`. Compiler commands, identities, compile/runtime logs,
SDL version, `drift.json`, and a copy of the private verifier are alongside it.
GCC 16.1.1 and Clang 22.1.8 compiled sequentially at nice 10, C11/O1,
Wall/Wextra/Werror, ASan+UBSan, no sanitizer recovery, frame pointers, pthread,
libm, and existing SDL 3.4.16. No production source was changed or linked from a
shared mutable object/archive. Installed compiler, SDL and system libraries are
external dependencies, not frozen binaries.

Both compilers produced:

```text
compile exit 0
positive exit 0
 audio async: stop PASS held callback, guest join, close once, arena last
 audio async: natural PASS held callback, guest join, close once, arena last
 audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown
skip-close exit 1 FAIL line 125: atomic_load(&p->active) == 0
Source drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

An initial verifier attempt stopped before compilation because it listed a
nonexistent `runtime/src/user32_input.c`; the closure now uses the actual
`user32shim.c` and host SDL input dependencies. Only the final run is acceptance
evidence. No aggregate suite, canonical archive, or boot run was performed.

Fresh-checkout reproduction with existing GCC, Clang and SDL3 development files:

```bash
set -euo pipefail
mkdir -p build/w31-audio-async
out=$(mktemp -d "$PWD/build/w31-audio-async/check-XXXXXXXX")
sources=(tests/astra_wave31/audio_async_lifecycle_test.c)
for name in apple_session apple_audio apple_lifecycle apple_user32_input apple_controls; do
  sources+=("platform/apple/$name.c")
done
for name in sdl_audio game_session user32_host_input sdl_input; do
  sources+=("platform/host/$name.c")
done
for name in dsound_adapters mixer winshim dispatch cpu pe_image address_space user32shim palette; do
  sources+=("runtime/src/$name.c")
done
mkdir -p "$out/source"/{runtime/src,platform/apple,platform/host,tests/astra_wave31}
cp -R runtime/include "$out/source/runtime/"
cp platform/apple/*.h "$out/source/platform/apple/"
cp platform/host/*.h "$out/source/platform/host/"
for source in "${sources[@]}"; do cp "$source" "$out/source/$source"; done
cd "$out/source"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror \
    -fno-strict-aliasing -fsanitize=address,undefined \
    -fno-sanitize-recover=all -fno-omit-frame-pointer \
    -Iruntime/include -Iplatform/host -Iplatform/apple "${sources[@]}" \
    $(pkg-config --cflags --libs sdl3) -pthread -lm -o "$out/$cc"
  timeout 15s "$out/$cc"
  rc=0
  timeout 15s "$out/$cc" --skip-close >"$out/$cc-negative.log" 2>&1 || rc=$?
  test "$rc" = 1
  rg -F 'atomic_load(&p->active) == 0' "$out/$cc-negative.log"
done
```

## App integration requirements and retained gates

The inspected `platform/apple/app_main.c:SDL_AppInit` creates an unstarted
session and explicitly leaves runtime startup/borrowed host to boot. It does not
call DirectSound init or session open-audio. Completion polling and AppQuit's
refusal to release borrowed resources while the worker is unjoined are already
present. This fixture does not add a product startup path or establish restart.

The future boot/app owner must initialize the arena and MIX adapter, install the
complete COM target union without later gfx replacement, acquire an audio
subsystem reference, and call `d2r_apple_session_open_audio` on the main owner
before session start. Use one output owner: do not also attach the game binding's
SDL stream. The worker must quiesce guest children and leave the adapter/arena
alive on return. Main must complete session join (including output close), then
shutdown DirectSound and release its audio reference before arena retirement.
The session owns output lifetime only; it does not destroy the adapter or arena.
Any forced-exit policy must retain resources until callback and guest producers
are stopped. These are integration proposals, not runtime fixes in this task.

[GAME_AUDIO_BINDING.md](GAME_AUDIO_BINDING.md),
[AUDIO_COMPOSITION.md](AUDIO_COMPOSITION.md), and
[GAME_AUDIO_IMPORT_ABI.md](../reversing/GAME_AUDIO_IMPORT_ABI.md) remain applicable.
The production ordinal/name catalogue, DSOUND ordinal 1/2 export-evidence gate,
registration approval, target-table collision/COM gates and gfx union retention
are unchanged. This direct-target fixture supplies no new DLL export evidence
and no permission to enable production ordinal imports. Bink/cine audio,
physical sound, Apple SDK/device operation, guest child coordination, concurrent
COM mutations, failure rollback, and vendor audio parity are outside this result.

Ownership remains w30-gameplay-next for boot/canonical, w29-build-register for
build rules, and w28-identity-repair for Apple CMake. Production files and inherited
dirty work remained read-only; no git writes, installs, nested agents or schedules.
