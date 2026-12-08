/* d2r/font_raster.c — text blitting over font_tbl + dc6 + raster.
 *
 * Composition contract lives in font_raster.h; this file is the
 * mechanics. Per code unit:
 *
 *   d2r_font_tbl_lookup(code)      -> glyph {advance, frame}  (font_tbl.c)
 *   frame bounds + d2r_dc6_decode_frame(frame) -> indexed cell (dc6.c)
 *   d2r_raster_blit(cell -> surface at pen)    -> clipped pixels (raster.c)
 *   pen += glyph.width
 *
 * Misses (no record, present==0, frame >= sheet->frame_count) follow the
 * configured policy; MISS_FALLBACK resolves the game's fallback glyph
 * (record 31) once per call and draws it on every miss. In-range frames
 * whose RLE body fails to decode are hard ERR_FRAME stops (a truncation
 * inside the sheet is data damage, not a missing glyph). All clipping,
 * transparency and remapping is delegated to d2r_raster_blit — nothing
 * here re-implements pixel policy. No allocation, no globals, reentrant;
 * every branch returns a house error code, so truncated/garbled inputs
 * degrade to errors or misses, never UB.
 */
#include "d2r/font_raster.h"

#include <limits.h>

const char *d2r_font_raster_errstr(int err) {
    switch (err) {
    case D2R_FONT_RASTER_OK:         return "ok";
    case D2R_FONT_RASTER_ERR_ARG:    return "bad argument";
    case D2R_FONT_RASTER_ERR_BOUNDS: return "surface out of bounds";
    case D2R_FONT_RASTER_ERR_SCRATCH:return "glyph scratch too small";
    case D2R_FONT_RASTER_ERR_FRAME:  return "font sheet frame undecodable";
    case D2R_FONT_RASTER_ERR_OVERFLOW: return "text metrics overflow";
    case D2R_FONT_RASTER_ERR_NOMEM:  return "out of memory";
    default:                         return "unknown error";
    }
}

int d2r_font_raster_shift_remap(uint8_t out[256], uint8_t offset) {
    unsigned i;
    if (!out) return D2R_FONT_RASTER_ERR_ARG;
    for (i = 0; i < 256; i++) out[i] = (uint8_t)(i + offset);
    return D2R_FONT_RASTER_OK;
}

/* Fill `opts` defaults for NULL (identity, DC6 transparency, SKIP). */
static d2r_font_raster_opts defaulted(const d2r_font_raster_opts *o) {
    d2r_font_raster_opts d;
    d.remap = NULL;
    d.transparent = 1;
    d.transparent_index = 0;
    d.miss_policy = D2R_FONT_RASTER_MISS_SKIP;
    d.scratch = NULL;
    d.scratch_len = 0;
    return o ? *o : d;
}

/* Map a raster entry-point error onto the house font_raster enum. */
static int map_raster(int rc) {
    switch (rc) {
    case D2R_RASTER_OK:      return D2R_FONT_RASTER_OK;
    case D2R_RASTER_ERR_ARG: return D2R_FONT_RASTER_ERR_ARG;
    case D2R_RASTER_ERR_NOMEM: return D2R_FONT_RASTER_ERR_NOMEM;
    default:                 return D2R_FONT_RASTER_ERR_BOUNDS;
    }
}

/* One code unit -> glyph + frame dims. Returns 0 = resolved (the frame
 * exists in the sheet and may be decoded), 1 = MISS (policy applies).
 * `g`/`fr` may be NULL when the caller only wants the classification. */
static int glyph_usable(const d2r_font_glyph *g, const d2r_dc6 *sheet,
                        const d2r_dc6_frame **fr) {
    if (g->present == 0)
        return 1;
    if (g->frame >= sheet->frame_count)
        return 1;
    if (fr) *fr = &sheet->frames[g->frame];
    return 0;
}

