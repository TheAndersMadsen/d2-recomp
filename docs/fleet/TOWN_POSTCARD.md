# TOWN_POSTCARD — ONE composed frame: map + shade + sprite + text +
# panels (wave 44 integration gate)
Owner: glm2-town-postcard. Composes the four landed wave-44
composition lanes into a single REAL frame and proves the painter
order per-pixel. Upstream module sets READ-ONLY.

## Painter order (stated lane policy)

    1. map    d2r_map_compose_multi townE1.ds1 + 4 DT1s ->
              1616x968 @ view (-672,-64); the world, drawn first
    2. shade  whole-surface ACT1 Pal.PL2 LUT, total (L12) — world
              light before actors (sprite/panel shading NOT claimed)
    3. sprite MP unit (TR,LA,RA) skip-0 at (715,277), unshaded
    4. text   4 real string.tbl records + an occlusion placement
              via font_raster (+ the guest DrawTextA body)
    5. panels menupanel f0 @(748,436) + ctrlpnl7 f0 @(40,824),
              skip-0 LAST — UI is topmost

Text sits UNDER panels by policy: the in-game ESC menu is modal and
covers the field; the occlusion placement (length-4 record at
(760,430) under the menupanel's top edge) makes that observable
(175 px would differ if text drew after panels). Placements are
LANE POLICY constants, not game-layout claims.

## Contracts (asserted in tests/glm_wave2/town_postcard_test.c)

- Final frame == sequential hand recomposition in the documented
  order: whole 1616x968 memcmp; the hand path RE-DECODES every
  layer and paints with its own loops; order flips must NOT
  reproduce it (panels-before-text 175 px, shade-after-sprite
  4,296 px differ).
- >= 16 probe pixels per layer read back from the final PPM: 8
  classes x 64 = 512 (map/sprite/text/panel topmost-writer +
  sprite/text/panel holes + text-under-panel), layer-canvas wants.
- Stage FNVs S0..S5 + RGB + PPM; interlocks: town a700482d, town
  RGB db0743e9, shade-L12 0f2b379a, MP 620c57d4/751e805d/e5d297ff,
  unit 0ffbc399, panels 82c5ff85/b369fdbc, font16 frames
  6bf39c0a0a9010ff (FNV-1a-64), tbl 5391 + selection
  3404/3345/777/713, sibling text pins; DrawTextA == font_raster x5.
- pl2 identity trick: LUT31 == identity (raw-byte asserted), so
  shade(L31) == plain town and pipeline(L31) == no-shade, bytes.

## Pins (FNV-1a 32; gcc == clang; rerun-stable)

S2 512ae3c8 | S3 4e298781 | S4 bb7d78d1 | S5 (THE frame) 1833b91b |
RGB f9b5bd55 | PPM 9ef40a1a | L31 a090e16e / bcf8c4cd ||
authored: index 819704c7 | RGB 0f022c89.

## Evidence (build/glm2-town-postcard/, gitignored)

run-001 gcc / run-002 clang / run-003 rerun / run-004 final: logs
identical mod paths; town_postcard_L{12,31}.ppm byte-identical
across all runs + in-process rerun memcmp == 0; run-san ASan+UBSan
+leaks clean, PPM == the O0 run. Authored 369 / REAL 1158 checks.
Viewable PNGs alongside the PPMs.

## Honesty

Pixel truth is INTRA-PIPELINE (final == hand-compose of
independently decoded layers, PPM round-trips, probe read-backs) +
cross-lane pin interlocks — NOT vs the original renderer. Shade
scope, panel placement, text pens and the occlusion pen are lane
policy; the L1 TBL record is '_' (8 ink px), so the occlusion
uses the length-4 record. Build + usage: the test header
(18-module link set); `./out <outdir>` is always-on; `./out REAL
<outdir> <ds1> <pal.dat> <PL2> <4 DT1s> <LA> <RA> <TR> <menupanel>
<ctrlpnl7> <string.tbl> <font-root>` SKIPs without the staging.
