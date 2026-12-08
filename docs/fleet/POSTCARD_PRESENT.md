# POSTCARD_PRESENT — the postcard frame through the driver present
# path (wave 44 bench #17, the capstone: full stack to screen)
Owner: glm2-postcard-present. Pushes the LANDED town-postcard
composed index surface (TOWN_POSTCARD.md: map -> shade(L12) ->
sprite -> text -> panels) through the LANDED video-8bit-upload
present path (VIDEO_8BIT_UPLOAD.md); both harnesses' modules are
READ-ONLY, the wiring lives in this lane's own test file.

## Path under test (one frame, end to end)
    postcard pipeline (this test's own stage buffers):
      map_compose_multi townE1 + 4 DT1s -> 1616x968 @ (-672,-64)
      PL2 L12 whole-surface shade -> MP unit (715,277) -> 4 real
      string.tbl texts + occlusion -> menupanel + ctrlpnl7 LAST
        | d2r_surface ALIAS of mem_host_ptr(D2R_D2GFX_FB_VA),
        | 1344x700 res code 3 (zero copy; stages applied IN PLACE)
        v
      driver 8-bit guest fb -> slots 6/7/8 present_frame
      (palette_apply_rect -> shadow32 -> upload_indices -> present)
      -> captured32 (capture backend) + slot-10 RGB readback

## End-to-end equalities (asserted per variant: L12 + L31)
- 8-bit fb == the same 1344x700 window cropped from the full
  postcard index surface: row memcmp + FNV over the window == fb
  FNV (L12 ac167a19, L31 3ef17e45). Fully-outside layers (ctrlpnl7
  at y=824, two text pens) must draw nothing — raster clip.
- captured32 == d2r_palette_apply(fb snapshot), byte-exact, both
  variants (f67eef59 / f20ecdf5); L31 != L12 on the wire.
- PPM chain: the full postcard PPM written HERE pins 9ef40a1a (the
  landed lane's own PPM pin — byte-identical frames); the captured
  PPM (fb_L12_captured.ppm, 219e6902) equals the postcard PPM's
  window disk-vs-disk; slot-10 RGB dfd09e39 == LUT(fb).
- Probes: 7 classes (map / sprite / sprite-hole / text / text-hole
  / panel / txt-under-panel), each >= 16 px, EVERY matching px of
  the window (940,978 total per variant) read back through the
  driver path: captured32 == slot-10 RGB == re-opened PPM ==
  pal.c[full-frame postcard index], + per-class layer-source
  assertions (unit/menu canvas, shaded map, glyph ink).
- Mode B raw-index contract (VIDEO_8BIT_UPLOAD.md, src32=NULL)
  re-verified on the postcard fb: full frame, corner-clamped rect,
  outside no-op; present_frame stays Mode A (video PROPOSALS 1).

## Pins (FNV-1a 32; gcc == clang; rerun-stable)
Landed interlocks reproduced byte-exactly: stages s2 512ae3c8 /
s3 4e298781 / s4 bb7d78d1 / s5 1833b91b, rgb f9b5bd55, ppm
9ef40a1a, L31 a090e16e / bcf8c4cd (+ town/sprite/text/panel/font
upstream pins). This lane: fb L12 ac167a19 / L31 3ef17e45;
captured32 f67eef59 / f20ecdf5; slot-10 dfd09e39; PPMs
219e6902 (fb L12) / b63b8b96 (fb L31) / 2d949462 (full L31).

## Evidence (build/glm2-postcard-present/, gitignored)
sandbox (reflink copies of the town-postcard staging, READ-ONLY);
run-001 gcc / run-002 clang / rerun gcc: 16,940,895 checks each,
all 4 PPMs byte-identical across all three (`cmp`); run-san-gcc +
run-san-clang (ASan/UBSan, detect_leaks=1): clean, PPM == O0.
In-process pass 2: all 6 stages + rgb + fb + captured32
byte-identical. REAL-only tier with SKIP convention (no authored
tier — the two mission variants are the real postcard's).

## Honesty

PORTABLE native driver path end to end (compose -> 8-bit fb ->
present -> captured32, capture/mock backends) — NOT the original
game's DDraw/GDI backend; no on-screen claim. Pixel truth is
intra-pipeline + the landed lanes' own pins, NOT vs the original
renderer. Placements/pens are the postcard lane's documented LANE
POLICY constants, reused unchanged.
Build + usage: the test header (16-module link set); REAL tier
always-on with SKIP-if-staging-absent:
`./out REAL <outdir> <townE1.ds1> <pal.dat> <Pal.PL2> <4 DT1s>
<LA> <RA> <TR> <menupanel> <ctrlpnl7> <string.tbl> <font-root>`.
