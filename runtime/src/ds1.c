/* d2r/ds1.c — Diablo II DS1 level-preset parser (versions 1..18).
 *
 * Design notes:
 *  - Version gates follow the combined evidence of OpenDiablo2's reader,
 *    OpenD2's DS1.cpp and Diablerie (see d2r/ds1.h and
 *    docs/reversing/MAP_ASSETS.md for the table). The 8 unknown bytes of
 *    v9-13 sit AFTER the file list and BEFORE the wall/floor counts.
 *  - Layer streams are read layer-major: one u32 per tile, whole grid
 *    row-major, per stream, in schema order.
 *  - Versions < 7 fold the 25-entry orientation lookup into the low byte of
 *    the stored orientation words so callers always read final values.
 *  - Substitution groups: v12 entries are 4 dwords (x, y, w, h), v13+ add
 *    the 5th "unknown" dword. Shipped files may declare more groups than
 *    the tail holds (trees.ds1: 20 declared, 13 + 1 dword present) or end
 *    without the trailing NPC-count dword (xtransition.ds1); both are
 *    engine-tolerated (per-dword bounds checks in OpenD2 DS1.cpp), so
 *    those reads zero-fill / default to 0 instead of failing.
 *  - Every other read is bounds-checked against the remaining length;
 *    counts and grid sizes are capped before allocation; truncated or
 *    hostile input returns an error, never crashes.
 */
#include "d2r/ds1.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Bounds-checked LE readers (return 0 when the buffer is too small)
 * ------------------------------------------------------------------ */

static int rd_u32(const uint8_t *d, size_t len, size_t off, uint32_t *out) {
    if (off > len || len - off < 4) return 0;
    *out = (uint32_t)d[off] | ((uint32_t)d[off + 1] << 8) |
           ((uint32_t)d[off + 2] << 16) | ((uint32_t)d[off + 3] << 24);
    return 1;
}

static int rd_i32(const uint8_t *d, size_t len, size_t off, int32_t *out) {
    uint32_t v;
    if (!rd_u32(d, len, off, &v)) return 0;
    *out = v <= INT32_MAX ? (int32_t)v : -1 - (int32_t)(UINT32_MAX - v);
    return 1;
}

const char *d2r_ds1_errstr(int err) {
    if (err < 0 && err >= -D2R_DS1_ERR_NOMEM) err = -err;
    switch (err) {
    case D2R_DS1_OK:            return "ok";
    case D2R_DS1_ERR_ARG:       return "bad argument";
    case D2R_DS1_ERR_TRUNCATED: return "truncated ds1";
    case D2R_DS1_ERR_BAD_VERSION: return "unsupported ds1 version";
    case D2R_DS1_ERR_BAD_COUNT: return "absurd layer/object/npc count";
    case D2R_DS1_ERR_BAD_SIZE:  return "bad grid size";
    case D2R_DS1_ERR_STRING:    return "unterminated file-list string";
    case D2R_DS1_ERR_NOMEM:     return "out of memory";
    default:                    return "unknown error";
    }
}

/* Versions < 7 map raw orientation bytes through this table (OpenD2
 * DS1.cpp `directionLookup`, OpenDiablo2 ds1.go `dirLookup`). */
static const uint8_t k_dir_lookup[25] = {
    0x00, 0x01, 0x02, 0x01, 0x02, 0x03, 0x03, 0x05, 0x05, 0x06,
    0x06, 0x07, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E,
    0x0F, 0x10, 0x11, 0x12, 0x14,
};

/* Layer stream ids in schema order. */
enum {
    L_WALL1 = 0, L_WALL2, L_WALL3, L_WALL4,
    L_ORIENT1, L_ORIENT2, L_ORIENT3, L_ORIENT4,
    L_FLOOR1, L_FLOOR2,
    L_SHADOW,
    L_SUBST,
};

static int grid_alloc(d2r_ds1 *d, uint32_t **dst) {
    *dst = (uint32_t *)calloc((size_t)d->width * d->height, sizeof(uint32_t));
    if (!*dst) return D2R_DS1_ERR_NOMEM;
    return D2R_DS1_OK;
}

