# Cinematics: Bink/Smacker decode via FFmpeg

Status: draft v1 (2026-10-07, wave 12). Code lives in
`platform/host/cine.h`, `platform/host/cine_ffmpeg.c`,
`platform/host/cine_test.c`. Facts only; no Blizzard bytes, no decompiled
code reproduced. Scope note: this is a **standalone decoder package**. It is
verified by unit tests and a CLI smoke run; it is **not** wired into the
game boot path yet (the guest reaches cinematics through D2GDI/DirectDraw
paths that the boot work has not crossed).

## 1. What the original game does

Diablo II plays its intro/act cinematics out of `d2video.mpq` /
`d2xvideo.mpq` as **Bink Video (.bik)** files (Smacker .smk for the oldest
logos), with their audio interleaved in the same container. Playback is a
full-screen overlay at the game mode (640x480; the LoD logo clips are
640x240, line-doubled by the original player). ESC or a click skips. All of
that lived behind `binkw32.dll` in 1.14b (the DLL sits in
`priv/game/1.14d/`); we do not reimplement Bink — FFmpeg has native Bink and
Smacker decoders, so we dynamic-link those instead (§7).

## 2. Package shape

| File | Contents |
|---|---|
| `platform/host/cine.h` | Public API: memory byte source, open/info/next/skip/close, letterbox fit/blit |
| `platform/host/cine_ffmpeg.c` | FFmpeg demux/decode/resample core + `D2R_CINE_CLI` player CLI |
| `platform/host/cine_test.c` | SDL-free unit tests (6,743 checks) |

Design points:

- **No temp files**: the caller reads the whole video out of the MPQ stack
  (`d2r_mpq_stack_read`) and hands the bytes to `d2r_cine_open_memory`; a
  custom `AVIOContext` (`d2r_cine_avio_read` / `d2r_cine_memsrc_seek`)
  reads/seeks over that buffer. The buffer is borrowed and must stay valid
  and unchanged until `d2r_cine_close`.
- **EOF through avio must be negative**: FFmpeg's `fill_buffer` treats a 0
  return from the read callback as EAGAIN and spins forever, so
  `d2r_cine_avio_read` maps a 0-at-EOF to `AVERROR_EOF`. Found by
  `cine_test` and kept as a regression test.
- **One video stream, one optional audio stream** (`av_find_best_stream`).
  A broken audio stream demotes to silent rather than failing the open.
- **Interleaved decode**: one `d2r_cine_next` call yields exactly one
  event — `D2R_CINE_VIDEO` (RGBA ready to blit), `D2R_CINE_AUDIO` (S16
  stereo @ 44100 Hz, resampled by libswresample), `D2R_CINE_EOF`
  (repeatable; also returned immediately after `d2r_cine_request_skip`),
  or `D2R_CINE_ERROR` (see `d2r_cine_errstr`). At end of file both codecs
  are flushed (`avcodec_send_packet(NULL)`) so delayed frames are not lost.
- **Threading**: a `d2r_cine` is single-threaded by design; the CLI and the
  future game adapter call it from the thread that owns the renderer and
  the audio stream.

## 3. Counters and timing semantics

- `d2r_cine_frames(c)` counts VIDEO events delivered so far. It is the
  skip/screen-shot counter in the CLI (`--frames N`, `--screenshot`) and is
  frozen once EOF repeats. Covered exactly by the synthetic lifecycle test.
- Video PTS comes from the decoder's `best_effort_timestamp` in stream time
  base, converted to seconds; if a packet has no PTS, the last seen packet
  PTS is used and advanced by one tick per frame (Bink/Smacker demux as one
  frame per packet). The caller paces VIDEO frames against it (CLI
  `--nopace` disables pacing for headless runs).
- Audio chunks are full PCM frames resampled to `D2R_CINE_AUDIO_RATE`
  (44100) stereo S16 — the SDL device format — so the game side can queue
  them straight into an `SDL_AudioStream`.
- Letterbox presentation is pure math (`d2r_cine_fit`/`d2r_cine_blit`):
  integer upscale at >= 1x, fractional only below 1x, centered, bars left
  untouched; the CLI letterboxes by default and `--fit double` reproduces
  the original 640x240 → 640x480 line doubling.

## 4. Verification (commands + observed output, this worktree)