static int resolve(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                   uint16_t code, d2r_font_glyph *g,
                   const d2r_dc6_frame **fr) {
    d2r_font_glyph local;
    d2r_font_glyph *into = g ? g : &local;
    if (d2r_font_tbl_lookup(font, code, into) != D2R_FONT_TBL_OK)
        return 1;
    return glyph_usable(into, sheet, fr);
}

/* MISS_FALLBACK's glyph: font record 31 by RECORD ORDER (the game's
 * getter adds 0x1B2 = 31*14 to the record base — not a code lookup).
 * Same usability criteria as any glyph; 1 = unusable, and the caller
 * degrades that miss to MISS_SKIP semantics (draw nothing, advance 0,
 * continue) — a case stock data never exercises. */
static int fallback_glyph(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                          d2r_font_glyph *g, const d2r_dc6_frame **fr) {
    if (d2r_font_tbl_at(font, D2R_FONT_RASTER_MISS_FALLBACK_RECORD, g)
        != D2R_FONT_TBL_OK)
        return 1;
    return glyph_usable(g, sheet, fr);
}

int d2r_font_raster_measure(const d2r_font_tbl *font, const d2r_dc6 *sheet,
                            const uint16_t *codes, size_t n,
                            const d2r_font_raster_opts *opts,
                            d2r_font_raster_metrics *m) {
    d2r_font_raster_metrics acc = { 0, 0, 0, 0, 0 };
    int miss_stop = 0;
    d2r_font_glyph fbg;
    const d2r_dc6_frame *fbfr = NULL;
    int fb_ok = 0;
    size_t i;

    if (m) { m->width = 0; m->height = 0; m->cells = 0;
             m->misses = 0; m->scratch_bytes = 0; }
    if (!font || !sheet || (codes == NULL && n > 0) || !m)
        return D2R_FONT_RASTER_ERR_ARG;

    /* miss_policy is the only field measure consumes; MISS_FALLBACK
     * resolves the fallback glyph once, up front. */
    {
        int policy = defaulted(opts).miss_policy;
        miss_stop = policy == D2R_FONT_RASTER_MISS_STOP;
        if (policy == D2R_FONT_RASTER_MISS_FALLBACK)
            fb_ok = fallback_glyph(font, sheet, &fbg, &fbfr) == 0;
    }

    for (i = 0; i < n; i++) {
        d2r_font_glyph g;
        const d2r_dc6_frame *fr;
        if (resolve(font, sheet, codes[i], &g, &fr) != 0) {
            if (miss_stop) { acc.misses = 1; break; }
            acc.misses++;
            if (!fb_ok) continue;
            g = fbg;
            fr = fbfr;
        }
        /* Guard BEFORE adding: signed overflow would be UB. */
        if (acc.width > LONG_MAX - (long)g.width)
            return D2R_FONT_RASTER_ERR_OVERFLOW;
        acc.width += g.width;
        if (fr->height > acc.height) acc.height = (long)fr->height;
        acc.cells++;
        /* u16*u16 fits any size_t; keep the math widened anyway. */
        {
            uint64_t cell = (uint64_t)fr->width * fr->height;
            if (cell > (uint64_t)acc.scratch_bytes)
                acc.scratch_bytes = (size_t)cell;
        }
    }

    *m = acc;
    return D2R_FONT_RASTER_OK;
}

