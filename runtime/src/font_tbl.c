/* d2r/font_tbl.c — Diablo II font-table (.tbl) minimal reader.
 *
 * Implements the docs/research/formats.md §6 font checklist: "Woo!\x01"
 * signature, 12-byte header, and 14-byte glyph records that reference
 * DC6 sheet frames (codepoint, cell width/height, frame index). See
 * font_tbl.h for the field map and the deliberately decoupled DC6
 * contract: this module never opens the sheet, it only hands out frame
 * references for d2r_dc6_parse callers.
 *
 * Hardening: signature and geometry are validated up front (len >= 12,
 * (len - 12) % 14 == 0, magic bytes exact), after which record access
 * is offset arithmetic on proven bounds only. Malformed input yields an
 * error code, never UB. No allocation, no globals (see font_tbl.h).
 */
#include "d2r/font_tbl.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_font_tbl_errstr(int err) {
    switch (err) {
    case D2R_FONT_TBL_OK:         return "ok";
    case D2R_FONT_TBL_ERR_ARG:    return "bad argument";
    case D2R_FONT_TBL_ERR_TRUNCATED: return "truncated font tbl";
    case D2R_FONT_TBL_ERR_BAD_MAGIC: return "bad font tbl signature";
    case D2R_FONT_TBL_ERR_NOT_FOUND: return "glyph not found";
    default:                      return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Record field readers. Callers only reach records after open has
 * proven len >= 12 and (len - 12) a multiple of 14, so base + 14*index
 * stays inside the buffer for any index < glyph_count by construction.
 * ------------------------------------------------------------------ */

static uint16_t rec_code(const d2r_font_tbl *t, uint32_t i) {
    size_t b = D2R_FONT_TBL_HEADER_SIZE + (size_t)i * D2R_FONT_TBL_GLYPH_SIZE;
    return (uint16_t)(t->data[b] | ((uint16_t)t->data[b + 1] << 8));
}

static void rec_load(const d2r_font_tbl *t, uint32_t i, d2r_font_glyph *g) {
    size_t b = D2R_FONT_TBL_HEADER_SIZE + (size_t)i * D2R_FONT_TBL_GLYPH_SIZE;
    g->code    = (uint16_t)(t->data[b + 0] | ((uint16_t)t->data[b + 1] << 8));
    g->width   = t->data[b + 3];
    g->height  = t->data[b + 4];
    g->present = t->data[b + 5];
    g->frame   = (uint16_t)(t->data[b + 8] | ((uint16_t)t->data[b + 9] << 8));
    g->index   = i;
}

/* ------------------------------------------------------------------ *
 * Open
 * ------------------------------------------------------------------ */

int d2r_font_tbl_open(d2r_font_tbl *t, const uint8_t *data, size_t len) {
    if (t == NULL) return D2R_FONT_TBL_ERR_ARG;
    memset(t, 0, sizeof *t);
    if (data == NULL && len != 0) return D2R_FONT_TBL_ERR_ARG;

    if (len < D2R_FONT_TBL_HEADER_SIZE) return D2R_FONT_TBL_ERR_TRUNCATED;

    /* Format identity: the exact 5-byte signature "Woo!\x01". Real
     * counter-examples ship inside the same MPQ directory (font\latin\
     * DEFAULT.TBL / FONTER.TBL are text-format files with .tbl
     * extensions) — they die here, by design. */
    if (!(data[0] == 'W' && data[1] == 'o' && data[2] == 'o' &&
          data[3] == '!' && data[4] == 0x01))
        return D2R_FONT_TBL_ERR_BAD_MAGIC;

    /* No record-count field exists: every aligned remainder after the
     * header is a glyph record, anything else is a truncation. */
    if ((len - D2R_FONT_TBL_HEADER_SIZE) % D2R_FONT_TBL_GLYPH_SIZE != 0)
        return D2R_FONT_TBL_ERR_TRUNCATED;

    t->data = data;
    t->len  = len;
    t->version = (uint16_t)(data[4] | ((uint16_t)data[5] << 8));
    t->locale  = (uint32_t)data[6] |
                 ((uint32_t)data[7] << 8) |
                 ((uint32_t)data[8] << 16) |
                 ((uint32_t)data[9] << 24);
    t->height = data[10];
    t->width  = data[11];
    t->glyph_count =
        (uint32_t)((len - D2R_FONT_TBL_HEADER_SIZE) / D2R_FONT_TBL_GLYPH_SIZE);
    return D2R_FONT_TBL_OK;
}

uint32_t d2r_font_tbl_count(const d2r_font_tbl *t) {
    return t == NULL ? 0 : t->glyph_count;
}

/* ------------------------------------------------------------------ *
 * Glyph access — record order and by-codepoint lookup
 * ------------------------------------------------------------------ */

int d2r_font_tbl_at(const d2r_font_tbl *t, uint32_t n, d2r_font_glyph *g) {
    if (t == NULL || n >= t->glyph_count) return D2R_FONT_TBL_ERR_NOT_FOUND;
    if (g != NULL) rec_load(t, n, g);
    return D2R_FONT_TBL_OK;
}

int d2r_font_tbl_lookup(const d2r_font_tbl *t, uint16_t code,
                        d2r_font_glyph *g) {
    uint32_t i;
    if (t == NULL) return D2R_FONT_TBL_ERR_ARG;
    for (i = 0; i < t->glyph_count; i++) {
        if (rec_code(t, i) != code) continue;
        if (g != NULL) rec_load(t, i, g);
        return D2R_FONT_TBL_OK; /* first record wins on duplicates */
    }
    return D2R_FONT_TBL_ERR_NOT_FOUND;
}

long d2r_font_tbl_text_width(const d2r_font_tbl *t,
                             const uint16_t *codes, size_t n) {
    uint64_t total = 0;
    size_t i;
    if (t == NULL || (codes == NULL && n != 0)) return -1;
    for (i = 0; i < n; i++) {
        d2r_font_glyph g;
        if (d2r_font_tbl_lookup(t, codes[i], &g) != D2R_FONT_TBL_OK)
            continue; /* missing glyph advances nothing (D2Win skips) */
        total += g.width;
    }
    return (long)total;
}
