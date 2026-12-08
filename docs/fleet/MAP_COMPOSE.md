# MAP_COMPOSE — DS1 preset + DT1 tile sets → indexed surface (wave 44)
Owner: glm2-map-compose. Composes the landed ds1.c + dt1.c + tile_blit.c
onto raster surfaces — the towns become visible. Neighbors READ-ONLY.

## API (`runtime/include/d2r/map_compose.h`)

    long d2r_map_compose(map, tileset, dst, dst_bytes, opts, stats);
    long d2r_map_compose_multi(map, const d2r_dt1 *const *sets, nsets, ...);
    void d2r_map_compose_opts_init(opts);  const char *errstr(int err);

Returns pixels written or `-D2R_MAP_COMPOSE_ERR_*` (ARG/PITCH/OVERFLOW/
BOUNDS share tile_blit's 1..4 meanings; malformed tile pixel data is the
-5 FORMAT passthrough and stops the walk). No allocation, deterministic
int math; the destination is never cleared. `stats` = considered /
drawn / misses / fills / hidden_skipped.

## Coordinate math (as implemented)

    cell (i, j) = (row i, column j); word grids[y * width + x]
    px = (j - i) * 16          py = (i + j) * 8 + <class y offset>

Draws go through `d2r_tile_blit_tile(dst, bytes, px - view_x,
py - view_y, tile, flip)`: tile_blit's extent shift hangs wall bodies
above their cell anchor automatically. `opts.view_x/view_y` place dst
inside the full-map pixel plane, so a sub-region compose is
byte-identical to full-compose-then-crop without materializing the map
(cells whose ±CULL_PX paint range misses the view are culled).

## Resolution + composition order

- floor stream → lookup (orientation 0, style, sequence); shadow → 13;
  wall stream → `d2r_ds1_orientation(orient word)` (v<7 dirLookup
  folded by the parse). Orientation 15 = ROOF class; 16..19 = WALL;
  >19 = miss (tile_blit's range guard).
- Class order FLOOR → SHADOW → WALL → ROOF; within a class, streams in
  index order, then cells row-major — the deterministic tie-break.
  Later opaque pixels overwrite; index 0 is never written.
- Candidates across tile sets concatenate in set order; the pick is
  `candidate[prop1 % count]` (DS1 prop1 = deterministic rarity
  selector). Zero candidates → `MISS_SKIP` (default) or `MISS_FILL`
  (32x32 cell rect with fill_index; 0 = no-op). Hidden bit (word 31)
  skips that layer instance unless `opts.draw_hidden`; the substitution
  stream is never drawn. Masks: `classes` + `floor_mask`/`wall_mask`,
  0 = all.

## Test matrix (`tests/glm_wave2/map_compose_test.c`, 102,277 checks)

Hand-derived exact bytes (1x1 full-surface); prop1 tie-break; 2x1
y-stagger; wall extent; layer order with deliberate conflict pixels;
hidden bit + draw_hidden; class/stream masks; miss SKIP/FILL/FILL-0;
region == full-then-crop over 4 windows (one fed only by a wall whose
anchor lies outside); determinism + idempotence; per-class offsets; flip;
multi-set candidates; validation + hostile hand-built structs; errstr.
Full-link-set direct build (not the make-runtime per-module wildcard);
gcc+clang `-Wall -Wextra -Werror` + ASan/UBSan clean.

## Real-asset path (evidence under build/ only)

`map_compose_test REAL MAP.DS1 TILES.DT1...` composes a real preset
through up to 16 real tile sets (skips when the build/glm2-asset-sweep/
staging is absent; hashes only in docs): townE1.ds1 (v18 57x41) + TOWN/
{floor,fence,objects,trees}.dt1 (383 tiles): 1616x968 view, 1,342,110
px, drawn=132 miss=9187 hidden=29, double-compose fnv1a=a700482d;
townW1: fnv1a=d757daa3. Misses are honest: the preset names DT1s across
many folders, the smoke stages only four. Next: stage one preset's full
levels.txt DT1 closure (asset-sweep successor) → drawn ~100%; the
dt1-pixel-tier palette work then makes this the first true town render.

## PROPOSALS — render integration (files this lane does not own)

1. Video-driver owner: frame-ready for the iso map view — point
   `d2r_surface.indices` at the driver's 8-bit index buffer (per level
   load or rolling window) and feed the existing palette apply/upload
   path; scrolling is only `view_x/view_y`.
2. Makefile (root-owned): to join the make-runtime aggregate add
   `DEPS_map_compose := runtime/src/{ds1,dt1,tile_blit}.c` beside
   DEPS_unitcomp and move the test to runtime/src/ (not required as
   landed; tests/glm_wave2 convention).
3. DRLG/map owner: an outdoor preset grid wants a stamps-form wrapper
   over compose_multi. tile_blit/dt1/ds1 need zero changes.
