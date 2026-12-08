# MENU_TEXT_E2E — end-to-end menu-text render on REAL strings (wave 44)

Lane: `glm2-menu-text-e2e`. DONE — real game strings through the real
landed pipeline to PPM + FNV evidence, cell-exact vs hand-derivable
compose truth. Suite: `python3 tests/glm_wave2/menu_text_e2e_test.py`
(11 tests; truth tier always runs, real tier SKIPs without staging).
Evidence: `build/glm2-menu-text-e2e/run-*/` (gitignored).

## Pipeline (every stage a REAL landed module; only the font is authored)
    REAL TBLs (build/glm2-tbl-real-verify/run-001/tbl/, READ-ONLY)
      | d2r_tbl_open -> d2r_tbl_at ITERATION, record order (the sdbm
      |   name lookup is REFUTED on real files, 0/57,174 — TBL_REAL_
      |   VERIFY.md verdict 2 — never used); first N printable-ASCII
      |   records, len 4..28 (det.), bytes widened to u16 code units
      v
    AUTHORED font: font_tbl fixture, 95 glyphs (0x20..0x7E), advance =
    3+code%4, height = 7+(code>>2)%2 + 95-frame DC6 sheet built bit-
    exactly. code->frame = (7*slot)%95 (non-identity); frame f carries
    its owner code's pattern (owner = 0x20+(f*68)%95, 68 = 7^-1 mod 95)
    so a record renders its OWN code's pixels.
      | d2r_font_tbl_lookup -> advance + frame ref
    d2r_font_raster_text -> d2r_dc6_decode_frame -> d2r_raster_blit
      | onto a 320x40 palette-indexed surface, bg 0x0A, pen (8, 8)
      v
    FNV-1a-64 (index surface + RGB) + P6 PPM per string; 95 frame FNVs.
Compose truth (hand-derivable; mirrored by the Python side): frame pixel
(x, y) of code c is 0x00 when c == 0x20 (space, transparent), else
0x20 + (c*7 + x*3 + y*11) % 0xDF — never 0 and never the 0x0A background
(no collision can mask a skipped write). Pen advances by the record's
width byte; frames draw whole and top-aligned; index 0 transparent. The
unittest reads the REAL TBL itself (mini-reader == `d2r_tbl_at`), selects
the same strings, recomposes every expected surface byte and requires
the harness FNV, metrics AND PPM to match — glyph cell == record x frame.

## Evidence (run-20261008-063731-64e5b8f3; gcc 16.1.1 == clang 22.1.8)
| TBL (staging) | records | strings | renders |
|---|---|---|---|
| d2data `eng\string.tbl` | 5391 (pinned) | 8 | 24 (asis/skip/stop) |
| d2exp `ENG\patchstring.tbl` | 869 | 8 | 24 (asis/skip/stop) |
eng_string surface FNV-1a-64, rec/len, asis|skip|stop: 686/9
15ec82562e7cf4c3|e2baa42da57a6943|5f29f7eb56f9cd03 · 724/17
7e9b819efdc0df4e|f2fae1ebc932062a|893ecce2d437022a; eng_patch asis 0/15
3121012f46ba1218. All 48 renders + rgbfnv + metrics: run-*/evidence.txt.
Selection, frame FNVs and surface FNVs identical across reruns/compilers.

## MISS semantics (proven, not assumed; documented miss code = 0x7F)
0x7F has no font record (font covers 0x20..0x7E). Each of the 16 real
strings renders three ways, asserted against compose truth: `asis` — all
resolve, misses 0, cells = vlen; `skip` — value[vlen/2] -> 0x7F under
MISS_SKIP: nothing drawn, advance 0, surface == miss-DELETED composition,
cells = vlen-1, misses = 1 (16/16); `stop` — MISS_STOP: string ends at
the miss, surface == vlen/2 prefix, cells = k, misses = 1 (16/16).

## Real-tier honesty
REAL: the strings and every pipeline module (tbl, font_tbl, dc6,
font_raster, raster, palette). AUTHORED: the font (records + DC6 sheet)
— real font glyph format is verified separately (FONT_TBL.md: 14/14
real tables decode; real pixels are those lanes' evidence). No game
bytes tracked: only record numbers/lengths/metrics/hashes; strings and
PPMs stay under gitignored build/.

## Remaining path to on-screen menu text
1. tbl-hash-re: RE the 1.14d D2Lang loader for the true string hash
   (verdict 2); not a blocker — `#N`/iteration reaches every string.
2. Adapter wiring: the landed user32 text adapters (USER32_TEXT.md,
   TextOutA-class bodies) route guest calls through tbl -> font_raster;
   point them at a REAL font pair (data\local\font\latin\<name>.tbl +
   .DC6, d2data.mpq) + real palette (shift_remap covers +0x80 shift).
3. Present: the composed 8-bit surface already flows through the
   verified palette/upload path (palette.c, d2gfx driver, mock backend).