All builds `nice -n 10`, private `build/w12-cine/**` outputs, one compiler
at a time. Sources frozen at the hashes in `docs/fleet/status/w12-cine.md`.

    make BUILD_DIR=build/w12-cine/mk-gcc test-cine
    -> cine_test: 6743 checks, 0 failures
    make CC=clang BUILD_DIR=build/w12-cine/mk-clang test-cine
    -> cine_test: 6743 checks, 0 failures
    make CC=clang BUILD_DIR=build/w12-cine/mk-san test-cine-sanitize
    -> cine_test: 6743 checks, 0 failures   (ASan+UBSan, detect_leaks=1)
    make CC=clang BUILD_DIR=build/w12-cine/mk-san test-cine-real-sanitize
    -> d2r_cine: data\local\video\New_Bliz640x240.bik (1121060 bytes)
       video: binkvideo 640x240 @ 12.000 fps, duration 15.33 s
       audio-dump 1443840 bytes (8.19 s), RMS 0.0965 (non-silent)
       done — 90 frame(s) decoded, last video pts 7.42 s, stopped at --frames

The 6,743 checks break down as the inherited 6,330 (memsrc/avio/fit/blit)
plus 413 new lifecycle checks added this wave: `d2r_cine_open_memory` error
paths and null safety, a full synthetic decode walk (frame counter exact,
PTS strictly increasing, audio interleaved, repeatable EOF), skip-before-
and-after-first-frame, and three close/reopen cycles with byte-identical
decoded frames, identical counters and identical audio totals. The
synthetic fixture is a tiny NUT clip built in-memory with FFmpeg's own
MJPEG encoder + raw PCM packets — no game data, no downloads. FFV1 was
tried first and rejected: this FFmpeg build's bare FFV1 decoder refuses to
open without extradata, so it does not round-trip through the NUT muxer
here.

The real-data run above reads `New_Bliz640x240.bik` from the user's MPQs at
`priv/game/1.14d` (logos are shared across 1.14b/1.14d data archives),
under ASan+UBSan with leak detection, offscreen renderer. The same matrix
also re-ran clean after the conversion-cleanup fixes (§5), and
`tests/portability/cine_alignment_test.c` still passes
(`cine unaligned byte source: PASS`).

## 5. Change log (this wave)

- 5 extended-warning conversion sites fixed in `cine_ffmpeg.c` (reported by
  w12-portability): explicit `int64_t`→`double` casts for duration and PTS,
  explicit `(size_t)` on both factors of the RGBA row/pixel products in
  `cine_convert_video`/`d2r_cine_blit`. All are provably in range (decoder
  dimensions are checked > 0 at entry; 64-bit `size_t` cannot overflow at
  8K-frame sizes). Bounds checks unchanged;
  `clang -Wall -Wextra -Wconversion -Wsign-conversion -Wshorten-64-to-32
  -Wcast-align ... -c cine_ffmpeg.c` is now warning-free.
- Doc citations in `cine.h`/`cine_ffmpeg.c` now point at this file
  (`docs/reversing/CINEMATICS.md`), which previously did not exist
  (dangling-reference report from w15-doclinks).

## 6. Known limits / next steps

- **Not integrated**: nothing in the boot path opens a `d2r_cine` yet. The
  guest calls `PlayCutscene` (see `docs/reversing/VIDEO_SEAM.md`); wiring
  the player behind that seam is future work and is NOT claimed done here.
- The CLI plays one clip per process; a game adapter would keep one
  `d2r_cine` per cutscene and reuse the close/reopen pattern proven by
  `cine_test`.
- Decode performance is unprofiled; Bink 640x240 decodes 90 frames far
  faster than real time on this machine (`--nopace`), which is enough for
  the milestone but not a claim about full-length 640x480 clips.
- `docs/platform/host.mk` comment (owned by build-steward) still cites
  `docs/platform/CINEMATICS.md`; the canonical path is
  `docs/reversing/CINEMATICS.md` (proposal filed in the fleet outbox).

## 7. Licensing / legal notes

- FFmpeg is linked **dynamically** via pkg-config
  (`libavformat`/`libavcodec`/`libswscale`/`libswresample`/`libavutil`);
  nothing is vendored into this repo and no FFmpeg source is modified.
- FFmpeg is Licensed under the **GNU Lesser General Public License (LGPL)
  version 2.1 or later**. Dynamic linking keeps our combined work under the
  LGPL's "using the Library" terms (LGPL §2 combined-work provision);
  object files that include our headers are not modified FFmpeg sources.
  This package therefore stays compatible with the repo's non-LGPL code
  **only as long as it is not statically linked**; if a static FFmpeg build
  is ever required, that decision must be escalated to the orchestrator
  first.
- FFmpeg's Bink/Smacker decoders are clean-room reimplementations of
  publicly documented reverse engineering, not Blizzard-derived code.
  No `.bik`/`.smk` bytes, MPQ extracts or Blizzard-derived tables are
  committed to the repo; test fixtures are synthesized in code, and
  real-data decode outputs stay under gitignored `build/`.
- `priv/` game files remain the user's own copies and are never read at
  test time except through the explicit `CINE_MPQ_DIR` real-data targets.
