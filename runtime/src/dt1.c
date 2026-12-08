/* d2r/dt1.c — Diablo II DT1 parser + tile-graphics decoder.
 *
 * Design notes:
 *  - Tiles are reached through each tile header's own block_header_pointer
 *    (absolute file offset); block pixel data through pointer + block
 *    file_offset. Stock files keep everything contiguous, but nothing in
 *    the format guarantees adjacency, so we never assume it.
 *  - Every multi-byte read goes through bounds-checked little-endian
 *    helpers; a truncated or hostile file produces an error return.
 *  - Isometric blocks decode the fixed 32x15 diamond (256 pixels, xjump/
 *    nbpix tables); RLE blocks decode (skip, run) pairs with (0,0) as the
 *    row advance. Pixel writes are clipped to the caller's canvas.
 *  - Trailing data after the last declared block is ignored, matching the
 *    stock files (they sometimes carry padding).
 *  - Classic v4.1 tilesets (the six shipped in the base-game MPQs) use a
 *    different, smaller header and carry no v7.6 count/pointer fields at
 *    0x114/0x118, so parse_v41() derives every count from the file body
 *    (see the block comment above parse_v41 and docs/fleet/DT1_V41.md).
 */
#include "d2r/dt1.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Bounds-checked LE readers (return 0 when the buffer is too small)
 * ------------------------------------------------------------------ */

static int rd_u16(const uint8_t *d, size_t len, size_t off, uint16_t *out) {
    if (off > len || len - off < 2) return 0;
    *out = (uint16_t)((uint16_t)d[off] | ((uint16_t)d[off + 1] << 8));
    return 1;
}

static int rd_i16(const uint8_t *d, size_t len, size_t off, int16_t *out) {
    uint16_t v;
    if (!rd_u16(d, len, off, &v)) return 0;
    *out = v <= 0x7FFFu ? (int16_t)v : (int16_t)(-1 - (int16_t)(0xFFFFu - v));
    return 1;
}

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

const char *d2r_dt1_errstr(int err) {
    if (err < 0 && err >= -D2R_DT1_ERR_NOMEM) err = -err;
    switch (err) {
    case D2R_DT1_OK:            return "ok";
    case D2R_DT1_ERR_ARG:       return "bad argument";
    case D2R_DT1_ERR_TRUNCATED: return "truncated dt1";
    case D2R_DT1_ERR_BAD_COUNT: return "absurd tile/block count";
    case D2R_DT1_ERR_BAD_POINTER: return "body/block pointer out of range";
    case D2R_DT1_ERR_BAD_DIM:   return "bad tile dimensions";
    case D2R_DT1_ERR_BAD_DATA:  return "malformed tile graphics data";
    case D2R_DT1_ERR_NOMEM:     return "out of memory";
    default:                    return "unknown error";
    }
}

/* ------------------------------------------------------------------ *
 * Parse
 * ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ *
 * Parse — classic v4.1 tilesets
 *
 * The six v4.1 files shipped in the base-game MPQs predate the 7.6
 * layout: they have no 260-byte gap and no fields at 0x114/0x118 (the
 * file body starts earlier, so reading v7.6 fields yields garbage).
 * Layout derived from binary evidence, consistent across all six files
 * (docs/fleet/DT1_V41.md); every count is derived from the body:
 *
 *   u32 major = 4; u32 minor = 1;
 *   u32 data_start;    (= 0x18 + 4*tile_count: end of the pointer array)
 *   u32 unknown;       (header offset 0x0c)
 *   u32 trailer_pos;   (offset 0x10: start of the flag tables)
 *   u32 tile_count;    (redundant duplicate of the array extent)
 *   u32 tile_header_pointer[tile_count];  -> 44-byte records, below
 *
 *   data section at data_start:
 *     u32 section marker (= 1); u32 unknown;
 *     u32 block_count; u32 block_data_offset[block_count];
 *     then per block: u32 rle_length, rle_length bytes, 3 bytes padding
 *
 *   flag tables at trailer_pos:
 *     u32 table_count; then table_count x 25 subtile-flag bytes
 *
 *   44-byte tile record, 11 x i32:
 *     [0] orientation   [1] pixel height + 32   [2] width
 *     [3] legacy width  [4] type   [5] style    [6] sequence
 *     [7] rarity/frame  [8] flag-table index
 *     [9] block count (0 in legacy records)
 *     [10] legacy block count (0 in current records)
 *
 *   Blocks are 32x32 RLE chunks (v7.6 pair encoding, always format 0),
 *   consumed by tiles in record order. Current records declare their
 *   count in [9] and place block j at x = 32*(j % cols),
 *   y = -32*(j / cols) - 32. Legacy records (count in [10]) append one
 *   (i32 x, i32 y, i32 block_index) position record per block after the
 *   tile records; those take precedence over the grid.
 *
 *   The shipped files declare more blocks in sum than they carry.
 *   Sharing/deduplication is an unproven explanation, not an established
 *   mapping. Retain the provisional sequential assignment for compatibility;
 *   preserve declared_block_count so callers can detect partial/empty tiles.
 *   Even an unclamped v4.1 tile is not independently pixel-validated.
 * ------------------------------------------------------------------ */

