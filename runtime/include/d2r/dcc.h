/* d2r/dcc.h — Diablo II DCC (compressed sprite animation) decoder.
 *
 * DCC stores character/monster animations as bit-packed data. Everything is
 * bit-granular and little-bit-order (LSB-first within each byte); direction
 * payloads are split into FIVE sub-streams that share one bit continuum —
 * sub-streams preserve bit phase, e.g. if the split lands on byte 3 bit 6,
 * the next stream starts at byte 3+declared_size, bit 6 (see
 * docs/reversing/GFX_FORMATS.md §DCC).
 *
 * Pipeline (per direction):
 *   direction header (bit stream): out-size, 2-bit flags, seven 4-bit
 *     indices into k_crazy_bits {0,1,2,4,6,8,10,12,14,16,20,24,26,28,30,32}
 *   per frame: variable0, width, height, SIGNED x/y offsets, optional-byte
 *     count, coded-byte count, 1-bit bottom-up flag
 *   stream sizes: 20-bit equal-cell (flag&2), 20-bit pixel-mask, and with
 *     flag&1: 20-bit encoding-type + 20-bit raw-pixel-code sizes
 *   256-bit palette bitmap: bit i set -> palette index i is in use; the
 *     in-use indices are compacted into a list that pixel codes address
 *   five sub-streams back-to-back at the current bit offset (phase kept)
 *   4x4-pixel cell grid over the direction bounding box; per frame, cells
 *   are re-tiled to the frame box with partial first column/row; per cell a
 *   pixel-buffer entry holds up to 4 palette values (mask bit set = new
 *   value from the streams, else inherited from the cell's previous entry);
 *   pixel codes (1-2 bits) pick the value per pixel; equal-cell bits copy
 *   whole cells from the previous frame instead of re-encoding.
 *
 * Optional bytes and bottom-up frames do not occur in stock files; we
 * return D2R_DCC_ERR_UNSUPPORTED for them (the Go reference panics).
 *
 * The decoder is hardened: all reads are bounds-checked with an overrun
 * latch, absurd counts are rejected up front, and malformed input yields an
 * error, never a crash (dcc_test.c truncates/garbles a fixture at every
 * byte offset under ASan/UBSan).
 */
#ifndef D2R_DCC_H
#define D2R_DCC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_DCC_MAX_DIRECTIONS 64u
#define D2R_DCC_MAX_FRAMES     1024u
#define D2R_DCC_MAX_DIM        16384u
#define D2R_DCC_MAX_PIXELS     (64u * 1024u * 1024u) /* dir box cap */

typedef enum d2r_dcc_err {
    D2R_DCC_OK = 0,
    D2R_DCC_ERR_ARG,
    D2R_DCC_ERR_SIGNATURE,   /* first byte is not 0x74                     */
    D2R_DCC_ERR_TAG,         /* tag field is not 1                         */
    D2R_DCC_ERR_TRUNCATED,   /* bit stream ran past the buffer             */
    D2R_DCC_ERR_BAD_COUNT,   /* directions/frames outside the sane range   */
    D2R_DCC_ERR_BAD_DIM,     /* frame/direction box empty or oversized     */
    D2R_DCC_ERR_BAD_OFFSET,  /* direction offset outside the buffer        */
    D2R_DCC_ERR_OVERFLOW,    /* pixel-code stream overrun while filling    */
    D2R_DCC_ERR_UNSUPPORTED, /* optional bytes / bottom-up frame           */
    D2R_DCC_ERR_NOMEM,
} d2r_dcc_err;

const char *d2r_dcc_errstr(int err);

/* ------------------------------------------------------------------ *
 * File header (bytes 0..): signature u8 =0x74, version u8,
 * directions u8, frames-per-direction i32, tag i32 =1, total-size-coded
 * i32 (hint only), direction-offset[i32 x directions] — BYTE offsets,
 * each becoming a bit offset x8.
 * ------------------------------------------------------------------ */
typedef struct d2r_dcc {
    const uint8_t *data; /* borrowed; caller keeps the buffer alive      */
    size_t         len;

    uint32_t signature;  /* 0x74                                        */
    uint32_t version;
    uint32_t directions;
    uint32_t frames_per_direction;
    uint32_t tag;        /* 1                                           */
    uint32_t total_size_coded;

    const uint32_t *direction_offsets; /* owned array of byte offsets   */
} d2r_dcc;

/* Parse and validate the file header only (cheap; decode per direction).
 * Borrows data; free an earlier parse before reusing out. */
int d2r_dcc_parse(d2r_dcc *out, const uint8_t *data, size_t len);

/* File convenience wrapper (owns the file bytes; free after use). */
int d2r_dcc_from_file(d2r_dcc *out, const char *path,
                      uint8_t **out_bytes, size_t *out_len);

void d2r_dcc_free(d2r_dcc *d);

/* ------------------------------------------------------------------ *
 * Decoded direction
 * ------------------------------------------------------------------ */
typedef struct d2r_dcc_frame {
    /* Raw header fields (verbatim). */
    uint32_t variable0;
    uint32_t width, height;
    int32_t  x_offset, y_offset; /* verbatim (y_offset anchors the bottom) */
    uint32_t optional_bytes, coded_bytes;
    uint32_t bottom_up;

    /* Derived frame box. top = y_offset - height + 1 (non bottom-up). */
    int32_t  min_x, min_y; /* box origin, direction-relative coords      */
    uint32_t box_w, box_h;

    /* Decoded pixels: box_w x box_h palette indices, row-major, origin at
     * (min_x,min_y). 0 = transparent. Own allocation. */
    uint8_t *pixels;
} d2r_dcc_frame;

typedef struct d2r_dcc_dir {
    uint32_t direction;

    /* Direction header echo. */
    uint32_t out_size_coded;
    uint32_t compression_flags; /* bit0: encoding-type streams, bit1: equal */
    uint32_t var0_bits, width_bits, height_bits, xoffset_bits, yoffset_bits,
             optional_bits, coded_bytes_bits;

    /* Direction bounding box (union of frame boxes), direction-relative. */
    int32_t  min_x, min_y;
    uint32_t width, height;

    uint32_t frames_per_direction;
    d2r_dcc_frame *frames; /* owned array of frames_per_direction        */

    /* Compacted palette: codes address this list. */
    uint8_t palette_map[256]; /* palette_map[k] = palette index of code k */
    uint32_t palette_count;

    /* Sub-stream accounting: declared sizes (from the header) vs bits the
     * decoder actually consumed. A well-formed file matches exactly on all
     * four (the pcd stream is size-unbounded, hence its own read count).
     * formats.md §2 suggests exactly this as the unit test. */
    uint32_t equal_cells_decl, equal_cells_read;
    uint32_t pixel_mask_decl, pixel_mask_read;
    uint32_t encoding_decl, encoding_read;
    uint32_t raw_pixels_decl, raw_pixels_read;
    uint64_t pixel_code_read;
    int      streams_exact; /* 1 when every declared stream was consumed
                             * to exactly its declared bit size           */
} d2r_dcc_dir;

/* Fully decode one direction (allocates frame bitmaps; free with
 * d2r_dcc_dir_free). `dir` must be < d->directions. Frame pixels survive
 * freeing the parsed file and input buffer. Free an earlier direction
 * before reusing out; on failure out is freeable and owns no allocations. */
int d2r_dcc_decode_direction(const d2r_dcc *d, uint32_t dir,
                             d2r_dcc_dir *out);

void d2r_dcc_dir_free(d2r_dcc_dir *dir);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DCC_H */
