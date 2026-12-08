/* cof.c — Diablo II COF parser (see d2r/cof.h for the format). */
#include "d2r/cof.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *d2r_cof_errstr(int err) {
    switch (err) {
    case D2R_COF_OK:            return "ok";
    case D2R_COF_ERR_ARG:       return "bad argument";
    case D2R_COF_ERR_IO:        return "file I/O error";
    case D2R_COF_ERR_TRUNCATED: return "truncated COF";
    case D2R_COF_ERR_BAD_COUNT: return "layer/frame/direction count out of range";
    case D2R_COF_ERR_BAD_ORDER: return "priority byte is not a component id";
    case D2R_COF_ERR_NOMEM:     return "out of memory";
    default:                    return "unknown error";
    }
}

/* Validity tag written by d2r_cof_parse; d2r_cof_free only releases
 * allocations when it is present, so parsing into a fresh (garbage) struct
 * is safe and double-free is a no-op. */
#define D2R_COF_INIT_MAGIC 0xC0F00001u

void d2r_cof_free(d2r_cof *cof) {
    if (cof == NULL) return;
    if (cof->_init_tag == D2R_COF_INIT_MAGIC) {
        free(cof->keyframes);
        free(cof->priority);
    }
    memset(cof, 0, sizeof *cof);
}

int d2r_cof_parse(d2r_cof *out, const uint8_t *data, size_t len) {
    if (out == NULL) return D2R_COF_ERR_ARG;
    d2r_cof_free(out);

    if (data == NULL) return D2R_COF_ERR_ARG;

    if (len < 28) return D2R_COF_ERR_TRUNCATED;

    d2r_cof c;
    memset(&c, 0, sizeof c);
    c._init_tag = D2R_COF_INIT_MAGIC;

    uint32_t layers   = data[0];
    uint32_t frames   = data[1];
    uint32_t dirs     = data[2];
    c.version         = data[3];
    c.unknown1 = (uint32_t)data[4] | ((uint32_t)data[5] << 8) |
                 ((uint32_t)data[6] << 16) | ((uint32_t)data[7] << 24);
    c.x_min = (int32_t)((uint32_t)data[8] | ((uint32_t)data[9] << 8) |
                        ((uint32_t)data[10] << 16) | ((uint32_t)data[11] << 24));
    c.x_max = (int32_t)((uint32_t)data[12] | ((uint32_t)data[13] << 8) |
                        ((uint32_t)data[14] << 16) | ((uint32_t)data[15] << 24));
    c.y_min = (int32_t)((uint32_t)data[16] | ((uint32_t)data[17] << 8) |
                        ((uint32_t)data[18] << 16) | ((uint32_t)data[19] << 24));
    c.y_max = (int32_t)((uint32_t)data[20] | ((uint32_t)data[21] << 8) |
                        ((uint32_t)data[22] << 16) | ((uint32_t)data[23] << 24));
    c.anim_rate = (uint32_t)data[24] | ((uint32_t)data[25] << 8);

    if (layers == 0 || layers > D2R_COF_MAX_LAYERS ||
        dirs == 0 || dirs > D2R_COF_MAX_DIRECTIONS ||
        frames == 0 || frames > D2R_COF_MAX_FRAMES) {
        return D2R_COF_ERR_BAD_COUNT;
    }
    c.layer_count = layers;
    c.frames_per_dir = frames;
    c.direction_count = dirs;

    /* Layer records: 9 bytes each, immediately after the header. */
    if (len < 28 + (size_t)layers * 9) return D2R_COF_ERR_TRUNCATED;
    for (uint32_t i = 0; i < layers; i++) {
        const uint8_t *rec = data + 28 + (size_t)i * 9;
        d2r_cof_layer *lay = &c.layer[i];
        lay->component = rec[0];
        lay->shadow = rec[1];
        lay->selectable = rec[2];
        lay->override_trans_lvl = rec[3];
        lay->draw_effect = rec[4];
        uint32_t n = 0;
        while (n < 4 && rec[5 + n] != 0) n++;
        memcpy(lay->weapon_class, rec + 5, n);
        lay->weapon_class[n] = '\0';
    }
    size_t off = 28 + (size_t)layers * 9;

    /* Keyframes: one byte per frame. */
    c.keyframes = (uint8_t *)calloc(frames, 1);
    if (c.keyframes == NULL) { d2r_cof_free(&c); return D2R_COF_ERR_NOMEM; }
    if (len < off + frames) { d2r_cof_free(&c); return D2R_COF_ERR_TRUNCATED; }
    memcpy(c.keyframes, data + off, frames);
    off += frames;

    /* Priority table: dirs x frames x layers component ids, draw order. */
    size_t prio_len = (size_t)dirs * frames * layers;
    c.priority = (uint8_t *)calloc(prio_len ? prio_len : 1, 1);
    if (c.priority == NULL) { d2r_cof_free(&c); return D2R_COF_ERR_NOMEM; }
    if (len < off + prio_len) { d2r_cof_free(&c); return D2R_COF_ERR_TRUNCATED; }
    for (size_t i = 0; i < prio_len; i++) {
        uint8_t comp = data[off + i];
        if (comp >= D2R_COF_COMPONENT_COUNT) {
            d2r_cof_free(&c);
            return D2R_COF_ERR_BAD_ORDER;
        }
        c.priority[i] = comp;
    }
    c.priority_len = (uint32_t)prio_len;

    *out = c;
    return D2R_COF_OK;
}

int d2r_cof_from_file(d2r_cof *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (out == NULL || path == NULL) return D2R_COF_ERR_ARG;
    if (out_bytes != NULL) *out_bytes = NULL;
    if (out_len != NULL) *out_len = 0;

    FILE *f = fopen(path, "rb");
    if (f == NULL) return D2R_COF_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_COF_ERR_IO; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return D2R_COF_ERR_IO;
    }
    uint8_t *buf = (uint8_t *)malloc(sz > 0 ? (size_t)sz : 1u);
    if (buf == NULL) { fclose(f); return D2R_COF_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_COF_ERR_IO;
    }
    fclose(f);

    int rc = d2r_cof_parse(out, buf, (size_t)sz);
    if (rc != D2R_COF_OK) {
        free(buf);
        return rc;
    }
    if (out_bytes != NULL) {
        /* Hand the bytes back when the caller wants them (common: the
         * borrowed-buffer style of the other loaders). */
        *out_bytes = buf;
        if (out_len != NULL) *out_len = (size_t)sz;
    } else {
        free(buf);
    }
    return D2R_COF_OK;
}

int d2r_cof_priority(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                     uint32_t slot) {
    if (cof == NULL || cof->priority == NULL ||
        dir >= cof->direction_count || frame >= cof->frames_per_dir ||
        slot >= cof->layer_count) {
        return -1;
    }
    return cof->priority[((size_t)dir * cof->frames_per_dir + frame) *
                             cof->layer_count + slot];
}

const char *d2r_cof_component_name(unsigned component) {
    static const char k_names[D2R_COF_COMPONENT_COUNT][3] = {
        "HD", "TR", "LG", "RA", "LA", "RH", "LH", "SH",
        "S1", "S2", "S3", "S4", "S5", "S6", "S7", "S8",
    };
    if (component >= D2R_COF_COMPONENT_COUNT) return "?";
    return k_names[component];
}

int d2r_cof_component_index(const char *name) {
    if (name == NULL) return -1;
    for (unsigned i = 0; i < D2R_COF_COMPONENT_COUNT; i++) {
        if (strcmp(name, d2r_cof_component_name(i)) == 0) return (int)i;
    }
    return -1;
}
