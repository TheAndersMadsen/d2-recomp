/* d2r/d2pal.c — Diablo II .dat palette and .pl2 transform loaders.
 *
 * See d2r/d2pal.h for the byte-layout rationale. The PL2 parser is pure
 * pointer arithmetic over fixed offsets (the format has no header), so the
 * layout and exact size are checked before exposing any pointers.
 */
#include "d2r/d2pal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_pal_errstr(int err) {
    switch (err) {
    case D2R_PAL_OK:         return "ok";
    case D2R_PAL_ERR_ARG:    return "bad argument";
    case D2R_PAL_ERR_IO:     return "file i/o error";
    case D2R_PAL_ERR_TRUNCATED: return "file truncated";
    case D2R_PAL_ERR_SIZE: return "noncanonical pl2 size";
    default:                 return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * File slurp
 * ------------------------------------------------------------------ */

int d2r_pal_read_file(const char *path, uint8_t **out_bytes, size_t *out_len) {
    if (!path || !out_bytes || !out_len) return D2R_PAL_ERR_ARG;

    *out_bytes = NULL;
    *out_len = 0;

    FILE *f = fopen(path, "rb");
    if (!f) return D2R_PAL_ERR_IO;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_PAL_ERR_IO; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return D2R_PAL_ERR_IO; }

    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1u);
    if (!buf) { fclose(f); return D2R_PAL_ERR_IO; }

    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_PAL_ERR_IO;
    }
    fclose(f);

    *out_bytes = buf;
    *out_len = (size_t)sz;
    return D2R_PAL_OK;
}

/* ------------------------------------------------------------------ *
 * .dat palettes (256 x B,G,R)
 * ------------------------------------------------------------------ */

int d2r_pal_from_dat(d2r_palette *out, const uint8_t *dat, size_t len) {
    if (!out || !dat) return D2R_PAL_ERR_ARG;
    if (len < 768) return D2R_PAL_ERR_TRUNCATED;

    for (uint32_t i = 0; i < 256; i++) {
        uint8_t b = dat[i * 3 + 0];
        uint8_t g = dat[i * 3 + 1];
        uint8_t r = dat[i * 3 + 2];
        out->c[i] = d2r_rgba_pack(r, g, b, 0xFF);
    }
    return D2R_PAL_OK;
}

int d2r_pal_from_dat_file(d2r_palette *out, const char *path) {
    uint8_t *buf = NULL;
    size_t len = 0;
    int rc = d2r_pal_read_file(path, &buf, &len);
    if (rc != D2R_PAL_OK) return rc;
    rc = d2r_pal_from_dat(out, buf, len);
    free(buf);
    return rc;
}

/* ------------------------------------------------------------------ *
 * .pl2 transforms
 * ------------------------------------------------------------------ */

/* Two shipped PL2 variants exist (both land exactly on EOF, no header):
 *
 *   LoD     D2R_PL2_SIZE        (443,175 B): 13 text colors / 13 shifts.
 *   classic D2R_PL2_CLASSIC_SIZE(442,916 B): 12 text colors / 12 shifts —
 *           delta = 259 = 3 (one RGB triplet) + 256 (one shift LUT); the
 *           shifts therefore start at 0x6B624, not 0x6B627. Binary
 *           evidence: the first 12 text-color triplets of the classic
 *           data\global\palette\loading\Pal.PL2 are byte-identical to the
 *           LoD palettes, which add a 13th color (00 C8 00) — and
 *           0x6B624 + 12*256 = 442,916 = exact classic file size.
 *
 * AUTO accepts only canonical sizes. No content signature distinguishes a
 * classic file from modern data truncated to the same exact size; callers
 * with provenance should select the expected variant explicitly. */
#define D2R_PL2_CLASSIC_TEXT_COLORS 0x6B600u
#define D2R_PL2_CLASSIC_SHIFTS      0x6B624u

int d2r_pl2_parse(d2r_pl2 *out, const uint8_t *data, size_t len) {
    return d2r_pl2_parse_variant(out, data, len, D2R_PL2_VARIANT_AUTO);
}

int d2r_pl2_parse_variant(d2r_pl2 *out, const uint8_t *data, size_t len,
                          d2r_pl2_variant variant) {
    if (!out) return D2R_PAL_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!data) return D2R_PAL_ERR_ARG;

    size_t required;
    switch (variant) {
    case D2R_PL2_VARIANT_AUTO:
        if (len < D2R_PL2_CLASSIC_SIZE) return D2R_PAL_ERR_TRUNCATED;
        if (len != D2R_PL2_CLASSIC_SIZE && len != D2R_PL2_SIZE)
            return D2R_PAL_ERR_SIZE;
        required = len;
        break;
    case D2R_PL2_VARIANT_CLASSIC: required = D2R_PL2_CLASSIC_SIZE; break;
    case D2R_PL2_VARIANT_MODERN: required = D2R_PL2_SIZE; break;
    default: return D2R_PAL_ERR_ARG;
    }
    if (len < required) return D2R_PAL_ERR_TRUNCATED;
    if (len > required) return D2R_PAL_ERR_SIZE;
    size_t shifts_off = required == D2R_PL2_SIZE ? 0x6B627u
                                               : D2R_PL2_CLASSIC_SHIFTS;

    out->data = data;
    out->len = len;

    out->base_rgb0      = data + 0x00000;
    out->light_level    = data + 0x00400;
    out->inv_color      = data + 0x02400;
    out->selected_unit  = data + 0x03400;
    out->blend25        = data + 0x03500;
    out->blend50        = data + 0x13500;
    out->blend75        = data + 0x23500;
    out->screen         = data + 0x33500;
    out->multiplicative = data + 0x43500;
    out->hue            = data + 0x53500;
    out->tone_r         = data + 0x5A400;
    out->tone_g         = data + 0x5A500;
    out->tone_b         = data + 0x5A600;
    out->unknown        = data + 0x5A700;
    out->max_component  = data + 0x5B500;
    out->darken         = data + 0x6B500;
    out->text_colors    = data + D2R_PL2_CLASSIC_TEXT_COLORS;
    out->text_shifts    = data + shifts_off;
    return D2R_PAL_OK;
}

