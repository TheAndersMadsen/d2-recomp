# TOWN_PALETTE_CHECK — first true town render evidence (wave 44)
Owner: glm2-town-palette-check. The palette tier on TOP of the composed
map surface: DS1+DT1 → map_compose (indexed) → d2r_palette_apply (RGB)
→ PPM; production sources READ-ONLY.

## Pipeline

    townE1.ds1 + 4 TOWN DT1s --d2r_map_compose_multi--> indexed surface
    (tile_blit painter order; index 0 never written)      │
    ACT1 pal.dat / Pal.PL2 --d2pal--> d2r_palette (AABBGGRR)
        └--- d2r_palette_apply (pure LUT) <---┘  └-> RGB32 -> PPM+FNV

## Contracts (asserted in tests/glm_wave2/town_palette_check_test.c)

- Transparency lives UPSTREAM of the palette: compose/tile_blit never
  write index 0, so untouched pixels keep their pre-filled background
  byte to the end. `d2r_palette_apply(_row/_rect)` is a PURE LUT —
  out = pal.c[in] for every index INCLUDING 0; no alpha keying here.
  Asserted both ways: zero background → untouched px == c[0]; 0x2A
  pre-fill → untouched px == c[0x2A], FNV distinct from pin.
- Commutativity that HOLDS: apply is pointwise, so compose-then-apply
  == per-tile-apply-then-RGB-compose, byte-exact. Each of the 16
  fixture draws is blitted alone, LUT-mapped, painted onto an RGB
  canvas (seeded c[0]) in compose's painter order (FLOOR → SHADOW →
  WALL → ROOF, streams in index order, cells row-major); the result
  == whole-surface apply and the write sum == compose's 50.
- Path independence: whole-buffer apply == per-row apply_row ==
  hand-chunked splits == apply_rect on tight and padded pitches (rect
  clamps; untouched dst keeps sentinel 0xAAAAAAAA). Authored 2x2 town
  (map_compose_test encoders): 16 draws, 50 px, layer conflicts,
  prop1 tie-break; full-pipeline determinism.

## Pin table (FNV-1a 32-bit; gcc == clang, deterministic)

| artifact                        | FNV      | where |
|---------------------------------|----------|-------|
| authored town, index surface    | a7cf1189 | test pin |
| authored town, RGB (auth. pal)  | d6449ca1 | test pin |
| authored town 0x2A bg, index    | 48b5eb6d | test pin |
| authored town 0x2A bg, RGB      | 85611011 | test pin |
| townE1 1616x968, index surface  | a700482d | == MAP_COMPOSE.md pin |
| townE1 RGB via ACT1 pal.dat     | db0743e9 | smoke print   |
| townE1 PPM file (both palettes) | fd31c706 | smoke print   |

## Real smoke (build/glm2-town-palette/run-001 gcc, run-002 clang)

townE1.ds1 (57691 B, v18 57x41) + TOWN/{floor,fence,objects,trees}.dt1
(144+31+91+117 = 383 tiles) → 1616x968 at view (-672,-64): 1,342,110
px, drawn=132 miss=9187 hidden=29 — exactly the sibling lane's numbers.
ACT1 pal.dat + Pal.PL2 applied over the whole surface; double-apply
byte-identical; PPMs written (run-001 == run-002 byte-identical across
compilers). The PPM is a sparse but real town: 142 unique colors,
classic D2 terrain browns — misses are the staged-DT1 fraction, not
pipeline loss (MAP_COMPOSE.md).
Cross-format finding (pinned): ACT1 pal.dat (256 x B,G,R) and the
Pal.PL2 base (256 x R,G,B,00) agree entry for entry — the two
independent d2pal parsers produce the identical palette and renders.

## Honesty notes

- This proves OUR pipeline's determinism and internal consistency
  (compose↔apply commutativity, cross-compiler byte-identical PPMs,
  cross-lane index-FNV agreement with map-compose). Pixel truth vs the
  ORIGINAL renderer is the render-lane comparison — not claimed here.
  No Blizzard bytes tracked: PPMs + hashes under build/ (gitignored).

## Reproduction

    cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o /tmp/tp \
      tests/glm_wave2/town_palette_check_test.c runtime/src/map_compose.c \
      runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
      runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
    /tmp/tp    # authored tier; REAL <outdir> <ds1> <pal.dat|-> <pl2|->
               # <dt1...> is the smoke (SKIPs if staging absent; see test
               # header for the full staging command)

Per the wave-44 lane-test convention the test lives under
tests/glm_wave2/ (direct full-link builds); `make runtime` is
unaffected — 30 PASS, 0 FAIL at close.

