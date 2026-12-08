# glm2-video-8bit-upload — outbox (wave 44)

## FILES

- `tests/glm_wave2/video_8bit_upload_test.c` — new; the composite →
  8-bit driver-surface upload lane. Authored tier (930 checks,
  deterministic, no game bytes): fixture DT1/DS1/DC6 (sibling wire
  layout) composed ZERO-COPY into the native driver's 640x480 guest
  framebuffer via an aliased d2r_surface (PROPOSAL 2), authored sprite
  blitted in, frames presented through the REAL slot 6/7/8 path into a
  Mode A capture backend (captured32 == palette_apply(fb) byte-exact
  per variant), slot-10 RGB sanity, the DEFINED Mode B raw-index
  contract (src32=NULL) at the vtable + d2r_dirty_flush
  (full/sub/clamped rects), 0x2A background survival through compose
  AND present, two in-process passes byte-compared. REAL tier
  (1,713,401 checks): real townE1.ds1 + 4 TOWN DT1s + ACT1 pal.dat +
  3 real MP DC6 layers (sandbox reflink copies, READ-ONLY); whole
  1344x700 fb compose byte-identical to the landed a700482d /
  1394edfe standalone surfaces' crop (map_compose.h "sub-region ==
  crop" proven on real bytes), real sprite 4672 px verified in the fb,
  both variants uploaded+presented (captured32 == LUT(fb)), slot-10
  RGB whole-buffer, Mode B full-frame raw upload == fb, frame-ready
  PPMs written from the CAPTURED frames + read-back, in-test
  determinism recompose. 12 new FNV pins + 10 asserted cross-lane
  pins; SKIP-if-staging-absent convention.
- `docs/fleet/VIDEO_8BIT_UPLOAD.md` — new; path diagram, Mode B
  contract definition, pin table, evidence, honesty notes (<=70 lines).
- `docs/fleet/status/glm2-video-8bit-upload.md` — new; lane status.
- `docs/fleet/outbox/glm2-video-8bit-upload.md` — this file.

Read-only inputs, unchanged: d2gfx_driver.c/.h, video_driver.h,
palette.c, raster.c, map_compose.c, ds1.c, dt1.c, tile_blit.c, d2pal.c,
dc6.c, cpu.c, pe_image.c, dispatch.c, address_space.c, Makefile.
Evidence tree: build/glm2-video-8bit-upload/ (gitignored; sandbox +
run-001 + rerun + run-san + run-pins).

## VERIFY

Direct builds (gcc 16.1.1 + clang 22.1.8, aarch64), `-std=c11 -O0 -g
-Wall -Wextra -Werror -Iruntime/include`, link = test + d2gfx_driver.c
+ cpu.c + pe_image.c + dispatch.c + address_space.c + map_compose.c +
ds1.c + dt1.c + tile_blit.c + raster.c + palette.c + d2pal.c + dc6.c:

```text
$ ./video_8bit_upload_gcc
video_8bit_upload: authored pass 1 complete (460 checks)
video_8bit_upload: determinism pass 2 == pass 1 (fb + captured32 + rgb)
video_8bit_upload: PASS (930 checks)            [identical for clang]

$ ./video_8bit_upload_gcc REAL run-001 sandbox/{townE1.ds1,ACT1_pal.dat,
    floor, fence, objects, trees}.dt1 sandbox/mp/{MPLA,MPRA,MPTR}...
smoke map index fnv1a=a700482d (pin a700482d)          [cross-lane]
smoke unit canvas: 151x227, 4672 opaque px, fnv1a=0ffbc399
smoke composite index fnv1a=1394edfe (pin 1394edfe)    [cross-lane]
smoke fb compose (zero-copy alias): 1011791 px, drawn=132 miss=9187 hidden=29
smoke fb town fnv1a=2d9bb490 (== the a700482d compose crop)
smoke fb 0x2A background: 704161 untouched px survive the compose
smoke present town: upload 1x full rect, captured32 fnv1a=8174d765 == palette_apply(fb)
smoke fb sprite: 4672 opaque px verified, 29605 transparent px kept the
  town byte, fb fnv1a=a8170147 (== composite crop)
smoke present town+sprite: captured32 fnv1a=7bf0907d == palette_apply(fb)
smoke slot-10 RGB readback: fnv1a=cdcb9a55 == LUT(fb) whole-buffer
smoke mode-b raw8 upload: full frame fnv1a=a8170147 == fb (src32=NULL contract)
smoke ppm town_uploaded.ppm: file fnv1a=74ea6b86 (read-back 2822400 B exact)
smoke ppm town_sprite_uploaded.ppm: file fnv1a=53dc6a76 (read-back exact)
smoke ppm unit_crop_uploaded.ppm: file fnv1a=1a22e55b (read-back exact)
  [== sprite-over-map's unit_crop_normal.ppm pin, cross-lane]
smoke determinism: recomposed fb + re-presented frame byte-identical
video_8bit_upload REAL: OK (1713401 checks)
```

Rerun-twice stability: second gcc REAL run (rerun/) — all 3 PPMs
byte-identical (`cmp`, zero output). Sanitizers (gcc + clang, `-O1
-fsanitize=address,undefined -fno-sanitize-recover=all`,
detect_leaks=1): authored PASS (930); REAL OK under gcc sanitizers.

Aggregates at close: `make poc` exit 0; `make test` exit 0 (24 tests
OK); `make runtime` exit 0 (54 PASS / 0 FAIL); `python3
tools/repo_guard.py tree` → clean (0 violations).

## STATUS

done — the 8-bit upload path is defined and verified end to end on the
portable native driver: composed surfaces (plain town + town+sprite,
authored AND real) are wired zero-copy onto the driver's 8-bit guest
framebuffer, the fb bytes match the compose surfaces exactly (pinned),
the real present path delivers a palette-exact frame per variant, the
RGB sanity path matches, and the Mode B raw-index contract is defined +
verified at the vtable. All owned files delivered; no production file
touched; honest labels throughout (portable driver path, capture
backends — NOT original DDraw, no on-screen claim).

## PROPOSALS

1. d2gfx_driver.c owner (one line, in present_frame): to actually emit
   Mode B, branch on a backend-declared capability and call
   `vb->upload_indices(ctx, handle, NULL, width, &full)` so Mode B
   backends receive raw indices through the same hook (contract as
   defined in VIDEO_8BIT_UPLOAD.md §"Mode B"; needs a capability flag
   or a second hook in d2r_video_backend.h — owner's call). Kept
   out of this test-only lane deliberately.
2. Makefile (root-owned, optional): this lane follows the wave-44
   tests/glm_wave2 direct-build convention (14-module link set); no
   DEPS rule required.
3. Boot/frame successor: drive the same checks from a live frame loop
   (boot lane SOVEREIGN — their call), reusing this test's alias
   wiring so the driver fb is composed in-place each frame.

## NEXT

Either the Mode B one-liner (PROPOSALS 1) so slot 8 serves raw-index
backends, or hand the alias-wiring recipe (VIDEO_8BIT_UPLOAD.md §
"Zero-copy compose→driver wiring") to whichever lane first renders a
live town frame through the SDL host backend.
