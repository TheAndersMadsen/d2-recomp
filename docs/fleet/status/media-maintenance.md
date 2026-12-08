# media-maintenance status (wave 11)

Agent: media-maintenance (glm). OWNED: runtime/src/mixer.c,
runtime/src/mixer_test.c, platform/host/sdl_audio.c,
platform/host/sdl_audio.h, these status/outbox files,
build/media-maintenance-wave11/** (ignored).

Current task: NARROW BUILD CLEANUP — done.

## What changed (2026-10-07)

1. **GCC -O1 mixer maybe-uninitialized fixed.** Reproduced on the
   inherited (pre-edit) runtime/src/mixer.c:
   `gcc -std=c11 -O1 -Wall -Wextra -c runtime/src/mixer.c` ->
   `mixer.c:504: warning: 's' may be used uninitialized` and same for
   `t` (GCC 16.1.1, voice_frame inlined into d2r_mixer_render; -O0/-O2
   and clang stay silent). This is exactly the flag combination
   `tests/astra_wave10/audio_run.py --sanitize` uses with -Werror, so
   `test-audio-adapters-sanitize` could not build before.
   Fix: zero-initialize `float s[2] = {0,0}, t[2] = {0,0}` in
   voice_frame. Every read element (`s[0]/t[0]` always; `s[1]/t[1]`
   only when ch==2) is written by the channel loop before any read, so
   output is unchanged; GCC just cannot prove ch>=1 through the voice
   pool. Verified gone: gcc and clang at -O0/-O1/-O2/-Os with
   `-Wall -Wextra -Werror -pedantic`, all clean.
2. **platform/host/sdl_audio.c published** (assigned to me this wave;
   fulfills asset-finisher's wave10 request). Byte-identical (cmp) to
   the staged copy built and tested under build/media-maintenance-wave11/
   before publishing. mixer_test.c and sdl_audio.h untouched.

## Verified results (all run 2026-10-07, this tree)

- mixer_test (regressions test_multi_voice_sum + test_stream_fast_end
  intact): gcc -O0 and clang -O0 (direct flags and via the canonical
   Makefile rule in a private BUILD_DIR), gcc and clang
  -O1 ASan+UBSan, gcc TSan -> `mixer_test: 7295 checks, 0 failures`
  in every configuration (same count as the wave10 baseline).
- DirectSound lane, no SDL: `python3 tests/astra_wave10/audio_run.py`
  with --cc gcc/clang, normal and --sanitize ->
  `audio adapters: PASS (12916 checks, 0 failures)` +
  `WAV proof: PASS (4800 stereo frames; every PCM sample exact)` x4.
- SDL lane (exercises published platform/host/sdl_audio.c):
  same runner with --sdl, gcc/clang, normal and --sanitize ->
  `SDL3 callback: 9216 frames, 18432 nonzero samples`,
  `audio adapters: PASS (12946 checks, 0 failures)`, WAV proof PASS x4.
- Standalone backend check (draft harness, both compilers,
  SDL_AUDIO_DRIVER=dummy): `sdl_audio: paused frames=0, after 300ms
  running=14336, mixer-open=ok`, exit 0 both.
- Dependency freeze: sha256 of every peer file the above compiles
  (dsound_adapters, winshim, dispatch, cpu, pe_image, address_space,
  audio_adapter_test.c, audio_run.py, sdl_audio.h) recorded before and
  after; only runtime/src/mixer.c drifted (my edit). Snapshots:
  build/media-maintenance-wave11/dep-hashes-{before,after}.txt.
- `python3 tools/repo_guard.py tree` -> clean, 0 violations.

## Honest limitations

- Audio verified only against SDL's dummy driver on this Linux host.
  No real audio hardware, no Apple SDK/device here — no on-device or
  macOS/iPhone audio claim is made or implied.
- Determinism evidence is the pre-existing exact-value unit tests
  (bit-exact expectations), not a new multi-run study.
- The dummy-driver frame count is timing-dependent (14336 frames this
  wave vs 15360 in asset-finisher's log); the check asserts only
  paused==0 and running>0, which is what it proves.
- sdl_audio.c has no tracked test of its own (a dedicated
  platform/host test would be new-file work outside this narrow brief);
  its live coverage is audio_run.py --sdl plus the ignored harness under
  build/media-maintenance-wave11/sdl/.
- `d2r_sound_main` remains declared-but-unimplemented under
  D2R_SOUND_CLI in sdl_audio.h (pre-existing; nothing builds with it).
- mixer.c fix touched initialization only; no mixing-semantics change
  was needed, so none was reviewed by the adapters owner — flagging in
  case Astra adapters wants to countersign (outbox has the note).

## READY TO COMMIT

Files (complete and green):

- runtime/src/mixer.c            (git state: UNTRACKED — inherited wave10
  mixer + my 4-line zero-init fix; stage the whole file)
- platform/host/sdl_audio.c      (new; published backend)
- docs/fleet/status/media-maintenance.md
- docs/fleet/outbox/media-maintenance.md

Owned but untouched by me, also untracked and verified green as
inherited (asset-finisher's wave10 READY TO COMMIT already lists them;
stage together so the mixer package lands coherently):
runtime/src/mixer_test.c, platform/host/sdl_audio.h.

Commands for the orchestrator to re-run:

    # warning fix matrix (all must print OK / stay silent)
    for cc in gcc clang; do for o in 0 1 2 s; do \
      $cc -std=c11 -O$o -Wall -Wextra -Werror -pedantic \
      -Iruntime/include -c runtime/src/mixer.c -o /tmp/m.o && echo "$cc -O$o OK"; \
    done; done
    # mixer unit tests (both compilers)
    make BUILD_DIR=build/orch-mm CC=gcc   build/orch-mm/mixer_test && build/orch-mm/mixer_test
    make BUILD_DIR=build/orch-mm CC=clang build/orch-mm/mixer_test && build/orch-mm/mixer_test
    # DirectSound lane incl. the previously-broken gcc -O1 sanitizer build
    python3 tests/astra_wave10/audio_run.py --cc gcc
    python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize
    python3 tests/astra_wave10/audio_run.py --cc clang
    python3 tests/astra_wave10/audio_run.py --cc clang --sanitize
    # published SDL backend, both compilers, normal + sanitized
    python3 tests/astra_wave10/audio_run.py --cc gcc   --sdl
    python3 tests/astra_wave10/audio_run.py --cc gcc   --sdl --sanitize
    python3 tests/astra_wave10/audio_run.py --cc clang --sdl
    python3 tests/astra_wave10/audio_run.py --cc clang --sdl --sanitize
    # guard
    python3 tools/repo_guard.py tree

Expected: mixer_test 7295 checks / 0 failures; audio adapters 12916
checks (no SDL) and 12946 checks (--sdl), 0 failures, WAV proof PASS;
repo_guard clean.

Next concrete step (for whoever picks it up): have build-steward land the
optional `test-audio-adapters-sdl` target (see my outbox) so the SDL
backend stays covered in CI, then the adapters owner can drive
d2r_sdl_audio_open_renderer from the live DirectSound path in the boot.
