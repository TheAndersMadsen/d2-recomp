# status — glm2-dt1-labels (wave 44)

Lane: apply the documentation/labeling proposals left by glm2-dt1-pixel-tier,
glm2-dt1-v41 and glm2-asset-sweep-full. 2026-10-08.

## State: DONE (three proposals applied; suites green)

- **dt1.h/dt1.c comment fix** (pixel-tier proposal): the dt1.h block-struct
  comment claimed grid_x/grid_y are "always 32x32 in stock files"; the
  pixel-tier census proved v7.6 block-header bytes 6-7 hold 32x32 only on
  some tiles — iso floors carry 0..4 subtile coords there (bytes 4-5 zero).
  dt1.h now states the real semantics and dt1.c carries the matching note at
  the block-header parse. Comment-only; no decode behavior touched.
- **census harness undecoded label** (v41 proposal): `run_dt1` now appends
  `undecoded=%u` to the detail string when tiles > decoded, so
  shared-graphics tails (v4.1 pool clamp, empty v7.6 tiles, e.g. town.dt1
  156/157) are visible in sweep state instead of looking like silent skips.
  Counts unchanged; suffix only, prefix-compatible with every consumer
  (dt1_pixel_tier_test DETAIL_RE uses match/search on the `v=..tiles=..
  decoded=x/y` prefix). Edited tests/glm_wave2/asset_census_harness.c per
  brief ("edit whichever owns it" — the detail string is built there).
- **sweep tool label note** (asset-sweep-full proposal): the ~33 zero-tile
  1.14b blocks sniffed OK as dt1 are labeled in tools/asset_sweep_full.py —
  docstring note (scoping them vs the 295 dt1 OKs) and a fixed caveat line
  in every generated sweep.md after the per-format table. No computed
  census values added.
- docs/fleet/DT1_PIXEL_TIER.md: the "comment fix proposed" honesty note now
  cross-refs this lane as landed.

## Evidence pointers

- docs/fleet/DT1_PIXEL_TIER.md (source of the grid-bytes finding),
  docs/fleet/DT1_V41.md + docs/fleet/outbox/glm2-dt1-v41.md (source of the
  undecoded proposal), docs/fleet/ASSET_SWEEP_FULL.md (zero-tile sniffing).
- Verify: make poc test runtime; python3 tests/glm_wave2/dt1_pixel_tier_test.py;
  python3 tools/repo_guard.py tree; harness self-test + a real
  tiles>decoded file (barracks.dt1) showing the appended label.

## Not done / next

- The 301 dt1 census records in build/glm2-asset-sweep/state.json predate
  the label; a re-decode run (fresh --state) regenerates details with
  `undecoded=` — left to the sweep owner to avoid state churn.
- glm2-dt1-v41's other proposals (sweep --force-decode filter; formats.md
  v4.1 pointer) still open with their owners.
