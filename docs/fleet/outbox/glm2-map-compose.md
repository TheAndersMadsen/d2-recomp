# glm2-map-compose — outbox (wave 44)

## FILES

- `runtime/src/map_compose.c` — new; DS1 preset + DT1 tile sets →
  indexed-surface composition. Per-cell (orientation, style, sequence)
  lookup across multiple tile sets, deterministic prop1 % candidates
  pick, isometric placement ((j−i)·16, (i+j)·8 + per-class y offset)
  via d2r_tile_blit_tile, class order FLOOR → SHADOW → WALL → ROOF
  (orientation 15 = ROOF), hidden-bit skip, pixel-space view window
  with exact cell culling, MISS_SKIP/MISS_FILL fallback, class/stream
  masks. No allocation, house error enums, deterministic.
- `runtime/include/d2r/map_compose.h` — new; API + full contract
  documentation (geometry, order semantics, view/clip, error codes).
- `tests/glm_wave2/map_compose_test.c` — new; 102,277 authored-fixture
  checks: exact hand-derived surface bytes, prop1 tie-break, y-stagger,
  wall extent, layer-order conflicts, hidden bit, masks, miss policies,
  region == full-then-crop (4 windows incl. wall overhang),
  determinism/idempotence, offsets, flip, multi-set, validation +
  hostile structs, errstr; opt-in REAL smoke over build/ staging.
- `docs/fleet/MAP_COMPOSE.md` — new; API, coordinate math, order
  semantics, test matrix, real-asset path, proposals (80 lines).
- `docs/fleet/status/glm2-map-compose.md` — new; lane status.
- `docs/fleet/outbox/glm2-map-compose.md` — this file.

Read-only inputs, unchanged: ds1.c/.h, dt1.c/.h, tile_blit.c/.h,
raster.c/.h, palette.c, Makefile.

## VERIFY

`build/glm2-map-compose/run-001`, gcc 16.1.1 + clang 22.1.8 (aarch64);
`-std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include`, link =
test + `runtime/src/map_compose.c` + `runtime/src/ds1.c` +
`runtime/src/dt1.c` + `runtime/src/tile_blit.c`:

```text
gcc compile exit 0 / clang compile exit 0
runtime map_compose: PASS (102277 checks)   [identical both compilers]
```

Sanitizers (`build/glm2-map-compose/run-san`, both compilers, `-O1
-fsanitize=address,undefined -fno-sanitize-recover=all`,
`ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`): PASS
(102277 checks) each.

Real-file smoke (staging READ-ONLY, hashes only):

```text
smoke ds1 .../ACT1/TOWN/townE1.ds1: 57691 B, v18 57x41 walls=2 floors=1
  dt1 floor.dt1 1008003 B 144 tiles | fence.dt1 423367 B 31 tiles
  dt1 objects.dt1 661515 B 91 tiles | trees.dt1 511673 B 117 tiles
smoke compose: 1616x968 at view (-672,-64): 1342110 px written,
  drawn=132 miss=9187 hidden=29
smoke determinism: OK fnv1a=a700482d      (townW1: fnv1a=d757daa3)
map_compose smoke: OK
```

Aggregates at close: `make poc` exit 0; `make test` exit 0; `make
runtime` exit 0 (29 PASS rows, 0 FAIL); `python3 tools/repo_guard.py
tree` → `repo_guard: clean — no Blizzard binaries/assets tracked
(0 violations)`.

Note: per the wave-44 lane-test convention this test lives at
tests/glm_wave2/map_compose_test.c and compiles directly with the
four-module link set; `make runtime` builds only runtime/src/*_test.c
per module and is unaffected (map_compose.c lands with no
runtime/src/map_compose_test.c, so the shared build never touches it).

## STATUS

done — the map composition primitive is landed and tested; DS1 layer
bitfields → DT1 lookup → ordered tile_blit draws at iso coordinates
works on authored fixtures and real act-1 town bytes; all owned files
delivered; no production file touched.

## PROPOSALS

1. Makefile (root-owned): add
   `DEPS_map_compose := runtime/src/ds1.c runtime/src/dt1.c
   runtime/src/tile_blit.c` beside DEPS_unitcomp and move the test to
   `runtime/src/map_compose_test.c` if this lane should join the
   `make runtime` aggregate. Not required for the lane as landed.
2. Video driver (driver owner): surface map_compose to the video path
   by pointing a d2r_surface at the driver's 8-bit index buffer and
   feeding the existing palette apply/upload chain; scrolling needs
   only opts.view_x/view_y (see docs/fleet/MAP_COMPOSE.md §PROPOSALS).
3. DRLG/map owner: a stamps-grid form over d2r_map_compose_multi for
   outdoor concatenation (levels.txt DS1 stamps) — defer until that
   lane exists.
4. Asset-sweep successor: stage the full DT1 closure of one town
   preset (levels.txt/lvlprest.txt resolution) so the smoke's
   drawn/miss ratio approaches 100% on real bytes.

## NEXT

Real-tier follow-up: resolve a town preset's DT1 list from the staged
tree (budget-capped), re-run the smoke with the full tile-set closure,
and hand the composed act-1 town surface to the dt1-pixel-tier lane for
palette-verified spot checks — that is the first genuine town render
evidence.
