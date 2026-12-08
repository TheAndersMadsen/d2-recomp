# glm2-video-8bit-upload — lane status (wave 44)

Date: 2026-10-08. Owner: glm2-video-8bit-upload (GLM Flash fleet lane).

Mission: define+verify the 8-bit index-buffer upload path from a composed
surface to the video driver's presentation path (TOWN_PALETTE_CHECK
PROPOSAL 2 extended to sprites, per sprite-over-map PROPOSALS 3).

## Delivered

- tests/glm_wave2/video_8bit_upload_test.c — authored tier 930 checks
  (PASS, gcc == clang, 2 in-process passes byte-identical); REAL tier
  1,713,401 checks (OK) over the sandbox copies of the real townE1.ds1 +
  4 TOWN DT1s + ACT1 pal.dat + 3 MP DC6 sprite layers.
- docs/fleet/VIDEO_8BIT_UPLOAD.md — path diagram, the DEFINED Mode B
  raw-index contract, pin table (12 new pins + 10 cross-lane pins),
  evidence map, honesty notes.
- docs/fleet/outbox/glm2-video-8bit-upload.md — this lane's report.

## Verified state

- Zero-copy wiring: compose + sprite blit write through a d2r_surface
  aliased onto the driver fb; fb bytes == standalone compose/composite
  per-pixel (authored 640x480 and real 1344x700).
- Real frame path: slots 6/7/8 -> present_frame -> capture backend;
  captured 32-bit frame == d2r_palette_apply(fb) byte-exact, 4 variants
  (2 authored + 2 real). src32 != NULL asserted on every driver upload.
- RGB sanity: slot 10 readback == LUT(fb) whole-buffer (real tier).
- Mode B raw-index upload (src32=NULL): contract defined + verified at
  the portable vtable + d2r_dirty_flush (full/sub/clamped rects).
- Cross-lane agreement: real fb pins == crops of the landed a700482d /
  1394edfe surfaces; the unit crop PPM pin 1a22e55b == sprite-over-map's
  independent crop pin.
- Gates at close: make poc exit 0; make test exit 0; make runtime exit 0
  (54 PASS / 0 FAIL); repo_guard tree clean. Sanitizers (ASan+UBSan,
  detect_leaks=1): authored PASS + REAL OK (gcc; authored clang). Rerun:
  second gcc REAL run PPMs byte-identical (cmp).

No shared runtime/src file was modified; no Blizzard bytes tracked;
build/glm2-video-8bit-upload/ holds sandbox + PPMs + logs (gitignored).
