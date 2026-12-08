/* d2r/tile_blit.c — DT1 tile-block -> indexed-surface blits.
 * Composition of d2r_dt1_block decode geometry (see d2r/dt1.h) with
 * d2r_surface conventions (see d2r/raster.h). Self-contained: only the
 * dt1.h/video_driver.h types are used, no sibling .c symbols, so the
 * fleet's per-module test link (module + address_space) suffices.
 * No game binary/code dependencies; no allocation; deterministic. */
#include "d2r/tile_blit.h"

/* Isometric scanline geometry: DT1 format facts (docs/research/formats.md
 * §3), identical to the decoder's tables — 15 rows widening 4,8,...,32
 * then narrowing 28,...,4; each row starts at the xjump column. */
static const uint8_t tb_xjump[D2R_DT1_ISO_ROWS] = {
    14, 12, 10, 8, 6, 4, 2, 0, 2, 4, 6, 8, 10, 12, 14
};
static const uint8_t tb_nbpix[D2R_DT1_ISO_ROWS] = {
    4, 8, 12, 16, 20, 24, 28, 32, 28, 24, 20, 16, 12, 8, 4
};

static int tb_valid_orientation(int32_t orientation) {
    return orientation >= D2R_DT1_ORIENT_FLOOR &&
           orientation <= D2R_DT1_ORIENT_LOWER_S_CORNER;
}

/* raster.h's final-row span contract, restated for raw buffers. */
static int tb_check_span(uint32_t dst_w, uint32_t dst_h, uint32_t pitch,
                         size_t dst_bytes) {
    uint64_t span = (uint64_t)(dst_h - 1u) * pitch + dst_w;
    if (span > (uint64_t)SIZE_MAX || span > (uint64_t)PTRDIFF_MAX)
        return D2R_TILE_BLIT_ERR_OVERFLOW;
    if (span > (uint64_t)dst_bytes) return D2R_TILE_BLIT_ERR_BOUNDS;
    return D2R_TILE_BLIT_OK;
}

/* Shared pixel walk. Writes only nonzero indices, clipped; returns the
 * write count or a negative error (partial writes possible after a
 * malformed-RLE error, matching d2r_dt1_decode_tile's contract). */
static long tb_blit_block(uint8_t *dst, uint32_t dst_w, uint32_t dst_h,
                          uint32_t pitch, int64_t bx, int64_t by,
                          const d2r_dt1_block *bl, int flip) {
    const int64_t cell_w = bl->grid_x ? (int64_t)bl->grid_x
                                      : (int64_t)D2R_DT1_BLOCK_W;
    long written = 0;
    size_t idx = 0;

    if (bl->format == 1) { /* isometric: exactly 256 diamond pixels */
        if (bl->length < D2R_DT1_ISO_BYTES) return -D2R_TILE_BLIT_ERR_FORMAT;
        for (int row = 0; row < D2R_DT1_ISO_ROWS; row++) {
            for (uint32_t k = 0; k < tb_nbpix[row]; k++, idx++) {
                int64_t local = (int64_t)tb_xjump[row] + (int64_t)k;
                int64_t fx = bx + (flip ? cell_w - 1 - local : local);
                int64_t fy = by + row;
                if (fx < 0 || fy < 0 ||
                    fx >= (int64_t)dst_w || fy >= (int64_t)dst_h)
                    continue;
                uint8_t v = bl->data[idx];
                if (v == 0) continue; /* index 0 = transparent per DT1 */
                dst[(size_t)fy * pitch + (size_t)fx] = v;
                written++;
            }
        }
        return written;
    }

    /* RLE: (skip, run) pairs; (0,0) advances to the next cell row. */
    int64_t x = 0, row = 0;
    while (idx < bl->length) {
        if (bl->length - idx < 2) return -D2R_TILE_BLIT_ERR_FORMAT;
        uint32_t skip = bl->data[idx];
        uint32_t run = bl->data[idx + 1];
        idx += 2;
        if (skip == 0 && run == 0) { x = 0; row++; continue; }
        x += (int64_t)skip;
        if (bl->length - idx < (size_t)run)
            return -D2R_TILE_BLIT_ERR_FORMAT;
        for (uint32_t k = 0; k < run; k++) {
            int64_t local = x + (int64_t)k;
            int64_t fx = bx + (flip ? cell_w - 1 - local : local);
            int64_t fy = by + row;
            if (fx < 0 || fy < 0 ||
                fx >= (int64_t)dst_w || fy >= (int64_t)dst_h)
                continue;
            uint8_t v = bl->data[idx + k];
            if (v == 0) continue;
            dst[(size_t)fy * pitch + (size_t)fx] = v;
            written++;
        }
        idx += run;
        x += (int64_t)run;
    }
    return written;
}

