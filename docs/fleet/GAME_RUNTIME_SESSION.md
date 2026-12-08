# Runtime/session owner composition

2026-10-07, w40-session-runtime-compose. New isolated host adapter; portable
Linux authored composition only. No app_main/CMake wiring, launch gate change,
cooperative capability acceptance, sound-enabled gameplay or Apple device proof.
The historical missing-quiesce/session-seam paragraphs in
[AUDIO_ACTIVATION_CONTRACT.md](AUDIO_ACTIVATION_CONTRACT.md) are superseded by
actual `game_runtime_quiesce` and the opt-in
[APPLE_COMPLETION_FENCE.md](APPLE_COMPLETION_FENCE.md). Its remaining startup,
registration, resource ownership and callback constraints still apply.

## Ownership and API

`platform/host/game_runtime_session.{h,c}` adopts an already PREPARED runtime
and an unstarted Apple session. Adoption verifies runtime owner/phase via the
real inspection API and session creator/pre-start state via the real completion
fence setter. Failure leaves both caller handles intact; success clears both.
Prepare, adoption, completion, retirement and destruction all use the same host
thread (SDL main for eventual Apple use). The adapter retains the process token
until successful checked caller resource release and runtime destruction.

The caller supplies three **mandatory operations**, not quiescence booleans:

- `fence_producers`: actually stop admission and join/fence non-group native,
  cine and input callbacks. READY must exclude future invocation too. Pending
  main-loop input pumping must respect that independent callback protocol.
- `release_media`: after session output close and input detach, close the audio
  binding, detach cine/gfx and uninstall gfx while dispatch/config/arena remain
  live. Preserve the destination context until session destruction.
- `release_resources`: after session destruction and runtime retirement, release
  union, CPU/TEB, image, arena and remaining dependencies with checked results.

Each returns READY, PENDING or FAILED (unexpected statuses become FAILED).
Successful stages latch once; failed stages retain owners and retry. A callback
with partial work must record its own progress so that retry is safe. The adapter
cannot independently prove a caller's external callback registry is drained;
its REQUIRED producer operation must implement that proof for the actual app.
Callbacks may not recurse into teardown, cancel, longjmp, or prematurely free
borrowed owners. Callback contexts must remain valid through completion.

`borrow` exposes the session on the owner thread for existing start/pump/stop
APIs. It is not permission to replace the fence or call join/destroy directly.
There is deliberately **no start API**: cooperative target capability,
primary CPU/TEB ownership and worker/group binding remain caller prerequisites.
This module neither validates nor bypasses them. No new guest admission is
permitted after teardown begins. Stop is only a request, never completion proof.

`poll` uses actual `d2r_apple_session_poll_completion`. The order is:

1. Primary native pthread join inside Apple session.
2. Completion callback invokes `d2r_game_runtime_quiesce`: closes child admission,
   joins real group children including native TLS cleanup, ends the group, and
   retains adapters/configuration/dispatch. BUSY returns PENDING; other failure
   returns FAILED. No producer hook/output release runs on barrier failure.
3. Required non-group producer fence. Only its READY permits session output
   close/join and borrowed input detach. Output close owns its callback join.
4. Required media release while runtime dependencies remain available.
5. Session destruction (including destination surface cleanup), runtime retire,
   required checked resource release, then runtime destroy/token release.

`poll` returns 1 complete, 0 pending, -2 retryable stage failure, -1
usage/native-primary-join error. Caller result stays unchanged until full
completion, including during post-join media/resource failures. Error text
identifies the retained stage. Repeated successful polls return the stored
worker result without repeated cleanup. `destroy` refuses unfinished/wrong-
thread/reentrant owners and frees only the completed adapter.

An unstarted poll stays pending. `abort_unstarted` first proves the session has
not successfully started using its pre-start setter, then performs child and
producer fences before invoking session try_join/output cleanup. A started
session is rejected, including after normal completion. Accepted abort prevents
further startup/borrow and retries through the abort API. Failed session start
already rolls back session output; that rollback cannot be fenced retroactively.
Therefore the caller must not admit producers before a failed start. The test
checks this real native-create-failure path as well as unattempted startup.
Partially failed runtime prepare remains governed by the runtime's original
rollback contract; adoption refuses non-PREPARED owners.

## Concrete test evidence

`tests/astra_wave40/game_runtime_session_test.c` links real runtime preparation
(all fourteen registrars), child group, Apple/session coordinator, native primary,
USER32 input, game_audio_binding, DirectSound and PCM mixer. An inert authored PE
and authored child callback provide no private game bytes. The primary is an
ordinary host callback using existing APIs, **not** a demonstration of production
cooperative guest entry or primary binding.

The primary returns with a closed-handle runtime child still gated. The test
proves no child barrier before primary join, child BUSY retains output/input/
tables, closed child admission, native primary join error retry, native child
join error/INCOMPLETE retry, and exactly one successful join of each. A separate
non-group native producer is actually joined by the required hook. Its PENDING,
FAILED and invalid status retain output/input/runtime. A held output thread
renders through real DSOUND in a still-live arena and is joined by output close.
The media hook closes the real binding only afterward; a real session destination
is destroyed while dispatch is live. Actual arena munmap failure retains the
retired runtime/token, rejects replacement prepare, and succeeds on retry.

