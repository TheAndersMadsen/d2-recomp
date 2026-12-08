# Audio SDL bridge: real callback pulls over the production render path

2026-10-08, wave 44 `glm2-audio-sdl-bridge`. Composes the two verified audio
lanes that [AUDIO_PRODUCTION_EVIDENCE.md](AUDIO_PRODUCTION_EVIDENCE.md) and
[AUDIO_ASYNC_LIFECYCLE.md](AUDIO_ASYNC_LIFECYCLE.md) left separate: the
production composition (authored WAV -> `d2r_wav_parse` -> mixer voices) is
now pulled by the wave-31 SDL3 dummy-driver lane, not main-thread renders.
All PCM authored in-test; no boot.

## What tests/glm_wave2/audio_sdl_bridge_test.c proves

1. `SDL_AUDIO_DRIVER=dummy`; driver string `dummy`; the shipped
   `d2r_sdl_audio_open_renderer` opens an SDL3 device stream **paused**;
   `d2r_sdl_audio_start` unpauses it and SDL's audio thread pulls through
   the published stream callback (`additional_amount` -> fixed 512-frame
   blocks -> `d2r_mixer_render`).
2. Determinism (single-consumer design): SDL's audio thread is the only
   renderer; each block is mixed through the real deterministic render path
   and appended contiguously to a monotonic accumulation buffer. Main reads
   content only after `d2r_sdl_audio_close`, whose `SDL_DestroyAudioStream`
   joins the audio thread — the wave-31 lifetime fence. `d2r_mixer_render`
   is a pure per-frame function of voice state, so the first 7680 frames
   are bit-identical to the production evidence's 32 x 240-frame sequence
   regardless of chunking (observed: 1024-frame device requests paced in
   real time — intentional, hash-neutral).
3. Lifecycle per scenario, bounded and alarm(60)-guarded: open (paused) ->
   start -> bounded pulls (5 s deadline) -> pause -> settle + bounded
   stillness window (pull count frozen) -> resume (pulls restart) -> close
   while voices are live -> join fence -> quiescence: entries == exits, no
   active render, pull count stable, first pull saw both voices
   (census == 2), stream voice retired (census == 1), drained exactly once
   (`ws.pos == 720`); plus a mono-only restart scenario.

## Pin comparison (same authored inputs -> same bytes out)

| oracle          | production evidence | SDL bridge | match |
|-----------------|---------------------|------------|-------|
| compose_cycle1  | `8e5f18b0`          | `8e5f18b0` | exact |
| compose_full    | `0a9c7aa4`          | `0a9c7aa4` | exact |
| lifecycle_first | `6ec7c885`          | `6ec7c885` | exact |

`-ffp-contract=off`; the mixer is libm-free — pins bit-identical across
gcc/clang and -O0/-O2, verified. Not re-proved here: the s16 pin
`f7edd721`, gain endpoints, stop/stop-all/corrupt-WAV and DSOUND stub
dispatch checks (the bridge replaces only the render-loop pull). 57 checks.

## Exact link set and reproduction (repository root)

`runtime/src/mixer.c runtime/src/wavfile.c platform/host/sdl_audio.c` plus
the test — no dispatch/PE/TEB scaffolding (no guest imports run). SDL3 dev
files present on this host (pkg-config sdl3 -> 3.4.16, real headers), so
no stub-header fallback.

```sh
out=$(mktemp -d build/glm2-audio-sdl-bridge/run-XXXXXXXX); mkdir -p "$out"
srcs="tests/glm_wave2/audio_sdl_bridge_test.c runtime/src/mixer.c \
      runtime/src/wavfile.c platform/host/sdl_audio.c"
for cc in gcc clang; do
  $cc -std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off \
      -Iruntime/include -Iplatform/host $(pkg-config --cflags sdl3) \
      -o "$out/$cc" $srcs $(pkg-config --libs sdl3) -pthread -lm
  timeout 60s "$out/$cc"
done
```

Executed 2026-10-08 (`build/glm2-audio-sdl-bridge/run-smAa4e0O`, GCC 16.1.1
+ Clang 22.1.8, aarch64); both printed the PASS line above. Also green:
`-O2` (same pins) and `-O1` ASan+UBSan (`detect_leaks=1`, clean teardown);
15 repeat runs, zero failures; a flipped-pin private copy exits 1 naming
the check.

## Honesty note

The SDL3 **dummy** driver pulls to a null sink: callbacks, pacing and byte
pulls are real, but nothing reaches a speaker and no audio device is
claimed. Pausing evidence is a bounded stillness window, not a proof about
arbitrary future time. Not proved: guest DSOUND activation (still the
documented `DSERR_NODRIVER` stub), Bink/cine audio, device playback, boot
or gameplay — device audio remains the Apple shell's job
(`d2r_apple_session_open_audio`, [AUDIO_ACTIVATION_CONTRACT.md](AUDIO_ACTIVATION_CONTRACT.md)).
