# glm2-audio-sdl-bridge — lane status (wave 44)

Owner: glm2-audio-sdl-bridge (flash). Composition lane; mixer/wavfile/
sdl_audio production sources read-only; no git writes, no boot, no
Blizzard bytes in tracked files.

## Delivered

`tests/glm_wave2/audio_sdl_bridge_test.c` — the wave-44 audio-production
scenario (authored PCM16 WAV -> `d2r_wav_parse` -> mixer: looping sample
voice + one-shot streaming voice) driven by REAL SDL3 callback pulls
through the shipped wave-31 lane (`platform/host/sdl_audio.c`) on the
dummy audio driver, instead of the production test's main-thread render
loop. Single-consumer determinism design: SDL's audio thread is the only
renderer; content is read only after the `SDL_DestroyAudioStream` join
fence. Lifecycle: open paused -> start -> bounded pulls -> pause (frozen)
-> resume (restart) -> close while live -> quiescence (entries == exits,
census checks, stream drained once). Three content pins match the
production evidence bit-for-bit: `bridge_cycle1 8e5f18b0` ==
`compose_cycle1`, `bridge_full 0a9c7aa4` == `compose_full`,
`bridge_restart 6ec7c885` == `lifecycle_first`/`lifecycle_restart`.
57 checks, alarm(60)-guarded, `--print-hashes` regen aid.

`docs/fleet/AUDIO_SDL_BRIDGE.md` — what is composed, exact link set, pin
comparison table, SDL3 host availability, honesty notes (77 lines).

## Verification (2026-10-08, build/glm2-audio-sdl-bridge/run-smAa4e0O)

GCC 16.1.1 and Clang 22.1.8, aarch64 Linux, both compilers, `-std=c11 -O0
-g -Wall -Wextra -Werror -ffp-contract=off` + `pkg-config sdl3`:

```text
compile exit 0
audio sdl bridge: PASS dummy-driver SDL3 callback pulls the production render path with exact FNV-1a oracles, pause/resume lifecycle, clean join (57 checks)
run exit 0
```

Also green: both compilers at `-O2` (same pins) and at `-O1` ASan+UBSan
(leak detection on, no leaks); 10 gcc + 5 clang repeat runs, zero
failures; flipped-pin sensitivity control exits 1 naming the check.
Aggregate gates at close of work: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` -> clean (0 violations).

## Status

The gap named in the audio-evidence outbox NEXT is closed at the test
layer: "the published SDL backend consumes exactly those bytes" — the
shipped SDL output lane now demonstrably pulls the verified production
render output bit-for-bit. Still true and unchanged: dummy-driver output
is a null sink; guest DSOUND activation remains the documented failure
stub; no device playback, boot, or gameplay claim.
