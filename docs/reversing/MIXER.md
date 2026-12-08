# MIXER.md — d2r audio mixer / WAV / SDL backend package

Owner: w12-mixer (wave 12). Predecessors: asset-finisher (wave 10,
inherited implementation), media-maintenance (wave 11, published
`platform/host/sdl_audio.c`, fixed the gcc -O1 maybe-uninitialized
warning in `mixer.c`). This file packages the inherited state; the API
design facts below are also in the headers themselves.

## What the package is

A deterministic, SDL-free software mixer that the game's DirectSound
guest code drives through `runtime/src/dsound_adapters.c` (owned by
w12-audio), plus a bounds-checked RIFF WAVE parser for the game's .wav
assets, plus the published SDL3 output backend used on the host side.

- Device format: 48000 Hz, stereo, interleaved float32
  (`D2R_MIXER_RATE`, `D2R_MIXER_CHANNELS`).
- Guest-facing controls are DirectSound-shaped: volume in hundredths of
  dB (`DS SetVolume`), pan in DS units, frequency in Hz (resampling via
  linear interpolation at 32.32 fixed point).
- Determinism: same mixer state + same call sequence => bit-identical
  float output. `d2r_mix_db_to_linear` is libm-free on purpose (12-term
  exp2 Taylor + IEEE exponent scaling) so output does not depend on the
  host libm.
- Threading: one C11 atomic_flag spinlock guards control state; render
  and streaming reads run outside it. `d2r_mixer_render` may be pulled
  from an SDL audio thread while the game thread uses the control API.

## File inventory (all wave-12 owned by w12-mixer)

| File | Role |
|---|---|
| `runtime/include/d2r/mixer.h` | Mixer API + DS-shaped constants/enums |
| `runtime/src/mixer.c` | Deterministic mixer implementation |
| `runtime/src/mixer_test.c` | 7295 exact-math/threaded checks (synthetic, no hardware) |
| `runtime/include/d2r/wavfile.h` | WAV parser contract + error codes |
| `runtime/src/wavfile.c` | Bounds-checked RIFF/PCM/IMA ADPCM parser |
| `runtime/src/wavfile_test.c` | 59 checks incl. deterministic fuzz (synthetic only) |
| `platform/host/sdl_audio.h` | SDL3 backend API |
| `platform/host/sdl_audio.c` | SDL3 stream callback backend |
| `docs/reversing/MIXER.md` | This file |

## Complete header dependency list

Runtime core is deliberately leaf-level (no cross-module includes
inside `runtime/src`):

- `runtime/src/mixer.c` → `d2r/mixer.h` (+ `<stdatomic.h>`,
  `<stdlib.h>`, `<string.h>`). Nothing else.
- `runtime/src/mixer_test.c` → `d2r/mixer.h` (+ pthread/stdio/stdlib/
  string; needs `-pthread` at link time on glibc < 2.34).
- `runtime/src/wavfile.c` → `d2r/wavfile.h` (+ `<stdlib.h>`,
  `<string.h>`). Nothing else.
- `runtime/src/wavfile_test.c` → `d2r/wavfile.h` only.
- `platform/host/sdl_audio.c` → `platform/host/sdl_audio.h`.
- `platform/host/sdl_audio.h` → `<SDL3/SDL.h>` and `d2r/mixer.h`.

Peer files that consume this package (read-only from here):

- `runtime/src/dsound_adapters.c` (w12-audio) → its own header; drives
  the mixer through the `d2r_sdl_audio_render_fn`-shaped output path.
- `tests/astra_wave10/audio_adapter_test.c` (w12-audio) → `sdl_audio.h`
  only under `#ifdef D2R_AUDIO_TEST_SDL`.

Build rules (Makefile owned by build-steward; do not edit from here):

- `make runtime` auto-builds `mixer_test` / `wavfile_test` through the
  generic rule (`%_test` links `runtime/src/$*.c` +
  `address_space.c`; header prerequisites are covered by the
  `$(wildcard runtime/include/d2r/*.h)` glob, so no `DEPS_mixer` /
  `DEPS_wavfile` entries are needed — the dependency list above is the
  complete one).
- The SDL lane is `tests/astra_wave10/audio_run.py --sdl`
  (`test-audio-adapters-sdl` / `-sanitize` Makefile targets), which
  compiles `platform/host/sdl_audio.c` with `pkg-config sdl3` flags and
  `-DD2R_AUDIO_TEST_SDL`.

## D2R_SOUND_CLI status (checked wave 12)

`sdl_audio.h` declares `d2r_sound_main` under `#ifdef D2R_SOUND_CLI`,
but **no implementation exists and no supported target defines
`D2R_SOUND_CLI`**: verified by grep over Makefile, platform/host/host.mk,
platform/apple/**, .github/**, tools/**, tests/**, runtime/** and
docs/** — the only source hit is the guard itself. The declaration is
inert; compiling `sdl_audio.c` with `-DD2R_SOUND_CLI` is
warning-clean; nothing links it. The stale comment reference to a
nonexistent `docs/platform/AUDIO.md` was corrected (points here now).

## Verified (w12-mixer, 2026-10-07, this tree; all commands nice -n 10)

- Warning matrix: `gcc`/`clang` × `-O0/-O1/-O2/-Os` `-std=c11 -Wall
  -Wextra -Werror -pedantic` on `mixer.c` and `wavfile.c` — all clean
  (this re-proves the wave11 gcc -O1 fix for
  `tests/astra_wave10/audio_run.py --sanitize`'s flag set). `sdl_audio.c`
  clean at -O0/-O2 with `pkg-config --cflags sdl3`, gcc and clang.
- `make BUILD_DIR=... CC=gcc|clang mixer_test wavfile_test`:
  `mixer_test: 7295 checks, 0 failures`,
  `wavfile_test: 59 checks, 0 failures` (both compilers).
- ASan+UBSan (`-O1 -fsanitize=address,undefined -fno-sanitize-recover=all`,
  leak check on): same counts, 0 failures, both compilers.
- `audio_run.py` lane matrix (private copy, outputs under
  `build/w12-mixer/`), gcc+clang × normal+sanitize × plain/`--sdl`:
  `audio adapters: PASS (13012 checks, 0 failures)` plain,
  `PASS (13039 checks, 0 failures)` with SDL callback line
  (`SDL3 callback: ... frames ... nonzero samples`) + WAV proof
  `PASS (4800 stereo frames; every PCM sample exact)` in all 8 runs;
  `Source hash drift: 0 files` in all 8 runs.
  (Check counts grew vs wave 11's 12916/12946 because w12-audio added
  checks to `audio_adapter_test.c`; that is their file.)
- `python3 tools/repo_guard.py tree` → clean, 0 violations.

## Honest limitations

- Audio was exercised only against SDL's dummy driver on Linux/aarch64.
  No real audio hardware, no Apple SDK/device: no on-device or macOS/iOS
  audio claim is made.
- Determinism evidence is the exact-value unit tests (bit-exact
  expectations), not a new multi-host study.
- `platform/host/sdl_audio.c` has no dedicated tracked unit test; its
  coverage is the `--sdl` lane plus this package's verification.
- `d2r_sound_main` remains unimplemented (see D2R_SOUND_CLI status).
- The plain `mixer_test` link has no `LDLIBS_mixer := -pthread` in the
  Makefile; it links and passes here on glibc 2.43 (pthread symbols in
  libc), but glibc < 2.34 would need the flag — proposed to
  build-steward, not edited (their reserved file).
