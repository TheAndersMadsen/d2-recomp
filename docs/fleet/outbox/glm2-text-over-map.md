# glm2-text-over-map — outbox (wave 44)

## FILES

- `tests/glm_wave2/text_over_map_test.c` — new; the first TEXT-ON-MAP
  evidence. Authored tier (44 checks, always runs): 1x1 DS1/DT1 town
  through real map_compose + two-glyph authored font; "AB" at a pen
  with 6 opaque glyph pixels over map ink and 1 transparent pixel over
  map ink (map shows through); miss SKIP == asis, STOP == prefix;
  whole-surface memcmp vs a hand recomposition; PPM round-trip; pins
  18f35459/e02a29e0. REAL tier (opt-in, SKIP without staging; 8,780
  checks, ~3 s): real townE1 render pinned to map-compose (a700482d,
  1342110 px, drawn 132 / miss 9187 / hidden 29); ENG string.tbl
  selection pinned to font-real-render (records 3404/3345/777/713);
  all four real font pairs pinned to FONT_REAL_PAIR frame FNVs; 16
  string placements (4 fonts × 4 strings) each verified by
  whole-surface memcmp vs hand recomposition, PPM write + read-back,
  per-pixel painter-order glyph checks (writer map — real cells
  overlap), outside-union == untouched town, and placement FNV pins;
  16 DrawTextA draws FNV-identical to font_raster with rc == header
  height; 8 font16 miss rows (SKIP/STOP) pixel-exact vs deleted/prefix
  composes with FNV pins; font42 edge-clip placement; showcase frame
  with all four strings palette-applied (pure-LUT read-back, ACT1
  pal.dat == PL2 base pins). gcc == clang == ASan/UBSan clean.
- `docs/fleet/TEXT_OVER_MAP.md` — new; 70 lines, pipeline, contracts,
  pin table, real-run facts, honesty, reproduction.
- `docs/fleet/status/glm2-text-over-map.md` — new; lane status.
- `docs/fleet/outbox/glm2-text-over-map.md` — this file.

Read-only inputs, unchanged: map_compose/ds1/dt1/tile_blit/raster/
palette/d2pal/tbl/font_tbl/dc6/font_raster/address_space/
user32_text_adapters/user32shim/winshim/dispatch/cpu/pe_image, the
Makefile, and every other lane's staging tree (real bytes copied into
build/glm2-text-over-map/run-001/sandbox/ via cp --reflink=always).

## VERIFY

build/glm2-text-over-map/run-001 (gcc 16.1.1 + clang 22.1.8, aarch64;
`-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, 18-module
link set per the test header):

```text
$ text_over_map_gcc sandbox/authored && text_over_map_clang ...
text_over_map: authored tier pinned (map+text FNV e02a29e0,
  baseline 18f35459, transparent-over-ink fact)
text_over_map: PASS (44 checks)                    [both compilers]

$ text_over_map_gcc REAL out_gcc <sandbox paths...>   (see doc)
real sel L=1 record=3404 vlen=1 (pin OK)   ... L=2 3345, L=3 777, L=4 713
real font font16 hdrH=10 cell=14x16 frames_fnv=6bf39c0a0a9010ff (pin OK)
real place font=font16 L=1 pen=(96,128) w=9 h=16 fnv=103aa0d3 ...
real drawtext font=font16 L=1 rc=10 fnv=103aa0d3 (== font_raster)
real miss font=font16 L=3 variant=skip cells=2 fnv=e13e110e (pin OK)
real clip font=font42 L=4 pen=(1560,640) fnv=89ee6450 ...
real showcase index_fnv=97baee6e rgb_fnv=9a72b2d1 ppm_fnv=d0b25d7e ...
text_over_map smoke: OK (8780 checks)
```

gcc/clang logs identical; out_gcc/ == out_clang/ byte-identical
(diff -r); rerun identical; ASan+UBSan+leaks clean both tiers, log
identical to the O0 run. Aggregates at close: `make poc` exit 0;
`make test` exit 0 (24 tests OK); `make runtime` exit 0 (54 PASS,
0 FAIL); `python3 tools/repo_guard.py tree` → clean (0 violations).
No game bytes tracked: PPMs/hashes under build/ (gitignored).

## STATUS

done — ≥4 real strings (4 records × 4 fonts = 16 placements + clip +
showcase) rendered over REAL map pixels through the full text stack
(string TBL → font TBL → DC6 glyphs → font_raster → DrawTextA body),
per-pixel verified at known pens, FNV-pinned, stable across reruns,
compilers and sanitizers. Labeled honestly: pixel-truth is
intra-pipeline + cross-lane pins, not vs the original renderer.

## PROPOSALS

1. video-driver owner: the showcase surface (town_text_act1.ppm) is
   frame-ready end-to-end evidence for the compose+text path; pointing
   d2r_surface.indices at the driver's 8-bit buffer would put it on
   screen (extends TOWN_PALETTE_CHECK PROPOSALS 2).
2. user32-text owner: DrawTextA-with-context is proven over a real
   composed frame here; wiring `d2r_register_user32_text` after
   `d2r_register_user32()` remains their call (their PROPOSAL, now
   with on-map evidence).
3. menu/lane successor: placements are fixed pens; a text-layout
   successor could add multi-line DrawTextA (DT_WORDBREAK is currently
   documented-unsupported) over map panels — new module, none touched.

## NEXT

Eyeball build/glm2-text-over-map/run-001/out_gcc/town_text_act1.ppm;
then either hand the composed+texted surface to the video-driver lane
(PROPOSALS 1) or stage the full town DT1 closure (MAP_COMPOSE PROPOSALS
4) so drawn/miss approaches 100% before re-pinning the showcase.