static int parse_v41(d2r_dt1 *out, const uint8_t *data, size_t len) {
    uint32_t data_start, trailer_pos, tile_count_hdr;
    if (!rd_u32(data, len, 0x08, &data_start) ||
        !rd_u32(data, len, 0x10, &trailer_pos) ||
        !rd_u32(data, len, 0x14, &tile_count_hdr))
        return D2R_DT1_ERR_TRUNCATED;

    /* count-from-body: the pointer array fills [0x18, data_start) */
    if (data_start < 0x18u || data_start > len || (data_start - 0x18u) % 4u)
        return D2R_DT1_ERR_BAD_POINTER;
    uint32_t ntiles = (data_start - 0x18u) / 4u;
    (void)tile_count_hdr; /* shipped duplicate of ntiles; body is authoritative */
    if (ntiles > D2R_DT1_MAX_TILES)
        return D2R_DT1_ERR_BAD_COUNT;

    /* block section: marker, unknown, count, offset table */
    if ((uint64_t)data_start + 12u > (uint64_t)len)
        return D2R_DT1_ERR_TRUNCATED;
    uint32_t block_count;
    if (!rd_u32(data, len, data_start + 8u, &block_count))
        return D2R_DT1_ERR_TRUNCATED;
    if (block_count > D2R_DT1_MAX_TOTAL_BLOCKS)
        return D2R_DT1_ERR_BAD_COUNT;
    if ((uint64_t)data_start + 12u + (uint64_t)block_count * 4u > (uint64_t)len)
        return D2R_DT1_ERR_TRUNCATED;

    /* validate every block record: [u32 rle_length][rle bytes][3 pad] */
    for (uint32_t k = 0; k < block_count; k++) {
        uint32_t off, rle_len;
        if (!rd_u32(data, len, data_start + 12u + (size_t)k * 4u, &off) ||
            (uint64_t)off + 4u > (uint64_t)len)
            return D2R_DT1_ERR_BAD_POINTER;
        if (!rd_u32(data, len, off, &rle_len))
            return D2R_DT1_ERR_TRUNCATED;
        if (rle_len > D2R_DT1_MAX_BLOCK_BYTES)
            return D2R_DT1_ERR_BAD_DATA;
        if ((uint64_t)off + 4u + (uint64_t)rle_len > (uint64_t)len)
            return D2R_DT1_ERR_BAD_POINTER;
    }

    /* tile header pointers */
    uint32_t *ptrs = NULL;
    if (ntiles) {
        ptrs = (uint32_t *)malloc((size_t)ntiles * 4u);
        if (!ptrs) return D2R_DT1_ERR_NOMEM;
    }
    uint64_t tile_end = data_start;
    for (uint32_t k = 0; k < ntiles; k++) {
        if (!rd_u32(data, len, 0x18u + (size_t)k * 4u, &ptrs[k]) ||
            (uint64_t)ptrs[k] + 44u > (uint64_t)len) {
            free(ptrs);
            return D2R_DT1_ERR_BAD_POINTER;
        }
        if ((uint64_t)ptrs[k] + 44u > tile_end)
            tile_end = (uint64_t)ptrs[k] + 44u;
    }

    /* legacy per-block position records after the tile records; they
     * only exist in files that carry legacy tiles (record [9] == 0) */
    int has_legacy = 0;
    for (uint32_t k = 0; k < ntiles; k++) {
        int32_t r9, r10;
        if (!rd_i32(data, len, (size_t)ptrs[k] + 36u, &r9) ||
            !rd_i32(data, len, (size_t)ptrs[k] + 40u, &r10)) {
            free(ptrs);
            return D2R_DT1_ERR_TRUNCATED;
        }
        if (r9 == 0 && r10 > 0) has_legacy = 1;
    }
    int32_t *pos_x = NULL, *pos_y = NULL;
    uint8_t *pos_set = NULL;
    uint32_t nrec = (uint32_t)((len > (size_t)tile_end ? len - (size_t)tile_end
                                                       : 0) / 12u);
    if (nrec && has_legacy) {
        if (nrec > block_count) nrec = block_count;
        pos_x = (int32_t *)calloc(block_count, sizeof(int32_t));
        pos_y = (int32_t *)calloc(block_count, sizeof(int32_t));
        pos_set = (uint8_t *)calloc(block_count, 1);
        if (!pos_x || !pos_y || !pos_set) {
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_NOMEM;
        }
        for (uint32_t r = 0; r < nrec; r++) {
            int32_t x, y, idx;
            size_t at = (size_t)tile_end + (size_t)r * 12u;
            if (!rd_i32(data, len, at, &x) || !rd_i32(data, len, at + 4, &y) ||
                !rd_i32(data, len, at + 8, &idx) ||
                idx < 0 || (uint32_t)idx >= block_count ||
                x < -D2R_DT1_MAX_DIM || x > D2R_DT1_MAX_DIM ||
                y < -D2R_DT1_MAX_DIM || y > D2R_DT1_MAX_DIM) {
                free(pos_x); free(pos_y); free(pos_set); free(ptrs);
                return D2R_DT1_ERR_BAD_DATA;
            }
            pos_x[idx] = x;
            pos_y[idx] = y;
            pos_set[idx] = 1;
        }
    }

    /* flag tables */
    uint32_t tbl_n = 0;
    if (trailer_pos) {
        if ((uint64_t)trailer_pos + 4u > (uint64_t)len) {
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_BAD_POINTER;
        }
        if (!rd_u32(data, len, trailer_pos, &tbl_n) ||
            (uint64_t)trailer_pos + 4u + (uint64_t)tbl_n * 25u > (uint64_t)len) {
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_BAD_POINTER;
        }
        if (tbl_n > D2R_DT1_MAX_TILES) {
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_BAD_COUNT;
        }
    }

    out->data = data;
    out->len = len;
    out->tile_count = ntiles;
    out->body_position = ntiles ? ptrs[0] : data_start;

    if (!ntiles) {
        free(pos_x); free(pos_y); free(pos_set); free(ptrs);
        return D2R_DT1_OK; /* nothing more to do */
    }

    out->tiles = (d2r_dt1_tile *)calloc(ntiles, sizeof(d2r_dt1_tile));
    if (!out->tiles) {
        free(pos_x); free(pos_y); free(pos_set); free(ptrs);
        return D2R_DT1_ERR_NOMEM;
    }

    uint32_t cursor = 0;
    for (uint32_t i = 0; i < ntiles; i++) {
        d2r_dt1_tile *t = &out->tiles[i];
        size_t to = ptrs[i];
        int32_t f[11];
        for (int j = 0; j < 11; j++) {
            if (!rd_i32(data, len, to + (size_t)j * 4u, &f[j])) {
                d2r_dt1_free(out);
                free(pos_x); free(pos_y); free(pos_set); free(ptrs);
                return D2R_DT1_ERR_TRUNCATED;
            }
        }

        int legacy = (f[9] == 0 && f[10] > 0);
        int32_t declared = legacy ? f[10] : f[9];
        int32_t width = legacy ? f[3] : f[2];
        int32_t height_px = legacy ? f[2] : f[1];
        if (declared < 0 || (uint32_t)declared > D2R_DT1_MAX_BLOCKS) {
            d2r_dt1_free(out);
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_BAD_COUNT;
        }
        if (width < 1 || width > D2R_DT1_MAX_DIM) {
            d2r_dt1_free(out);
            free(pos_x); free(pos_y); free(pos_set); free(ptrs);
            return D2R_DT1_ERR_BAD_DIM;
        }

        t->orientation = f[0];
        t->width = width;
        /* the record's height field carries the pixel height plus one
         * extra 32-px row */
        t->height = height_px > 32 ? -(height_px - 32) : 0;
        t->type = f[4];
        t->style = f[5];
        t->sequence = f[6];
        t->rarity_frame_index = f[7];
        if (tbl_n && f[8] >= 0 && (uint32_t)f[8] < tbl_n)
            memcpy(t->subtile_flags,
                   data + trailer_pos + 4u + (size_t)f[8] * 25u, 25);

        uint32_t have = (uint32_t)declared;
        t->declared_block_count = have;
        if (have > block_count - cursor)
            have = block_count - cursor; /* unresolved pool deficit */
        t->block_count = have;
        if (have) {
            t->blocks = (d2r_dt1_block *)calloc(have, sizeof(d2r_dt1_block));
            if (!t->blocks) {
                d2r_dt1_free(out);
                free(pos_x); free(pos_y); free(pos_set); free(ptrs);
                return D2R_DT1_ERR_NOMEM;
            }
        }

        int32_t cols = width / D2R_DT1_BLOCK_W;
        if (cols < 1) cols = 1;
        for (uint32_t j = 0; j < have; j++) {
            d2r_dt1_block *bl = &t->blocks[j];
            uint32_t g = cursor + j, off, rle_len;
            if (!rd_u32(data, len, data_start + 12u + (size_t)g * 4u, &off) ||
                !rd_u32(data, len, off, &rle_len)) {
                d2r_dt1_free(out);
                free(pos_x); free(pos_y); free(pos_set); free(ptrs);
                return D2R_DT1_ERR_TRUNCATED;
            }
            bl->grid_x = D2R_DT1_BLOCK_W;
            bl->grid_y = D2R_DT1_BLOCK_H;
            bl->format = 0; /* v4.1 has no per-block format field: RLE */
            bl->length = rle_len;
            bl->data = data + off + 4u;
            if (pos_set && pos_set[g]) {
                bl->x = (int16_t)pos_x[g];
                bl->y = (int16_t)pos_y[g];
            } else {
                bl->x = (int16_t)(D2R_DT1_BLOCK_W * (int32_t)(j % (uint32_t)cols));
                bl->y = (int16_t)(-D2R_DT1_BLOCK_W *
                                  (int32_t)(j / (uint32_t)cols) - D2R_DT1_BLOCK_W);
            }
        }
        cursor += have;
    }

    free(pos_x); free(pos_y); free(pos_set); free(ptrs);
    return D2R_DT1_OK;
}

