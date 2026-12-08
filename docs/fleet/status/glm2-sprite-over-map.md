# glm2-sprite-over-map — lane status (wave 44)

Owner: glm2-sprite-over-map (flash). Unit-sprite tier over the composed
town render; map_compose/ds1/dt1/tile_blit/raster/palette/d2pal/dc6 and
all other production sources read-only; no git writes, no boot, no
Blizzard bytes in tracked files (PPMs under build/ only).

## Delivered

`tests/glm_wave2/sprite_over_map_test.c` — composites REAL DC6 unit
sprite frames over the REAL composed town through the landed render
stack. Authored tier (21,555 checks, deterministic, no game bytes):
byte-exact DC6 fixture encoder (dc6_test wire layout), 9x7 sprite with
18 opaque pixels decoded through `d2r_dc6_decode_frame`, placed by the
documented bottom-left rule (cols [ax+ox, ax+ox+w), rows
[ay-oy-h, ay-oy)) onto the 2x2 town fixture of town_palette_check
(index pin a7cf1189 carries over): exact composite bytes at two anchors
(one top-clipped row, clipped pixel proven never to land), transparency
(sprite 0 never touches the town byte), pure-LUT RGB proof over every
pixel, FNV pins; authored 443,175-byte PL2 with blend50 LUT — the
oracle is the fixture buffer read back, never a formula — blend exact
on all 18 pixels, characterized (not claimed) vs the 50% RGB mix;
determinism + hostile args. REAL tier (opt-in, pins asserted):
townE1.ds1 + 4 TOWN DT1s pinned to map-compose's a700482d (1342110 px,
drawn=132 miss=9187 hidden=29); three real MP-token monster component
frames (LA 54x120 / RA 75x99 / TR 49x168, dir 0 frame 0, real offsets)
decoded and stacked into a 151x227 unit canvas (4672 opaque px) via
`d2r_raster_blit`, blitted over the town, ACT1 pal.dat applied; 70
probe locations checked in memory (untouched / opaque / transparent /
bbox-outside) plus strided whole-surface LUT proof; PL2 blend50 variant
proven LUT-exact on the same pixels; three P6 PPMs written AND read
back (all 1,564,288 file pixels equal memory); 11 real FNV pins.

`docs/fleet/SPRITE_OVER_MAP.md` — pipeline, placement rule, honest
mode labels, pin table, evidence map, reproduce commands.
`docs/fleet/status/glm2-sprite-over-map.md` — this file.
`docs/fleet/outbox/glm2-sprite-over-map.md` — the report.

Read-only inputs, unchanged: map_compose.c/.h, ds1.c, dt1.c,
tile_blit.c, raster.c, palette.c, d2pal.c, dc6.c, video_driver.h,
Makefile. Evidence tree: build/glm2-sprite-over-map/ (gitignored).

## Verification highlights

gcc 16.1.1 + clang 22.1.8 (aarch64), -std=c11 -O0 -g -Wall -Wextra
-Werror: authored tier PASS (21555 checks) both compilers; REAL smoke
OK both compilers, identical FNVs. Rerun: all 3 PPMs byte-identical
(cmp). ASan+UBSan+detect_leaks clean on both tiers. Visual check: the
greater-mummy composite stands on the town in run-001/crop_normal.png;
blend50 variant ghosted in crop_blend50.png.
