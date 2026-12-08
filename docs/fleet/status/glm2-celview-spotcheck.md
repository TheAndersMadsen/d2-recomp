# status — glm2-celview-spotcheck (wave 44)

Lane: pixel-verify sampled census-OK DC6 assets (next evidence tier after
docs/fleet/ASSET_CENSUS.md). 2026-10-08.

## State: DONE (spot-check protocol live, 14/300 frames PASS)

- `tools/celview.py` already existed at lane start (the pure-Python oracle
  named in runtime/src/dc6_test.c) — NOT touched, per brief. The lane is
  implemented entirely in test-owned code.
- `tests/glm_wave2/celview_spotcheck_test.py`: generates a C helper into a
  unique per-run dir under build/glm2-celview/, linking only
  dc6.c + d2pal.c + address_space.c; gcc AND clang build clean at
  -Wall -Wextra -Werror and agree byte-for-byte.
- 14 census-OK DC6s sampled across font/item/monster/UI families (deterministic
  quotas from the census OK list; case-variant path resolution). 300 frames
  verified: npix==w*h, transparency accounting closes via an independent RLE
  walk (zeros == w*h - opaque + literal-0s, eol==h, leftover==0), palette
  roundtrip identical, FNV-1a stable across reruns/compilers and equal to
  tools/celview.py (import + CLI), PPM bytes equal a pure-Python recomposition.
- Golden case: authored 7x5 DC6 with hand-computed indices (literals in the
  test, not round-tripped) decodes to exact PPM bytes under both compilers.

## Evidence pointers

- docs/fleet/CELVIEW_SPOTCHECK.md (method, sample table, honesty notes)
- build/glm2-celview/spotcheck-<uniq>/ (gitignored: harness, PPMs,
  report.json with hashes/dimensions/invariants only)

## Not done / next

- DCC pixel spot-checks (celview.py has a DCC decoder; the census's 679 OK
  DCCs are unverified at the pixel tier) — natural follow-on.
- Human-visual leg: PPMs are on disk; a PNG conversion via
  `tools/celview.py ppm2png` would let a human eyeball the samples.
