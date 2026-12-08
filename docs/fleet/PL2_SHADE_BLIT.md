# PL2_SHADE_BLIT — real PL2 light tables over the composed town (wave 44)
Owner: glm2-pl2-shade-blit. The shading tier on TOP of the composed map
surface: REAL ACT1 Pal.PL2 light-level LUTs blitted over the REAL
townE1 compose, verified per-pixel against direct table lookups.
Production sources READ-ONLY; blits live in the test (promotion to
runtime/ = PROPOSAL).

## Pipeline

    townE1.ds1 + 4 TOWN DT1s --d2r_map_compose_multi--> indexed town
    ACT1 Pal.PL2 --d2pal--> light LUTs (32 x 256 @ 0x400) + base palette
        shade_blit_normal/transparent  (out = `lut[level][src]`)
        blend_blit total/skip0         (out = table[src*256 + dst])
        d2r_palette_apply(base) -> RGB32 -> PPM + FNV per level

## Contracts (asserted in tests/glm_wave2/pl2_shade_blit_test.c)

- NORMAL blend (total LUT): dst = `lut[level][src]` for EVERY byte incl.
  index 0 — the d2r_palette_apply contract; no transparency.
  TRANSPARENT blend (sprite-draw policy): src==0 leaves dst untouched.
- Shaded-palette commutation: apply(pal_shaded, town) ==
  apply(base, shade_blit(town)), pal_shaded.c[j] = base.c[lut[j]] —
  exhaustive, authored AND real town.
- INDEXED blends 25/50/75: out = table[src*256 + dst] from the REAL
  256x256 tables, both policies (total / skip0). Row=source,
  column=background is the documented d2pal.h layout, verified against
  RAW file bytes with independent offsets; the engine's operand order
  is a binary-side question we do NOT claim.
- Real-file byte-truth (runtime-asserted): 32 light LUTs all distinct;
  LUT 31 == identity; lut[k][0] == 0 for all k; aggregate mapped
  (R+G+B) strictly increases with k (0 = darkest, 31 = full bright);
  blend diagonals (src==dst) are identity for 25/50/75. Per-entry
  monotonicity does NOT hold (18 nearest-index violations across k).

## Acceptance metric (mission)

≥128 probes across ≥5 levels: EXCEEDED — every pixel of the real
composed surface probed per level (1,564,288 index + RGB comparisons),
8 levels {0,3,7,12,19,26,30,31} = 25,028,608 probes, all == direct
lookup. Transparent L12 over a 0x2A sky and blend25/50/75 (skip0,
bg = shaded town) verified exhaustive vs raw PL2 bytes.

## Pin table (FNV-1a 32-bit; gcc == clang; 3 runs byte-identical)

| artifact                        | FNV      | provenance |
|---------------------------------|----------|------------|
| town index surface (all levels) | a700482d | == MAP_COMPOSE/town-palette |
| L31 RGB / PPM (identity LUT)    | db0743e9 / fd31c706 | == town_palette |
| L00 idx/rgb/ppm                 | 734fe184 / 3a04e605 / a004c1fa | pin |
| L12 idx/rgb/ppm                 | 0f2b379a / 0d50f749 / a1c1199e | pin |
| transparent L12 over 0x2A       | c41a5a54 | pin |
| blend25/50/75 idx (skip0)       | da91b788 / af3b3b70 / e2826729 | pin |
| authored town L15 rgb           | b2840d7e | pin (L31 d6449ca1 == sibling) |

## Honesty notes

Byte-truth: PL2 table arithmetic, per-pixel equality, FNVs, compose
stats. Pixel-truth vs the ORIGINAL renderer's lighting: NOT claimed.
31=identity (brightest at the TOP index) is a byte-fact of the shipped
ACT1 Pal.PL2. Compose writes 1,342,110 px; 317,215 distinct nonzero
pixels result (staged-DT1 overlap); transparent/skip0 blits write
exactly those. No Blizzard bytes tracked: PPMs + hashes under
build/glm2-pl2-shade-blit/ (gitignored). Build: cc -std=c11 -O0 -g
-Wall -Wextra -Werror -Iruntime/include with the 7-module link set
(test + map_compose/ds1/dt1/tile_blit/raster/palette/d2pal); REAL
<outdir> <ds1> <pal.dat|-> <PL2> <4 DT1s> is the real smoke (SKIPs if
staging absent). `make runtime` unaffected — 32 PASS, 0 FAIL at close.
