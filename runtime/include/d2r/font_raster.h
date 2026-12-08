/* d2r/font_raster.h — text blitting: string -> glyphs -> DC6 frames ->
 * palette-indexed surface.
 *
 * Composition layer over three landed, independently tested modules:
 *
 *     string (uint16_t code units / C string)
 *       -> d2r_font_tbl   (codepoint -> glyph record: advance + frame ref)
 *       -> d2r_dc6        (paired sheet: frame ref -> 8-bit indexed pixels)
 *       -> d2r_raster     (clipped, transparent, optional-remap blit)
 *       -> d2r_surface    (caller's palette-index destination)
 *
 * Rendering contract (deterministic, kerning-free):
 *   - The pen starts at (x, y) and advances by the glyph record's width
 *     byte (= advance width) per resolved code. No kerning, no spacing
 *     adjustments, no locale shaping.
 *   - A resolved glyph draws its WHOLE decoded DC6 frame with the frame's
 *     top-left at the pen position (top-aligned). The record's width is
 *     the advance; the record's height is informational — the frame in
 *     the sheet is the truth for pixels. This keeps record/frame dim
 *     mismatches (garbled or hand-made data) deterministic: pixels always
 *     come from the decoded frame, never from the record.
 *   - Clipping is entirely delegated to d2r_raster_blit: glyphs partially
 *     outside the surface draw their visible part; fully outside draws
 *     nothing. Blits never write outside dst->w/h (pitch padding above w
 *     is untouched).
 *   - Transparency: DC6 decodes transparent runs to index 0, so the
 *     default is transparent=1 with transparent_index=0 — background
 *     pixels survive wherever the sheet is transparent. Transparency is
 *     tested on the ORIGINAL decoded index, before any remap (raster
 *     contract), so remapping can never punch holes in a glyph.
 *   - Color remap: an optional 256-entry index-to-index map applied by
 *     the blit (D2 font colors are palette shifts; build one with
 *     d2r_font_raster_shift_remap). NULL = identity.
 *   - Unknown glyph fallback: a code with no font record, a record with
 *     present==0, or a frame reference outside the sheet is a MISS and
 *     follows opts->miss_policy: MISS_SKIP draws nothing and advances 0
 *     (rendering continues); MISS_STOP ends the string there, like a
 *     terminator; MISS_FALLBACK draws the game's fallback glyph (record
 *     D2R_FONT_RASTER_MISS_FALLBACK_RECORD = 31, code 0x1F in every
 *     stock Latin table) with its advance width byte and continues —
 *     the original renderer's only miss behavior (RENDER_SWEEP_264:
 *     getter 0x501690 adds 0x1B2 to the record base; dst(skip) ==
 *     dst(stop) per (font, L)). measure() reports what happened via
 *     metrics.misses.
 *
 * No allocation happens here: the caller provides the destination surface
 * and a scratch canvas big enough for the largest rendered frame
 * (metrics.scratch_bytes from measure is exactly that bound). The only
 * allocation in the whole path is d2r_raster_blit's internal per-blit
 * snapshot, owned and documented by raster.c. No globals, reentrant,
 * C11, house error enums (d2r_font_tbl.h convention).
 */
#ifndef D2R_FONT_RASTER_H
#define D2R_FONT_RASTER_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/raster.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_font_raster_err {
    D2R_FONT_RASTER_OK = 0,
    D2R_FONT_RASTER_ERR_ARG,      /* NULL surface/font/sheet/opts/scratch  */
    D2R_FONT_RASTER_ERR_BOUNDS,   /* dst surface rejected by raster validate */
    D2R_FONT_RASTER_ERR_SCRATCH,  /* opts.scratch smaller than a frame     */
    D2R_FONT_RASTER_ERR_FRAME,    /* in-range frame whose RLE decode failed */
    D2R_FONT_RASTER_ERR_OVERFLOW, /* advance sum / pen beyond long / int32  */
    D2R_FONT_RASTER_ERR_NOMEM,    /* raster blit snapshot allocation failed */
} d2r_font_raster_err;

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_font_raster_errstr(int err);

/* MISS_* values for d2r_font_raster_opts.miss_policy. */
typedef enum d2r_font_raster_miss {
    D2R_FONT_RASTER_MISS_SKIP = 0, /* draw nothing, advance 0, continue  */
    D2R_FONT_RASTER_MISS_STOP,     /* end the string at the miss         */
    /* Game miss semantics (RENDER_SWEEP_264): draw font record 31 below
     * with its own advance width byte and continue. Stock Latin tables
     * make record 31 the code 0x1F block glyph. If record 31 itself is
     * unresolvable (absent record, present==0, frame out of range), the
     * miss degrades to MISS_SKIP for that code. */
    D2R_FONT_RASTER_MISS_FALLBACK,
} d2r_font_raster_miss;

