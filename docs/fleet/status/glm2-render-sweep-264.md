# status — glm2-render-sweep-264 (wave 44, bench #42)

Lane: mechanical sweep of the full 264-render pin set through the proven
string-oracle driver (RENDER_STRING_ORACLE succession; data-only).

STATE: done (2026-10-08).

- 264/264 pinned renders swept ×2 seeds, seed-identical: 168 EXACT
  (120 probes + 48 asis) / 96 DIFFERS (48 skip + 48 stop), every DIFFERS
  named: real getter miss -> record 31 (code 0x1F) fallback drawn and
  continue; our MISS_SKIP/MISS_STOP are conventions the chain lacks.
- All 168 EXACT rows ink-identical with the pinned FONT_REAL_RENDER PPMs
  (bbox-aligned); zero stub calls; touched==ink on every EXACT row.
- New coverage (labeled, not pin-set): newline 4/4 EXACT with the
  advance derived from the staged TBL header byte ([0x72e000] NOT
  involved — corrects the predecessor note); 0xFF escape arms 12/12
  EXACT (empty-name match on the unbacked BSS buffer, literal 0xFF
  glyph, digit-0 no-op); digit-3 color index faults at 0x6c864e
  (unstaged palette-shift table base), deterministic.
- Suite green: python3 tests/glm_wave2/render_sweep_264_test.py -v
  (6 tests, SKIP-not-fail; live oracle re-derivation of 9 rows incl.
  3 DIFFERS).

Evidence: build/glm2-render-sweep-264/ (merged artifact
render_sweep_264_results.json, raw seed files, scout drivers).

Doc: docs/fleet/RENDER_SWEEP_264.md.
