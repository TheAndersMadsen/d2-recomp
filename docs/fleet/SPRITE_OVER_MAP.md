# SPRITE_OVER_MAP — a real DC6 unit sprite over the real town (wave 44)
Owner: glm2-sprite-over-map. The unit tier on TOP of the town-palette
render: DS1+DT1 town -> real monster DC6 layers -> raster blit ->
palette -> PPM; production sources READ-ONLY.

## Pipeline

    townE1.ds1 + 4 TOWN DT1s --d2r_map_compose_multi--> indexed town
    (1616x968 at view (-672,-64); index FNV pin a700482d)
    MP-token monster DC6 layers (dir 0, frame 0) --d2r_dc6_decode_frame-->
    layer canvases --d2r_raster_blit (skip 0)--> 151x227 unit canvas
    --d2r_raster_blit (skip 0)--> composite index surface
    ACT1 pal.dat --d2pal--> d2r_palette_apply --> RGB32 -> PPM + FNV

## Placement rule (documented + hand-verified; NOT a game-math claim)

Bottom-left anchoring: frame (w x h, offset ox,oy) at anchor (ax,ay)
occupies cols [ax+ox, ax+ox+w), rows [ay-oy-h, ay-oy), y down. Unit
anchor = iso cell (i=20,j=28) -> map px ((j-i)*16,(i+j)*8) = (128,384)
-> surface (800,448). Real offsets LA (12,-18), RA (-85,-56), TR
(-17,3) give union cols [715,866), rows [277,504). Draw order TR, LA,
RA is a documented choice (MP's COF priority is not staged).

## Honest mode labels

- Normal draw = NORMAL 256-COLOR BLIT: index copy, skip 0, no shading.
- Blend draw = PL2 INDEXED blend50 (8-bit LUT [src*256+dst], the
  UNIT_ASSETS.md override_trans_lvl convention) + palette LUT.
  Claimed: exact LUT use. NOT claimed: that blend50 equals arithmetic
  50% RGB mixing (measured mean |delta| 2.27 channel units on real
  data — characterization only).

## Pins (FNV-1a; derive via -DSPRITE_PINS_UNVERIFIED)

town index a700482d (cross-lane) | LA canvas 620c57d4 | RA 751e805d |
TR e5d297ff | unit 0ffbc399 (4672 opaque px) | composite index
1394edfe | composite RGB f8ec7a71 | town_mp_normal.ppm 613393f6 |
blend index 037974a3 | blend RGB fd142fed | crop normal 1a22e55b |
crop blend50 fef2c62f || authored: sprite 11c61822 | composite
4b19a402 | RGB ec7f0a3e | blend 66dc482e

## Evidence (build/glm2-sprite-over-map/, gitignored)

run-001: gcc+clang binaries/logs, town_mp_normal.ppm (1616x968),
unit_crop_{normal,blend50}.ppm (320x320) + crop_{normal,blend50}.png
(the mummy visibly standing on the town; blend variant ghosted).
rerun: second gcc run, all 3 PPMs byte-identical (cmp). run-san:
ASan+UBSan clean, both tiers. sandbox: real assets copied from the
sweep staging with cp --reflink=always (source READ-ONLY; no game
bytes tracked).

## Reproduce

    cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
      tests/glm_wave2/sprite_over_map_test.c runtime/src/map_compose.c \
      runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
      runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
      runtime/src/dc6.c
    ./out                       # authored tier: PASS (21555 checks)
    ./out REAL <outdir> <sandbox>/townE1.ds1 <sandbox>/ACT1_pal.dat \
      <sandbox>/ACT1_Pal.PL2 <sandbox>/{floor,fence,objects,trees}.dt1 \
      <sandbox>/mp/{MPLA,MPRA,MPTR}LITNUHTH.DC6   # smoke: OK

## Honesty notes

- The unit is 3 of MP's >= 9 components (HD/LG/LH/RH/SH not staged):
  "unit sprite" = the real LA/RA/TR composite, not a full COF
  composite (that is unitcomp.c's job, DCC-side). dir 0/frame 0 is
  arbitrary but pinned; 8x13 frames exist. The blend delta is
  measured on ONE act palette; no cross-act claim.
