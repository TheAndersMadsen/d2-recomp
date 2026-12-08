/* d2r/dcc.c — Diablo II DCC decoder (bit-level sprite animation).
 *
 * Clean-room C11 implementation of the well-documented DCC pipeline
 (Paul Siramy's spec as summarized in docs/research/formats.md §2, with the
 algorithm cross-checked against the GPL reference decoders in reference/
 — layout facts only, no code copied). See d2r/dcc.h for the format tour.
 *
 * Hardening strategy: one bounds-checked bit reader with an overrun latch;
 * every count validated before allocation; every palette/value indexed
 * through range checks. Malformed input => error code, never UB.
 */
#include "d2r/dcc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Bit reader — DCC bit order is LSB-first within each byte
 * ------------------------------------------------------------------ */

typedef struct {
    const uint8_t *data;
    size_t         end;     /* exclusive bit limit (file or substream) */
    size_t         bitpos;  /* absolute bit offset                    */
    int            overrun; /* latched: a read crossed the end        */
} bitsrc;

static uint32_t bits_get(bitsrc *b, unsigned n) {
    uint32_t v = 0;
    if (n == 0) return 0;
    if (b->overrun || b->bitpos > b->end || n > b->end - b->bitpos) {
        b->overrun = 1;
        return 0;
    }
    for (unsigned i = 0; i < n; i++) {
        v |= (uint32_t)((b->data[b->bitpos >> 3] >> (b->bitpos & 7u)) & 1u)
             << i;
        b->bitpos++;
    }
    return v;
}

/* Sign-extend an n-bit field (DCC offsets are n-bit two's complement;
 * a 1-bit field of 1 means -1, matching the reference semantics). */
static int32_t bits_get_signed(bitsrc *b, unsigned n) {
    uint32_t v = bits_get(b, n);
    if (n == 0 || n > 32) return 0;
    if (n == 1) return v ? -1 : 0;
    if (n < 32 && (v & (1u << (n - 1)))) v |= 0xFFFFFFFFu << n;
    return v <= INT32_MAX ? (int32_t)v : -1 - (int32_t)(UINT32_MAX - v);
}

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */

const char *d2r_dcc_errstr(int err) {
    switch (err) {
    case D2R_DCC_OK:          return "ok";
    case D2R_DCC_ERR_ARG:     return "bad argument";
    case D2R_DCC_ERR_SIGNATURE: return "bad signature (want 0x74)";
    case D2R_DCC_ERR_TAG:     return "bad tag (want 1)";
    case D2R_DCC_ERR_TRUNCATED: return "truncated dcc";
    case D2R_DCC_ERR_BAD_COUNT: return "absurd direction/frame count";
    case D2R_DCC_ERR_BAD_DIM: return "bad frame/direction box";
    case D2R_DCC_ERR_BAD_OFFSET: return "direction offset out of range";
    case D2R_DCC_ERR_OVERFLOW: return "pixel stream/palette overrun";
    case D2R_DCC_ERR_UNSUPPORTED: return "optional bytes / bottom-up frame";
    case D2R_DCC_ERR_NOMEM:   return "out of memory";
    default:                  return "unknown error";
    }
}

/* 4-bit field -> actual bit width (the "crazy bit table"). */
static const uint8_t k_crazy_bits[16] = {
    0, 1, 2, 4, 6, 8, 10, 12, 14, 16, 20, 24, 26, 28, 30, 32
};

/* ------------------------------------------------------------------ *
 * Header
 * ------------------------------------------------------------------ */

static int rd_u32le(const uint8_t *d, size_t len, size_t off, uint32_t *out) {
    if (off > len || len - off < 4) return 0;
    *out = (uint32_t)d[off] | ((uint32_t)d[off + 1] << 8) |
           ((uint32_t)d[off + 2] << 16) | ((uint32_t)d[off + 3] << 24);
    return 1;
}