int d2r_dt1_parse(d2r_dt1 *out, const uint8_t *data, size_t len) {
    if (!out) return D2R_DT1_ERR_ARG;
    memset(out, 0, sizeof *out);
    if (!data) return D2R_DT1_ERR_ARG;

    if (len < 8u) return D2R_DT1_ERR_TRUNCATED;
    if (!rd_i32(data, len, 0, &out->version_major) ||
        !rd_i32(data, len, 4, &out->version_minor))
        return D2R_DT1_ERR_TRUNCATED;

    /* classic v4.1 tilesets: different header layout, counts derived from
     * the body (their v7.6-style fields at 0x114/0x118 do not exist) */
    if (out->version_major == 4 && out->version_minor == 1)
        return parse_v41(out, data, len);

    /* fixed header: 2x i32 version + 260 unknown bytes + 2x i32 */
    if (len < 8u + 260u + 8u) return D2R_DT1_ERR_TRUNCATED;

    out->data = data;
    out->len = len;

    size_t off = 8;
    off += 260; /* unknown header bytes, opaque */

    int32_t tile_count;
    if (!rd_i32(data, len, off, &tile_count)) return D2R_DT1_ERR_TRUNCATED;
    off += 4;
    uint32_t body;
    if (!rd_u32(data, len, off, &body)) return D2R_DT1_ERR_TRUNCATED;
    off += 4;

    if (tile_count < 0 || (uint32_t)tile_count > D2R_DT1_MAX_TILES)
        return D2R_DT1_ERR_BAD_COUNT;
    if ((size_t)body > len) return D2R_DT1_ERR_BAD_POINTER;
    out->tile_count = (uint32_t)tile_count;
    out->body_position = body;

    if (out->tile_count == 0) return D2R_DT1_OK; /* nothing more to do */

    /* Tile headers live at body_position. */
    if ((uint64_t)body + (uint64_t)out->tile_count * 96u > (uint64_t)len)
        return D2R_DT1_ERR_TRUNCATED;

    /* First pass: validate every tile header (caps) so the second pass can
     * allocate safely. */
    uint64_t total_blocks = 0;
    for (uint32_t i = 0; i < out->tile_count; i++) {
        size_t to = body + (size_t)i * 96u;
        int32_t height, width, num_blocks;
        if (!rd_i32(data, len, to + 8, &height) ||
            !rd_i32(data, len, to + 12, &width))
            return D2R_DT1_ERR_TRUNCATED;
        if (!rd_i32(data, len, to + 80, &num_blocks))
            return D2R_DT1_ERR_TRUNCATED;
        if (num_blocks < 0 || (uint32_t)num_blocks > D2R_DT1_MAX_BLOCKS)
            return D2R_DT1_ERR_BAD_COUNT;
        if (width < 0 || (uint32_t)width > D2R_DT1_MAX_DIM ||
            height < -D2R_DT1_MAX_DIM || height > D2R_DT1_MAX_DIM)
            return D2R_DT1_ERR_BAD_DIM;
        total_blocks += (uint64_t)num_blocks;
        if (total_blocks > D2R_DT1_MAX_TOTAL_BLOCKS)
            return D2R_DT1_ERR_BAD_COUNT;
    }

    out->tiles = (d2r_dt1_tile *)calloc(out->tile_count, sizeof(d2r_dt1_tile));
    if (!out->tiles) {
        d2r_dt1_free(out);
        return D2R_DT1_ERR_NOMEM;
    }

    /* Second pass: parse headers, then each tile's block headers. */
    for (uint32_t i = 0; i < out->tile_count; i++) {
        d2r_dt1_tile *t = &out->tiles[i];
        size_t to = body + (size_t)i * 96u;

        if (!rd_i32(data, len, to + 0, &t->orientation) ||
            !rd_i16(data, len, to + 4, &t->roof_height) ||
            !rd_u16(data, len, to + 6, &t->material_flags) ||
            !rd_i32(data, len, to + 8, &t->height) ||
            !rd_i32(data, len, to + 12, &t->width) ||
            !rd_i32(data, len, to + 20, &t->type) ||
            !rd_i32(data, len, to + 24, &t->style) ||
            !rd_i32(data, len, to + 28, &t->sequence) ||
            !rd_i32(data, len, to + 32, &t->rarity_frame_index)) {
            d2r_dt1_free(out);
            return D2R_DT1_ERR_TRUNCATED;
        }
        memcpy(t->subtile_flags, data + to + 40, 25);

        int32_t block_ptr, block_count;
        if (!rd_i32(data, len, to + 72, &block_ptr) ||
            !rd_i32(data, len, to + 80, &block_count)) {
            d2r_dt1_free(out);
            return D2R_DT1_ERR_TRUNCATED;
        }
        /* block header size at to+76 is opaque (never used by decoders) */
        t->block_count = (uint32_t)block_count;
        t->declared_block_count = t->block_count;
        /* block_count re-checked against the same cap */
        if (t->block_count > D2R_DT1_MAX_BLOCKS) {
            d2r_dt1_free(out);
            return D2R_DT1_ERR_BAD_COUNT;
        }

        if (t->block_count == 0) continue;

        size_t bh;
        if (block_ptr < 0 || (uint64_t)block_ptr > (uint64_t)len ||
            (uint64_t)block_ptr + (uint64_t)t->block_count * 20u > (uint64_t)len) {
            d2r_dt1_free(out);
            return D2R_DT1_ERR_BAD_POINTER;
        }
        bh = (size_t)block_ptr;

        t->blocks = (d2r_dt1_block *)calloc(t->block_count,
                                            sizeof(d2r_dt1_block));
        if (!t->blocks) {
            d2r_dt1_free(out);
            return D2R_DT1_ERR_NOMEM;
        }

        for (uint32_t b = 0; b < t->block_count; b++) {
            d2r_dt1_block *bl = &t->blocks[b];
            size_t bo = bh + (size_t)b * 20u;
            int32_t file_offset;
            uint16_t grids;
            int16_t format;
            int32_t length;
            if (!rd_i16(data, len, bo + 0, &bl->x) ||
                !rd_i16(data, len, bo + 2, &bl->y) ||
                !rd_u16(data, len, bo + 6, &grids) ||
                !rd_i16(data, len, bo + 8, &format) ||
                !rd_i32(data, len, bo + 10, &length) ||
                !rd_i32(data, len, bo + 16, &file_offset)) {
                d2r_dt1_free(out);
                return D2R_DT1_ERR_TRUNCATED;
            }
            /* bytes 6-7 are NOT always 32x32: iso floor tiles carry
             * 0..4 subtile coords there (bytes 4-5 zero). Opaque to the
             * decode, which keys off block.x/y/format only (pixel-tier
             * evidence, docs/fleet/DT1_PIXEL_TIER.md). */
            bl->grid_x = (uint8_t)(grids & 0xFF);
            bl->grid_y = (uint8_t)(grids >> 8);
            bl->format = format < 0 || format > 1 ? 0 : format; /* else RLE */
            bl->length = (uint32_t)length;
            if (bl->length > D2R_DT1_MAX_BLOCK_BYTES) {
                d2r_dt1_free(out);
                return D2R_DT1_ERR_BAD_DATA;
            }
            uint64_t at = (uint64_t)(uint32_t)block_ptr + (uint32_t)file_offset;
            if (file_offset < 0 || at > (uint64_t)len ||
                at + bl->length > (uint64_t)len) {
                d2r_dt1_free(out);
                return D2R_DT1_ERR_BAD_POINTER;
            }
            bl->data = data + at;
        }
    }
    return D2R_DT1_OK;
}

