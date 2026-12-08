/* d2r/dc6.c — Diablo II DC6 parser + RLE decoder.
 *
 * Design notes:
 *  - Frames are reached THROUGH the file's frame-pointer table (duplicates
 *    allowed — shared frames are the norm in sheet files), matching
 *    D2CMP InitCellFile semantics rather than the sequential walk the Go
 *    reference does.
 *  - Every multi-byte read goes through bounds-checked little-endian
 *    helpers; a truncated or hostile file produces an error return, and the
 *    fuzz tests in dc6_test.c exercise every truncation offset.
 *  - RLE decode writes bottom-up (flipped==0) or top-down (flipped==1) and
 *    refuses scanlines whose runs overflow the canvas width.
 */
#include "d2r/dc6.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Bounds-checked LE readers (return false when the buffer is too small)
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

const char *d2r_dc6_errstr(int err) {
    if (err < 0 && err >= -D2R_DC6_ERR_NOMEM) err = -err;
    switch (err) {
    case D2R_DC6_OK:          return "ok";
    case D2R_DC6_ERR_ARG:     return "bad argument";
    case D2R_DC6_ERR_TRUNCATED: return "truncated dc6";
    case D2R_DC6_ERR_BAD_COUNT: return "absurd direction/frame count";
    case D2R_DC6_ERR_BAD_POINTER: return "frame pointer out of range";
    case D2R_DC6_ERR_BAD_DIM: return "bad frame dimensions";
    case D2R_DC6_ERR_OVERFLOW: return "rle overrun";
    case D2R_DC6_ERR_NOMEM:   return "out of memory";
    default:                  return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Parse
 * ------------------------------------------------------------------ */

int d2r_dc6_parse(d2r_dc6 *out, const uint8_t *data, size_t len) {
    if (!out) return D2R_DC6_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!data) return D2R_DC6_ERR_ARG;

    if (len < 0x18) return D2R_DC6_ERR_TRUNCATED; /* fixed header */

    out->data = data;
    out->len = len;

    int32_t v;
    size_t off = 0;

    if (!rd_i32(data, len, off, &v)) return D2R_DC6_ERR_TRUNCATED;
    out->version = v;
    off += 4;
    if (!rd_u32(data, len, off, &out->flags)) return D2R_DC6_ERR_TRUNCATED;
    off += 4;
    if (!rd_u32(data, len, off, &out->encoding)) return D2R_DC6_ERR_TRUNCATED;
    off += 4;
    off += 4; /* termination filler, opaque */
    if (!rd_u32(data, len, off, &out->directions)) return D2R_DC6_ERR_TRUNCATED;
    off += 4;
    if (!rd_u32(data, len, off, &out->frames_per_direction))
        return D2R_DC6_ERR_TRUNCATED;
    off += 4;

    /* Guard the product before multiplying. */
    uint64_t count = (uint64_t)out->directions * out->frames_per_direction;
    if (count == 0 || count > D2R_DC6_MAX_FRAME_POINTERS)
        return D2R_DC6_ERR_BAD_COUNT;
    out->frame_count = (uint32_t)count;

    if (off + (size_t)count * 4u > len) return D2R_DC6_ERR_TRUNCATED;

    out->frame_pointers =
        (uint32_t *)malloc((size_t)count * sizeof(uint32_t));
    out->frames = (d2r_dc6_frame *)malloc((size_t)count * sizeof(*out->frames));
    if (!out->frame_pointers || !out->frames) {
        d2r_dc6_free(out);
        return D2R_DC6_ERR_NOMEM;
    }

    for (uint32_t i = 0; i < out->frame_count; i++) {
        if (!rd_u32(data, len, off, &out->frame_pointers[i]))
            return D2R_DC6_ERR_TRUNCATED; /* unreachable given the check */
        off += 4;
    }

    /* Parse every frame header through its pointer. Shared pointers simply
     * parse twice — that is the point. */
    for (uint32_t i = 0; i < out->frame_count; i++) {
        uint32_t p = out->frame_pointers[i];
        if ((size_t)p >= len) {
            d2r_dc6_free(out);
            return D2R_DC6_ERR_BAD_POINTER;
        }
        d2r_dc6_frame *fr = &out->frames[i];
        size_t fo = p;
        if (len - fo < 32) {
            d2r_dc6_free(out);
            return D2R_DC6_ERR_TRUNCATED;
        }
        if (!rd_u32(data, len, fo + 0, &fr->flipped) ||
            !rd_u32(data, len, fo + 4, &fr->width) ||
            !rd_u32(data, len, fo + 8, &fr->height) ||
            !rd_i32(data, len, fo + 12, &fr->offset_x) ||
            !rd_i32(data, len, fo + 16, &fr->offset_y) ||
            !rd_u32(data, len, fo + 20, &fr->unknown) ||
            !rd_u32(data, len, fo + 24, &fr->next_block) ||
            !rd_u32(data, len, fo + 28, &fr->length)) {
            d2r_dc6_free(out);
            return D2R_DC6_ERR_TRUNCATED;
        }
        if (fr->width == 0 || fr->height == 0 ||
            fr->width > D2R_DC6_MAX_DIM || fr->height > D2R_DC6_MAX_DIM) {
            d2r_dc6_free(out);
            return D2R_DC6_ERR_BAD_DIM;
        }
        fo += 32;
        if ((uint64_t)fo + fr->length + 3 > (uint64_t)len) {
            d2r_dc6_free(out);
            return D2R_DC6_ERR_TRUNCATED;
        }
        fr->rle = data + fo;
    }
    return D2R_DC6_OK;
}

int d2r_dc6_from_file(d2r_dc6 *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (!out || !path || !out_bytes || !out_len) return D2R_DC6_ERR_ARG;
    *out_bytes = NULL;
    *out_len = 0;
    memset(out, 0, sizeof *out);

    /* Self-contained slurp so tests link dc6.c alone (fleet Makefile rule). */
    FILE *f = fopen(path, "rb");
    if (!f) return D2R_DC6_ERR_TRUNCATED;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_DC6_ERR_TRUNCATED; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return D2R_DC6_ERR_TRUNCATED; }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1u);
    if (!buf) { fclose(f); return D2R_DC6_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_DC6_ERR_TRUNCATED;
    }
    fclose(f);

    int rc = d2r_dc6_parse(out, buf, (size_t)sz);
    if (rc != D2R_DC6_OK) {
        d2r_dc6_free(out);
        free(buf);
        return rc;
    }
    *out_bytes = buf;
    *out_len = (size_t)sz;
    return D2R_DC6_OK;
}

