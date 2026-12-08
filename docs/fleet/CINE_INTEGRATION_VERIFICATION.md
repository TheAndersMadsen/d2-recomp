# Cine integration verification (w18-cine-check)

Status: **PASS** (bounded, standalone). Run id
`20261007T175338Z-336615-e7fffb`, private outputs under
`build/w18-cine-check/20261007T175338Z-336615-e7fffb/` (gitignored).

Scope: independent re-verification of the terminal w12-cine lifecycle
package in the current tree — `platform/host/cine.h`, `cine_ffmpeg.c`,
`cine_test.c` (read-only for this agent; no cine runtime changes, no
FFmpeg installation). Runner:
`python3 tests/astra_wave18/cine_verify.py` (stdlib only, serial, one
compiler at a time, `nice -n 10`, unique per-run output dirs).

## What is verified vs what is NOT

**Verified here** (standalone decoder package):
- `cine_test` suite (includes w12's `test_lifecycle`: open error/null
  paths, event walk with exact frame counters and strictly increasing
  PTS, repeatable EOF with frozen counters, 3 close/reopen cycles,
  skip paths) — gcc/clang × normal/ASan+UBSan, pinned 6743 checks.
- An authored independent lifecycle probe (C source embedded in the
  runner, materialized only into the private run dir) against a fresh
  synthetic NUT clip and the existing private Bink sample (below).
- Warning gates: `-Werror -pedantic` on every build plus a
  `-Wconversion -Wsign-conversion` compile-only pass over
  `cine_ffmpeg.c` and the probe, both compilers — clean.
- Real-sample decode through the `d2r_cine` CLI (screenshot + WAV dump,
  parsed independently in the runner).

**NOT verified / NOT claimed**:
- **Game playback is not wired and is not tested.** Nothing in the boot
  path opens a `d2r_cine` (docs/reversing/CINEMATICS.md §6). The current
  boot stops earlier, at D2.LNG resource loading, before any cinematic
  seam; boot/canonical builds are owned by w17-world. Every sample
  result below is standalone decoder evidence only.
- No full-length 640x480 clip, no Apple/device execution (Linux only),
  no performance claim, no in-game cutscene-seam integration.

## Frozen environment (manifest.json `env`)

| Component | Version |
|---|---|
| gcc | gcc (GCC) 16.1.1 20260430 |
| clang | clang version 22.1.8 |
| ffmpeg CLI | n9.0.2 (/usr/bin/ffmpeg, used read-only) |
| libavformat/libavcodec/libavutil | 63.1.102 / 63.1.102 / 61.1.102 |
| libswscale/libswresample | 10.1.102 / 7.1.102 |
| sdl3 (CLI host) | 3.4.16 |
| host | aarch64 Linux, 10 CPUs, serial builds under nice 10 |

## Frozen inputs (sha256, unchanged after the run — no drift)

| File | sha256 |
|---|---|
| platform/host/cine.h | b4de0746b7b289ea01b2b3018775548c1e0102b858983ed44466f6d6151fd1f6 |
| platform/host/cine_ffmpeg.c | ff6ecf126fb3a4a665546f41b5d27d3599d452ba2846f4dad2dd23d28e43f612 |
| platform/host/cine_test.c | d9e9c6b1ef5536385aecbc0afadbfad97fa5f15755f9b3957b8cf5930c1f5f0d |
| platform/host/host.mk | 8e7030eb73e7d1b00a1fbee663f622ca06d86ce9f85010d9232dbd981a43cfc6 |
| platform/host/sdl_video.c | 7cb1207efec6fb7401d50e9cb3962385cab10bec81dbe2cb28180d8b954c9988 |
| platform/host/sdl_input.c | 181cdc39231abd5f719b32e7c0f0b7739429f8289f316bf0b541e30365f30f37 |
| runtime/src/mpq.c | 5ce211011f462b5916eac735b4c07b9ae87279918c6d8204314a814d8e972308 |
| docs/reversing/CINEMATICS.md | 41565936c87871237255e00e23cbfb3847a982420a60992cf2463e052db7477b |

The four cine-package hashes are byte-identical to those recorded in
`docs/fleet/status/w12-cine.md` at w12's terminal verification: **the
current tree carries w12-cine's lifecycle changes unmodified** (drift:
none).

## 1. w12 cine_test suite (terminal lifecycle package)

Command (per compiler/variant; `-Werror -pedantic` in every build):

    <cc> -std=c11 -Wall -Wextra -Werror -pedantic <flags> <av cflags> \
      -o <run>/bins/cine_test_<cc>_<variant> platform/host/cine_test.c \
      platform/host/cine_ffmpeg.c <av libs>
    <run>/bins/cine_test_<cc>_<variant>

