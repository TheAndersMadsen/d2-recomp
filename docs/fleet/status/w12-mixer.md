# w12-mixer status (wave 12)

Agent: w12-mixer (glm). OWNED: runtime/src/mixer.c, mixer_test.c,
wavfile.c, wavfile_test.c; runtime/include/d2r/mixer.h, wavfile.h;
platform/host/sdl_audio.c, sdl_audio.h; docs/reversing/MIXER.md; these
status/outbox files; build/w12-mixer/** (ignored).

Current task: PACKAGE inherited mixer/WAV/SDL state — done.

## What changed (2026-10-07)

1. **docs/reversing/MIXER.md written** (owned, did not exist): packages
   the inherited mixer/WAV/SDL state with the complete header
   dependency list (see that file), build-rule notes and limitations.
2. **platform/host/sdl_audio.h: comment-only fix.** The guarded
   `d2r_sound_main` declaration referenced a nonexistent
   `docs/platform/AUDIO.md`; comment now states it is unimplemented and
   points to docs/reversing/MIXER.md. No code change; re-verified
   compile-clean after the edit.
3. Nothing else: inherited mixer.c (with the wave11 zero-init fix at
   line 472), mixer_test.c, wavfile.c, wavfile_test.c, wavfile.h and
   sdl_audio.c were verified as-is and left byte-identical.

## Verification focus per brief

- Both-compiler normal+sanitize rerun after the wave11 initialization
  fix: done, all green (counts below; the gcc -O1 -Werror case is clean
  again in this tree).
- D2R_SOUND_CLI leak check: defined by NO supported target. Grep over
  Makefile, platform/host/host.mk, platform/apple/**, .github/**,
  tools/**, tests/**, runtime/**, docs/** finds the guard only
  (`platform/host/sdl_audio.h:40`). Compiling sdl_audio.c with
  -DD2R_SOUND_CLI -Werror is clean; nothing links it. No leak.
- Only mechanical defects fixed; DirectSound adapters untouched
  (w12-audio's).

## Verified results (all 2026-10-07, this tree, nice -n 10)

- Warning matrix `gcc`/`clang` x -O0/-O1/-O2/-Os, -std=c11 -Wall
  -Wextra -Werror -pedantic: mixer.c and wavfile.c all print OK
  (12/12); sdl_audio.c with `pkg-config --cflags sdl3` clean at -O0/-O2
  both compilers, plus -DD2R_SOUND_CLI variants clean.
- `make BUILD_DIR=build/w12-mixer/rt-gcc CC=gcc ...` and rt-clang:
  `mixer_test: 7295 checks, 0 failures`,
  `wavfile_test: 59 checks, 0 failures` — both compilers.
- ASan+UBSan (-O1, leak check): same counts, 0 failures, both compilers
  (binaries under build/w12-mixer/san/).
- Audio lanes via a private copy of tests/astra_wave10/audio_run.py
  (only change: output base redirected from build/w12-audio to
  build/w12-mixer so I don't write into w12-audio's build space; the
  tracked script is untouched):
  plain and --sdl, gcc+clang, normal+sanitize — 8/8 runs
  `audio adapters: PASS (13012 checks, 0 failures)` plain and
  `PASS (13039 checks, 0 failures)` --sdl, SDL3 callback line present,
  `WAV proof: PASS (4800 stereo frames; every PCM sample exact)`,
  `Source hash drift: 0 files` every run.
  Check counts grew vs wave11 (12916/12946) because w12-audio added
  checks to audio_adapter_test.c (their file) — expected, not drift.
- `python3 tools/repo_guard.py tree` -> clean, 0 violations.

## Honest limitations

- Dummy SDL driver on Linux/aarch64 only: no hardware, no Apple
  SDK/device, no in-game audio claim. Mixer integration into the live
  DirectSound boot path is w12-audio/boot-lead's to demonstrate.
- `d2r_sound_main` stays declared-but-unimplemented (inert; documented).
- sdl_audio.c has no dedicated tracked unit test of its own (coverage
  is the --sdl lane); unchanged from wave11 position.
- mixer_test needs -pthread on glibc < 2.34 (links fine here on 2.43
  via the generic rule without LDLIBS_mixer); proposed to
  build-steward, not edited.

## READY TO COMMIT

Files (complete and green):

- docs/reversing/MIXER.md        (new; packaging + header dep list)
- platform/host/sdl_audio.h      (comment-only fix; full re-verify done)
- docs/fleet/status/w12-mixer.md
- docs/fleet/outbox/w12-mixer.md

Owned but untouched, verified green as inherited — stage with the above
so the whole package lands coherently (all currently untracked):

- runtime/src/mixer.c            (includes wave11 zero-init fix)
- runtime/src/mixer_test.c
- runtime/src/wavfile.c
- runtime/src/wavfile_test.c
- runtime/include/d2r/mixer.h
- runtime/include/d2r/wavfile.h
- platform/host/sdl_audio.c

Commands for the orchestrator to re-run:

    # warning fix matrix (12 combos, all must print OK / stay silent)
    for cc in gcc clang; do for o in 0 1 2 s; do \
      $cc -std=c11 -O$o -Wall -Wextra -Werror -pedantic \
      -Iruntime/include -c runtime/src/mixer.c -o /tmp/m.o && \
      $cc -std=c11 -O$o -Wall -Wextra -Werror -pedantic \
      -Iruntime/include -c runtime/src/wavfile.c -o /tmp/w.o && \
      echo "$cc -O$o OK"; done; done
    # unit tests, both compilers (canonical Makefile rule)
    make BUILD_DIR=build/orch-mx CC=gcc   build/orch-mx/mixer_test build/orch-mx/wavfile_test \
      && build/orch-mx/mixer_test && build/orch-mx/wavfile_test
    make BUILD_DIR=build/orch-mx CC=clang build/orch-mx/mixer_test build/orch-mx/wavfile_test \
      && build/orch-mx/mixer_test && build/orch-mx/wavfile_test
    # DirectSound + SDL lanes, both compilers, normal + sanitized
    python3 tests/astra_wave10/audio_run.py --cc gcc
    python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize
    python3 tests/astra_wave10/audio_run.py --cc clang
    python3 tests/astra_wave10/audio_run.py --cc clang --sanitize
    python3 tests/astra_wave10/audio_run.py --cc gcc   --sdl
    python3 tests/astra_wave10/audio_run.py --cc gcc   --sdl --sanitize
    python3 tests/astra_wave10/audio_run.py --cc clang --sdl
    python3 tests/astra_wave10/audio_run.py --cc clang --sdl --sanitize
    # leak check
    python3 tools/repo_guard.py tree

Expected: mixer_test 7295 checks / wavfile_test 59 checks, 0 failures;
audio adapters PASS 13012 checks plain / 13039 checks --sdl (counts
track w12-audio's audio_adapter_test.c), 0 failures, WAV proof PASS,
SDL3 callback line on --sdl runs; repo_guard clean.

Next concrete step: w12-audio drives d2r_sdl_audio_open_renderer from
the live DirectSound lifecycle in the boot (their mission); the
optional test-audio-adapters-sdl Makefile target already exists.
