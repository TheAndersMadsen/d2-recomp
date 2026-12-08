/* unitcomp.c — D2 composite unit animation (see d2r/unitcomp.h). */
#include "d2r/unitcomp.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *d2r_uc_errstr(int err) {
    switch (err) {
    case D2R_UC_OK:       return "ok";
    case D2R_UC_ERR_ARG:  return "bad argument";
    case D2R_UC_ERR_RANGE:return "direction/frame/component out of range";
    case D2R_UC_ERR_TOO_BIG: return "composite canvas too large";
    case D2R_UC_ERR_NOMEM:return "out of memory";
    default:              return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Field validation for path building
 * ------------------------------------------------------------------ */

static int alnum_n(const char *s, size_t min, size_t max) {
    if (s == NULL) return 0;
    size_t n = 0;
    for (; s[n] != '\0'; n++) {
        if (!isalnum((unsigned char)s[n])) return 0;
    }
    return n >= min && n <= max;
}

static void copy_upper(char *dst, size_t cap, const char *src) {
    size_t n = 0;
    for (; src[n] != '\0' && n + 1 < cap; n++) {
        dst[n] = (char)toupper((unsigned char)src[n]);
    }
    dst[n] = '\0';
}

/* ------------------------------------------------------------------ *
 * Path resolution
 * ------------------------------------------------------------------ */

static const char *class_name(d2r_uc_class cls) {
    return cls == D2R_UC_CHARS ? "chars" : "monsters";
}

int d2r_uc_cof_path(char *buf, size_t cap, d2r_uc_class cls,
                    const char *token, const char *mode,
                    const char *wclass) {
    if (buf == NULL || cap == 0) return D2R_UC_ERR_ARG;
    buf[0] = '\0';
    if (!alnum_n(token, 1, 8) || !alnum_n(mode, 2, 2) ||
        !alnum_n(wclass, 1, 4)) {
        return D2R_UC_ERR_ARG;
    }
    char tok[9] = "", mod[3] = "", wc[5] = "";
    copy_upper(tok, sizeof tok, token);
    copy_upper(mod, sizeof mod, mode);
    copy_upper(wc, sizeof wc, wclass);
    int n = snprintf(buf, cap,
                     "data\\global\\%s\\%s\\COF\\%s%s%s.cof",
                     class_name(cls), tok, tok, mod, wc);
    if (n < 0 || (size_t)n >= cap) return D2R_UC_ERR_ARG;
    return D2R_UC_OK;
}

int d2r_uc_layer_path(char *buf, size_t cap, d2r_uc_class cls,
                      const char *token, unsigned component,
                      const char *item_code, const char *mode,
                      const char *layer_weapon_class, const char *ext) {
    if (buf == NULL || cap == 0) return D2R_UC_ERR_ARG;
    buf[0] = '\0';
    if (component >= D2R_COF_COMPONENT_COUNT || !alnum_n(token, 1, 8) ||
        !alnum_n(mode, 2, 2)) {
        return D2R_UC_ERR_ARG;
    }
    /* The weapon class comes from the COF layer record; the game treats a
     * blank one as "use the COF's own" — callers pass that through. */
    if (layer_weapon_class == NULL || layer_weapon_class[0] == '\0' ||
        !alnum_n(layer_weapon_class, 1, 4)) {
        return D2R_UC_ERR_ARG;
    }
    if (item_code != NULL && !alnum_n(item_code, 0, 8)) return D2R_UC_ERR_ARG;
    if (ext == NULL || !alnum_n(ext, 1, 3)) return D2R_UC_ERR_ARG;

    const char *comp = d2r_cof_component_name(component);
    char tok[9] = "", code[9] = "", mod[3] = "", wc[5] = "";
    copy_upper(tok, sizeof tok, token);
    copy_upper(code, sizeof code, item_code != NULL ? item_code : "");
    copy_upper(mod, sizeof mod, mode);
    copy_upper(wc, sizeof wc, layer_weapon_class);
    int n = snprintf(buf, cap,
                     "data\\global\\%s\\%s\\%s\\%s%s%s%s%s.%s",
                     class_name(cls), tok, comp, tok, comp, code, mod, wc,
                     ext);
    if (n < 0 || (size_t)n >= cap) return D2R_UC_ERR_ARG;
    return D2R_UC_OK;
}

int d2r_uc_fs_path(char *buf, size_t cap, const char *mpq_path) {
    if (buf == NULL || cap == 0 || mpq_path == NULL) return D2R_UC_ERR_ARG;
    size_t n = 0;
    for (; mpq_path[n] != '\0'; n++) {
        if (n + 1 >= cap) return D2R_UC_ERR_ARG;
        buf[n] = mpq_path[n] == '\\' ? '/' : mpq_path[n];
    }
    buf[n] = '\0';
    return D2R_UC_OK;
}

/* ------------------------------------------------------------------ *
 * Compositing
 * ------------------------------------------------------------------ */

void d2r_uc_frame_free(d2r_uc_frame *f) {
    if (f == NULL) return;
    free(f->pixels);
    memset(f, 0, sizeof *f);
}

/* Union of the involved frame boxes -> canvas geometry, or error. */
static int canvas_bounds(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                         const d2r_uc_layer *layers, int32_t *min_x,
                         int32_t *min_y, uint32_t *width, uint32_t *height) {
    int64_t x0 = INT64_MAX, y0 = INT64_MAX, x1 = INT64_MIN, y1 = INT64_MIN;
    int any = 0;

    for (uint32_t slot = 0; slot < cof->layer_count; slot++) {
        int comp = d2r_cof_priority(cof, dir, frame, slot);
        if (comp < 0) return D2R_UC_ERR_RANGE;
        const d2r_uc_layer *lay = &layers[comp];
        if (!lay->present || lay->dir == NULL) continue;
        if (frame >= lay->dir->frames_per_direction) return D2R_UC_ERR_RANGE;
        const d2r_dcc_frame *f = &lay->dir->frames[frame];
        if (f->pixels == NULL || f->box_w == 0 || f->box_h == 0) continue;

        int64_t fx0 = f->min_x, fy0 = f->min_y;
        int64_t fx1 = fx0 + (int64_t)f->box_w;
        int64_t fy1 = fy0 + (int64_t)f->box_h;
        if (fx0 < x0) x0 = fx0;
        if (fy0 < y0) y0 = fy0;
        if (fx1 > x1) x1 = fx1;
        if (fy1 > y1) y1 = fy1;
        any = 1;
    }

    if (!any) {
        *min_x = *min_y = 0;
        *width = *height = 0;
        return D2R_UC_OK;
    }

    int64_t w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0 || w > (int64_t)D2R_DCC_MAX_DIM ||
        h > (int64_t)D2R_DCC_MAX_DIM || w * h > (int64_t)D2R_DCC_MAX_PIXELS) {
        return D2R_UC_ERR_TOO_BIG;
    }
    *min_x = (int32_t)x0;
    *min_y = (int32_t)y0;
    *width = (uint32_t)w;
    *height = (uint32_t)h;
    return D2R_UC_OK;
}

