# status — glm2-font-real-pair (wave 44)

Lane: real font pairs (data\local\font\latin\*.tbl + *.DC6 from
d2data.mpq, read-only extraction) through font_tbl + dc6 + font_raster +
the user32 text adapters — upgrades the font tier from AUTHORED to REAL.
2026-10-08.

## State: DONE (9/9 suite; real tier all four pairs PAIRED)

- Extraction (explicit, budget-capped): 8 files / 331,089 B of the ≤20
  files / ≤5 MB budget — font16/24/30/42 .tbl + .DC6 under
  build/glm2-font-real-pair/run-001/font (gitignored, READ-ONLY).
- `tests/glm_wave2/font_real_pair_test.py`: 4 truth-model tests
  (mini font-TBL reader, mini DC6 RLE decoder incl. bottom-up/flipped/
  transparent-run cases, compose(), FNV vectors — synthetic authored
  fixtures only) + 5 real-tier tests (SKIP-clean when staging absent).
- PAIR invariants hold on all 4 pairs: every glyph frame index resolves
  within the 256-frame sheets; code==record==frame (stock Latin
  identity, asserted, never relied on); present 256/256; record height
  == header height; uniform sheet cells 14x16 / 22x26 / 29x30 / 39x41.
- 1,024/1,024 frames decoded through d2r_dc6_decode_frame; per-sheet
  running FNV equals the independent Python decoder. Sample render
  ("SINGLE PLAYER", 13 cells, 0 misses, advance sum 115/168/208/282):
  surface FNV + rgb FNV + metrics + PPM bytes all equal the compose
  truth. The SAME pair through d2r_user32_text_out, guest TextOutA
  (real d2r arena) and guest DrawTextA: FNV-identical to the
  font_raster render; extent == metrics; DrawTextA returns the header
  line advance (10/15/19/27).
- Determinism: all FNVs/TSV rows stable across reruns x gcc/clang;
  PPMs byte-identical across compilers; run-001 FNVs pinned in the test
  (drift fails loudly).
- Honesty: structural pairing + determinism, not artistic correctness
  (render-lane comparison future). Real-file fact pinned: record width
  = ADVANCE, frames ship ONE uniform cell per size. No game bytes in
  tracked files (counts/metrics/hashes only); production sources
  READ-ONLY (harness links, never edits); no boot runs.

## Evidence pointers

- docs/fleet/FONT_REAL_PAIR.md (pairs table, method, SKIP semantics,
  reproduction, TEXT_STACK path completion)
- build/glm2-font-real-pair/run-*/ (gitignored: harness source, 4 PPMs,
  evidence.txt with the full FNV/metrics table)

## Not done / next

- menu-text-e2e can now swap its authored font for these REAL pairs
  (string TBLs from its staging + this staging) — the natural successor.
- The other 10 latin pairs (font6/8/exocet/formal/ridiculous/chat) are
  one budget raise away; same harness, extend FONTS.
- tbl-hash-re (string-TBL hash path) still gates on-menu string lookup.
