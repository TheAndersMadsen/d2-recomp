# outbox — glm2-palette-real (wave 44)

FILES:
- tests/glm_wave2/palette_real_test.py (embedded C harness + stdlib
  unittest; authored tier never skips, real tier SKIPs with message
  when build/glm2-asset-sweep/files is absent; PALETTE_REAL_SWEEP_DIR
  override; unique run dirs under build/glm2-palette-real/run-*)
- docs/fleet/PALETTE_REAL.md (70-line evidence tier: per-family table,
  findings, method/honesty, reproduce)
- docs/fleet/status/glm2-palette-real.md (lane status)
- docs/fleet/outbox/glm2-palette-real.md (this file)

HEADLINE: 36/36 real palettes loaded (19 DAT + 17 PL2) through the
SHIPPED, unmodified d2pal.c/palette.c; 17/17 DAT-vs-PL2 families
color-identical after decode (byte orders corroborated); classic
loading\Pal.PL2 parses 12-shift with the 13th index NULL; apply-FNV
deterministic across reruns and compilers; truncation floors clean;
suite 10/10.

VERIFY (repo root, real output in the final report):
- python3 tests/glm_wave2/palette_real_test.py -v -> 10 tests OK
- PALETTE_REAL_SWEEP_DIR=/nonexistent ... -> real tier skipped (6) with
  message, authored tier still 4/4 OK
- gcc/clang -Wall -Wextra -Werror clean; ASan/UBSan clean on
  probe/apply/neg over real files
- make poc test runtime -> exit 0, 27 "PASS runtime/" lines
- python3 tools/repo_guard.py tree -> clean

NOTES:
- No Blizzard bytes in tracked files: hashes (sha256-12 in docs),
  counts, FNVs only; palette bytes stay in the read-only gitignored
  sweep extraction. Production decoders compiled, never edited.
- The sweep's frozen state.json predates the classic-PL2 fix (its
  run-001 record for loading\Pal.PL2 still says FAIL); the 17/17 here
  is the post-fix decode evidence through the same shipped d2pal.c.
- Honest scope: decode tier + structural invariants + LUT-apply
  determinism. NOT pixel-verified rendering (tile/render lanes).

PROPOSALS (files I do not own):
1. runtime/include/d2r/d2pal.h (d2pal owner): expose the classic size
   (442,916) / text-color count (12 vs 13) as constants or a pl2 field
   so callers need not derive the variant from len. Same ask as the
   pl2-ds1-variants outbox; unchanged by this lane.
2. docs/fleet/ASSET_SWEEP_FULL.md owner (if the sweep lane re-runs):
   after a rerun with the fixed decoders, state.json's loading FAIL
   row will flip to OK on resume; no action needed from this lane.

NEXT: hand the 17 matched families to the pixel tiers (dt1-pixel-tier /
celview) as spot-check candidates; menu2 (81 distinct colors) and
STATIC (34) are the most discriminating palette targets for render
diffs.
