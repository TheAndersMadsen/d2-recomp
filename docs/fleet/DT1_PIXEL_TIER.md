# DT1 pixel tier — pixel evidence for tile assets

Lane: wave 44 `glm2-dt1-pixel-tier`. The sweep (ASSET_SWEEP_FULL.md) proved all 301 unique DT1s DECODE;
DT1_V41.md fixed the 6 classic files; dt1_test.c covers hand-encoded fixtures at unit scale. This lane
adds the pixel tier, mirroring what celview did for DC6/DCC (DCC_SPOTCHECK.md): read-only over `priv/**`,
the sweep extract and the production decoders; artifacts under gitignored `build/glm2-dt1-pixel/`.
DT1 has NO Python oracle in celview.py — the dual implementation IS this lane: a Python DT1 encoder vs
the shipped C decoder, with hand-derived expectations.
## Method

1. `tests/glm_wave2/dt1_pixel_tier_test.py` generates a C helper (per-run dir) linking ONLY
   `runtime/src/{dt1,d2pal,address_space}.c`; gcc AND clang build clean at `-Wall -Wextra -Werror`.
   `tiles` mode decodes EVERY tile into an extent-sized index canvas (w x (max_y-min_y),
   y_offset=-min_y, like the census callers), prints per-tile stats + per-canvas FNV-1a, appends all
   canvases to `<out>.allbin`, and writes the selected tile as `.bin` + palette-applied P6 `.ppm`.
2. Goldens (hand-derived, honestly scoped): two minimal DT1s authored byte-by-byte from formats.md
   §DT1 (+ DT1_V41.md); expected canvases derived BY HAND before any decoder ran. v7.6 (809 B, 2
   tiles): RLE (skip,run) pairs, (0,0) as the subtile scanline advance, unwritten pixels staying 0x00,
   plus one isometric block (the fixed 32x15 diamond; xjump/nbpix from the spec, hand-computed running
   sums 0,4,12,...,252). v4.1 (204 B, 1 tile, 4 blocks): classic 28-byte header, block pool
   `[u32 1][u32 unknown][u32 count][offsets]`, grid placement x=32*(j%cols), y=-32*(j/cols)-32, 3x0xEE
   inter-block padding, out-of-line flag tables (0x07 asserted). Asserted: `.bin`/`.allbin` == hand
   canvases, FNVs equal, PPM == Python recomposition, both compilers, 0xEE never leaks into pixels.
3. Real files: the 6 shipped v4.1 tilesets + 16 sampled sweep-OK v7.6 tilesets (deterministic: one per
   tileset dir, sorted, cap 16; the ~33 zero-tile sniffed 1.14b blocks excluded — `v=<garbage>
   tiles=0`). Per tile: size classes (width 0 placeholder or multiple of 32, height <= 0, orientation
   in [0,19], extent/block-x/y in range); subtile-count coherence (v4.1: blocks <= cols x rows; iso
   floors: 25 blocks covering the 5x5 subtile grid exactly once — 8,105 probed tree-wide, 0 bad);
   decoded-count == sweep census detail per file; v4.1 counts match DT1_V41.md; FNVs stable across
   reruns + compilers.
4. Render smoke: every real file's selected tile palette-applied with the real ACT1 pal.dat -> PPM;
   payload must equal the Python recomposition of the helper's `.bin` indices with the palette bytes
   (cross-checks d2pal per file); rgb FNV recorded. Robustness: `sweep` mode truncates each authored
   fixture at EVERY byte offset and single-bit garbles every byte x 8 masks through `d2r_dt1_parse` +
   guarded decode — exit 0, clean errors; skips are SKIP, never FAIL (`DT1_PIXEL_EVIDENCE` overrides).

## Sample table (run pixel-20261008-060342-1945b832, gcc+clang, 1.7 s)

iso25 = tiles whose 25-block 5x5 subtile cover was verified (v4.1 blocks are all RLE); ppm0 = rgb FNV
of the palette-applied first tile. All 22 PASS every invariant; 11,811,232 decoded pixels total.

