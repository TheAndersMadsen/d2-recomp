# status — glm2-menu-text-e2e (wave 44)

Lane: end-to-end menu-text render on REAL data — tbl.c ITERATION over the
real ENG TBL staging (READ-ONLY) -> authored font_tbl/DC6 fixtures ->
dc6 frames -> font_raster -> PPM + FNV evidence. 2026-10-08.

## State: DONE (11/11 suite; real tier 48/48 renders cell-exact)

- `tests/glm_wave2/menu_text_e2e_test.py`: generates a C harness into a
  unique per-run dir under build/glm2-menu-text-e2e/, linking ONLY
  tbl.c + font_tbl.c + dc6.c + font_raster.c + raster.c + palette.c +
  address_space.c; gcc 16.1.1 AND clang 22.1.8 both build clean at
  -std=c11 -O2 -Wall -Wextra -Werror -pedantic and agree byte-for-byte.
- Real tier: d2data eng/string.tbl (5391 records, pinned) + d2exp ENG
  patchstring.tbl (869); 8 strings each via d2r_tbl_at ITERATION (name
  lookup refuted, never used). 48 renders (16 strings x asis/skip/stop):
  surface FNV, rgb FNV, metrics AND PPM bytes equal the Python compose
  truth (independent mini-reader + documented glyph formulas); 95/95
  frame decode FNVs equal the pattern. Record selection, frame FNVs and
  all FNVs stable across reruns and compilers; PPMs byte-identical.
- MISS fallbacks proven: injected 0x7F (absent from the authored font's
  0x20..0x7E) — MISS_SKIP = miss-deleted composition (16/16),
  MISS_STOP = vlen/2 prefix (16/16); documented in MENU_TEXT_E2E.md.
- Honesty: strings REAL, font AUTHORED (real fonts are the font-tbl
  lane's evidence); no game bytes in tracked files — harness stdout,
  unittest and docs carry record numbers/lengths/metrics/hashes only.
  repo_guard clean.

## Evidence pointers

- docs/fleet/MENU_TEXT_E2E.md (pipeline, compose truth, FNV table,
  SKIP semantics, remaining path)
- build/glm2-menu-text-e2e/run-*/ (gitignored: harness sources, 48 PPMs,
  evidence.txt with the full FNV/metrics table)

## Not done / next

- Real font pairs (data\local\font\latin\*.tbl + .DC6) would make the
  FONT real too — needs the mpq extraction budget + palette choice
  (paired with the user32-text-adapter wiring; see MENU_TEXT_E2E.md).
- tbl-hash-re remains the lookup-unlocking successor (not a blocker).