void d2r_dc6_free(d2r_dc6 *d) {
    if (!d) return;
    free(d->frame_pointers);
    free(d->frames);
    memset(d, 0, sizeof *d);
}

/* ------------------------------------------------------------------ *
 * RLE decode
 * ------------------------------------------------------------------ */

long d2r_dc6_decode_frame(const d2r_dc6 *d, uint32_t frame_index,
                          uint8_t *out_indices, size_t out_len) {
    if (!d || !d->frames || !out_indices) return -D2R_DC6_ERR_ARG;
    if (frame_index >= d->frame_count) return -D2R_DC6_ERR_ARG;

    const d2r_dc6_frame *fr = &d->frames[frame_index];
    if (!fr->rle || fr->width == 0 || fr->height == 0 ||
        fr->width > D2R_DC6_MAX_DIM || fr->height > D2R_DC6_MAX_DIM)
        return -D2R_DC6_ERR_BAD_DIM;
    uint64_t area = (uint64_t)fr->width * fr->height;
    if (area > SIZE_MAX || area > LONG_MAX) return -D2R_DC6_ERR_OVERFLOW;
    size_t npix = (size_t)area;
    if (out_len < npix) return -D2R_DC6_ERR_ARG;

    memset(out_indices, 0, npix);

    const uint8_t *p = fr->rle;
    size_t remaining = fr->length;

    /* Scanlines are stored bottom-up (last row first); flipped==1 stores
     * them top-down. x walks left->right either way. */
    int32_t y = fr->flipped ? 0 : (int32_t)fr->height - 1;
    const int32_t y_last = fr->flipped ? (int32_t)fr->height - 1 : 0;
    const int32_t y_step = fr->flipped ? 1 : -1;
    uint32_t x = 0;

    for (;;) {
        if (remaining == 0) return -D2R_DC6_ERR_OVERFLOW;
        uint8_t b = *p++;
        remaining--;

        if (b == 0x80) { /* end of scanline */
            if (y == y_last) break;
            y += y_step;
            x = 0;
            continue;
        }

        if (b & 0x80) { /* transparent run */
            x += (uint32_t)(b & 0x7F);
        } else { /* opaque run: b pixels follow */
            if (x + (uint32_t)b > fr->width) return -D2R_DC6_ERR_OVERFLOW;
            if (remaining < (size_t)b) return -D2R_DC6_ERR_OVERFLOW;
            uint8_t *row = out_indices + (size_t)y * fr->width + x;
            memcpy(row, p, (size_t)b);
            p += b;
            remaining -= b;
            x += (uint32_t)b;
        }

        if (x > fr->width) return -D2R_DC6_ERR_OVERFLOW;
    }

    return (long)npix;
}