int d2r_dcc_parse(d2r_dcc *out, const uint8_t *data, size_t len) {
    if (!out) return D2R_DCC_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!data || len > SIZE_MAX / 8u) return D2R_DCC_ERR_ARG;

    if (len < 15) return D2R_DCC_ERR_TRUNCATED;
    out->data = data;
    out->len = len;

    out->signature = data[0];
    if (out->signature != 0x74) return D2R_DCC_ERR_SIGNATURE;
    out->version = data[1];
    out->directions = data[2];
    if (out->directions < 1 || out->directions > D2R_DCC_MAX_DIRECTIONS)
        return D2R_DCC_ERR_BAD_COUNT;
    if (!rd_u32le(data, len, 3, &out->frames_per_direction))
        return D2R_DCC_ERR_TRUNCATED;
    if (out->frames_per_direction < 1 ||
        out->frames_per_direction > D2R_DCC_MAX_FRAMES)
        return D2R_DCC_ERR_BAD_COUNT;
    if (!rd_u32le(data, len, 7, &out->tag)) return D2R_DCC_ERR_TRUNCATED;
    if (out->tag != 1) return D2R_DCC_ERR_TAG;
    if (!rd_u32le(data, len, 11, &out->total_size_coded))
        return D2R_DCC_ERR_TRUNCATED; /* decoded-size hint; not enforced   */

    if (15u + (size_t)out->directions * 4u > len)
        return D2R_DCC_ERR_TRUNCATED;

    uint32_t *offs =
        (uint32_t *)malloc((size_t)out->directions * sizeof(uint32_t));
    if (!offs) return D2R_DCC_ERR_NOMEM;
    for (uint32_t i = 0; i < out->directions; i++) {
        uint32_t off;
        if (!rd_u32le(data, len, 15u + (size_t)i * 4u, &off)) {
            free(offs);
            return D2R_DCC_ERR_TRUNCATED;
        }
        if ((size_t)off >= len) {
            free(offs);
            return D2R_DCC_ERR_BAD_OFFSET;
        }
        offs[i] = off;
    }
    out->direction_offsets = offs;
    return D2R_DCC_OK;
}

int d2r_dcc_from_file(d2r_dcc *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (!out || !path || !out_bytes || !out_len) return D2R_DCC_ERR_ARG;
    *out_bytes = NULL;
    *out_len = 0;
    memset(out, 0, sizeof *out);

    FILE *f = fopen(path, "rb");
    if (!f) return D2R_DCC_ERR_TRUNCATED;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_DCC_ERR_TRUNCATED; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return D2R_DCC_ERR_TRUNCATED;
    }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1u);
    if (!buf) { fclose(f); return D2R_DCC_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_DCC_ERR_TRUNCATED;
    }
    fclose(f);

    int rc = d2r_dcc_parse(out, buf, (size_t)sz);
    if (rc != D2R_DCC_OK) {
        d2r_dcc_free(out);
        free(buf);
        return rc;
    }
    *out_bytes = buf;
    *out_len = (size_t)sz;
    return D2R_DCC_OK;
}

void d2r_dcc_free(d2r_dcc *d) {
    if (!d) return;
    free((void *)d->direction_offsets);
    memset(d, 0, sizeof *d);
}

/* ------------------------------------------------------------------ *
 * Cells
 * ------------------------------------------------------------------ */

typedef struct {
    int32_t x, y; /* offset relative to the direction box origin       */
    uint32_t w, h;
} dcc_cell;

/* Width of the first cell column for a span starting at `pos` in a 4-px
 * grid, then the standard partial-cell tiling rule (Go recalculateCells).
 * Signed math throughout: size can be smaller than the first cell width. */
static uint32_t frame_cell_count(int32_t pos, uint32_t size) {
    uint32_t first = 4u - ((uint32_t)pos & 3u);
    int64_t rem = (int64_t)size - (int64_t)first;
    if (rem <= 1) return 1;
    uint32_t tmp = (uint32_t)(rem - 1);
    uint32_t n = 2u + tmp / 4u;
    if ((tmp & 3u) == 0) n--;
    return n;
}

static void frame_cell_sizes(int32_t pos, uint32_t size, uint32_t n,
                             uint32_t *out) {
    uint32_t first = 4u - ((uint32_t)pos & 3u);
    if (n == 1) {
        out[0] = size;
        return;
    }
    out[0] = first;
    for (uint32_t i = 1; i < n - 1; i++) out[i] = 4;
    out[n - 1] = size - first - 4u * (n - 2u);
}

typedef struct {
    dcc_cell *cells;
    uint32_t  nw, nh; /* cells per row / per column for this frame     */
} frame_tiles;