int d2r_dt1_from_file(d2r_dt1 *out, const char *path, uint8_t **out_bytes,
                      size_t *out_len) {
    if (!out || !path || !out_bytes || !out_len) return D2R_DT1_ERR_ARG;
    *out_bytes = NULL;
    *out_len = 0;
    memset(out, 0, sizeof *out);

    /* Self-contained slurp so tests link dt1.c alone (fleet Makefile rule). */
    FILE *f = fopen(path, "rb");
    if (!f) return D2R_DT1_ERR_TRUNCATED;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_DT1_ERR_TRUNCATED; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return D2R_DT1_ERR_TRUNCATED; }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1u);
    if (!buf) { fclose(f); return D2R_DT1_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_DT1_ERR_TRUNCATED;
    }
    fclose(f);

    int rc = d2r_dt1_parse(out, buf, (size_t)sz);
    if (rc != D2R_DT1_OK) {
        d2r_dt1_free(out);
        free(buf);
        return rc;
    }
    *out_bytes = buf;
    *out_len = (size_t)sz;
    return D2R_DT1_OK;
}

void d2r_dt1_free(d2r_dt1 *d) {
    if (!d) return;
    if (d->tiles) {
        for (uint32_t i = 0; i < d->tile_count; i++) free(d->tiles[i].blocks);
    }
    free(d->tiles);
    memset(d, 0, sizeof *d);
}

