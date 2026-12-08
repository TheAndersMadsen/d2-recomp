# outbox — glm2-font-raster-miss-fallback (wave 44, bench #52)

FILES:
- runtime/src/font_raster.c — additive: MISS_FALLBACK (game miss
  semantics: miss -> font record 31 by RECORD ORDER, its advance width
  byte, continue; unusable record 31 degrades that miss to SKIP-like).
  glyph_usable() factored out of resolve(); measure() mirrors render().
  MISS_SKIP/STOP code paths untouched (landed contracts).
- runtime/include/d2r/font_raster.h — additive: enum value
  D2R_FONT_RASTER_MISS_FALLBACK + D2R_FONT_RASTER_MISS_FALLBACK_RECORD
  (31u) + contract paragraphs. NOTE: header not in the brief's owned
  list; the enum is required for any caller to opt in and the owner
  lane is terminal (root-routed fix) — disclosed here for the roster.
- tests/glm_wave2/font_raster_test.c — additive §10 test_miss_fallback
  (self-contained 32-record fixture; 324 new checks; 1305 -> 1629;
  existing 1305 untouched and byte-identical PASS).
- tests/glm_wave2/font_raster_miss_fallback_test.py — new; 5 tests:
  universe 1:1 vs the sweep artifact, dst(skip)==dst(stop) 48/48,
  96/96 miss rows byte-equal via the C MISS_FALLBACK path (gcc AND
  clang harnesses; bar >=16), 168/168 plain rows byte-equal under the
  default policy, per-font fallback advance == record 31 width byte.
  SKIP-not-fail without build/ staging.
- docs/fleet/FONT_RASTER_MISS_FALLBACK.md (70 lines), status file, outbox.

## VERIFY

- gcc + clang `-std=c11 -O0 -g -Wall -Wextra -Werror` direct builds of
  tests/glm_wave2/font_raster_test.c (test + font_raster + font_tbl +
  dc6 + raster): `runtime font_raster: PASS (1629 checks)` — identical
  both compilers; rerun x2 exit 0. ASan/UBSan (-O1,
  -fno-sanitize-recover=all, leak detect): PASS (1629) x2 compilers.
- python3 tests/glm_wave2/font_raster_miss_fallback_test.py -v
  -> Ran 5 tests in ~1.0s — OK (96/96 + 168/168 + invariant 48/48);
  rerun x2 OK; artifact moved away -> OK (skipped=5), restored -> OK.
- make poc test -> exit 0 (Ran 24 tests ... OK)
- make runtime -> exit 0 (all PASS runtime/ rows, no FAIL lines)
- python3 tools/repo_guard.py tree -> `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`
- Shared-file regression (landed lanes linking font_raster.c, gcc
  direct builds, all PASS unchanged): user32_text_adapters 1956,
  multiline_drawtext 207, text_over_map 38, screen_frame authored
  10474, town_postcard authored 369 + REAL smoke 1158,
  postcard_present REAL 16,940,895 checks.

STATUS: done. MISS_FALLBACK matches the original game's miss behavior
byte-for-byte on the full 96-row oracle set (evidence bar was >=16);
SKIP/STOP remain available and unchanged; default policy unchanged;
cross-check rule satisfied against the sweep lane's oracle compose.

PROPOSALS:
1. Roster/ownership: runtime/include/d2r/font_raster.h took a minimal
   additive edit from this lane (see FILES note). Regularize by adding
   the header to this lane's owned set or noting the terminal-owner
   succession in OWNER_INDEX.
2. user32-text successors (user32_text_adapters.c, landed; root-routed):
   production DrawTextA/TextOutA bodies currently render with the
   SKIP default; game-truth rendering wants MISS_FALLBACK (this lane's
   96 oracle rows are the proof). The opts struct is passed per call,
   so the wiring is a one-line change per body + test updates — owner
   decision, since SKIP rows are pinned in its landed suite.
3. docs/fleet/FONT_RASTER.md (owner terminal): its policy table lists
   only SKIP/STOP — add a MISS_FALLBACK row pointing at
   FONT_RASTER_MISS_FALLBACK.md (not my file; dashboard note optional).
4. Makefile (root, unchanged predecessor proposal): DEPS_font_raster
   would let font_raster_test.c join the `make runtime` aggregate;
   still not required under the tests/glm_wave2 direct-build convention.

NEXT: opt-in wiring of MISS_FALLBACK into the landed DrawTextA body
(PROPOSAL 2) would make the guest-visible text path game-exact on missy
strings; alternatively extend the oracle to font6 (the patch_d2
corruption pinned by fonts-latin-widen) to characterize fallback on a
table whose record 31 is NOT the stock block glyph.
