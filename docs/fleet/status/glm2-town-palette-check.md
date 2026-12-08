# glm2-town-palette-check — lane status (wave 44)

Owner: glm2-town-palette-check (flash). Palette tier over the composed
map surface; map_compose/ds1/dt1/tile_blit/raster/palette/d2pal and all
other production sources read-only; no git writes, no boot, no Blizzard
bytes in tracked files (PPMs under build/ only).

## Delivered

`tests/glm_wave2/town_palette_check_test.c` — the indexed→RGB render
pipeline end to end on a REAL map: authored 2x2 town fixture (6-tile
DT1 via the map_compose_test byte-exact encoder, v18 DS1 stream layout;
16 draws, 50 px, layer-order conflicts, prop1 tie-break) composed with
`d2r_map_compose`, an authored deterministic palette applied with
`d2r_palette_apply`. Matrix (1,753 checks): FNV-pinned index and RGB
surfaces (a7cf1189 / d6449ca1; 0x2A-background variants 48b5eb6d /
85611011); pure-LUT contract incl. index 0 (no alpha keying — stated,
asserted both ways); apply path independence (whole == row == chunked
== rect, tight + padded pitch, rect clamping with sentinel); the exact
commutativity guarantee — compose-then-apply == per-tile-apply-then-
RGB-compose byte-exact over all 16 draws in painter order, write sum
== compose's; full-pipeline determinism. Opt-in REAL smoke: townE1
compose pinned to the sibling lane (index FNV a700482d, drawn=132
miss=9187 hidden=29), real ACT1 pal.dat + Pal.PL2 applied (double-apply
identical, strided pointwise proof, rect == whole), viewable P6 PPMs
under build/glm2-town-palette/<run>/, honest SKIP when staging absent.

`docs/fleet/TOWN_PALETTE_CHECK.md` — pipeline diagram, contracts, pin
table, honesty notes, reproduction commands.

## Verification (2026-10-08, build/glm2-town-palette/{run-001,run-002,run-san})

gcc 16.1.1 + clang 22.1.8 (aarch64), `-std=c11 -O0 -g -Wall -Wextra
-Werror -Iruntime/include`, link set = test + map_compose.c + ds1.c +
dt1.c + tile_blit.c + raster.c + palette.c + d2pal.c:

```text
town_palette_check: PASS (1753 checks)         [identical both compilers]
```

Sanitizers (run-san, both compilers, `-O1 -fsanitize=address,undefined
-fno-sanitize-recover=all`, detect_leaks=1): PASS (1753 checks) each;
REAL smoke under ASan/UBSan: OK.

Real smoke (staging READ-ONLY, hashes only): townE1.ds1 + 4 real ACT1
TOWN DT1s (383 tiles) → 1616x968, 1,342,110 px, drawn=132 miss=9187
hidden=29, index fnv1a=a700482d — exactly MAP_COMPOSE.md's pin. ACT1
pal.dat / Pal.PL2 → RGB fnv1a=db0743e9, PPM file fnv1a=fd31c706;
run-001 (gcc) == run-002 (clang) byte-identical PPMs.

Cross-format finding: ACT1 pal.dat (256 x B,G,R) and Pal.PL2 base
(256 x R,G,B,00) agree entry for entry — the two d2pal parsers
produce the identical palette and byte-identical renders.

Aggregates at close: `make poc` exit 0, `make test` exit 0, `make
runtime` exit 0 (30 PASS rows, 0 FAIL), `python3 tools/repo_guard.py
tree` → clean (0 violations).

## Status

done — first true town render evidence: real act-1 town bytes composed
to an indexed surface, real ACT1 palettes applied through the landed
palette stack, viewable PPM + FNV evidence under build/, contracts
pinned in the tracked test. No production file touched.
