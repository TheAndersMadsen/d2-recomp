# outbox — glm2-dt1-pixel-tier (wave 44)

FILES:
- tests/glm_wave2/dt1_pixel_tier_test.py (new; entire lane — test-owned
  code embedding the generated C helper + the authored golden fixtures)
- docs/fleet/DT1_PIXEL_TIER.md (new; 80 lines)
- docs/fleet/status/glm2-dt1-pixel-tier.md (new)
- docs/fleet/outbox/glm2-dt1-pixel-tier.md (this file)

No files outside the OWNED list were touched: runtime/src/dt1.c,
runtime/include/d2r/dt1.h and d2pal.* READ-ONLY (helper links the shipped
sources); tools/celview.py untouched (DT1 has no Python oracle there);
real DT1s/palette under build/glm2-asset-sweep/ READ-ONLY. All decode
artifacts (allbins, .bin, 42 PPMs, report.json, harness) live in the
gitignored run dir build/glm2-dt1-pixel/pixel-<uniq>/; tracked docs carry
hashes, counts, dimensions and verdicts only.

VERIFY (repo root; real outputs):
1. python3 tests/glm_wave2/dt1_pixel_tier_test.py -v
   -> Ran 6 tests in 1.692s — OK
   -> "dt1 pixel-tier: 6 v4.1 + 16 v7.6 samples PASS, goldens exact
      (real ACT1 pal.dat), artifacts in
      build/glm2-dt1-pixel/pixel-20261008-060342-1945b832"
   Goldens: authored v7.6 (809 B) + v4.1 (204 B) decode byte-exact to the
   hand-derived canvases (canvas 64x32 RLE+iso; 64x64 v4.1 grid, flags
   0x07) under gcc AND clang; PPM == Python recomposition.
2. Real-file headline: 6/6 v4.1 (barracks 18/34, gargtrap 1/1,
   Catacombs 16/22, Cathedrl 51/65, Court 44/76, Outdoor1 46/54 — all
   match DT1_V41.md) + 16 v7.6 samples (>= 12 required), 0 crashes, 0
   decode errors; per-tile invariants PASS (size classes, v4.1
   cols x rows coherence, 5x5 subtile permutation, census detail match);
   FNV-1a per canvas + per file recorded (e.g. Cathedrl c3de7154,
   cave e5f57430; full table in DT1_PIXEL_TIER.md). 11,811,232 px.
3. Determinism: reruns + clang identical (decode records, allbin, PPM
   bytes); PPM payload == .bin indices + pal.dat recomposed in Python.
4. Robustness: v76 sweep 809 B -> 810 cuts + 6,472 garbles, 6,060 clean
   parses, 11,996 clean tile decodes, exit 0; v41 sweep 204 B -> 205
   cuts + 1,632 garbles, exit 0 (both compilers).
5. DT1_PIXEL_EVIDENCE=/nonexistent ... -v
   -> Ran 6 tests — OK (skipped=2), tests 03/04 skip with reasons
   (SKIP semantics proven).
6. make poc test runtime -> exit 0; "runtime dt1: PASS" among 29
   "PASS runtime/" lines (dt1_test.c untouched and green).
7. python3 tools/repo_guard.py tree
   -> "repo_guard: clean — no Blizzard binaries/assets tracked
      (0 violations)"

STATUS: done — DT1 assets moved from decode-tier to pixel-tier evidence:
hand-derived goldens exact under both compilers, 22 real tilesets
(6 v4.1 + 16 v7.6) invariant-checked with recorded FNVs, palette-applied
PPMs machine-checked, determinism across reruns/compilers, truncation +
garble sweeps clean.

PROPOSALS:
- dt1.h / dt1.c (owner glm2-dt1-v41, read-only to me): the comment "grid_x,
  grid_y — always 32x32 in stock files" is not true as stated. Empirically
  the 20-byte block header's bytes 4-5 are zero and bytes 6-7 (which dt1.c
  exposes as grid_x/grid_y) hold 32,32 on many wall blocks but 0..4 subtile
  cell coords on iso floor blocks (5x5 cover verified on 8,105 tiles).
  Fields are unused by the decode — comment-only fix suggested.
- asset_sweep_full.py owner: the 295 dt1 OK verdicts include ~33 unnamed
  1.14b patch blocks with v=<garbage> tiles=0 (sniffer false positives);
  consider a `tiles>=1` note in the census detail or verdict label.

NEXT: render-lane comparison for true pixel correctness, or scale the same
harness to all 262 v7.6 tilesets (~1 min) if exhaustive coverage is wanted.
