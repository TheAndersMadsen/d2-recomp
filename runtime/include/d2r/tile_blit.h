/* d2r/tile_blit.h — blit decoded DT1 tile blocks onto palette-indexed
 * surfaces (the ground/wall rendering primitive between dt1.c's decoder
 * and a future DS1 map-compose layer).
 *
 * Block -> surface geometry (follows d2r_dt1_decode_tile exactly; DT1
 * facts per docs/research/formats.md §3):
 *
 *   A d2r_dt1_block is one 32x32 subtile cell of the tile bitmap at
 *   pixel (block.x, block.y). Its decoded pixels land at
 *
 *       x' = dst_x + block.x + local_x
 *       y' = dst_y + block.y + y_offset + row
 *
 *   where, for format 1 (isometric, always exactly D2R_DT1_ISO_BYTES 256
 *   pixels), row r in [0,15) draws nbpix[r] pixels starting at column
 *   xjump[r] of the cell:
 *       xjump {14,12,10,8,6,4,2,0,2,4,6,8,10,12,14}
 *       nbpix {4,8,12,16,20,24,28,32,28,24,20,16,12,8,4}
 *   and for every other format (RLE) the stream is (skip, run) pairs
 *   consumed left-to-right, (0,0) advancing to the next cell row.
 *
 *   y_offset is the wall shift from d2r_dt1_tile_block_extent's contract
 *   (wall blocks carry negative y and hang above the cell; pass
 *   -min_y so they land inside the destination). Floors pass 0.
 *
 * Transparency: palette index 0 is transparent per DT1 and is never
 * written (the destination keeps its prior byte). Flip mirrors each
 * pixel horizontally within the block's own cell: local_x becomes
 * (cell_w - 1) - local_x, cell_w = block->grid_x (32 when 0). The pixel
 * stream is NOT re-encoded — values keep their order, positions mirror.
 *
 * Orientation is the DT1/DS1 tile orientation (D2R_DT1_ORIENT_*, 0..19).
 * Pixel geometry comes solely from block->format, matching the decoder;
 * the value is range-checked as a caller-contract guard and otherwise
 * advisory (draw-order decisions belong to the map-compose layer).
 *
 * No allocation, no globals, deterministic, int math only (64-bit wide
 * where offsets could overflow). Coordinates are signed, extents
 * unsigned; anything outside the destination is clipped. A malformed
 * block returns a negative error and may leave partial writes (like
 * d2r_dt1_decode_tile). The destination is never read.
 */
#ifndef D2R_TILE_BLIT_H
#define D2R_TILE_BLIT_H

#include "d2r/dt1.h"
#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_tile_blit_err {
    D2R_TILE_BLIT_OK = 0,
    D2R_TILE_BLIT_ERR_ARG,      /* NULL dst/block, missing pixel data     */
    D2R_TILE_BLIT_ERR_PITCH,    /* pitch < width                          */
    D2R_TILE_BLIT_ERR_OVERFLOW, /* visible span overflows addressable size */
    D2R_TILE_BLIT_ERR_BOUNDS,   /* destination bytes shorter than the span */
    D2R_TILE_BLIT_ERR_FORMAT,   /* malformed RLE / short isometric block  */
} d2r_tile_blit_err;

/* Blit one decoded DT1 block at (dst_x,dst_y) (the tile origin on the
 * surface; the block's own x/y/y_offset are added on top). Returns the
 * number of pixels written or -D2R_TILE_BLIT_ERR_*. Argument checks
 * (including a block that claims pixels without data) run first; empty
 * surfaces then succeed with no block walk; out-of-surface blits
 * succeed writing 0. */
long d2r_tile_blit(d2r_surface *dst, size_t dst_bytes,
                   int32_t dst_x, int32_t dst_y,
                   const d2r_dt1_block *block, int32_t y_offset,
                   int flip, int32_t orientation);

/* Raw-pitch variant for direct-to-locked surfaces without a descriptor:
 * `dst` is row 0 of a dst_h-row, dst_w-column index buffer with `pitch`
 * bytes per row; dst_bytes must cover (dst_h-1)*pitch + dst_w like
 * d2r_raster_validate's final-row contract. Same geometry/errors. */
long d2r_tile_blit_stride(uint8_t *dst, size_t dst_bytes,
                          uint32_t dst_w, uint32_t dst_h, uint32_t pitch,
                          int32_t dst_x, int32_t dst_y,
                          const d2r_dt1_block *block, int32_t y_offset,
                          int flip);

/* Convenience: blit every block of a decoded tile with the extent shift
 * from its dt1.h contract (y_offset = -min block.y, computed locally so
 * this module stays self-contained). Tiles with zero blocks write 0.
 * Orientation is taken from tile->orientation. Returns pixels written
 * or -D2R_TILE_BLIT_ERR_* (a malformed block stops the walk). */
long d2r_tile_blit_tile(d2r_surface *dst, size_t dst_bytes,
                        int32_t dst_x, int32_t dst_y,
                        const d2r_dt1_tile *tile, int flip);

#ifdef __cplusplus
}
#endif
#endif /* D2R_TILE_BLIT_H */
