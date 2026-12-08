# glm2-map-compose — lane status (wave 44)

Owner: glm2-map-compose (flash). DS1+DT1 map-composition lane;
`ds1.c` / `dt1.c` / `tile_blit.c` / `raster.c` and all other production
sources read-only; no git writes, no boot, no Blizzard bytes in tracked
files (authored fixtures only).

## Delivered

`runtime/src/map_compose.c` + `runtime/include/d2r/map_compose.h` — the
map composition primitive: a parsed DS1 preset plus one or more parsed
DT1 tile sets resolved per cell (`d2r_dt1_tile_find` by orientation,
style, sequence; prop1 % candidates as the deterministic variant pick)
and drawn through `d2r_tile_blit_tile` at the isometric coordinates
((j−i)·16, (i+j)·8 + per-class y offset). Class order
FLOOR → SHADOW → WALL → ROOF (a wall-layer instance resolving to
orientation 15 becomes ROOF and draws last), streams in index order,
cells row-major. Hidden bit (word 31) skips the layer instance unless
`draw_hidden`. Pixel-space view window (`view_x/view_y`) makes a
sub-region compose byte-identical to full-compose-then-crop without
materializing the map; conservative ±4096 px cell culling. Miss
policies: SKIP (default) or FILL (32x32 cell rect, fill_index). Masks:
classes bitfield + per-stream masks (0 = all). House error enums; no
allocation beyond the caller's surface; deterministic; hostile
hand-built structs (NULL grids/tiles) degrade to skips, never UB.

`tests/glm_wave2/map_compose_test.c` — 102,277 checks over authored
fixtures (6-tile DT1 via the dt1_test byte-exact encoder, v18 DS1 grids
via the ds1_test stream layout): hand-derived exact surface bytes,
prop1 tie-break, y-stagger, wall extent, layer-order conflict pixels,
hidden bit, masks, miss policies, region == full-then-crop over 4
windows (incl. a wall-overhang crop), determinism + idempotence,
per-class offsets, flip, multi-set candidates, validation + hostile
structs, errstr. Opt-in real-file smoke: `map_compose_test REAL ...`.

`docs/fleet/MAP_COMPOSE.md` — API, coordinate math, order semantics,
test matrix, real-asset path, render-integration proposals (80 lines).

## Verification (2026-10-08, build/glm2-map-compose/run-001 + run-san)

gcc 16.1.1 + clang 22.1.8 (aarch64), `-std=c11 -O0 -g -Wall -Wextra
-Werror -Iruntime/include`, link set = test + map_compose.c + ds1.c +
dt1.c + tile_blit.c:

```text
runtime map_compose: PASS (102277 checks)     [identical both compilers]
```

Sanitizers (run-san, both compilers, `-O1 -fsanitize=address,undefined
-fno-sanitize-recover=all`, `detect_leaks=1`): PASS (102277 checks).

Real-file smoke (staging present, READ-ONLY): townE1.ds1 (v18 57x41) +
4 real ACT1/TOWN DT1s (383 tiles) → 1616x968 compose, 1,342,110 px,
drawn=132 miss=9187 hidden=29, deterministic double-compose
(fnv1a=a700482d); townW1.ds1 → fnv1a=d757daa3. Hashes only; no game
bytes tracked.

Aggregates at close: `make poc` exit 0, `make test` exit 0, `make
runtime` exit 0 (29 PASS rows, 0 FAIL), `python3 tools/repo_guard.py
tree` → clean (0 violations).

## Findings

- The composition needed zero changes to the four neighbors — ds1.c's
  already-folded orientation lookup, dt1.c's find, and tile_blit's
  extent-shifted blits compose exactly as documented in their headers
  and TILE_BLIT.md §PROPOSALS.
- Real town presets exercise the hidden bit (29-41 instances per view)
  and reference far more DT1s than any one folder stages — drawn/miss
  stats in the smoke quantify the staged fraction honestly.
- Wave-44 lane-test convention applies: this test lives under
  tests/glm_wave2/ and is compiled directly with the four-module link
  set; `make runtime` is unaffected and stayed green throughout.

## Status

done — tested, deterministic map composition over the landed
ds1/dt1/tile_blit/raster stack; all owned files delivered; no
production file touched.
