# status — glm2-dt1-pixel-tier (wave 44)

Lane: pixel-verify DT1 tile assets (succeeds glm2-dt1-v41; the sweep's
301 OK DT1s were decode-tier only). 2026-10-08.

## State: DONE (goldens exact; 6 v4.1 + 16 v7.6 samples PASS)

- `tests/glm_wave2/dt1_pixel_tier_test.py` (new, entire lane): generates
  a C helper into a unique per-run dir under build/glm2-dt1-pixel/,
  linking only dt1.c + d2pal.c + address_space.c; gcc AND clang build
  clean at -Wall -Wextra -Werror. Decodes every tile through the
  production decoder into extent-sized index canvases.
- Golden cases (hand-derived before any decoder ran): authored minimal
  v7.6 DT1 (809 B, 2 tiles: RLE pairs + (0,0) scanline advance + one
  32x15 isometric diamond from the spec's xjump/nbpix) and authored
  minimal v4.1 DT1 (204 B, 1 tile, 4 grid-placed blocks, 3x0xEE
  inter-block padding, out-of-line flag tables). The shipped decoder
  reproduces the hand canvases byte-exactly under both compilers; PPM ==
  Python recomposition; 0xEE never leaks into pixels.
- Real files: all 6 shipped v4.1 tilesets (tile/decoded counts match
  DT1_V41.md exactly) + 16 deterministic sweep-OK v7.6 samples. Per-tile
  invariants: size classes (width 0 or multiple of 32, height <= 0,
  orientation in [0,19], extent/block coords in range); subtile-count
  coherence (v4.1 blocks <= cols x rows; iso floors' 25-block 5x5
  subtile cover a permutation — 8,105 such tiles probed tree-wide, 0
  violations); decoded-count == sweep census detail on every file.
- Determinism: per-tile FNV-1a + pixel counts + allbin bytes + PPM bytes
  identical across reruns and gcc/clang; 11,811,232 pixels decoded.
- Render smoke: every real file's selected tile palette-applied with the
  real ACT1 pal.dat via d2pal -> PPM under the gitignored run dir;
  payload == Python recomposition of the helper's .bin indices + palette
  bytes (rgb FNV recorded per file).
- Robustness: authored fixtures truncated at EVERY byte offset + every
  byte x 8 single-bit garbles through parse + guarded decode — exit 0.
- Skip semantics proven: DT1_PIXEL_EVIDENCE=/nonexistent -> tests 03/04
  skip with reasons, goldens still exact, suite OK (skipped=2).

## Evidence pointers

- docs/fleet/DT1_PIXEL_TIER.md (method, 22-file sample table, honesty
  notes, reproduce)
- build/glm2-dt1-pixel/pixel-20261008-060342-1945b832/ (gitignored:
  harness, allbins, 42 PPMs, report.json — hashes/counts only)

## Not done / next

- True pixel correctness vs the original game's renderer awaits the
  render-lane comparison (structural + determinism + hand-golden only).
- The remaining 244 sweep-OK v7.6 tilesets are the same proof by
  extension; a full sweep is ~1 min at current per-file cost.
- dt1.h says block grid_x/grid_y are "always 32x32 in stock files"; on
  iso floors those bytes hold 0..4 subtile coords (fields unused by the
  decode) — comment fix proposed to the dt1.c/dt1.h owner.