static void free_all(d2r_ds1 *d) {
    for (unsigned i = 0; i < D2R_DS1_MAX_WALL_LAYERS; i++) {
        free(d->wall_words[i]);   d->wall_words[i] = NULL;
        free(d->orient_words[i]); d->orient_words[i] = NULL;
    }
    for (unsigned i = 0; i < D2R_DS1_MAX_FLOOR_LAYERS; i++) {
        free(d->floor_words[i]); d->floor_words[i] = NULL;
    }
    free(d->shadow_words); d->shadow_words = NULL;
    free(d->subst_words);  d->subst_words = NULL;
    if (d->files) {
        for (uint32_t i = 0; i < d->file_count; i++) free(d->files[i]);
    }
    free(d->files); d->files = NULL;
    for (uint32_t i = 0; i < d->npc_count; i++) free(d->npcs[i].paths);
    free(d->npcs); d->npcs = NULL;
    free(d->objects); d->objects = NULL;
    free(d->subgroups); d->subgroups = NULL;
    d->object_count = d->subgroup_count = d->npc_count = 0;
    d->file_count = 0;
}

int d2r_ds1_parse(d2r_ds1 *out, const uint8_t *data, size_t len) {
    if (!out) return D2R_DS1_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!data) return D2R_DS1_ERR_ARG;

    if (len < 12) return D2R_DS1_ERR_TRUNCATED;
    out->data = data;
    out->len = len;

    size_t off = 0;
    int32_t version, sw, sh;
    if (!rd_i32(data, len, off, &version)) return D2R_DS1_ERR_TRUNCATED;
    off += 4;
    if (version < 1 || version > D2R_DS1_MAX_VERSION)
        return D2R_DS1_ERR_BAD_VERSION;
    out->version = version;
    if (!rd_i32(data, len, off, &sw) || !rd_i32(data, len, off + 4, &sh))
        return D2R_DS1_ERR_TRUNCATED;
    off += 8;
    if (sw < 0 || sh < 0) return D2R_DS1_ERR_BAD_SIZE;
    uint64_t w = (uint64_t)sw + 1, h = (uint64_t)sh + 1; /* stored N-1 */
    if (w > D2R_DS1_MAX_DIM || h > D2R_DS1_MAX_DIM || w * h > D2R_DS1_MAX_CELLS)
        return D2R_DS1_ERR_BAD_SIZE;
    out->width = (uint32_t)w;
    out->height = (uint32_t)h;

    if (version >= 8) {
        if (!rd_i32(data, len, off, &out->act)) return D2R_DS1_ERR_TRUNCATED;
        off += 4;
    }
    if (version >= 10) {
        if (!rd_i32(data, len, off, &out->substitution_type))
            return D2R_DS1_ERR_TRUNCATED;
        off += 4;
    }

    /* Vestigial reference-file list. */
    if (version >= 3) {
        int32_t n;
        if (!rd_i32(data, len, off, &n)) return D2R_DS1_ERR_TRUNCATED;
        off += 4;
        if (n < 0 || (uint32_t)n > D2R_DS1_MAX_FILES)
            return D2R_DS1_ERR_BAD_COUNT;
        out->file_count = (uint32_t)n;
        if (n > 0) {
            out->files = (char **)calloc((size_t)n, sizeof(char *));
            if (!out->files) { free_all(out); return D2R_DS1_ERR_NOMEM; }
        }
        for (int32_t i = 0; i < n; i++) {
            size_t start = off;
            while (off < len && data[off] != 0) off++;
            if (off >= len) { free_all(out); return D2R_DS1_ERR_STRING; }
            size_t slen = off - start;
            off++; /* the NUL */
            if (slen >= D2R_DS1_MAX_STRING) { free_all(out); return D2R_DS1_ERR_STRING; }
            char *s = (char *)malloc(slen + 1);
            if (!s) { free_all(out); return D2R_DS1_ERR_NOMEM; }
            memcpy(s, data + start, slen);
            s[slen] = 0;
            out->files[i] = s;
        }
    }

    if (version >= 9 && version <= 13) {
        if (len - off < 8) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        off += 8;
    }

    /* Layer counts. One shadow layer and (per the schema below) at most one
     * substitution layer always exist; walls/floors are declared. */
    int32_t walls = 1, floors = 1;
    int have_subst = 0;
    if (version < 4) {
        walls = floors = 1;
        have_subst = 1; /* fixed 5-stream schema includes Substitution */
    } else {
        int32_t v;
        if (!rd_i32(data, len, off, &v)) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        off += 4;
        if (v < 0 || (uint32_t)v > D2R_DS1_MAX_WALL_LAYERS) {
            free_all(out); return D2R_DS1_ERR_BAD_COUNT;
        }
        walls = v;
        if (version >= 16) {
            if (!rd_i32(data, len, off, &v)) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
            off += 4;
            if (v < 0 || (uint32_t)v > D2R_DS1_MAX_FLOOR_LAYERS) {
                free_all(out); return D2R_DS1_ERR_BAD_COUNT;
            }
            floors = v;
        }
        if (version >= 10 && (out->substitution_type == 1 ||
                              out->substitution_type == 2))
            have_subst = 1;
    }
    out->wall_count = (uint32_t)walls;
    out->floor_count = (uint32_t)floors;

    /* Build the stream schema in file order. */
    uint8_t schema[4 + 4 + 2 + 1 + 1];
    uint32_t nstreams = 0;
    if (version < 4) {
        schema[nstreams++] = L_WALL1;
        schema[nstreams++] = L_FLOOR1;
        schema[nstreams++] = L_ORIENT1;
        schema[nstreams++] = L_SUBST;
        schema[nstreams++] = L_SHADOW;
    } else {
        for (int32_t i = 0; i < walls; i++) {
            schema[nstreams++] = (uint8_t)(L_WALL1 + i);
            schema[nstreams++] = (uint8_t)(L_ORIENT1 + i);
        }
        for (int32_t i = 0; i < floors; i++)
            schema[nstreams++] = (uint8_t)(L_FLOOR1 + i);
        schema[nstreams++] = L_SHADOW;
        if (have_subst) schema[nstreams++] = L_SUBST;
    }

    /* Allocate grids. */
    int rc;
    for (int32_t i = 0; i < walls; i++) {
        if ((rc = grid_alloc(out, &out->wall_words[i])) != D2R_DS1_OK ||
            (rc = grid_alloc(out, &out->orient_words[i])) != D2R_DS1_OK) {
            free_all(out); return rc;
        }
    }
    for (int32_t i = 0; i < floors; i++) {
        if ((rc = grid_alloc(out, &out->floor_words[i])) != D2R_DS1_OK) {
            free_all(out); return rc;
        }
    }
    if ((rc = grid_alloc(out, &out->shadow_words)) != D2R_DS1_OK) {
        free_all(out); return rc;
    }
    if (have_subst && (rc = grid_alloc(out, &out->subst_words)) != D2R_DS1_OK) {
        free_all(out); return rc;
    }

    /* Layer-major streams: each stream is the whole grid, row-major. */
    size_t cells = (size_t)out->width * out->height;
    for (uint32_t s = 0; s < nstreams; s++) {
        uint32_t *grid;
        switch (schema[s]) {
        case L_WALL1: case L_WALL2: case L_WALL3: case L_WALL4:
            grid = out->wall_words[schema[s] - L_WALL1];
            break;
        case L_ORIENT1: case L_ORIENT2: case L_ORIENT3: case L_ORIENT4:
            grid = out->orient_words[schema[s] - L_ORIENT1];
            break;
        case L_FLOOR1: case L_FLOOR2:
            grid = out->floor_words[schema[s] - L_FLOOR1];
            break;
        case L_SHADOW:
            grid = out->shadow_words;
            break;
        default: /* L_SUBST */
            grid = out->subst_words;
            break;
        }
        if (len - off < cells * 4u) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        for (size_t c = 0; c < cells; c++) {
            if (!rd_u32(data, len, off, &grid[c])) {
                free_all(out);
                return D2R_DS1_ERR_TRUNCATED; /* unreachable: pre-checked */
            }
            off += 4;
        }
        /* Fold the v<7 orientation lookup into the low byte now so callers
         * always read final orientations. */
        if (schema[s] >= L_ORIENT1 && schema[s] <= L_ORIENT4 && version < 7) {
            for (size_t c = 0; c < cells; c++) {
                uint32_t v = grid[c] & 0xFF;
                grid[c] &= ~(uint32_t)0xFF;
                grid[c] |= v < 25 ? k_dir_lookup[v] : v;
            }
        }
    }

    /* Objects (v3+). */
    if (version >= 3) {
        int32_t n;
        if (!rd_i32(data, len, off, &n)) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        off += 4;
        if (n < 0 || (uint32_t)n > D2R_DS1_MAX_OBJECTS) {
            free_all(out); return D2R_DS1_ERR_BAD_COUNT;
        }
        out->object_count = (uint32_t)n;
        if (n > 0) {
            out->objects = (d2r_ds1_object *)calloc((size_t)n,
                                                    sizeof(d2r_ds1_object));
            if (!out->objects) { free_all(out); return D2R_DS1_ERR_NOMEM; }
        }
        for (int32_t i = 0; i < n; i++) {
            d2r_ds1_object *o = &out->objects[i];
            if (!rd_i32(data, len, off + 0, &o->type) ||
                !rd_i32(data, len, off + 4, &o->id) ||
                !rd_i32(data, len, off + 8, &o->x) ||
                !rd_i32(data, len, off + 12, &o->y) ||
                !rd_i32(data, len, off + 16, &o->flags)) {
                free_all(out); return D2R_DS1_ERR_TRUNCATED;
            }
            off += 20;
        }
    }

    /* Substitution groups (v12+, and only for substitution types 1|2).
     * Version 12 groups are 4 dwords (x, y, w, h); the 5th "unknown" dword
     * appears in v13+ (OpenD2 DS1.cpp, Diablerie DS1.cs both gate it on
     * >= 13). The count can overstate the data actually present: shipped
     * data\global\tiles\ACT1\OUTDOORS\trees.ds1 (v12) declares 20 groups
     * but stops 4 bytes into the 14th ("There can be less groups than
     * expected ... this is why we explicitly check if the read head is
     * going out of bounds" — OpenD2 DS1.cpp). Like the engine we read each
     * dword bounds-checked and leave missing fields zero instead of
     * failing; path records below stay strict. */
    if (version >= 12 && have_subst) {
        if (version >= 18) {
            if (len - off < 4) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
            off += 4; /* unknown2 */
        }
        int32_t n;
        if (!rd_i32(data, len, off, &n)) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        off += 4;
        if (n < 0 || (uint32_t)n > D2R_DS1_MAX_SUBGROUPS) {
            free_all(out); return D2R_DS1_ERR_BAD_COUNT;
        }
        out->subgroup_count = (uint32_t)n;
        if (n > 0) {
            out->subgroups = (d2r_ds1_subgroup *)calloc((size_t)n,
                                                        sizeof(*out->subgroups));
            if (!out->subgroups) { free_all(out); return D2R_DS1_ERR_NOMEM; }
        }
        uint32_t dwords = version >= 13 ? 5u : 4u;
        for (int32_t i = 0; i < n; i++) {
            int32_t f[5] = { 0, 0, 0, 0, 0 };
            for (uint32_t k = 0; k < dwords; k++) {
                (void)rd_i32(data, len, off, &f[k]); /* absent -> 0 */
                off += 4;
            }
            d2r_ds1_subgroup *g = &out->subgroups[i];
            g->x = f[0];
            g->y = f[1];
            g->width = f[2];
            g->height = f[3];
            g->unknown = f[4];
        }
    }

    /* NPC paths (v15+ = ">v14"); actions (v16+ = ">v15"). The trailing
     * count dword can be absent at EOF in shipped files (v18
     * xtransition.ds1 ends right after the object count); like OpenD2 we
     * treat a read past the end as 0 NPCs. The path records themselves
     * remain strict. */
    if (version > 14) {
        int32_t n = 0;
        if (off < len) {
            if (!rd_i32(data, len, off, &n)) { free_all(out); return D2R_DS1_ERR_TRUNCATED; }
        }
        off += 4;
        if (n < 0 || (uint32_t)n > D2R_DS1_MAX_NPCS) {
            free_all(out); return D2R_DS1_ERR_BAD_COUNT;
        }
        out->npc_count = (uint32_t)n;
        if (n > 0) {
            out->npcs = (d2r_ds1_npc *)calloc((size_t)n, sizeof(d2r_ds1_npc));
            if (!out->npcs) { free_all(out); return D2R_DS1_ERR_NOMEM; }
        }
        for (int32_t i = 0; i < n; i++) {
            int32_t npaths, px, py;
            if (!rd_i32(data, len, off + 0, &npaths) ||
                !rd_i32(data, len, off + 4, &px) ||
                !rd_i32(data, len, off + 8, &py)) {
                free_all(out); return D2R_DS1_ERR_TRUNCATED;
            }
            off += 12;
            if (npaths < 0 || (uint32_t)npaths > D2R_DS1_MAX_PATHS) {
                free_all(out); return D2R_DS1_ERR_BAD_COUNT;
            }
            d2r_ds1_npc *npc = &out->npcs[i];
            npc->x = px;
            npc->y = py;
            npc->path_count = (uint32_t)npaths;
            if (npaths > 0) {
                npc->paths = (d2r_ds1_path *)calloc((size_t)npaths,
                                                    sizeof(d2r_ds1_path));
                if (!npc->paths) { free_all(out); return D2R_DS1_ERR_NOMEM; }
            }
            size_t stride = version > 15 ? 12u : 8u;
            if (len - off < (size_t)npaths * stride) {
                free_all(out); return D2R_DS1_ERR_TRUNCATED;
            }
            for (int32_t p = 0; p < npaths; p++) {
                d2r_ds1_path *pt = &npc->paths[p];
                if (!rd_i32(data, len, off + 0, &pt->x) ||
                    !rd_i32(data, len, off + 4, &pt->y)) {
                    free_all(out); return D2R_DS1_ERR_TRUNCATED;
                }
                pt->action = 0;
                if (version > 15) {
                    if (!rd_i32(data, len, off + 8, &pt->action)) {
                        free_all(out); return D2R_DS1_ERR_TRUNCATED;
                    }
                }
                off += stride;
            }
        }
    }

    return D2R_DS1_OK;
}

int d2r_ds1_from_file(d2r_ds1 *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (!out || !path || !out_bytes || !out_len) return D2R_DS1_ERR_ARG;
    *out_bytes = NULL;
    *out_len = 0;
    memset(out, 0, sizeof *out);

    /* Self-contained slurp so tests link ds1.c alone (fleet Makefile rule). */
    FILE *f = fopen(path, "rb");
    if (!f) return D2R_DS1_ERR_TRUNCATED;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_DS1_ERR_TRUNCATED; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return D2R_DS1_ERR_TRUNCATED; }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1u);
    if (!buf) { fclose(f); return D2R_DS1_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_DS1_ERR_TRUNCATED;
    }
    fclose(f);

    int rc = d2r_ds1_parse(out, buf, (size_t)sz);
    if (rc != D2R_DS1_OK) {
        d2r_ds1_free(out);
        free(buf);
        return rc;
    }
    *out_bytes = buf;
    *out_len = (size_t)sz;
    return D2R_DS1_OK;
}

void d2r_ds1_free(d2r_ds1 *d) {
    if (!d) return;
    free_all(d);
    memset(d, 0, sizeof *d);
}