| ver | file | tiles | dec | iso25 | px | fnv_all | ppm0 |
|---|---|---|---|---|---|---|---|
| 4.1 | tiles/ACT1/BARRACKS/barracks.dt1 | 34 | 18 | - | 451380 | 23e80994 | b4574e25 |
| 4.1 | tiles/ACT1/BARRACKS/gargtrap.dt1 | 1 | 1 | - | 8189 | 3ad14a52 | 4867c9a9 |
| 4.1 | tiles/ACT1/CATACOMB/Catacombs.dt1 | 22 | 16 | - | 377246 | 427e73f5 | 0ee407ad |
| 4.1 | tiles/ACT1/CATHEDRL/Cathedrl.dt1 | 65 | 51 | - | 1039430 | c3de7154 | 25d82915 |
| 4.1 | tiles/ACT1/COURT/Court.dt1 | 76 | 44 | - | 1006704 | a3a89ea7 | e5f26c55 |
| 4.1 | tiles/ACT1/OUTDOORS/Outdoor1.dt1 | 54 | 46 | - | 347641 | de0d53c6 | df136795 |
| 7.6 | tiles/ACT1/BARRACKS/barset.dt1 | 17 | 17 | 0 | 179712 | 38887247 | cd0ae539 |
| 7.6 | tiles/ACT1/CATACOMB/andariel.dt1 | 54 | 54 | 36 | 405972 | f15a7a77 | b3e8cb41 |
| 7.6 | tiles/ACT1/CATHEDRL/alter.dt1 | 36 | 36 | 25 | 233412 | a9c20c8f | 7850346d |
| 7.6 | tiles/ACT1/CAVES/cave.dt1 | 212 | 212 | 196 | 1309221 | e5f57430 | e8c599dd |
| 7.6 | tiles/ACT1/COURT/archwall.dt1 | 31 | 31 | 0 | 332366 | 572b8094 | f14fd269 |
| 7.6 | tiles/ACT1/Graveyard/graveyrd.dt1 | 104 | 104 | 17 | 596853 | 003d5bb2 | 5ee30c0d |
| 7.6 | tiles/ACT1/Monastry/facade.dt1 | 60 | 60 | 5 | 1388354 | 4ee9c4bf | f42f1cc5 |
| 7.6 | tiles/ACT1/OUTDOORS/blank.dt1 | 2 | 2 | 2 | 12800 | 765ba5c5 | d16459c5 |
| 7.6 | tiles/ACT1/Outdoors/cliff1.dt1 | 13 | 13 | 0 | 399458 | debbfdde | 1ffe941d |
| 7.6 | tiles/ACT1/TOWN/fence.dt1 | 31 | 31 | 0 | 330823 | 655d12b4 | 3f2ffedd |
| 7.6 | tiles/ACT1/crypt/basewall.dt1 | 26 | 26 | 0 | 313707 | bf6c1e3b | 222cacc9 |
| 7.6 | tiles/ACT1/tristram/town.dt1 | 157 | 156 | 59 | 1292579 | a85031d3 | 05bda909 |
| 7.6 | tiles/ACT2/Arcane/sanctuary.dt1 | 81 | 81 | 28 | 430335 | 90e364ff | ad9ab80d |
| 7.6 | tiles/ACT2/BigCliff/cliffleft.dt1 | 104 | 104 | 104 | 665600 | 32a92929 | 7523ce6d |
| 7.6 | tiles/ACT2/Maggot/den.dt1 | 69 | 69 | 0 | 567850 | af2ea967 | 5adcd1cd |
| 7.6 | tiles/ACT2/Outdoors/bone.dt1 | 19 | 19 | 19 | 121600 | 97ae8fa4 | 8efb7034 |

## Honesty notes

- Structural + determinism + hand-golden evidence; true pixel correctness vs the game's renderer
  awaits the render-lane comparison. Shared-misreading risk (encoder and dt1.c wrong the same way)
  mitigated by pre-decoder hand arithmetic from formats.md. Census-OK inputs only; no game bytes in
  git. town.dt1 decodes 156/157 (one zero-block placeholder), matching the census.
- v7.6 block-header bytes 6-7 (dt1.c grid_x/grid_y) hold (32,32) only on some tiles; on iso floors
  they hold 0..4 subtile coords (bytes 4-5 zero). Unused by the decode; the comment-only dt1.h/dt1.c
  fix landed (glm2-dt1-labels — docs/fleet/status/glm2-dt1-labels.md).
  v4.1 keeps its shared-graphics clamps (empty tiles keep block_count 0).

## Reproduce

    python3 tests/glm_wave2/dt1_pixel_tier_test.py -v   # needs the sweep extract; else SKIP
    DT1_PIXEL_EVIDENCE=/nonexistent ... # -> tests 03/04 skip, goldens still exact

## Full-sweep addendum (glm2-dt1-full-pixel)

APPEND note from the follow-on lane (wave 44 glm2-dt1-full-pixel,
2026-10-08): the sample table above scaled to the WHOLE census.
`tests/glm_wave2/dt1_full_pixel_driver.py` drives the UNMODIFIED
machinery of this file over all 262 census-OK v7.6 tilesets + the 6
shipped v4.1 files (run full-20261008-062428-b16f203e, gcc+clang,
6.6 s): gcc == clang decode records on 268/268 files (per-tile stats,
FNVs, canvas bytes, PPM bytes), census-detail agreement 268/268,
v4.1 counts == DT1_V41.md, subtile-cover permutations 8,105/8,105
clean (== the count in this file's method), PPM == Python recomposition
with the real ACT1 pal.dat per file, and a full rerun reproduces every
row. Headline (totals; per-file FNV table in
docs/fleet/outbox/glm2-dt1-full-pixel.md):

| ver | files | tiles | dec | subtiles(nz) | iso25 | px | canvas B |
|---|---|---|---|---|---|---|---|
| 4.1 | 6 | 252 | 176 | 1323 | - | 3230590 | 4478976 |
| 7.6 | 262 | 16692 | 16660 | 107829 | 8105 | 130064492 | 338281728 |
| all | 268 | 16944 | 16836 | 109152 | 8105 | 133295082 | 342760704 |

Fleet FNV-1a over the 268 per-file `fnv_all` words (run order) =
`00d3ce11`, rerun-stable. 265 distinct fnv_all among 268 files: two
cross-archive byte-identical duplicates (Kurast/sets.dt1,
BigCliff/cliffright.dt1, same sha256) and one byte-DIFFERENT pair that
decodes pixel-identical (tiles/ACT4/Expansion/specials.dt1 vs
tiles/expansion/specials.dt1). Reproduce:
`python3 tests/glm_wave2/dt1_full_pixel_driver.py` (SKIPs cleanly
without the sweep extract; per-file report under
build/glm2-dt1-full-pixel/full-*, gitignored).
