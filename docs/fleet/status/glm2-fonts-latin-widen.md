# status — glm2-fonts-latin-widen (wave 44)

Lane: widen the real font render tier from 4 stock latin pairs to ALL
14 latin pairs in d2data.mpq `data\local\font\latin` — the
glm2-font-real-render harness pattern (real TBL strings × real DC6
glyph frames → font_raster → DrawTextA body), bench #2 succession.
2026-10-08.

## State: DONE (16/16 suite; real tier all 14 pairs × 12 strings)

- `tests/glm_wave2/fonts_latin_widen_test.py`: 8 truth-model tests
  (mini font-TBL reader, mini DC6 decoder + parse-check, compose()
  with zero-advance and overlap-overwrite semantics, selection/
  probes/miss truth on authored fixtures) + 8 real-tier tests
  (SKIP-clean, `OK (skipped=8)`, when the staging is absent).
- ALL 14 pairs enumerated and PASSING: font16/24/30/42 (prior lane's,
  frame FNVs reproduce the FONT_REAL_PAIR.md pins cross-lane) +
  font6, font8, fontexocet8, fontexocet10, fontformal10/11/12,
  fontingamechat, fontridiculous, ReallyTheLastSucker. 14/14 PASS —
  every pair byte-exact; no hidden failures (see findings).
- Per pair: 256/256 identity glyph records, 256/256 frames decoded
  (running FNV == Python mini-decoder == this lane's pins), 30
  single-glyph probes byte-exact + per-pixel PPM read-back at the pen,
  12 strings × asis/skip/stop byte-exact vs the sequential compose
  (advance = record width byte; fontexocet8's FIVE real zero-advance
  glyphs exercised), DrawTextA rc == header advance
  {7,10,13,14,15,16,19,20,27} and FNV == font_raster on all 168.
- Miss rows: 14 × 12 × SKIP/STOP = 336, misses == 1, SKIP ==
  miss-deleted compose, STOP == prefix (0x100 absent from every pair).
- Evidence per run: 924 PPMs + 168 DrawTextA renders × {gcc, gcc-rerun,
  clang}; suite rerun byte-identical (924 PPMs × 2 independent runs,
  0 differing; evidence.txt identical).
- Findings (named, not hidden): (1) ReallyTheLastSucker is font6
  content — identical .tbl bytes (SHA 584d82fb…), d2data sheet decodes
  to font6's exact pixels: 14 pairs, 13 distinct pixel sheets.
  (2) patch_d2.mpq's shadow ReallyTheLastSucker.dc6 (SHA c275be21…)
  has a corrupt frame-178 length (537,100,825 vs 6,710 available) →
  d2r_dc6_parse rejects the sheet "truncated dc6" — the ASSET_CENSUS.md
  finding, pinned as an in-suite negative test (test_07); patch shadows
  base at load time, so the game would load the corrupt copy; the
  d2data copy rendered here (and d2exp's, SHA 55ae831f…) is healthy.
- Honesty: strings + fonts + modules real; renderer ours — pixel-truth
  vs the ORIGINAL renderer awaits the render-lane comparison. No game
  bytes tracked; production sources READ-ONLY; no boot runs.

## Staging (raise recorded)

build/glm2-fonts-latin-widen/run-001/: the 4 known pairs + string.tbl
`cp --reflink=always` from the landed READ-ONLY stagings (SHA-verified
identical), plus the 10 new pairs via tools/mpq.py extract-subset
(20 files / 374,194 B; budget raise: <=40 files / <=5 MB, from
font-real-pair's <=20 files / <=5 MB). Exact commands + SHAs: outbox.

## Evidence pointers

- docs/fleet/FONTS_LATIN_WIDEN.md (pipeline, glyph truth, 14-row
  verdict table with pinned frame FNVs, findings, reproduce)
- build/glm2-fonts-latin-widen/run-*/ (gitignored: harness source,
  924 PPMs per run, evidence.txt per-pair verdict table)

## Not done / next

- Render-lane comparison vs the original D2Win/D2Gfx text path (the
  shared honesty gap; boot-lane captures).
- The 13th distinct sheet could be diffed frame-by-frame against
  font6's to characterize the RLE re-encode (curiosity, zero risk).
- d2exp.mpq hosts only the ReallyTheLastSucker.dc6 copy of this dir —
  a per-archive latin-dir census would pin which archive serves which
  pair at load time (mpq-inventory lane territory).