/* ------------------------------------------------------------------ *
 * Decode
 * ------------------------------------------------------------------ */

void d2r_dt1_tile_block_extent(const d2r_dt1_tile *t,
                               int32_t *min_y, int32_t *max_y) {
    int32_t lo = 0, hi = 0;
    if (t && t->blocks && t->block_count) {
        lo = hi = t->blocks[0].y;
        for (uint32_t i = 0; i < t->block_count; i++) {
            int32_t y = t->blocks[i].y;
            if (y < lo) lo = y;
            if (y + D2R_DT1_BLOCK_H > hi) hi = y + D2R_DT1_BLOCK_H;
        }
    }
    if (min_y) *min_y = lo;
    if (max_y) *max_y = hi;
}

/* One isometric block: 256 pixels in a 32x15 diamond. */
static const uint8_t k_xjump[D2R_DT1_ISO_ROWS] = {
    14, 12, 10, 8, 6, 4, 2, 0, 2, 4, 6, 8, 10, 12, 14
};
static const uint8_t k_nbpix[D2R_DT1_ISO_ROWS] = {
    4, 8, 12, 16, 20, 24, 28, 32, 28, 24, 20, 16, 12, 8, 4
};

long d2r_dt1_decode_tile(const d2r_dt1_tile *t, uint8_t *out, size_t out_len,
                         uint32_t pitch, uint32_t canvas_h, int32_t y_offset) {
    if (!t || !out) return -D2R_DT1_ERR_ARG;
    if (!t->blocks && t->block_count) return -D2R_DT1_ERR_ARG;
    if (t->width <= 0 || (uint32_t)t->width > D2R_DT1_MAX_DIM)
        return -D2R_DT1_ERR_BAD_DIM;
    if (pitch < (uint32_t)t->width) return -D2R_DT1_ERR_ARG;
    uint64_t need = (uint64_t)pitch * canvas_h;
    if (need > (uint64_t)out_len) return -D2R_DT1_ERR_ARG;
    if (need) memset(out, 0, (size_t)need);

    long written = 0;

    for (uint32_t bi = 0; bi < t->block_count; bi++) {
        const d2r_dt1_block *bl = &t->blocks[bi];
        const int32_t bx = bl->x;
        const int32_t by = bl->y + y_offset;

        if (bl->format == 1) { /* isometric diamond */
            if (bl->length < D2R_DT1_ISO_BYTES) return -D2R_DT1_ERR_BAD_DATA;
            size_t idx = 0;
            for (int row = 0; row < D2R_DT1_ISO_ROWS; row++) {
                int32_t y = by + row;
                if (y < 0 || (uint32_t)y >= canvas_h) { idx += k_nbpix[row]; continue; }
                uint8_t *line = out + (size_t)y * pitch;
                for (uint32_t k = 0; k < k_nbpix[row]; k++, idx++) {
                    int32_t x = bx + k_xjump[row] + (int32_t)k;
                    if (x < 0 || (uint32_t)x >= pitch) continue;
                    line[x] = bl->data[idx];
                    written++;
                }
            }
        } else { /* RLE: (skip, run) pairs; (0,0) advances the row */
            size_t idx = 0;
            int32_t x = 0, y = 0;
            while (idx < bl->length) {
                if (bl->length - idx < 2) return -D2R_DT1_ERR_BAD_DATA;
                uint32_t skip = bl->data[idx];
                uint32_t run = bl->data[idx + 1];
                idx += 2;
                if (skip == 0 && run == 0) { x = 0; y++; continue; }
                x += (int32_t)skip;
                if (bl->length - idx < run) return -D2R_DT1_ERR_BAD_DATA;
                if (run > 0) {
                    int32_t py = by + y;
                    if (py >= 0 && (uint32_t)py < canvas_h) {
                        uint8_t *line = out + (size_t)py * pitch;
                        for (uint32_t k = 0; k < run; k++) {
                            int32_t px = bx + x + (int32_t)k;
                            if (px < 0 || (uint32_t)px >= pitch) continue;
                            line[px] = bl->data[idx + k];
                            written++;
                        }
                    }
                    idx += run;
                    x += (int32_t)run;
                }
            }
        }
    }
    return written;
}

long d2r_dt1_tile_find(const d2r_dt1 *d, int32_t orientation, int32_t style,
                       int32_t sequence, uint32_t *indices, uint32_t max) {
    if (!d || !d->tiles) return -D2R_DT1_ERR_ARG;
    long found = 0;
    for (uint32_t i = 0; i < d->tile_count; i++) {
        const d2r_dt1_tile *t = &d->tiles[i];
        if (t->orientation != orientation || t->style != style ||
            t->sequence != sequence) continue;
        if (indices && (uint32_t)found < max) indices[found] = i;
        found++;
    }
    return found;
}
