# FONTS_LATIN_WIDEN — all 14 latin pairs × real strings → rendered text (wave 44)

Lane `glm2-fonts-latin-widen` (bench #2; glm2-font-real-render's
successor): the SAME proven harness widened to ALL 14 latin pairs of
d2data.mpq `data\local\font\latin`. 16 tests (8+8; SKIP w/o staging).

## Pipeline (strings, fonts, modules REAL; only the renderer is ours)

    REAL string.tbl (run-001 staging; reflink of tbl-real-verify's 5391-
      record d2data eng table) → d2r_tbl_at ITERATION: first printable
      record of each len 1..12 (12 real strings)
    ALL 14 pairs (run-001 staging, READ-ONLY) → d2r_font_tbl_open +
      d2r_dc6_parse: 256/256 identity records, 256/256 frames decoded
      per pair; running FNV == Python mini-decoder == pins
    per pair: 30 DISTINCT string codes ALONE (unclipped) + each string
      asis | skip (MISS_SKIP 0x100 @ vlen/2) | stop (MISS_STOP);
      surface = measure(); asis ALSO via the guest DrawTextA body:
      rc == header advance, FNV == font_raster
    every render: FNV-1a-64 (index + RGB) + P6 PPM — 924 PPM-backed +
      168 DrawTextA renders/run × {gcc, rerun, clang}

## Glyph-level truth

All 420 probes BYTE-EXACT vs the Python compose of the real DC6 frame
at the pen, each PPM read back PIXEL BY PIXEL (ink → index,
transparent/outside → background). Strings equal the sequential compose
(advance = record width byte, fontexocet8's FIVE zero-advance glyphs
included; later ink overwrites earlier); 336 miss rows: SKIP ==
miss-deleted, STOP == prefix.

## Evidence (run-20261008-182324-83a01bef; gcc == clang; frame FNVs)

| pair                | hdrh | cell  | advance-run FNV   | zerow | verdict |
|---------------------|-----:|-------|-------------------|------:|---------|
| font16              |   10 | 14x16 | 6bf39c0a0a9010ff |     0 | PASS    |
| font24              |   15 | 22x26 | 0a4dc08e9faf646c |     0 | PASS    |
| font30              |   19 | 29x30 | 4bf11c191b5e0409 |     0 | PASS    |
| font42              |   27 | 39x41 | 8b06d1bf41843758 |     0 | PASS    |
| font6               |    7 | 9x11  | d5f3f56c716fd18f |     0 | PASS    |
| font8               |   14 | 15x14 | 7fda9f06bdd49c80 |     0 | PASS    |
| fontexocet8         |   13 | 13x13 | da18a92a6b5459aa |     5 | PASS    |
| fontexocet10        |   10 | 17x18 | e8ea03e997b0c951 |     0 | PASS    |
| fontformal10        |   15 | 15x15 | 66dd3a91c4c275b8 |     0 | PASS    |
| fontformal11        |   16 | 18x16 | 735f0a97e7c5169c |     0 | PASS    |
| fontformal12        |   20 | 35x30 | 948a75f5ce196828 |     0 | PASS    |
| fontingamechat      |   15 | 16x15 | 5ce5ccb5a9786c72 |     0 | PASS    |
| fontridiculous      |    7 | 12x14 | d0ff3e3a4e7ce997 |     0 | PASS    |
| ReallyTheLastSucker |    7 | 9x11  | d5f3f56c716fd18f |     0 | PASS    |

14/14 PASS; first four FNVs = FONT_REAL_PAIR.md pins; DrawTextA rc ==
advance {7..27}, FNV == font_raster 168/168; reruns identical.

## Named findings

* ReallyTheLastSucker IS font6 content (identical .tbl bytes, SHA
  584d82fb…; d2data sheet decodes to font6's exact pixels): 14 pairs,
  13 distinct pixel sheets.
* patch_d2.mpq's shadow ReallyTheLastSucker.dc6 (SHA c275be21…) is
  CORRUPT: frame 178 declares 537,100,825 RLE bytes vs 6,710 there →
  d2r_dc6_parse rejects the sheet ("truncated dc6", ASSET_CENSUS.md's
  finding). Patch shadows base at load time — the GAME would load it;
  the rendered d2data copy is healthy.

## Honesty + reproduce

REAL: strings, all 14 pairs, every module; OURS: the renderer (pixel-
truth vs the original awaits the render-lane comparison); no game
bytes tracked; repo-guard clean.  Staging (outbox has commands+SHAs):
reflink-copies of the 4 known pairs + string.tbl + extract-subset of
the 10 new pairs; run `python3 tests/glm_wave2/fonts_latin_widen_test.py`.