int d2r_font_raster_text(d2r_surface *surface, size_t surface_bytes,
                         const d2r_font_tbl *font, const d2r_dc6 *sheet,
                         const uint16_t *codes, size_t n,
                         int32_t x, int32_t y,
                         const d2r_font_raster_opts *opts,
                         d2r_font_raster_metrics *metrics_out) {
    d2r_font_raster_opts o;
    d2r_font_raster_metrics acc = { 0, 0, 0, 0, 0 };
    int64_t pen;
    int miss_stop;
    d2r_font_glyph fbg;
    const d2r_dc6_frame *fbfr = NULL;
    int fb_ok = 0;
    size_t i;
    int rc;

    if (metrics_out) {
        metrics_out->width = 0; metrics_out->height = 0;
        metrics_out->cells = 0; metrics_out->misses = 0;
        metrics_out->scratch_bytes = 0;
    }
    if (!surface || !font || !sheet || (codes == NULL && n > 0))
        return D2R_FONT_RASTER_ERR_ARG;

    rc = map_raster(d2r_raster_validate(surface, surface_bytes));
    if (rc != D2R_FONT_RASTER_OK) return rc;

    o = defaulted(opts);
    miss_stop = o.miss_policy == D2R_FONT_RASTER_MISS_STOP;
    if (o.miss_policy == D2R_FONT_RASTER_MISS_FALLBACK)
        fb_ok = fallback_glyph(font, sheet, &fbg, &fbfr) == 0;
    pen = x;

    for (i = 0; i < n; i++) {
        d2r_font_glyph g;
        const d2r_dc6_frame *fr;
        d2r_surface cell;
        d2r_raster_rect rect;
        d2r_raster_blit_options bo;
        uint64_t npix;

        if (resolve(font, sheet, codes[i], &g, &fr) != 0) {
            if (miss_stop) { acc.misses = 1; break; }
            acc.misses++;
            if (!fb_ok) continue;
            g = fbg;
            fr = fbfr;
        }

        npix = (uint64_t)fr->width * fr->height;
        if (o.scratch == NULL || npix > o.scratch_len)
            return D2R_FONT_RASTER_ERR_SCRATCH;

        /* Decode the whole frame; the frame is the truth for pixels. */
        {
            long decoded = d2r_dc6_decode_frame(sheet, g.frame, o.scratch,
                                                (size_t)npix);
            if (decoded < 0) return D2R_FONT_RASTER_ERR_FRAME;
        }

        cell.w = fr->width;
        cell.h = fr->height;
        cell.pitch = fr->width;
        cell.indices = o.scratch;
        rect.x = 0;
        rect.y = 0;
        rect.w = fr->width;
        rect.h = fr->height;
        bo.translation = o.remap;
        bo.transparent = o.transparent;
        bo.transparent_index = o.transparent_index;

        if (pen > INT32_MAX) return D2R_FONT_RASTER_ERR_OVERFLOW;
        rc = map_raster(d2r_raster_blit(surface, surface_bytes,
                                        (int32_t)pen, y, &cell, npix,
                                        &rect, &bo));
        if (rc != D2R_FONT_RASTER_OK) return rc;

        if (acc.width > LONG_MAX - (long)g.width)
            return D2R_FONT_RASTER_ERR_OVERFLOW;
        acc.width += g.width;
        if (fr->height > acc.height) acc.height = (long)fr->height;
        acc.cells++;
        if (npix > (uint64_t)acc.scratch_bytes)
            acc.scratch_bytes = (size_t)npix;
        pen += g.width;
    }

    if (metrics_out) *metrics_out = acc;
    return D2R_FONT_RASTER_OK;
}

int d2r_font_raster_text_ascii(d2r_surface *surface, size_t surface_bytes,
                               const d2r_font_tbl *font, const d2r_dc6 *sheet,
                               const char *str, int32_t x, int32_t y,
                               const d2r_font_raster_opts *opts) {
    d2r_font_raster_opts o;
    const unsigned char *p;
    int64_t pen;

    if (!str) return D2R_FONT_RASTER_ERR_ARG;
    o = defaulted(opts);
    pen = x;
    for (p = (const unsigned char *)str; *p; p++) {
        uint16_t code = (uint16_t)*p;
        d2r_font_raster_metrics mm;
        int rc = d2r_font_raster_text(surface, surface_bytes, font, sheet,
                                      &code, 1, (int32_t)pen, y, &o, &mm);
        if (rc != D2R_FONT_RASTER_OK) return rc;
        pen += mm.width;
        if (pen > INT32_MAX) return D2R_FONT_RASTER_ERR_OVERFLOW;
        if (mm.misses && o.miss_policy == D2R_FONT_RASTER_MISS_STOP) break;
    }
    return D2R_FONT_RASTER_OK;
}
