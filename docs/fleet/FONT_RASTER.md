# FONT_RASTER — text blitting (wave 44, glm2-font-raster)

Status: LANDED and tested (`runtime/src/font_raster.c` +
`runtime/include/d2r/font_raster.h` + `tests/glm_wave2/font_raster_test.c`,
1305 authored-fixture checks, gcc 16.1.1 + clang 22.1.8 `-Wall -Wextra
-Werror` clean, ASan/UBSan clean with leak detection). Composition layer
only — font_tbl.c / dc6.c / raster.c are read-only neighbors, unchanged.

## API

    int d2r_font_raster_measure(font, sheet, codes, n, opts, &m);
    int d2r_font_raster_text(surface, surface_bytes, font, sheet,
                             codes, n, x, y, opts, &m /*nullable*/);
    int d2r_font_raster_text_ascii(..., const char *str, x, y, opts);
    int d2r_font_raster_shift_remap(uint8_t out[256], uint8_t offset);
    const char *d2r_font_raster_errstr(int err);

`opts` = { remap (256-entry map or NULL), transparent + transparent_index
(default ON at 0 = DC6 transparency), miss_policy, scratch + scratch_len }.
`metrics` = { width (advance sum), height (max FRAME height), cells,
misses, scratch_bytes }. House error enums (OK, ERR_ARG, ERR_BOUNDS,
ERR_SCRATCH, ERR_FRAME, ERR_OVERFLOW, ERR_NOMEM). No allocation beyond the
caller's surfaces + scratch; no globals; deterministic; reentrant.

## Composition (string -> pixels)

    string (u16 code units, or C string via _ascii)
      -> d2r_font_tbl_lookup(code)   glyph: advance + frame ref
      -> miss policy (no record / present==0 / frame >= frame_count):
           MISS_SKIP draw nothing, +0 advance | MISS_STOP end the string
      -> d2r_dc6_decode_frame(frame) cell into opts.scratch
      -> d2r_raster_blit(cell -> surface at pen)  clipped, transparent,
         remapped (transparency tested BEFORE remap — raster contract)
      -> pen += glyph.advance

Contract: kerning-free; glyphs TOP-ALIGNED, whole decoded frame at the
pen (the frame is the truth for pixels; record width is the advance,
record height informational — record/frame dim mismatches stay
deterministic). Clipping is raster.c's: partial glyphs draw visibly,
pitch padding above w is never touched, fully-outside draws are no-ops.
measure() runs the identical resolution path, so centering and scratch
sizing (metrics.scratch_bytes = max frame w*h) are exact.

## Test matrix (authored fixtures only, no Blizzard bytes)

In-test bit-exact encoders build a 5-glyph font .tbl (zero-advance,
present=0, frame-OOR, record/frame dim mismatch) + 3-frame DC6 sheet
with hand-set transparent cells. Coverage: exact "AB" render -> full
hand-derived surface bytes; clipping on every edge + fully-outside (pads
untouched); transparency (bg survives 0 cells, transparent=0 punches raw
0, remap never punches holes but opaque->transparent_index is written);
shift_remap vectors + D2-style +0x80 shift + custom map; measure/render
agreement over 9 strings (metrics AND scanned pixel extents); empty
string + ascii wrapper; unknown-glyph SKIP/STOP; dim mismatch draws the
full frame, short scratch -> ERR_SCRATCH untouched; pitch<w / short
surface_bytes -> ERR_BOUNDS; NULL-arg sweep; errstr; double-render
determinism + idempotence; per-byte truncation and garble of BOTH
fixtures -> defined outcomes only (sanitized).

## What remains for on-menu text

1. user32 text adapter (TextOutA / GetTextExtentPoint32 family) =
   proposals lane: route guest GDI text through tbl_lookup ->
   font_raster_text onto the game surface.
2. Real-asset goldens (font .tbl + .DC6 pairs from d2data.mpq
   `data\local\font\latin\`) = asset-sweep successor; no game bytes in
   git.
3. Color/unicode: real font pixels index the act/level palette
   (shift_remap covers the classic shift; per-palette proof and >0xFF
   tables pending real assets).