/* The record MISS_FALLBACK draws on a miss: the original getter
 * (0x501690) reaches it by adding 0x1B2 (= 31 * 14) to the record base.
 * Record-order access, NOT a code lookup — non-stock tables keep the
 * game's record arithmetic. */
#define D2R_FONT_RASTER_MISS_FALLBACK_RECORD 31u

typedef struct d2r_font_raster_opts {
    /* NULL = identity; otherwise 256 readable index-to-index entries,
     * applied by the blit AFTER the transparency test. */
    const uint8_t *remap;
    int             transparent;       /* nonzero skips transparent_index */
    uint8_t         transparent_index; /* default 0 = DC6 transparent     */
    uint8_t         miss_policy;       /* d2r_font_raster_miss value      */
    /* One-frame decode canvas, must not overlap the destination pixels.
     * d2r_font_raster_measure reports the exact requirement in
     * metrics.scratch_bytes. A glyph whose frame needs more than
     * scratch_len fails the render with ERR_SCRATCH (surface untouched). */
    uint8_t        *scratch;
    size_t          scratch_len;
} d2r_font_raster_opts;

/* Fill opts with the house defaults: identity colors, DC6 transparency
 * (index 0) honored, MISS_SKIP, caller's scratch. */
static inline void d2r_font_raster_opts_init(d2r_font_raster_opts *o,
                                             uint8_t *scratch,
                                             size_t scratch_len) {
    o->remap = NULL;
    o->transparent = 1;
    o->transparent_index = 0;
    o->miss_policy = D2R_FONT_RASTER_MISS_SKIP;
    o->scratch = scratch;
    o->scratch_len = scratch_len;
}

typedef struct d2r_font_raster_metrics {
    long   width;         /* sum of advances over rendered/kept codes    */
    long   height;        /* max rendered FRAME height (0 if none)       */
    long   cells;         /* resolved glyphs (drawn or advancing)        */
    long   misses;        /* unresolved codes (SKIP: each; STOP: 1)      */
    size_t scratch_bytes; /* max frame w*h over cells = scratch bound    */
} d2r_font_raster_metrics;

/* Layout only, no pixels touched: per-code resolution exactly as
 * d2r_font_raster_text would do it (miss policy included), so callers
 * can center/align and size the scratch before rendering.
 * opts is used for miss_policy only and may be NULL (defaults).
 * On any error *m is zeroed. */
int d2r_font_raster_measure(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                            const uint16_t *codes, size_t n,
                            const d2r_font_raster_opts *opts,
                            d2r_font_raster_metrics *m);

/* Render `n` code units at (x, y). NULL opts = defaults (see
 * d2r_font_raster_opts_init, with scratch=NULL/0 — an empty string then
 * succeeds, any real glyph fails ERR_SCRATCH). metrics_out may be NULL;
 * on success it receives the same numbers measure() would return.
 * Empty input (n == 0, codes possibly NULL) succeeds without touching
 * the surface. On ERR_SCRATCH / ERR_FRAME / ERR_BOUNDS no further glyphs
 * are drawn; glyphs before the failure may already be on the surface. */
int d2r_font_raster_text(d2r_surface *surface, size_t surface_bytes,
                         const d2r_font_tbl *font, const d2r_dc6 *sheet,
                         const uint16_t *codes, size_t n,
                         int32_t x, int32_t y,
                         const d2r_font_raster_opts *opts,
                         d2r_font_raster_metrics *metrics_out);

/* Convenience wrapper: NUL-terminated C string, each byte widened as an
 * unsigned codepoint (the stock Latin identity code==byte case). NULL or
 * empty string succeeds without touching the surface. */
int d2r_font_raster_text_ascii(d2r_surface *surface, size_t surface_bytes,
                               const d2r_font_tbl *font, const d2r_dc6 *sheet,
                               const char *str, int32_t x, int32_t y,
                               const d2r_font_raster_opts *opts);

/* D2-style palette shift remap: out[i] = (uint8_t)(i + offset).
 * Returns D2R_FONT_RASTER_ERR_ARG on NULL out. */
int d2r_font_raster_shift_remap(uint8_t out[256], uint8_t offset);

#ifdef __cplusplus
}
#endif

#endif /* D2R_FONT_RASTER_H */