Variant flags: normal `-O2 -g`; sanitize `-O1 -g -fno-omit-frame-pointer
-fsanitize=address,undefined -fno-sanitize-recover=all` with
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`.

Observed (all four configs, logs `suite_*_run.log`):

    cine_test: 6743 checks, 0 failures

Pinned at w12-cine's recorded 6743-check terminal count; sanitizer runs
clean under leak detection. Suite binary sha256 pairwise distinct
(gcc≠clang, normal≠sanitize) — two toolchains, two binaries:

- gcc normal `790b5fd5…`, gcc sanitize `b736d795…`,
  clang normal `aef84178…`, clang sanitize `24539943…` (manifest
  `distinctness`).

## 2. Authored bounded lifecycle probe (independent of w12's fixture)

`w18_cine_lifecycle_probe.c` (embedded in the runner, written only into
the private run dir) uses only the public `cine.h` API: open null/zero/
junk error paths, info consistency, capped event walk with exact
`d2r_cine_frames` accounting, strictly increasing video PTS, first-frame
FNV-1a hash, audio totals + non-silence, repeatable EOF, ESC/skip before
first frame, **2 close/reopen cycles with identical counters and a
byte-identical first frame**. Inputs:

- Synthetic clip: `ffmpeg -f lavfi testsrc 64x48@12fps + 440 Hz sine`,
  MJPEG + PCM S16 in NUT, 36,428 bytes, generated per-run in the private
  dir (no game data).
- Private sample: `build/dbg_bliz.bik`, 1,121,060 bytes, `BIKi` magic,
  sha256 `20e6ccae20b25776b121e028ced8ff99ec382218061e8d8280f781c16d3acc5e`
  — an existing ignored inherited build artifact, used read-only.

Observed (identical for gcc/clang × normal/sanitize; logs
`probe_*_{clip,sample}.log`):

    w18_cine_lifecycle: 316 checks, 0 failures (file=…/clip.nut …
      vcodec=mjpeg 64x48 nvideos=12 naudios=8 aframes=44100 capped=0
      first_pts=0.0000 last_pts=0.9167 first_hash=e7394c40c107e869)
    w18_cine_lifecycle: 6001 checks, 0 failures (file=…/dbg_bliz.bik …
      vcodec=binkvideo 640x240 nvideos=184 naudios=353 aframes=677760
      capped=0 first_pts=0.0000 last_pts=15.2500 first_hash=73b2d195d132c383)

The Bink sample fully decodes under the probe bound (184 video frames,
353 audio events, 677,760 resampled audio frames ≈ 15.37 s at 44.1 kHz
stereo, consistent with last PTS 15.25 s), and close/reopen reproduces a
byte-identical first frame both compilers, both build modes.

Warning gate (compile-only, both compilers, exit 0, no output):

    <cc> -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Wconversion \
      -Wsign-conversion <av cflags> -c platform/host/cine_ffmpeg.c
    <same over the probe source>

## 3. Real-sample decode through the d2r_cine CLI — NOT game playback

Command (per compiler, normal build only; sanitizer coverage of the same
decode path comes from §1–2):

    SDL_VIDEO_DRIVER=offscreen SDL_AUDIODRIVER=dummy \
      <run>/bins/d2r_cine_<cc> --nopace --mpq-dir priv/game/1.14d \
      --window 640x480 --video 'data\local\video\New_Bliz640x240.bik' \
      --frames 90 --screenshot <run>/cli_<cc>/shot.ppm \
      --audio-dump <run>/cli_<cc>/audio.wav

Observed (identical gcc/clang; logs `cli_*_run.log`):

    d2r_cine: data\local\video\New_Bliz640x240.bik (1121060 bytes)
      video: binkvideo 640x240 @ 12.000 fps, duration 15.33 s
      audio: present (see dump header)
    d2r_cine: audio-dump 1443840 bytes (8.19 s), RMS 0.0965 (non-silent)
    d2r_cine: done — 90 frame(s) decoded, last video pts 7.42 s, stopped at --frames

Independent parse in the runner (not trusting the CLI's own numbers):
screenshot P6 640x480, 927 distinct RGB values in the first 4 MiB
(non-blank, letterboxed frame content); WAV 44,100 Hz stereo S16,
721,920 sample frames, RMS 0.09646 (non-silent). The RMS and last-PTS
values reproduce w12-cine's retained real-data evidence exactly.

**This section is standalone sample evidence only** — the 90-frame bound
and the offscreen SDL host are test harness choices; the game itself has
no cinematic playback wired (see top of this document).

## Coverage limits

- Suite + probe cover the lifecycle contract (open/info/walk/EOF/skip/
  reopen) on one synthetic clip and one Bink sample; no Smacker (.smk)
  sample exists in the tree, so Smacker reopen determinism is untested
  here (unit suite still covers the API on its fixture).
- CLI run bounded to 90 frames by design; the probe's full 184-frame
  walk covers the whole private sample.
- No FFmpeg installation, no cine source edits, no canonical builds, no
  Apple/device evidence.

## Reproduce

    nice -n 10 python3 tests/astra_wave18/cine_verify.py
    # optional: --no-mpq-cli / --no-sample / --run-id <id>
