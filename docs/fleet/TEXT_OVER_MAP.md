# TEXT_OVER_MAP — real text on the real town render (wave 44)
Owner: glm2-text-over-map. Composites the two proven wave-44 halves —
map_compose/town_palette's REAL town frame and font_real_render's REAL
strings × REAL fonts — into TEXT ON MAP PIXELS, verified per pixel.

## Pipeline

    townE1.ds1 + 4 TOWN DT1s --d2r_map_compose_multi--> indexed town
    (1616x968 @ view (-672,-64); pin a700482d)
    ENG string.tbl --d2r_tbl_at--> real strings (recs 3404/3345/777/713)
    font16/24/30/42 .tbl+.DC6 --font_tbl+dc6--> glyphs
        ---> d2r_font_raster_text ONTO a town copy (plus the guest
             DrawTextA body over the d2r arena)
        ---> ACT1 pal.dat/PL2 --d2r_palette_apply--> RGB --> PPM + FNV

## Contracts (asserted in tests/glm_wave2/text_over_map_test.c)

- Text over a map surface == baseline town + each glyph's WHOLE decoded
  DC6 frame top-aligned at the pen, advance = record width, index 0
  transparent (map pixels show THROUGH glyph holes), raster-clipped.
  The test recomposes that expectation by hand (explicit frame decodes
  + its own paint loop) and memcmps the WHOLE 1616x968 surface.
- PPM read-back per glyph: the written index-PPM is reopened; inside
  the glyph-rect union every pixel == the topmost opaque writer
  (PAINTER ORDER — real font cells are wider than the advance, later
  glyphs overwrite earlier ink); outside the union == untouched town.
- MISS rows over map pixels (code 0x100, absent from 256-glyph stock
  fonts): SKIP == miss-deleted composition, STOP == prefix
  composition (font16 × all 4 strings, pixel-exact + FNV).
- Guest DrawTextA (real arena, rect pen→corner, DT_TOP|DT_LEFT) is
  FNV-identical to the font_raster render, rc == header height (16x).

## Pins (FNV-1a-32 index surfaces; gcc == clang)

town baseline a700482d and town RGB db0743e9 (pal.dat == PL2 base) ==
the map-compose/town-palette sibling pins. Authored tier: 1x1 town
18f35459, with "AB" e02a29e0. Placement pins (k_place_pins, pens
(96,128)(704,464)(1184,768)(160,832)): font16 103aa0d3 791b2e0d
b201a190 932b3d35; font24 55b7a461 9b42fa77 7199e43f e68cc427; font30
982085e3 06ef530b 3e6351ec ca8ccd49; font42 b2e026c9 3470c059 0a4eb697
3395999d; font42 L4 edge-clip at (1560,640) 89ee6450. font16 miss
SKIP/STOP pins in k_miss_pins. Showcase frame 97baee6e, RGB 9a72b2d1,
PPM file d0b25d7e. Font frame-decode FNV-1a-64 == FONT_REAL_PAIR.md;
selected records == font_real_render's selection (3404/3345/777/713).

## Real-run facts (build/glm2-text-over-map/run-001)

Real tier 8,780 checks ~3 s; authored tier 44 checks (no staging
needed). Logs + all 18 PPMs byte-identical across gcc/clang and
reruns; ASan+UBSan+leaks clean. The showcase PPM (1616x968, 143 unique
colors): a viewable town with four real game strings over real terrain.

## Honesty

Game bytes (strings/fonts/map/palettes) stay under build/ (reflink
sandboxes, never committed); the RENDERER is ours. Pixel truth =
intra-pipeline (render == hand recomposition from independently
decoded frames, PPM round-trips, read-backs) + cross-lane pins; pixel
truth vs the ORIGINAL renderer is the render-lane comparison — not
claimed. Per-pixel loops are mismatch counters (one CHECK per loop).

## Reproduction

Build exactly the link set in the test header (18 runtime modules) and
run: `./out [authored-ppm-outdir]` for the authored tier; for the REAL
tier `cp --reflink=always` the 4 font pairs, townE1.ds1, the 4 DT1s,
ACT1 pal.dat + Pal.PL2 and the ENG string.tbl under the run's sandbox/
and run `./out REAL <outdir> <ds1> <pal.dat|-> <PL2|-> <string.tbl>
<font-root> <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1>` (SKIPs
when staging is absent; PPMs under build/ only).
