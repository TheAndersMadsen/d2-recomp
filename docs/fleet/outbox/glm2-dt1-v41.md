# outbox — glm2-dt1-v41 (wave 44)

FILES:
- runtime/src/dt1.c (v4.1 parse_v41 + RLE block.x fix; 7.6 path untouched)
- runtime/src/dt1_test.c (+4 v4.1 cases incl. real-file regression)
- docs/fleet/DT1_V41.md (format derivation, ≤80 lines)
- docs/fleet/status/glm2-dt1-v41.md
- docs/fleet/outbox/glm2-dt1-v41.md (this file)

VERIFY (commands from repo root; outputs in the report):
1. dt1_test, gcc and clang -Wall -Wextra -Werror: "runtime dt1: PASS"
   (9 case lines; ASan/UBSan clean).
2. Census-harness recount over all 301 unique DT1s from the sweep state:
   {'OK': 301} — the 6 classic files flip FAIL -> OK:
   barracks 34t/18d, gargtrap 1t/1d, Catacombs 22t/16d, Cathedrl 65t/51d,
   Court 76t/44d, Outdoor1 54t/46d; zero v7.6 regressions.
3. Fresh pipeline rerun (d2data, new state forces re-decode):
   python3 tools/asset_sweep_full.py --out-dir
   build/glm2-asset-sweep/run-dt1v41-fresh --state
   build/glm2-asset-sweep/run-dt1v41-fresh/state.json --archives d2data
   -> "swept 7912 files: 7912 OK / 0 FAIL" (was 7904 OK / 8 FAIL), wall
   100.5 s, 345 MB extracted.
4. make poc test runtime -> rc=0; python3 tools/repo_guard.py tree ->
   clean.

NOTES:
- v4.1 has no fields at 0x114/0x118; the fix derives the tile count from
  the pointer-array extent ((data_start - 0x18) / 4) and reads blocks
  through a file-wide offset table with per-block `[u32 len][RLE][3 pad]`.
- Two tile-record sub-variants: current (counts in [9], grid positions)
  and gargtrap legacy (counts in [10], explicit (x,y,idx) records).
- Σ declared block counts exceeds the pool in every multi-tile file
  (exporter shared graphics): pool consumed sequentially, clamped; empty
  tiles are legal (harness: undecoded, verdict OK). Documented in
  DT1_V41.md as an open observation with per-file numbers.
- Latent v7.6 bug fixed en route: RLE decode ignored block.x (iso path
  honored it). Stock files always carry RLE x = 0, so no v7.6 decode
  changes; dt1.h already specified x' = block.x + x.

PROPOSALS (files I do not own):
1. tests/glm_wave2/asset_census_harness.c (run_dt1): decoded < tiles is
   now normal for v4.1 (shared-graphics tail). Consider appending
   "undecoded=%u" to the detail line when tile_count > decoded so the
   sweep state distinguishes it from a silent skip.
2. tools/asset_sweep_full.py: --state defaults into the shared BASE
   state.json, so a rerun after a decoder change reuses stale verdicts
   unless a fresh --state is passed. A "--force-decode FMT" filter (or a
   note in the docstring) would make per-format reruns obvious.
3. docs/research/formats.md §3 (DT1): add a v4.1 pointer to
   docs/fleet/DT1_V41.md next to the v7.6 layout table.

NEXT: pixel-verified spot check of the decoded v4.1 tiles (celview /
PPM render against ACT1 palette — already proven coherent manually for
Cathedrl/Court/Outdoor1/barracks); then the remaining sweep gaps (DS1
v12/v18 truncations, classic PL2 variant) with their lane owners.