/* Tile a frame's box with 4-px cells (partial first column/row, remainder
 * in the last cell), offsets relative to the direction box origin. */
static int frame_tiles_build(const d2r_dcc_dir *dir, const d2r_dcc_frame *fr,
                             frame_tiles *ft) {
    int32_t fx = fr->min_x - dir->min_x;
    int32_t fy = fr->min_y - dir->min_y;
    ft->nw = frame_cell_count(fx, fr->box_w);
    ft->nh = frame_cell_count(fy, fr->box_h);
    ft->cells = (dcc_cell *)malloc((size_t)ft->nw * ft->nh * sizeof(dcc_cell));
    if (!ft->cells) return 0;

    uint32_t *ws = (uint32_t *)malloc((size_t)ft->nw * sizeof(uint32_t));
    uint32_t *hs = (uint32_t *)malloc((size_t)ft->nh * sizeof(uint32_t));
    if (!ws || !hs) {
        free(ws);
        free(hs);
        free(ft->cells);
        ft->cells = NULL;
        return 0;
    }
    frame_cell_sizes(fx, fr->box_w, ft->nw, ws);
    frame_cell_sizes(fy, fr->box_h, ft->nh, hs);

    uint32_t k = 0;
    int32_t cy = fy;
    for (uint32_t y = 0; y < ft->nh; y++) {
        int32_t cx = fx;
        for (uint32_t x = 0; x < ft->nw; x++) {
            ft->cells[k].x = cx;
            ft->cells[k].y = cy;
            ft->cells[k].w = ws[x];
            ft->cells[k].h = hs[y];
            k++;
            cx += (int32_t)ws[x];
        }
        cy += (int32_t)hs[y];
    }
    free(ws);
    free(hs);
    return 1;
}

/* ------------------------------------------------------------------ *
 * Pixel buffer fill (pass 1) and frame generation (pass 2)
 * ------------------------------------------------------------------ */

typedef struct {
    uint8_t val[4];
    int32_t frame;        /* frame that last wrote this entry, or -1     */
    int32_t frame_cell;   /* raster index of that cell within the frame  */
} pb_entry;

static int popcount4(uint32_t m) {
    int c = 0;
    while (m) {
        c += (int)(m & 1u);
        m >>= 1;
    }
    return c;
}

