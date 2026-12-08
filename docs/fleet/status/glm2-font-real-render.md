# status — glm2-font-real-render (wave 44)

Lane: real strings × real fonts → rendered text evidence — composes the
landed glm2-menu-text-e2e (real strings) + glm2-font-real-pair (real
fonts) lanes through font_raster + the user32 DrawTextA body. The text
vertical's final authored→real upgrade. 2026-10-08.

## State: DONE (13/13 suite; real tier all four fonts × 12 strings)

- `tests/glm_wave2/font_real_render_test.py`: 6 truth-model tests
  (mini font-TBL reader, mini DC6 decoder, compose() incl. the
  overlap-overwrite semantics real fonts need, selection/probes/miss
  truth on synthetic authored fixtures) + 7 real-tier tests (SKIP-clean
  when either READ-ONLY staging is absent).
- REAL inputs, READ-ONLY reuse: eng string.tbl (5391 records, tbl-real-
  verify staging) → 12 real strings, one per length 1..12; all four
  real pairs font16/24/30/42 (font-real-pair staging). No re-extraction.
- Renders: 264 PPM-backed font_raster renders (144 string views asis/
  skip/stop + 120 single-glyph probes) + 48 guest DrawTextA renders per
  run, × {gcc, gcc-rerun, clang} under build/glm2-font-real-render/.
- Glyph-level proof: each of the 120 probes byte-exact vs the Python
  compose of its real DC6 frame at the pen, PLUS literal per-pixel PPM
  read-back (ink → index, transparent/background/outside checks) —
  every rendered glyph's pixel pattern IS the font sheet's frame at
  the expected position. Strings cell-exact vs the sequential compose
  (advance = record width byte; later frames overwrite earlier ink).
- Miss fallback proven on real fonts: code 0x100 (absent from every
  256-glyph stock Latin font) at vlen/2; 96 miss rows all misses == 1,
  SKIP == miss-deleted compose, STOP == prefix compose (len-1 edge:
  both the empty composition).
- user32 DrawTextA body: rc == header line advance 10/15/19/27 and
  surface FNV == font_raster on all 48 string renders (real arena,
  rect == surface, DT_TOP|DT_LEFT).
- Cross-lane consistency: per-sheet frame FNVs reproduce the pinned
  font-real-pair hashes (same real bytes feeding both lanes).
- Determinism: FNVs/TSV stable across reruns × gcc/clang; PPMs
  byte-identical across compilers.
- Honesty: strings + fonts are the game's own; the renderer is ours —
  pixel-truth vs the ORIGINAL renderer awaits the render-lane
  comparison. No game bytes in tracked files; production sources
  READ-ONLY (harness links, never edits); no boot runs.

## Evidence pointers

- docs/fleet/FONT_REAL_RENDER.md (pipeline, glyph-truth method,
  evidence table font × string × FNV, honesty, reproduce)
- build/glm2-font-real-render/run-*/ (gitignored: harness source, 264
  PPMs per run, evidence.txt with the full metrics/FNV table)

## Not done / next

- Render-lane comparison: this lane's surfaces vs the original
  D2Win/D2Gfx text path (boot-lane captures) — the last honesty gap.
- The remaining 10 latin pairs (font6/8/exocet/formal/ridiculous/chat)
  are a staging budget raise away; same harness, extend FONTS.
- Palette-accurate present path: renders currently use the grayscale
  identity palette; composing through the real ACT palette is the
  town-palette-check lane's next step.
