# outbox — glm2-tile-blit (wave 44)

FILES:
- runtime/include/d2r/tile_blit.h — NEW: d2r_tile_blit_err enum, three
  entry points (block / raw-stride / whole-tile) with the implemented
  block→surface geometry contract documented in-header (iso 256-px
  diamond xjump/nbpix tables; RLE (skip,run) + (0,0) row advance;
  index-0 transparency; caller-chosen cell-local flip; orientation
  0..19 range guard, advisory; y_offset wall shift).
- runtime/src/tile_blit.c — NEW: shared pixel walk + three entry
  points. Self-contained (only dt1.h/video_driver.h types — no sibling
  .c symbols, so the fleet per-module wildcard link works unchanged).
  No allocation, deterministic, int math only (64-bit at the edges),
  per-pixel clip at all four edges, raster-style span validation
  (OVERFLOW before BOUNDS), malformed blocks error like the decoder.
- runtime/src/tile_blit_test.c — NEW: 14,354 checks, authored fixtures
  only: hand-exact RLE placement + y_offset shift, transparency incl.
  layering punch-through, flip mirror exactness (hand cells + 100-
  placement sweeps vs an independent two-stage reference model:
  materialize → mirror → clip-copy), every-pixel iso diamond asserts +
  flip value-reversal, all 20 orientations pixel-identical + 5
  out-of-range rejections with untouched-destination asserts, named
  per-edge clipping, stride==surface across 3 pitches + stride arg
  contract, surface validation (NULL / pitch<w / short bytes /
  address overflow / empty surfaces), malformed RLE + short-iso errors
  + error determinism, 3-block wall tile (extent shift, per-block
  equivalence, flip composition), zero-block tile, all-positive-y
  extent regression (shaped after a real orientation-5 tile), double-
  blit determinism, and the 2×2 isometric composition smoke (classic
  (j−i)·16 / (i+j)·8 stagger; interlock with zero overlap proven
  against independent |2c−31|+2|2r−14| ≤ 32 membership arithmetic).
- docs/fleet/TILE_BLIT.md — API, implemented geometry, test matrix,
  real-asset path, map-compose PROPOSALS (≤70 lines).
- docs/fleet/status/glm2-tile-blit.md — this lane's status.
- artifacts (gitignored): build/glm2-tile-blit/ — draft iterations,
  both-compiler + sanitizer + O2 runs, dbg probes, smoke_real_dt1
  (real-asset verifier over the asset-sweep extraction, READ-ONLY).

VERIFY:
- make runtime → all 29 modules PASS, aggregate exit 0. Mine:
  "cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o
  build/tile_blit_test runtime/src/tile_blit_test.c
  runtime/src/tile_blit.c runtime/src/address_space.c
  runtime tile_blit: PASS (14354 checks; RLE/iso fixtures, flips,
  clipping sweeps, stride, determinism, 2x2 iso composition)
  PASS runtime/tile_blit"
  (note: an earlier round showed "FAIL runtime/fp80" from the sibling
  fp80 lane's in-flight draft; it was green again by lane close.)
- Both compilers, direct runs (draft dir): gcc 16.1.1 and clang 22.1.8
  at -std=c11 -O0 -g -Wall -Wextra -Werror, link set tile_blit_test.c +
  tile_blit.c + address_space.c → both print
  "runtime tile_blit: PASS (14354 checks; ...)", exit 0 each.
  gcc -O2 and clang -O1 ASan+UBSan (detect_leaks=1) → identical PASS.
- make poc → exit 0; make test → exit 0 (24 tests OK).
- python3 tools/repo_guard.py tree → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)".
- Real-asset smoke (build/ only, inputs READ-ONLY from
  build/glm2-asset-sweep/files): 268 real DT1s / 0 parse failures;
  16,836 tiles byte-identical between d2r_tile_blit_tile and the
  transparent per-block merge of d2r_dt1_decode_tile (342,760,704
  canvas bytes); 6,285 tiles flip-verified against an independent
  per-cell mirror; 108 zero-extent tiles skipped; 0 tiles where a
  later block's zeros erase an earlier pixel (transparent ==
  overwrite semantics on every stock tile tested).

STATUS: done — tested isometric tile-blit primitive over the landed
dt1 decoder; every extracted real tileset tile byte-verified. Map
composition (DS1 instance iteration, orientation remap, draw order)
is the successor lane; production wiring left untouched.

PROPOSALS:
- None require edits to files this lane doesn't own. For the successor
  map-compose lane (TILE_BLIT.md §PROPOSALS): DS1 bitfield unpack +
  d2r_dt1_tile_find resolution + classic draw order on top of
  d2r_tile_blit_tile; keep tile_blit geometry-only; do NOT add dt1.c/
  raster.c symbol dependencies to tile_blit.c (breaks the per-module
  test link); per-row clip hoisting only if compose-tier profiling
  asks. Findings for dt1-pixel-tier: real tiles never exercise
  erase-overlap, and orientation-5 specials carry sub-32 grid fields
  the decoder intentionally ignores (grid_x/grid_y) — blit matches.

NEXT: map-compose lane (ds1 → tile instances → surfaces) using this
primitive; its first milestone is a 2×2-cell authored-DS1 composition
test reusing this lane's membership-arithmetic reference style.
