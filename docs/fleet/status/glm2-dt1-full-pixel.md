# status — glm2-dt1-full-pixel (wave 44)

Lane: scale the DT1 pixel tier from its 22-file sample to the WHOLE
census (succeeds glm2-dt1-pixel-tier; its NEXT). 2026-10-08.

## State: DONE (268/268 files PASS, 0 failures)

- Population: all 262 census-OK v7.6 DT1s (state.json verdict-OK
  records, v=7.6 detail, >= 1 tile — all 262 resolved onto the
  build/glm2-asset-sweep/ extract) + the 6 shipped v4.1 tilesets.
- Machinery reused UNMODIFIED: tests/glm_wave2/dt1_pixel_tier_test.py
  is imported, not edited (its select_samples() hardcaps the sample at
  16, so the new driver tests/glm_wave2/dt1_full_pixel_driver.py adds
  only full-coverage iteration + aggregation). Same generated C helper
  (dt1.c + d2pal.c + address_space.c), gcc AND clang at
  -Wall -Wextra -Werror; same SKIP semantics (exit 0 when the extract
  or a compiler is absent).
- Per file, the tier's invariants at fleet scale: gcc == clang decode
  records (per-tile stats, FNVs, canvas bytes, PPM bytes);
  check_invariants (size classes, orientation range, block coords,
  decoded-count coherence, 5x5 subtile-cover permutations); census
  detail agreement (v7.6) and DT1_V41.md shipped counts (v4.1, 252
  tiles / 176 decoded total); ppm_smoke vs the real ACT1 pal.dat.
- Headline: 268 files / 16,944 tiles / 16,836 decoded / 109,152 nonzero
  subtile flags / 8,105 iso25 (== the pixel tier's tree-wide count, all
  clean) / 133,295,082 decoded pixels / 342,760,704 canvas bytes. Fleet
  FNV over the per-file fnv_all words = 00d3ce11, identical across
  reruns; 6.6 s wall.
- Duplicates found (not failures): Kurast/sets.dt1 and
  BigCliff/cliffright.dt1 ship byte-identical (same sha256) from two
  archives each; ACT4/Expansion/specials.dt1 vs expansion/specials.dt1
  differ in sha256 but decode to pixel-identical canvases — byte-diff
  proposed in the outbox.
- No failure was ever observed (the first driver draft had a
  path-stripping bug that failed all 268 uniformly; fixed in the
  driver, nothing data-side). dt1-v41/pixel-tier suites untouched.

## Evidence pointers

- docs/fleet/DT1_PIXEL_TIER.md, section "Full-sweep addendum
  (glm2-dt1-full-pixel)" (APPEND-only edit): fleet aggregate table.
- docs/fleet/outbox/glm2-dt1-full-pixel.md: full 268-row per-file FNV
  table (the regression baseline) + verify transcripts.
- build/glm2-dt1-full-pixel/full-20261008-062428-b16f203e/ (gitignored):
  harness, per-file .bin/.ppm, report.json (aggregates + rows +
  failures); rerun leg full-20261008-062452-9954454e.
- Re-verification (this session, 2026-10-08): fresh run
  full-20261008-081651-03fb3a1c — all 268 rows byte-identical to the
  baseline (tiles/decoded/subtiles/iso25/px/fnv_all/ppm0), fleet fnv
  00d3ce11 again; make poc test runtime rc=0; repo_guard tree clean;
  dt1_pixel_tier_test.py -v OK (6 tests).

## Not done / next

- True pixel correctness vs the original game's renderer still awaits
  the render-lane comparison (unchanged scope from the pixel tier).
- Byte-level diff of the pixel-identical specials.dt1 pair needs an
  owner (census/dedup lane); proposal in the outbox.
- Optional: wire the tier test + this driver into a make evidence
  target (both SKIP cleanly; ~2 s + ~7 s).