long d2r_tile_blit(d2r_surface *dst, size_t dst_bytes,
                   int32_t dst_x, int32_t dst_y,
                   const d2r_dt1_block *block, int32_t y_offset,
                   int flip, int32_t orientation) {
    if (!dst || !block) return -D2R_TILE_BLIT_ERR_ARG;
    if (!tb_valid_orientation(orientation))
        return -D2R_TILE_BLIT_ERR_ARG;
    if (block->length && !block->data) return -D2R_TILE_BLIT_ERR_ARG;
    if (dst->pitch < dst->w) return -D2R_TILE_BLIT_ERR_PITCH;
    if (dst->w == 0 || dst->h == 0) return D2R_TILE_BLIT_OK;
    if (!dst->indices) return -D2R_TILE_BLIT_ERR_ARG;
    int err = tb_check_span(dst->w, dst->h, dst->pitch, dst_bytes);
    if (err) return -err;
    return tb_blit_block(dst->indices, dst->w, dst->h, dst->pitch,
                         (int64_t)dst_x + block->x,
                         (int64_t)dst_y + block->y + y_offset,
                         block, flip);
}

long d2r_tile_blit_stride(uint8_t *dst, size_t dst_bytes,
                          uint32_t dst_w, uint32_t dst_h, uint32_t pitch,
                          int32_t dst_x, int32_t dst_y,
                          const d2r_dt1_block *block, int32_t y_offset,
                          int flip) {
    if (!block) return -D2R_TILE_BLIT_ERR_ARG;
    if (block->length && !block->data) return -D2R_TILE_BLIT_ERR_ARG;
    if (pitch < dst_w) return -D2R_TILE_BLIT_ERR_PITCH;
    if (dst_w == 0 || dst_h == 0) return D2R_TILE_BLIT_OK;
    if (!dst) return -D2R_TILE_BLIT_ERR_ARG;
    int err = tb_check_span(dst_w, dst_h, pitch, dst_bytes);
    if (err) return -err;
    return tb_blit_block(dst, dst_w, dst_h, pitch,
                         (int64_t)dst_x + block->x,
                         (int64_t)dst_y + block->y + y_offset,
                         block, flip);
}

long d2r_tile_blit_tile(d2r_surface *dst, size_t dst_bytes,
                        int32_t dst_x, int32_t dst_y,
                        const d2r_dt1_tile *tile, int flip) {
    if (!dst || !tile) return -D2R_TILE_BLIT_ERR_ARG;
    if (!tb_valid_orientation(tile->orientation))
        return -D2R_TILE_BLIT_ERR_ARG;
    if (tile->block_count && !tile->blocks)
        return -D2R_TILE_BLIT_ERR_ARG;
    if (dst->pitch < dst->w) return -D2R_TILE_BLIT_ERR_PITCH;
    if (dst->w == 0 || dst->h == 0) return D2R_TILE_BLIT_OK;
    if (!dst->indices) return -D2R_TILE_BLIT_ERR_ARG;
    int err = tb_check_span(dst->w, dst->h, dst->pitch, dst_bytes);
    if (err) return -err;

    /* Wall tiles hang above the cell: shift by -min block.y per the
     * d2r_dt1_tile_block_extent contract — the scan seeds at the first
     * block's y (not 0), so all-positive tiles still shift up, and an
     * empty tile shifts by 0. */
    int32_t min_y = 0;
    if (tile->block_count) {
        min_y = tile->blocks[0].y;
        for (uint32_t i = 1; i < tile->block_count; i++) {
            if (tile->blocks[i].y < min_y) min_y = tile->blocks[i].y;
        }
    }

    long written = 0;
    for (uint32_t i = 0; i < tile->block_count; i++) {
        long r = tb_blit_block(dst->indices, dst->w, dst->h, dst->pitch,
                               (int64_t)dst_x + tile->blocks[i].x,
                               (int64_t)dst_y + tile->blocks[i].y - min_y,
                               &tile->blocks[i], flip);
        if (r < 0) return r;
        written += r;
    }
    return written;
}
