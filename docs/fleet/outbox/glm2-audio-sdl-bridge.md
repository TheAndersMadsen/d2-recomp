# glm2-audio-sdl-bridge — outbox (wave 44)

## FILES

- `tests/glm_wave2/audio_sdl_bridge_test.c` — new; the audio-production
  scenario (authored WAV -> `d2r_wav_parse` -> mixer voices) driven by
  real SDL3 dummy-driver callback pulls through the shipped wave-31 lane
  (`platform/host/sdl_audio.c`): open paused -> start -> bounded pulls ->
  pause/resume -> close join fence -> quiescence. Single-consumer
  accumulation; content hashed only after `SDL_DestroyAudioStream` joins
  the audio thread. Pins match production evidence exactly (`8e5f18b0`,
  `0a9c7aa4`, `6ec7c885`). 57 checks, alarm(60)-guarded,
  `--print-hashes` regen aid.
- `docs/fleet/AUDIO_SDL_BRIDGE.md` — composition, exact link set, pin
  comparison table, SDL3 availability note, honesty notes (77 lines).
- `docs/fleet/status/glm2-audio-sdl-bridge.md` — lane status.

## VERIFY

`build/glm2-audio-sdl-bridge/run-smAa4e0O`, GCC 16.1.1 + Clang 22.1.8
(aarch64); documented commands (`-std=c11 -O0 -g -Wall -Wextra -Werror
-ffp-contract=off -Iruntime/include -Iplatform/host $(pkg-config --cflags
sdl3)`, link set `test + runtime/src/{mixer,wavfile}.c +
platform/host/sdl_audio.c + $(pkg-config --libs sdl3) -pthread -lm`):

```text
gcc compile exit 0 / clang compile exit 0
audio sdl bridge: PASS dummy-driver SDL3 callback pulls the production render path with exact FNV-1a oracles, pause/resume lifecycle, clean join (57 checks)
gcc run exit=0 / clang run exit=0
```

`--print-hashes`: `bridge_cycle1 8e5f18b0`, `bridge_full 0a9c7aa4`,
`bridge_restart 6ec7c885` — identical to the production-evidence pins.
Also green: both compilers at `-O2` (same pins) and at `-O1` ASan+UBSan
(`detect_leaks=1`, clean teardown); 10 gcc + 5 clang repeat runs, zero
failures; flipped-pin sensitivity control exits 1
(`build/glm2-audio-sdl-bridge/negctl-GVxr1BqK`). SDL3 dev files present on
this host (pkg-config sdl3 = 3.4.16); no stub-header fallback needed.
Aggregate gates at close of work: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` -> `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`.

## STATUS

done — the audio-evidence NEXT is closed at the test layer: real SDL3
callback pulls drive the verified production render path and consume
bit-identical bytes. Dummy-driver output is a null sink; guest DSOUND
activation remains the documented failure stub; no device playback, boot,
or gameplay claim.

## PROPOSALS

- Makefile (build owner): register
  `test-audio-sdl-bridge: $(BUILD_DIR)/audio_sdl_bridge_test` with the
  exact link set in `docs/fleet/AUDIO_SDL_BRIDGE.md`
  (`tests/glm_wave2/audio_sdl_bridge_test.c runtime/src/mixer.c
  runtime/src/wavfile.c platform/host/sdl_audio.c`,
  `$(pkg-config --cflags/--libs sdl3)`, `-pthread -lm`); needs SDL3 dev
  files, so it should follow the opt-in pattern of test-audio-adapters-sdl
  (`tests/astra_wave10/audio_run.py --sdl`).
- VERIFIED_MILESTONES owner: cite this fixture as SDL-dummy pull-path
  parity evidence only; the "audio production" milestone stays gated on
  device/output acceptance elsewhere.

## NEXT

Highest-value follow-up: compose this pull path with the wave-31 session
lifecycle (`d2r_apple_session_open_audio` + COM/DSOUND adapters feeding
the same mixer), so a guest-authored buffer, not only a test-authored
one, is what the SDL callback drains — still dummy-driver, still no
device claim.
