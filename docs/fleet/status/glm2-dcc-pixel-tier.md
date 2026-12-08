# status — glm2-dcc-pixel-tier (wave 44)

Lane: pixel-verify sampled census-OK DCC assets (succeeds
glm2-celview-spotcheck; the census's 679 OK DCCs were decode-tier only).
2026-10-08.

## State: DONE (16 files / 46 directions / 398 frames byte-identical)

- `tests/glm_wave2/dcc_spotcheck_test.py` (new, entire lane): generates a
  C helper into a unique per-run dir under build/glm2-dcc-pixel/, linking
  only dcc.c + d2pal.c + address_space.c; gcc AND clang build clean at
  -Wall -Wextra -Werror and agree byte-for-byte. Decodes every direction
  and frame through the production decoder.
- 16 census-OK DCCs sampled across chars/CLASS/ARMOR families
  (deterministic quotas; both dirs=16 multi-direction files included).
  Structural invariants: direction/frame counts match the header,
  streams_exact=1 everywhere, and a trailing-bit accounting leg (an
  independent rebuild of each direction's bit layout) lands within
  [0, 8) bits of the payload end on all 46 directions — computed by BOTH
  the C helper and a Python walk, agreeing.
- Independent-decoder agreement: every frame of every direction is
  BYTE-IDENTICAL between the shipped C decoder and tools/celview.py's
  Python DCC decoder (full-buffer compare; plus dims/FNV/CLI-idxhash
  agreement and PPM == pure-Python recomposition). No disagreement found
  — nothing to classify.
- Golden case: a minimal DCC (1 dir, 1 frame, 6x6 box, 2x2 cells)
  authored byte-by-byte in the test with expected indices derived BY
  HAND from the format spec before any decoder ran; C (both compilers),
  the Python oracle, and the celview CLI all reproduce those exact bytes.
- Determinism: identical stdout/pixels across reruns and compilers.

## Evidence pointers

- docs/fleet/DCC_SPOTCHECK.md (method, sample table, golden story,
  honesty notes, reproduce)
- build/glm2-dcc-pixel/spotcheck-<uniq>/ (gitignored: harness, bins,
  PPMs, report.json — hashes/dimensions/invariants only)

## Not done / next

- The 663 unsampled census-OK DCCs are the same proof by extension; a
  full-sweep run (all 679, ~2 min at current cost) is the natural
  scale-up if the fleet wants exhaustive coverage.
- celview.py equal-cell copy is top-first vs dcc.c bottom-first on
  downward moves (theoretical divergence, never triggered here);
  dcc_test.c covers the overlap cases at the unit tier.
