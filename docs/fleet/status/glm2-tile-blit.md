# glm2-tile-blit — lane status (wave 44)

Owner: glm2-tile-blit (flash). Isometric tile-blit primitive lane;
`dt1.c` / `ds1.c` / `raster.c` / `palette.c` and their tests read-only;
no git writes, no boot, no Blizzard bytes in tracked files (authored
fixtures only; real DT1s used READ-ONLY from the asset-sweep extraction
under build/).

## Delivered

`runtime/include/d2r/tile_blit.h` + `runtime/src/tile_blit.c` — the
DT1 block→surface primitive: `d2r_tile_blit` (one decoded block onto a
palette-indexed `d2r_surface`), `d2r_tile_blit_stride` (raw-pitch
variant for locked surfaces, raster's final-row bytes contract), and
`d2r_tile_blit_tile` (whole decoded tile with the extent shift).
Geometry mirrors `d2r_dt1_decode_tile` exactly (iso 256-px diamond via
the xjump/nbpix format tables; RLE (skip,run) with (0,0) row advance);
index 0 transparent; caller-chosen flip mirrors within the 32-px block
cell; orientation range-checked 0..19 and otherwise advisory; signed
coords, unsigned extents, per-pixel clipping at all four edges; no
allocation, no globals, deterministic, int math only. Self-contained by
design (no dt1.c/raster.c symbols) so the fleet per-module test link
works unchanged.

`runtime/src/tile_blit_test.c` — 14,354 checks (auto-built by the
Makefile wildcard): hand-exact placements, transparency + layering
punch-through, flip mirror exactness, every-pixel iso diamond asserts,
orientation identity/rejection, named per-edge clipping plus 100-
placement reference sweeps (independent two-stage reference model),
stride equivalence, validation and malformed-input errors, multi-block
wall tile, double-blit determinism, and a 2×2 isometric composition
smoke proven against independent diamond-membership arithmetic.

`docs/fleet/TILE_BLIT.md` — API, implemented geometry, test matrix,
real-asset evidence, map-compose proposals (≤70 lines).

Artifacts: build/glm2-tile-blit/ (draft iterations, both-compiler and
sanitizer runs, dbg probes, smoke_real_dt1 binary; gitignored).

## Verification (2026-10-08)

- gcc 16.1.1 + clang 22.1.8, `-std=c11 -O0 -g -Wall -Wextra -Werror`:
  "runtime tile_blit: PASS (14354 checks ...)" both; gcc -O2 and
  clang -O1 ASan+UBSan (detect_leaks=1) identical PASS.
- `make runtime`: 29/29 modules PASS incl. tile_blit (aggregate exit 0).
- `make poc` exit 0; `make test` exit 0 (24 tests OK).
- `python3 tools/repo_guard.py tree` → clean (0 violations).
- Real-asset smoke (read-only over build/glm2-asset-sweep): 268 DT1
  files / 0 bad; 16,836 tiles byte-identical vs the per-block decode
  merge (342,760,704 canvas bytes); 6,285 tiles flip-verified vs an
  independent mirror; 108 zero-extent tiles skipped; full-tile decode
  never shows later-block erase on stock files (transparent ==
  overwrite semantics on everything tested).

## Findings

- The decode-to-blit mismatch class that matters is the extent shift:
  `d2r_dt1_tile_block_extent` seeds min at the FIRST block's y, so
  all-positive tiles (real orientation-5 specials, e.g. cottages.dt1
  tile 4) must shift by -16, not 0. Caught by the real-file smoke,
  fixed, and pinned with an authored regression test shaped like the
  real tile.
- DT1/DS1 carry no flip bit; flips are a renderer choice. Orientation
  is metadata (draw order), never pixel geometry — the blit enforces
  the 0..19 range as a caller-contract guard only.

## Status

done — tested ground/wall blit primitive over the landed dt1 decoder,
validated byte-identical on every tile of the extracted real tilesets.
Map composition (DS1 instance iteration, draw order) = successor lane
(proposals in TILE_BLIT.md).