int d2r_uc_compose(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                   const d2r_uc_layer *layers,
                   const uint8_t *blend[D2R_COF_EFFECT_COUNT],
                   d2r_uc_frame *out) {
    if (out == NULL) return D2R_UC_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (cof == NULL || cof->priority == NULL || layers == NULL ||
        dir >= cof->direction_count || frame >= cof->frames_per_dir) {
        return D2R_UC_ERR_ARG;
    }

    int32_t cx0, cy0;
    uint32_t cw, ch;
    int rc = canvas_bounds(cof, dir, frame, layers, &cx0, &cy0, &cw, &ch);
    if (rc != D2R_UC_OK) return rc;

    uint8_t *canvas = NULL;
    if (cw != 0 && ch != 0) {
        canvas = (uint8_t *)calloc((size_t)cw * ch, 1);
        if (canvas == NULL) return D2R_UC_ERR_NOMEM;
    }

    for (uint32_t slot = 0; slot < cof->layer_count; slot++) {
        int comp = d2r_cof_priority(cof, dir, frame, slot);
        if (comp < 0) { free(canvas); return D2R_UC_ERR_RANGE; }
        const d2r_uc_layer *lay = &layers[comp];
        if (!lay->present || lay->dir == NULL) continue;
        const d2r_dcc_frame *f = &lay->dir->frames[frame];
        if (f->pixels == NULL || f->box_w == 0 || f->box_h == 0) continue;

        /* Blend row for this layer, when its COF record overrides the
         * transparency and we have the matching .pl2 group. */
        const uint8_t *row = NULL;
        if (lay->override_trans_lvl != 0 && blend != NULL &&
            lay->draw_effect < D2R_COF_EFFECT_COUNT) {
            row = blend[lay->draw_effect];
        }

        int64_t dx0 = (int64_t)f->min_x - cx0;
        int64_t dy0 = (int64_t)f->min_y - cy0;
        for (uint32_t y = 0; y < f->box_h; y++) {
            const uint8_t *src = f->pixels + (size_t)y * f->box_w;
            uint8_t *dst = canvas + (size_t)(y + dy0) * cw + (size_t)dx0;
            for (uint32_t x = 0; x < f->box_w; x++) {
                uint8_t s = src[x];
                if (s == 0) continue; /* transparent                     */
                if (row != NULL) {
                    dst[x] = row[(size_t)s * 256u + dst[x]];
                } else {
                    dst[x] = s;
                }
            }
        }
    }

    out->min_x = cx0;
    out->min_y = cy0;
    out->width = cw;
    out->height = ch;
    out->pixels = canvas;
    return D2R_UC_OK;
}
