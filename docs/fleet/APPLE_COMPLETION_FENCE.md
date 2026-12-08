# Apple session completion fence

2026-10-07, w39-apple-completion. Opt-in portable session seam; no app launch,
Apple execution, production runtime-group composition or game audio acceptance.
Inherited session behavior is retained for callers that install no fence.

`d2r_apple_session_set_completion_fence(session, callback, context)` is creator
thread only and must precede successful start. NULL restores legacy behavior.
The callback returns `D2R_APPLE_COMPLETION_PENDING` (0),
`D2R_APPLE_COMPLETION_READY` (1), or `D2R_APPLE_COMPLETION_FAILED` (-2).
The callback runs on the creator thread only after successful primary native
join, while output, borrowed input host, frame destination and dependencies
remain live. Failed primary join does not invoke it. Pending and failed results
retain these resources; subsequent try_join/poll_completion retries the callback.
Unexpected callback values map to FAILED. Only completion result 1 writes the
worker result to the caller. -1 remains usage/native-join error.

READY is latched. Session closes/joins output, cancels/detaches input, and permits
subsequent destruction. Repeated polls neither repeat the callback nor close
output again. Recursive join/poll returns -1; recursive destruction is rejected
through callback and output cleanup. Destroy never drives the fence and refuses
an unresolved one. Stop remains nonblocking cancellation; it cannot bypass the
fence. Poll before start returns 0, try_join before start retains its historical
1 result, and failed start rolls back output/input without calling the fence.
No worker was admitted in that case; external runtime preparation/rollback is
still the app owner's responsibility. Callbacks must return normally.

## Required runtime integration

This is an owner-provided assertion boundary, not proof from a callback boolean.
Session owns neither runtime group nor native/cinematic callback registries.
A READY callback that lies can still cause unsafe cleanup.

The future app resource owner must prepare runtime on the session creator/SDL
main thread and retain it there. The worker performs primary execution, retaining
runtime dependencies when it returns. After primary join the fence must close
admission and actually join admitted children (including thread exit cleanup),
using the runtime owner's quiesce boundary, and separately fence all non-group
producers that may invoke COM/gfx. Active w39-runtime-quiesce exposes
`d2r_game_runtime_quiesce(runtime,error,size)` on its prepare thread, retaining
adapters/config/dispatch. Its return 0 is retention/retry, not permission to
release resources; runtime ledger/error inspection supplies failure detail.
That implementation is outside this fixture's frozen/tested closure.

Only after all required producer fences succeed may the callback return READY.
Session then closes output (whose close hook must actually join output callbacks)
and detaches input. The app next closes the binding, detaches gfx/cine backends
and uninstalls gfx while tables/union/arena are live; retires runtime; performs
checked resource release; and destroys the runtime on its owner thread.
Do not call runtime retire inside the completion callback: it would remove the
media cleanup interval. Quiesce alone does not establish primary or unrelated
native-callback completion. Pumping input while pending remains permitted and
must respect the app's separate input-callback ownership protocol.

`app_main.c`, Apple CMake and game_runtime are untouched. No existing caller is
automatically opted in; production activation still needs the app's full resource
owner, registration/union closure, SDL reference and failed-start retention path.
See [audio contract](AUDIO_ACTIVATION_CONTRACT.md).

## Authored evidence and reproduction

`tests/astra_wave39/apple_completion_fence_test.c` links the actual session,
frame session, lifecycle, USER32 input, DSOUND and mixer. Linux linker wrappers
inject one primary-create failure and one native-join failure per started case.
It runs real primary, child and output pthreads. The child remains gated after
primary join; PENDING/FAILED polls demonstrably retain input/output/destination.
The successful callback actually joins the child before output close. Output
close releases and joins a held output thread that renders through real DSOUND
while its mapped arena remains live. Destination destruction and arena release
follow. This is authored producer/output ordering, not a runtime group test.

Cases cover legacy, natural completion, cancellation, create retry, unstarted
rollback/destruction, callback removal, wrong-thread calls, recursive calls,
invalid status, unchanged pending/error result, and repeated completion. No
sleep-based quiescence claim is made; outer test timeout bounds spin waits.

Commands actually run from repository root:

```sh
nice -n 10 python3 -B build/w39-apple-completion/verify.py
nice -n 10 python3 -B build/w39-apple-completion/verify_legacy.py
python3 tools/repo_guard.py tree
```

The local ignored helpers freeze recursively included project headers and sources
in unique run directories, hash inputs, save compiler versions/argv/output and
check source drift. GCC then Clang run sequentially at nice 10, C11,
Wall/Wextra/Werror, ASan/UBSan, no sanitizer recovery and frame pointers; no
installation or aggregate build. The inherited helper's legacy negative control
intentionally skips output join and must fail the held-callback assertion.

Final new-fixture closure: `build/w39-apple-completion/run-wpao__8m/`.
Both compiler builds exit 0 and both tests exit 0 with:

```text
PASS unstarted: clear fence, invalid start rollback, destroy without callback
PASS mode 0: primary join once, fence calls 0, output closes 1, arena last
PASS mode 1: primary join once, fence calls 7, output closes 1, arena last
PASS mode 2: primary join once, fence calls 7, output closes 1, arena last
PASS mode 3: primary join once, fence calls 7, output closes 2, arena last
PASS apple completion fence: legacy/natural/cancel/start-retry; pending/error retention; owner/reentry; real child and output joins
Source drift: []
```

The retained `gcc-command.json` / `clang-command.json` give exact standalone
compile argv (cwd `source/`). The source closure is:

- This fixture; Apple apple_session, apple_audio, apple_lifecycle,
  apple_user32_input, apple_controls.
- Host sdl_audio, game_session, user32_host_input, sdl_input.
- Runtime dsound_adapters, mixer, winshim, dispatch, cpu, pe_image,
  address_space, user32shim, palette.

Include runtime/include, platform/host, platform/apple; link existing
`pkg-config --cflags --libs sdl3`, pthread, math, and
`-Wl,--wrap=pthread_create -Wl,--wrap=pthread_join`. No device is opened by the
new fixture; SDL dependency belongs to the existing input/output source closure.
All reported passes apply to the recorded frozen closure, not a moving tree.

Legacy async closure: `build/w39-apple-completion/run-agvz4ijo/`.
GCC and Clang each produced the following (build exit 0, positive exit 0,
expected negative exit 1):

```text
audio async: stop PASS held callback, guest join, close once, arena last
audio async: natural PASS held callback, guest join, close once, arena last
audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown
FAIL line 125: atomic_load(&p->active) == 0
Source drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The negative run intentionally exits without cleanup after the assertion; it is
sensitivity evidence, not sanitizer-clean negative teardown. Positive runs pass
ASan/UBSan. The legacy source itself was read-only. No global make aggregate
was run under the wave39 restriction.