int d2r_pl2_from_file(d2r_pl2 *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (!out || !path || !out_bytes || !out_len) return D2R_PAL_ERR_ARG;
    *out_bytes = NULL;
    *out_len = 0;
    memset(out, 0, sizeof *out);

    uint8_t *buf = NULL;
    size_t len = 0;
    int rc = d2r_pal_read_file(path, &buf, &len);
    if (rc != D2R_PAL_OK) return rc;
    rc = d2r_pl2_parse(out, buf, len);
    if (rc != D2R_PAL_OK) {
        free(buf);
        return rc;
    }
    *out_bytes = buf;
    *out_len = len;
    return D2R_PAL_OK;
}

int d2r_pl2_base_palette(const d2r_pl2 *p, d2r_palette *out) {
    if (!p || !p->base_rgb0 || !out) return D2R_PAL_ERR_ARG;
    for (uint32_t i = 0; i < 256; i++) {
        const uint8_t *e = p->base_rgb0 + i * 4; /* R,G,B,00 */
        out->c[i] = d2r_rgba_pack(e[0], e[1], e[2], 0xFF);
    }
    return D2R_PAL_OK;
}

/* Group descriptor: base pointer field offset from d2r_pl2 start, count of
 * 256-byte LUTs. Order matches the D2R_PL2_* enum. */
static const struct {
    size_t count;
} k_groups[D2R_PL2_GROUP_COUNT] = {
    /* D2R_PL2_LIGHT_LEVEL  */ { 32 },
    /* D2R_PL2_INV_COLOR    */ { 16 },
    /* D2R_PL2_SELECTED_UNIT*/ { 1  },
    /* D2R_PL2_HUE          */ { 111 },
    /* D2R_PL2_TONE_R       */ { 1  },
    /* D2R_PL2_TONE_G       */ { 1  },
    /* D2R_PL2_TONE_B       */ { 1  },
    /* D2R_PL2_MAX_COMPONENT*/ { 256 },
    /* D2R_PL2_DARKEN       */ { 1  },
    /* D2R_PL2_TEXT_SHIFT   */ { 13 },
};

static const uint8_t *group_base(const d2r_pl2 *p, int group) {
    switch (group) {
    case D2R_PL2_LIGHT_LEVEL:   return p->light_level;
    case D2R_PL2_INV_COLOR:     return p->inv_color;
    case D2R_PL2_SELECTED_UNIT: return p->selected_unit;
    case D2R_PL2_HUE:           return p->hue;
    case D2R_PL2_TONE_R:        return p->tone_r;
    case D2R_PL2_TONE_G:        return p->tone_g;
    case D2R_PL2_TONE_B:        return p->tone_b;
    case D2R_PL2_MAX_COMPONENT: return p->max_component;
    case D2R_PL2_DARKEN:        return p->darken;
    case D2R_PL2_TEXT_SHIFT:    return p->text_shifts;
    default:                    return NULL;
    }
}

const uint8_t *d2r_pl2_lut(const d2r_pl2 *p, int group, uint32_t index) {
    if (!p || group < 0 || group >= D2R_PL2_GROUP_COUNT) return NULL;
    if (index >= k_groups[group].count) return NULL;
    const uint8_t *base = group_base(p, group);
    if (!base) return NULL;
    /* The LUT must lie wholly inside the borrowed buffer: on classic-size
     * files the 12-LUT text-shift group is at the tail, so the 13th index
     * (allowed by the LoD-shaped count table) must fail here, not hand out
     * a past-the-end pointer. Offset arithmetic: no out-of-bounds pointer
     * is ever formed. */
    size_t lut_off = (size_t)(base - p->data) + (size_t)index * 256u;
    if (lut_off > p->len || p->len - lut_off < 256u) return NULL;
    return p->data + lut_off;
}

const uint8_t *d2r_pl2_blend_row(const d2r_pl2 *p, int percent25_50_75,
                                 uint32_t src_index) {
    if (!p || src_index >= 256u) return NULL;
    const uint8_t *table = NULL;
    switch (percent25_50_75) {
    case 25: table = p->blend25; break;
    case 50: table = p->blend50; break;
    case 75: table = p->blend75; break;
    default: return NULL;
    }
    if (!table) return NULL;
    return table + (size_t)src_index * 256u;
}