Cases: natural completion, requested stop, unstarted abort, failed pthread-create
startup abort, missing mandatory hook refusal, wrong-thread ownership, recursive
teardown refusal, stage latching, unchanged incomplete result, repeated completion
and NULL destruction. Sequential cases also exercise token reuse. No sleeps
stand in for joins; atomics gate authored producers and an alarm bounds the test.
Gfx/cine cleanup is a required caller hook contract, not exercised as real gfx/
cine integration here. PCM rendering uses silence; this is not audible playback.

Commands actually run from the worktree root:

```sh
nice -n 10 python3 -B build/w40-session-runtime-compose/verify.py
python3 -B tools/repo_guard.py tree
```

The ignored helper freezes all sources and recursively included project headers,
records SHA-256 inputs and exact compiler argv/versions, runs one nice-10 compiler
at a time (GCC then Clang), and reports source drift. Compile flags: C11,
`-O1 -g -Wall -Wextra -Werror -fno-strict-aliasing`, ASan/UBSan,
`-fno-sanitize-recover=all -fno-omit-frame-pointer`. Existing SDL3 development
files are used; no installation, aggregate or canonical rebuild occurs.

Final frozen output: `build/w40-session-runtime-compose/run-15y6setn/`.
GCC and Clang each compiled with exit 0 and ran with exit 0:

```text
PASS mode 0: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 1: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 2: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 3: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
Source drift: []
Initial handoff drift: []
Final handoff drift: ['runtime/src/dispatch.c']
```

`inputs.json`, `gcc-command.json`, `clang-command.json`, compiler versions
and logs retain the exact frozen closure. Reproduce either compile by running
its saved argv with cwd `source/`; outputs are unique to that run. The local
helper creates a new frozen run each time. For a portable focused compile in a
clean worktree, the same source closure is below (worktree evidence, not a claim
about the recorded snapshot); freeze these inputs before concurrent validation.

```sh
mkdir -p build/w40-session-runtime-compose
out=$(mktemp -d "$PWD/build/w40-session-runtime-compose/manual-XXXXXXXX")
nice -n 10 gcc \
  -std=c11 \
  -O1 \
  -g \
  -Wall \
  -Wextra \
  -Werror \
  -fno-strict-aliasing \
  -fsanitize=address,undefined \
  -fno-sanitize-recover=all \
  -fno-omit-frame-pointer \
  -Iruntime/include \
  -Iplatform/host \
  -Iplatform/apple \
  tests/astra_wave40/game_runtime_session_test.c \
  platform/apple/apple_session.c \
  platform/apple/apple_audio.c \
  platform/apple/apple_lifecycle.c \
  platform/apple/apple_user32_input.c \
  platform/apple/apple_controls.c \
  platform/host/sdl_audio.c \
  platform/host/game_session.c \
  platform/host/user32_host_input.c \
  platform/host/sdl_input.c \
  runtime/src/dsound_adapters.c \
  runtime/src/mixer.c \
  runtime/src/winshim.c \
  runtime/src/dispatch.c \
  runtime/src/cpu.c \
  runtime/src/pe_image.c \
  runtime/src/address_space.c \
  runtime/src/user32shim.c \
  runtime/src/palette.c \
  platform/host/game_runtime.c \
  platform/host/game_runtime_session.c \
  platform/host/game_audio_binding.c \
  runtime/src/kernel32_memory_adapters.c \
  runtime/src/kernel32_process_adapters.c \
  runtime/src/kernel32_files_adapters.c \
  runtime/src/kernel32_sync_adapters.c \
  runtime/src/kernel32_text_adapters.c \
  runtime/src/advapi_adapters.c \
  runtime/src/user32_adapters.c \
  runtime/src/gdi32_adapters.c \
  runtime/src/misc_adapters.c \
  runtime/src/audio_stub_adapters.c \
  runtime/src/import_gap_adapters.c \
  runtime/src/kernel32_boot_adapters.c \
  runtime/src/socket_stub_adapters.c \
  runtime/src/winsock_adapters.c \
  $(pkg-config --cflags --libs sdl3) \
  -Wl,--wrap=pthread_create \
  -Wl,--wrap=pthread_join \
  -Wl,--wrap=munmap \
  -pthread \
  -lm \
  -o "$out/test"
timeout 20s "$out/test"
```

Repeat sequentially with `clang` in place of `gcc` only when rechecking both
compilers is needed. Root may register this focused closure later; no build
registration or global acceptance is implied by these isolated passes.

At final handoff the shared `runtime/src/dispatch.c` changed after both compilers
passed (earlier source/handoff drift was empty). `handoff-drift.json` and
`handoff-dispatch.diff` record it. These passes certify the frozen closure only;
root must validate the eventual integrated closure. No shared file was modified
by this worker.