int d2r_dcc_decode_direction(const d2r_dcc *d, uint32_t di,
                             d2r_dcc_dir *out) {
    if (!out) return D2R_DCC_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!d || !d->data || !d->direction_offsets || di >= d->directions ||
        d->directions > D2R_DCC_MAX_DIRECTIONS ||
        d->frames_per_direction == 0 ||
        d->frames_per_direction > D2R_DCC_MAX_FRAMES || d->len > SIZE_MAX / 8u)
        return D2R_DCC_ERR_ARG;
    out->direction = di;

    size_t start = d->direction_offsets[di], end = d->len;
    if (start >= end) return D2R_DCC_ERR_BAD_OFFSET;
    /* Direction slots may be out of order or share a payload. The next
     * greater offset bounds this direction, independent of slot order. */
    for (uint32_t i = 0; i < d->directions; i++) {
        size_t off = d->direction_offsets[i];
        if (off > start && off < end) end = off;
    }
    size_t end_bits = end * 8u;
    bitsrc bs = { d->data, end_bits, start * 8u, 0 };

    /* ---- direction header ---- */
    out->out_size_coded = bits_get(&bs, 32);
    out->compression_flags = bits_get(&bs, 2);
    out->var0_bits        = k_crazy_bits[bits_get(&bs, 4)];
    out->width_bits       = k_crazy_bits[bits_get(&bs, 4)];
    out->height_bits      = k_crazy_bits[bits_get(&bs, 4)];
    out->xoffset_bits     = k_crazy_bits[bits_get(&bs, 4)];
    out->yoffset_bits     = k_crazy_bits[bits_get(&bs, 4)];
    out->optional_bits    = k_crazy_bits[bits_get(&bs, 4)];
    out->coded_bytes_bits = k_crazy_bits[bits_get(&bs, 4)];
    if (bs.overrun) return D2R_DCC_ERR_TRUNCATED;

    if (out->optional_bits > 32u || out->coded_bytes_bits > 32u ||
        out->width_bits > 32u || out->height_bits > 32u ||
        out->xoffset_bits > 32u || out->yoffset_bits > 32u)
        return D2R_DCC_ERR_TRUNCATED;

    /* ---- frame headers ---- */
    uint32_t nframes = d->frames_per_direction;
    out->frames_per_direction = nframes;
    out->frames = (d2r_dcc_frame *)calloc(nframes, sizeof(d2r_dcc_frame));
    if (!out->frames) return D2R_DCC_ERR_NOMEM;

    int64_t minx = INT64_MAX, miny = INT64_MAX;
    int64_t maxx = INT64_MIN, maxy = INT64_MIN;

    for (uint32_t f = 0; f < nframes; f++) {
        d2r_dcc_frame *fr = &out->frames[f];
        fr->variable0 = bits_get(&bs, out->var0_bits);
        fr->width = bits_get(&bs, out->width_bits);
        fr->height = bits_get(&bs, out->height_bits);
        fr->x_offset = bits_get_signed(&bs, out->xoffset_bits);
        fr->y_offset = bits_get_signed(&bs, out->yoffset_bits);
        fr->optional_bytes = bits_get(&bs, out->optional_bits);
        fr->coded_bytes = bits_get(&bs, out->coded_bytes_bits);
        fr->bottom_up = bits_get(&bs, 1);
        if (bs.overrun) {
            d2r_dcc_dir_free(out);
            return D2R_DCC_ERR_TRUNCATED;
        }
        if (fr->optional_bytes != 0 || fr->bottom_up != 0) {
            d2r_dcc_dir_free(out);
            return D2R_DCC_ERR_UNSUPPORTED;
        }
        /* Box: x anchors the left edge, y anchors the BOTTOM row. */
        int64_t top = (int64_t)fr->y_offset - fr->height + 1;
        if (fr->width == 0 || fr->height == 0 ||
            fr->width > D2R_DCC_MAX_DIM || fr->height > D2R_DCC_MAX_DIM ||
            top < INT32_MIN || top > INT32_MAX) {
            d2r_dcc_dir_free(out);
            return D2R_DCC_ERR_BAD_DIM;
        }
        fr->min_x = fr->x_offset;
        fr->min_y = (int32_t)top;
        fr->box_w = fr->width;
        fr->box_h = fr->height;

        int64_t rx = (int64_t)fr->min_x, ry = (int64_t)fr->min_y;
        int64_t x1 = rx + (int64_t)fr->box_w, y1 = ry + (int64_t)fr->box_h;
        if (rx < minx) minx = rx;
        if (ry < miny) miny = ry;
        if (x1 > maxx) maxx = x1;
        if (y1 > maxy) maxy = y1;
    }

    if (minx == INT64_MAX) { /* no frames (cannot happen: count >= 1) */
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_BAD_DIM;
    }
    int64_t bw = maxx - minx, bh = maxy - miny;
    if (bw < 1 || bh < 1 || bw > D2R_DCC_MAX_DIM || bh > D2R_DCC_MAX_DIM ||
        bw * bh > (int64_t)D2R_DCC_MAX_PIXELS) {
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_BAD_DIM;
    }
    out->min_x = (int32_t)minx;
    out->min_y = (int32_t)miny;
    out->width = (uint32_t)bw;
    out->height = (uint32_t)bh;

    /* ---- sub-stream sizes ---- */
    if (out->compression_flags & 2u)
        out->equal_cells_decl = bits_get(&bs, 20);
    out->pixel_mask_decl = bits_get(&bs, 20);
    if (out->compression_flags & 1u) {
        out->encoding_decl = bits_get(&bs, 20);
        out->raw_pixels_decl = bits_get(&bs, 20);
    }
    if (bs.overrun) {
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_TRUNCATED;
    }

    /* ---- 256-bit valid-palette bitmap -> compacted list ---- */
    uint32_t pc = 0;
    for (uint32_t i = 0; i < 256; i++) {
        if (bits_get(&bs, 1)) {
            if (pc >= 256) {
                d2r_dcc_dir_free(out);
                return D2R_DCC_ERR_TRUNCATED;
            }
            out->palette_map[pc++] = (uint8_t)i;
        }
    }
    out->palette_count = pc;
    if (bs.overrun) {
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_TRUNCATED;
    }

    /* ---- split the five sub-streams, preserving bit phase ---- */
    size_t base = bs.bitpos;
    size_t ec_pos = base;
    uint64_t declared = (uint64_t)out->equal_cells_decl + out->pixel_mask_decl +
                        out->encoding_decl + out->raw_pixels_decl;
    if (declared > end_bits - base) {
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_TRUNCATED;
    }
    size_t pm_pos = ec_pos + out->equal_cells_decl;
    size_t et_pos = pm_pos + out->pixel_mask_decl;
    size_t rp_pos = et_pos + out->encoding_decl;
    size_t pcd_pos = rp_pos + out->raw_pixels_decl;

    bitsrc ec = { d->data, pm_pos, ec_pos, 0 };
    bitsrc pm = { d->data, et_pos, pm_pos, 0 };
    bitsrc et = { d->data, rp_pos, et_pos, 0 };
    bitsrc rp = { d->data, pcd_pos, rp_pos, 0 };
    bitsrc pcd = { d->data, end_bits, pcd_pos, 0 };

    /* ---- tile the cells (once, shared by both passes) ---- */
    uint32_t hcc = 1u + (out->width - 1u) / 4u;
    uint32_t vcc = 1u + (out->height - 1u) / 4u;

    frame_tiles *tiles =
        (frame_tiles *)calloc(nframes, sizeof(frame_tiles));
    if (!tiles) {
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_NOMEM;
    }
    size_t total_pb = 0;
    for (uint32_t f = 0; f < nframes; f++) {
        if (!frame_tiles_build(out, &out->frames[f], &tiles[f])) {
            for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
            free(tiles);
            d2r_dcc_dir_free(out);
            return D2R_DCC_ERR_NOMEM;
        }
        size_t count = (size_t)tiles[f].nw * tiles[f].nh;
        if (count > SIZE_MAX / sizeof(pb_entry) - total_pb) {
            for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
            free(tiles);
            d2r_dcc_dir_free(out);
            return D2R_DCC_ERR_BAD_COUNT;
        }
        total_pb += count;
    }

    pb_entry *pb = (pb_entry *)malloc((size_t)total_pb * sizeof(pb_entry));
    pb_entry **cellbuf =
        (pb_entry **)calloc((size_t)hcc * vcc, sizeof(pb_entry *));
    if (!pb || !cellbuf) {
        free(pb);
        free(cellbuf);
        for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
        free(tiles);
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_NOMEM;
    }
    size_t pb_used = 0;
    int pass1_err = D2R_DCC_OK;

    /* ---- pass 1: fill the pixel buffer ---- */
    for (uint32_t f = 0; f < nframes && pass1_err == D2R_DCC_OK; f++) {
        const frame_tiles *ft = &tiles[f];
        int32_t ox = (out->frames[f].min_x - out->min_x) / 4;
        int32_t oy = (out->frames[f].min_y - out->min_y) / 4;

        for (uint32_t cy = 0; cy < ft->nh && pass1_err == D2R_DCC_OK; cy++) {
            for (uint32_t cx = 0; cx < ft->nw; cx++) {
                uint32_t cur = (uint32_t)(ox + (int32_t)cx) +
                               (uint32_t)(oy + (int32_t)cy) * hcc;
                uint32_t mask;
                if (cellbuf[cur]) {
                    uint32_t eq = 0;
                    if (out->compression_flags & 2u) {
                        eq = bits_get(&ec, 1);
                        out->equal_cells_read++;
                    }
                    if (eq) continue; /* equal cell: copy at pass 2      */
                    mask = bits_get(&pm, 4);
                    out->pixel_mask_read += 4;
                } else {
                    mask = 0xF; /* first touch: all four slots encoded   */
                }

                uint32_t stack[4];
                uint32_t last = 0;
                uint32_t decoded = 0;
                int nbits = popcount4(mask);
                uint32_t enc = 0;
                if (nbits > 0 && (out->compression_flags & 1u)) {
                    enc = bits_get(&et, 1);
                    out->encoding_read++;
                }
                for (int i = 0; i < nbits; i++) {
                    if (enc) {
                        stack[i] = bits_get(&rp, 8);
                        out->raw_pixels_read += 8;
                    } else {
                        uint32_t v = last, disp;
                        do {
                            disp = bits_get(&pcd, 4);
                            out->pixel_code_read += 4;
                            v += disp;
                        } while (disp == 15 && !pcd.overrun &&
                                 v < out->palette_count);
                        stack[i] = v;
                    }
                    if (stack[i] == last) { /* zero displacement: stop     */
                        stack[i] = 0;
                        break;
                    }
                    /* Check before narrowing to uint8_t; e.g. code 256
                     * must never wrap into palette_map[0]. */
                    if (stack[i] >= out->palette_count) {
                        pass1_err = D2R_DCC_ERR_OVERFLOW;
                        break;
                    }
                    last = stack[i];
                    decoded++;
                }
                if (ec.overrun || pm.overrun || et.overrun || rp.overrun ||
                    pcd.overrun) pass1_err = D2R_DCC_ERR_TRUNCATED;
                if (pass1_err != D2R_DCC_OK) break;

                pb_entry *e = &pb[pb_used++];
                pb_entry *old = cellbuf[cur];
                int32_t cur_idx = (int32_t)decoded - 1;
                for (int i = 0; i < 4; i++) {
                    if (mask & (1u << i)) {
                        if (cur_idx >= 0)
                            e->val[i] = (uint8_t)stack[cur_idx--];
                        else
                            e->val[i] = 0;
                    } else {
                        e->val[i] = old ? old->val[i] : 0;
                    }
                }
                cellbuf[cur] = e;
                e->frame = (int32_t)f;
                e->frame_cell = (int32_t)(cx + cy * ft->nw);
            }
        }
    }
    if (pass1_err != D2R_DCC_OK) {
        free(pb);
        free(cellbuf);
        for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
        free(tiles);
        d2r_dcc_dir_free(out);
        return pass1_err;
    }

    /* Map raw codes -> real palette indices. */
    for (size_t i = 0; i < pb_used; i++) {
        for (int k = 0; k < 4; k++) {
            if (pb[i].val[k] >= out->palette_count) {
                free(pb);
                free(cellbuf);
                for (uint32_t t = 0; t < nframes; t++) free(tiles[t].cells);
                free(tiles);
                d2r_dcc_dir_free(out);
                return D2R_DCC_ERR_OVERFLOW;
            }
            pb[i].val[k] = out->palette_map[pb[i].val[k]];
        }
    }

    /* ---- pass 2: generate frame pixels ---- */
    uint32_t W = out->width;
    uint32_t dbuf_h = out->height;
    uint8_t *dbuf = (uint8_t *)calloc((size_t)W * dbuf_h, 1);
    if (!dbuf) {
        free(pb);
        free(cellbuf);
        for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
        free(tiles);
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_NOMEM;
    }

    /* Per-direction-cell "last placement" for equal-cell copies. */
    int32_t *last_x = (int32_t *)malloc((size_t)hcc * vcc * sizeof(int32_t));
    int32_t *last_y = (int32_t *)malloc((size_t)hcc * vcc * sizeof(int32_t));
    uint32_t *last_w = (uint32_t *)malloc((size_t)hcc * vcc * sizeof(uint32_t));
    uint32_t *last_h = (uint32_t *)malloc((size_t)hcc * vcc * sizeof(uint32_t));
    if (!last_x || !last_y || !last_w || !last_h) {
        free(last_x); free(last_y); free(last_w); free(last_h);
        free(dbuf); free(pb); free(cellbuf);
        for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
        free(tiles);
        d2r_dcc_dir_free(out);
        return D2R_DCC_ERR_NOMEM;
    }
    for (uint32_t i = 0; i < hcc * vcc; i++) {
        last_x[i] = -1;
        last_y[i] = -1;
        last_w[i] = 0;
        last_h[i] = 0;
    }

    size_t pbi = 0; /* pixel-buffer cursor, in lockstep with pass 1  */
    int rc = D2R_DCC_OK;
    for (uint32_t f = 0; f < nframes; f++) {
        d2r_dcc_frame *fr = &out->frames[f];
        const frame_tiles *ft = &tiles[f];

        uint32_t c = 0;
        for (uint32_t cy = 0; cy < ft->nh; cy++) {
            for (uint32_t cx = 0; cx < ft->nw; cx++, c++) {
                const dcc_cell *cell = &ft->cells[cx + cy * ft->nw];
                uint32_t gx = (uint32_t)(cell->x / 4);
                uint32_t gy = (uint32_t)(cell->y / 4);
                uint32_t gi = gx + gy * hcc;

                int matched = (pbi < pb_used &&
                               pb[pbi].frame == (int32_t)f &&
                               pb[pbi].frame_cell == (int32_t)c);

                if (cell->w == 0 || cell->h == 0) {
                    if (matched) pbi++;
                    continue;
                }

                if (!matched) {
                    /* Equal-cell path: copy from the cell's previous
                     * placement (same size) or clear it. */
                    if (last_w[gi] == cell->w && last_h[gi] == cell->h &&
                        last_x[gi] >= 0) {
                        for (uint32_t i = 0; i < cell->h; i++) {
                            /* Copy bottom first when moving downward,
                             * preserving source rows and overlapping spans. */
                            uint32_t y = cell->y > last_y[gi] ?
                                         cell->h - 1u - i : i;
                            memmove(dbuf + (size_t)(cell->y + y) * W + cell->x,
                                    dbuf + (size_t)(last_y[gi] + y) * W +
                                       last_x[gi],
                                   cell->w);
                        }
                    } else {
                        for (uint32_t y = 0; y < cell->h; y++) {
                            memset(dbuf + (size_t)(cell->y + y) * W + cell->x,
                                   0, cell->w);
                        }
                    }
                } else {
                    pb_entry *e = &pb[pbi];
                    if (e->val[0] == e->val[1]) {
                        for (uint32_t y = 0; y < cell->h; y++) {
                            memset(dbuf + (size_t)(cell->y + y) * W + cell->x,
                                   e->val[0], cell->w);
                        }
                    } else {
                        unsigned code_bits =
                            (e->val[1] != e->val[2]) ? 2u : 1u;
                        for (uint32_t y = 0; y < cell->h; y++) {
                            uint8_t *row =
                                dbuf + (size_t)(cell->y + y) * W + cell->x;
                            for (uint32_t x = 0; x < cell->w; x++) {
                                uint32_t code = bits_get(&pcd, code_bits);
                                out->pixel_code_read += code_bits;
                                row[x] = e->val[code & ((1u << code_bits) - 1u)];
                            }
                        }
                    }
                    pbi++;
                }

                last_x[gi] = cell->x;
                last_y[gi] = cell->y;
                last_w[gi] = cell->w;
                last_h[gi] = cell->h;
            }
        }

        /* Crop the frame box out of the direction buffer. */
        if (fr->box_w && fr->box_h) {
            fr->pixels = (uint8_t *)malloc((size_t)fr->box_w * fr->box_h);
            if (!fr->pixels) {
                rc = D2R_DCC_ERR_NOMEM;
                break;
            } else {
                int32_t fx = fr->min_x - out->min_x;
                int32_t fy = fr->min_y - out->min_y;
                for (uint32_t y = 0; y < fr->box_h; y++) {
                    memcpy(fr->pixels + (size_t)y * fr->box_w,
                           dbuf + (size_t)(fy + (int32_t)y) * W + fx,
                           fr->box_w);
                }
            }
        }
    }

    if (pcd.overrun) rc = D2R_DCC_ERR_OVERFLOW;

    out->streams_exact =
        (out->equal_cells_read == out->equal_cells_decl) &&
        (out->pixel_mask_read == out->pixel_mask_decl) &&
        (out->encoding_read == out->encoding_decl) &&
        (out->raw_pixels_read == out->raw_pixels_decl);

    free(last_x);
    free(last_y);
    free(last_w);
    free(last_h);
    free(dbuf);
    free(pb);
    free(cellbuf);
    for (uint32_t i = 0; i < nframes; i++) free(tiles[i].cells);
    free(tiles);
    if (rc != D2R_DCC_OK) d2r_dcc_dir_free(out);
    return rc;
}

void d2r_dcc_dir_free(d2r_dcc_dir *dir) {
    if (!dir) return;
    if (dir->frames) {
        for (uint32_t i = 0; i < dir->frames_per_direction; i++)
            free(dir->frames[i].pixels);
    }
    free(dir->frames);
    memset(dir, 0, sizeof *dir);
}
