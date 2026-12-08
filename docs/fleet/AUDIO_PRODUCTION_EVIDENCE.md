# Audio production-path evidence (host-side)

2026-10-08, wave 44 `glm2-audio-evidence`. Closes the recorded gap that
audio had "only focused binding/lifecycle fixtures ... not yet inside any
frozen aggregate" (VERIFIED_MILESTONES, "Audio production"): the shipped
audio modules — `runtime/src/{wavfile,mixer,audio_stub_adapters}.c` — are
composed in one deterministic test linking only shipped runtime sources.
Production sources unchanged; all PCM authored in-test (no Blizzard bytes,
no boot).

## What tests/glm_wave2/audio_production_test.c proves

1. Guest-facing audio start through the real production import path:
   `d2r_register_audio_stubs()` (idempotent) and
   `d2r_register_audio_stub_dsound_ordinals(1, 2)` bind a synthetic PE's
   `DSOUND.dll` ordinals 1/2 through the REAL dispatcher (thunk lookup,
   stdcall contract gates, byte-exact stack cleanup) to the published
   failure stubs: `DSERR_NODRIVER` / `E_INVALIDARG`, `*ppDS` zeroed
   exactly when specified, counters exact, zero CPU traps.
2. Authored WAV bytes (PCM16 mono 22050 Hz, PCM16 stereo 48000 Hz, each
   with an unknown odd-sized LIST chunk + pad byte) decode via
   `d2r_wav_parse` (fields and every sample verified) and attach to the
   mixer as a looping sample voice plus a one-shot streaming voice pulled
   through the production stream-read callback.
3. Bounded deterministic run — 32 `d2r_mixer_render` cycles of 240 frames
   (160 ms at 48 kHz) — hashes to pinned FNV-1a constants
   (`compose_cycle1 8e5f18b0`, `compose_full 0a9c7aa4`) with an exact
   per-cycle voice census; `d2r_mixer_render_s16` pins `s16_mono
   f7edd721`; -100 dB voice/master and hard-right pan are contract-exact
   +0.0f.
4. Lifecycle and negative paths: voice stop retires at the next render
   pass leaving exact silence, re-stop returns `D2R_MIXER_ERR_HANDLE`,
   `stop_all` twice is idempotent quiescence, restarting the same authored
   WAV reproduces the first-cycle hash bit-for-bit (`lifecycle_first ==
   lifecycle_restart == 6ec7c885`); six corrupt-WAV shapes are rejected
   cleanly with `*out` NULL; the zero-voice render path is exact silence.

Determinism: `-ffp-contract=off` makes every float op in the libm-free
render path correctly rounded IEEE — pins bit-identical across gcc/clang
and -O0/-O1/-O2 (verified). 124 checks; self-verifying main; alarm-guarded.

## Exact link set (shipped lanes' closure, nothing invented)

`AUDIO_STUB_TEST_SRC` (Makefile) plus the generic runtime rule's `mixer.c`
/ `wavfile.c` / `address_space.c`; TEB fakes stand in for `winshim.c`
exactly as shipped `tests/claude_wave4/audio_stub_test.c`: test +
`audio_stub_adapters.c dispatch.c cpu.c pe_image.c address_space.c
mixer.c wavfile.c`.

## Reproduction (repository root; unique output dir per run)

```sh
out=$(mktemp -d build/glm2-audio-evidence/run-XXXXXXXX)
srcs="tests/glm_wave2/audio_production_test.c
      runtime/src/audio_stub_adapters.c runtime/src/dispatch.c
      runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
      runtime/src/mixer.c runtime/src/wavfile.c"
for cc in gcc clang; do
  $cc -std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off \
      -Iruntime/include -o "$out/$cc" $srcs -pthread -lm
  timeout 60s "$out/$cc"
done
```

Executed 2026-10-08 (`build/glm2-audio-evidence/run-LAOFkQwM`, GCC 16.1.1 + Clang 22.1.8, aarch64); both printed:

```text
audio production: PASS stub dispatch lane, authored WAV -> mixer render with exact FNV-1a oracles, corrupt-wav rejection, stop/start/stop idempotence (124 checks)
```

Both also pass at `-O1` ASan+UBSan (`detect_leaks=1`; clean teardown) and
at `-O2` (same pins); a private copy with one flipped pin exits 1 naming
the check, so the hash oracle binds.

## Honesty note

Host-side production-path evidence, **not device audio output**: no sound
card, SDL stream or DSOUND object exists; the guest-facing start path
remains the documented failure stub (`DSERR_NODRIVER`). Not proved:
ordinal activation, Bink/cine audio, device playback, boot or gameplay
claims. Build registration is the build owner's call.