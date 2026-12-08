# glm2-pl2-shade-blit — lane status (wave 44)

Owner: glm2-pl2-shade-blit (flash). REAL PL2 shade tables (light
levels) over the composed town surface; map_compose/ds1/dt1/
tile_blit/raster/palette/d2pal and all other production sources
read-only; no git writes, no boot, no Blizzard bytes in tracked files
(PPMs under build/ only). Successor context: town-palette-check
(palette tier) and pl2-ds1-variants (PL2 format) — this lane is the
shading tier.

## Delivered

`tests/glm_wave2/pl2_shade_blit_test.c` — the lane's blit
implementations + verification: shade_blit_normal (total LUT),
shade_blit_transparent (src==0 keeps dst), blend_blit_total /
blend_blit_skip0 (out = PL2 256x256 blend table[src*256 + dst]),
shade_palette (fold LUT into a palette). Authored tier (80,332
checks): 443,175-byte authored PL2 fixture (31=identity, 0=black
light LUTs; closed-form blend tables with diagonal identity) over the
composed 2x2 town — exhaustive per-pixel equality vs table bytes AND
independent closed-form oracles; shaded-palette commutation
apply(pal_shaded, t) == apply(base, shade_blit(t)) byte-exact; FNV
pins; determinism. REAL tier (opt-in, honest SKIP): real townE1
compose (index FNV a700482d == map_compose/town_palette), real ACT1
Pal.PL2; runtime-asserted real-byte facts (32 distinct light LUTs,
LUT 31 identity, lut[k][0]==0, aggregate (R+G+B) strictly increasing
in k, blend diagonals identity, blend API rows == raw offsets for all
256 rows x 3 tables); 8 light levels x 3,128,576 probes = 25,028,608
per-pixel checks, all == direct table lookup; transparent + blend25/
50/75 exhaustive vs raw bytes; PPMs + FNVs per level.

`docs/fleet/PL2_SHADE_BLIT.md` — pipeline, contracts, pin table,
honesty notes, reproduction.

## Verification (2026-10-08, build/glm2-pl2-shade-blit/{run-001..003,run-san})

gcc 16.1.1 + clang 22.1.8 (aarch64), `-std=c11 -O0 -g -Wall -Wextra
-Werror -Iruntime/include`, link set = test + map_compose.c + ds1.c +
dt1.c + tile_blit.c + raster.c + palette.c + d2pal.c:

```text
pl2_shade_blit: PASS (80332 checks)   [identical both compilers]
pl2_shade_blit smoke: OK              [run-001 gcc (discovery),
                                       run-002 gcc, run-003 clang
                                       (pin-enforced); all FNVs equal;
                                       PPMs byte-identical x3 (cmp)]
smoke total probes: 25028608 across 8 levels (>=128 x >=5 required)
smoke level 31: idx=a700482d rgb=db0743e9 ppm=fd31c706  (cross-lane)
```

Sanitizers (run-san, both compilers, `-O1 -fsanitize=address,undefined
-fno-sanitize-recover=all`, detect_leaks=1): PASS (80332 checks) each;
REAL smoke under ASan/UBSan: OK.

Real evidence: sandbox staged via `cp --reflink=always` from
build/glm2-asset-sweep (READ-ONLY). Compose: 1616x968, 1,342,110 px,
drawn=132 miss=9187 hidden=29 — exactly the sibling pins. Town has
317,215 distinct nonzero pixels (of 1,342,110 writes); transparent/
skip0 blits write exactly those. L31 == plain apply (identity LUT):
RGB/PPM FNVs byte-match town_palette's db0743e9/fd31c706.

Aggregates at close: `make poc test runtime` exit 0 (32 PASS rows,
0 FAIL), `python3 tools/repo_guard.py tree` → clean (0 violations).

## Status

done — real PL2 shade tables applied to the real composed town with
per-pixel proof at 8 light levels, normal + transparent + 25/50/75
blends implemented and honestly labeled, FNV-pinned and ×2/×3-stable
across gcc and clang. No production file touched.
