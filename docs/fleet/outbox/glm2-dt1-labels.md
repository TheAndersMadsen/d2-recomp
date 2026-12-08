# outbox — glm2-dt1-labels (wave 44)

FILES:
- runtime/include/d2r/dt1.h (grid_x/grid_y comment fix, comments only)
- runtime/src/dt1.c (matching comment at the v7.6 block-header parse,
  comments only)
- tests/glm_wave2/asset_census_harness.c (run_dt1 appends
  `undecoded=%u` when tiles > decoded; doc-comment updated — edited per
  brief since run_dt1's detail string is built here)
- tools/asset_sweep_full.py (label note: ~33 zero-tile 1.14b sniffed dt1
  OKs — docstring paragraph + fixed caveat line in generated sweep.md)
- docs/fleet/DT1_PIXEL_TIER.md (one-line cross-ref: comment fix landed)
- docs/fleet/status/glm2-dt1-labels.md
- docs/fleet/outbox/glm2-dt1-labels.md (this file)

VERIFY:
- make poc test runtime -> rc=0 (tail in report)
- python3 tests/glm_wave2/dt1_pixel_tier_test.py -> OK (SKIPs intact)
- python3 tools/repo_guard.py tree -> clean
- harness rebuilt gcc/clang -Wall -Wextra -Werror, --self-test PASS;
  real file barracks.dt1 -> `v=4.1 tiles=34 decoded=18/34 undecoded=16`
- python3 tools/asset_census.py --self-test-only -> PASS (census gate)

NOTES:
- The harness detail change is suffix-only; every known consumer parses
  the `v=.. tiles=.. decoded=x/y` prefix (match/search), verified by
  reading dt1_pixel_tier_test.py, dt1_full_pixel_driver.py.
- No census/comparator values changed anywhere: label + comments only.

PROPOSALS (files I do not own):
1. build/glm2-asset-sweep/state.json (sweep owner): existing dt1 records
   predate the `undecoded=` label; a re-decode with a fresh --state
   regenerates them — worth one resume run before the next doc cites it.
2. tools/asset_census.py: its detail examples in the module docstring
   mention the dt1 format; could mirror the undecoded suffix note.

NEXT: nothing blocking; render-lane DT1 pixel comparison remains the top
DT1 follow-up (per DT1_PIXEL_TIER.md honesty notes).
