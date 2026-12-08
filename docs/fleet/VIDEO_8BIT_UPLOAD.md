# VIDEO_8BIT_UPLOAD — composite → 8-bit driver-surface upload path (wave 44)
Owner: glm2-video-8bit-upload. TEST-ONLY implementation of TOWN_PALETTE_CHECK.md
PROPOSAL 2 (to sprites, per sprite-over-map PROPOSALS 3): compose/sprite
sources, driver, palettes READ-ONLY; the composed surface is wired onto the
driver's 8-bit guest framebuffer and presented through the REAL frame path.

## Path under test (runtime/src/d2gfx_driver.c + d2r/video_driver.h)

    map_compose / raster_blit ─d2r_surface.indices = fb (ALIAS, zero copy)─▶
    driver 8-bit fb (D2R_D2GFX_FB_VA, guest memory)
        │ slots 6 StartDraw / 7 EndDraw / 8 Blit = present:
        ▼ d2r_palette_apply_rect ─▶ shadow32 ─▶ upload_indices ─▶ present
    slot 10 GetBackBuffer = packed R,G,B sanity readback
    Mode B (DEFINED here): upload_indices(src32=NULL) = raw-index upload

## The Mode B raw-index contract (defined + verified here)

video_driver.h says "pass src32=NULL contract, backend-defined". Defined
here concretely: the backend resolves raw index bytes from an index
surface bound out-of-band (its own index store; here the driver fb
snapshot), copies the rect row-wise, clamps rects to its surface, treats
fully-outside rects as no-ops. Verified at the portable vtable AND through
d2r_dirty_flush (batched, src32=NULL): full frame, the sprite-bbox sub-rect,
a clamped rect. HONEST LIMIT: present_frame today always sends the Mode A
shadow (src32 != NULL, asserted per upload); the one-line Mode B branch in
slot 8 is a PROPOSAL, not done here.

## Zero-copy compose→driver wiring (PROPOSAL 2, proven)

A `d2r_surface` whose `.indices` points at `d2r_mem_host_ptr(fb_va)` accepts
`d2r_map_compose(_multi)` and `d2r_raster_blit` directly — authored tier
composes a 112x64 sub-surface view (pitch 640) into the 640x480 fb; REAL
tier composes the town view into the 1344x700 fb (res code 3) and blits
the real MP unit at (715,277). Afterwards fb bytes == the same
compose/blit into a standalone buffer, per-pixel, both variants.

## Pin table (FNV-1a 32-bit; gcc == clang; deterministic)

| artifact                          | FNV      | where |
|-----------------------------------|----------|-------|
| 640x480 fb, authored town / +sprite | 4a2cd849 / 2a4232c2 | test pins |
| captured32 frame, authored town / +sprite | 16304e21 / 6c6515be | test pins |
| 1344x700 fb, real town / +sprite | 2d9bb490 / a8170147 | == crop of a700482d / 1394edfe |
| captured32 frame, real town / +sprite | 8174d765 / 7bf0907d | == palette_apply(fb) |
| slot-10 RGB, real +sprite         | cdcb9a55 | == LUT(fb) whole buffer |
| town PPMs (plain / sprite) | 74ea6b86 / 53dc6a76 | test pins |
| unit_crop_uploaded.ppm (320x320) | 1a22e55b | == sprite-over-map crop pin |

Cross-lane pins asserted unchanged: a7cf1189 48b5eb6d d6449ca1 11c61822
(authored), a700482d 0ffbc399 1394edfe 620c57d4 751e805d e5d297ff (real).

## Evidence (build/glm2-video-8bit-upload/; gitignored)

run-001 (gcc + clang), rerun (gcc; all 3 PPMs byte-identical via cmp),
run-san (gcc+clang ASan/UBSan, detect_leaks=1), sandbox/ (cp
--reflink=always copies of the sprite-over-map staging, READ-ONLY).
Real compose 1342110 px (drawn=132 miss=9187 hidden=29); the fb
sub-region compose (1011791 px) is byte-identical to the whole-map crop —
map_compose.h's "sub-region == crop" contract proven on REAL bytes;
704161 untouched 0x2A-prefilled px survive compose AND present; 4672
sprite px verified; one full-frame upload per present.

## Honesty notes

PORTABLE native driver path against mock/capture backends — not the
original game's DDraw/GDI backend; no on-screen claim of any kind, no
GPU/Metal/SDL parity claim. Slot-8 Mode B wiring explicitly not attempted
(shared-source edit avoided; proposal filed). Rerun stability: authored
tier twice in-process (byte-identical); REAL tier twice across separate
processes (PPM cmp = 0).
