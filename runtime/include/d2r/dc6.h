/* d2r/dc6.h — Diablo II DC6 indexed-sprite parser/decoder.
 *
 * DC6 is the workhorse 2D format: uncompressed-at-rest RLE, 8-bit palette
 * indices, one file holding D directions x F frames (UI images are 1x1,
 * font sheets and animations use more).
 *
 * Layout (docs/research/formats.md §1, docs/reversing/GFX_FORMATS.md §DC6):
 *
 *   i32 Version; u32 Flags (1=serialized CEL, 4=24-bit); u32 Encoding (1|2);
 *   4B termination; i32 Directions; i32 FramesPerDirection;
 *   u32 FramePointer[D*F]  — ABSOLUTE file offsets to each frame header;
 *   then frame headers + RLE data; each frame ends in a 3-byte terminator.
 *
 * Trap we honor deliberately: frame pointers may contain DUPLICATES (shared
 * frames). D2CMP's InitCellFile seeks by pointer, so we decode through the
 * pointer table — not by walking frames sequentially like the Go reference.
 *
 * RLE, per scanline: control byte 0x80 = end of line; b&0x80 = transparent
 * run of (b&0x7F); else (b) opaque pixels follow verbatim. Scanlines are
 * stored BOTTOM-UP unless the frame header's Flipped field is 1 (top-down).
 *
 * The parser is hardened: every field is bounds-checked against the buffer
 * and malicious/truncated input returns an error code, never crashes.
 */
#ifndef D2R_DC6_H
#define D2R_DC6_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Sanity caps — far above anything the game ships, but they stop absurd
 * malloc sizes from crafted headers before we ever touch pixel data. */
#define D2R_DC6_MAX_FRAME_POINTERS 65536u
#define D2R_DC6_MAX_DIM            65535u

typedef enum d2r_dc6_err {
    D2R_DC6_OK = 0,
    D2R_DC6_ERR_ARG,
    D2R_DC6_ERR_TRUNCATED,   /* buffer too small for the declared layout   */
    D2R_DC6_ERR_BAD_COUNT,   /* directions/frames absurd or overflowing    */
    D2R_DC6_ERR_BAD_POINTER, /* frame pointer outside the buffer           */
    D2R_DC6_ERR_BAD_DIM,     /* frame dimensions zero or beyond caps       */
    D2R_DC6_ERR_OVERFLOW,    /* RLE data overruns the frame canvas         */
    D2R_DC6_ERR_NOMEM,
} d2r_dc6_err;

/* Accepts positive parse errors and negative decode errors. */
const char *d2r_dc6_errstr(int err);

typedef struct d2r_dc6_frame {
    uint32_t flipped;   /* 0 = scanlines bottom-up, 1 = top-down         */
    uint32_t width;
    uint32_t height;
    int32_t  offset_x;  /* placement: draw at (screen + offset), bottom  */
    int32_t  offset_y;  /* anchor row (game-specific; kept verbatim)     */
    uint32_t unknown;   /* opaque                                        */
    uint32_t next_block;/* opaque, unused by the original decoder        */
    uint32_t length;    /* RLE byte count                                */
    const uint8_t *rle; /* points into the parsed buffer (not owned)     */
} d2r_dc6_frame;

typedef struct d2r_dc6 {
    const uint8_t *data; /* borrowed; caller keeps the buffer alive      */
    size_t         len;

    int32_t  version;
    uint32_t flags;
    uint32_t encoding;
    uint32_t directions;
    uint32_t frames_per_direction;
    uint32_t frame_count; /* directions * frames_per_direction           */

    /* Owning arrays (free with d2r_dc6_free). */
    uint32_t      *frame_pointers; /* frame_count absolute file offsets  */
    d2r_dc6_frame *frames;         /* frame_count parsed frame headers   */
} d2r_dc6;

/* Parse header + pointer table + per-frame headers. Validates every frame
 * pointer and header against `len`. The d2r_dc6 borrows `data`.
 * Free an earlier parse before reusing `out`; failure leaves it freeable. */
int d2r_dc6_parse(d2r_dc6 *out, const uint8_t *data, size_t len);

/* File convenience wrapper: reads the whole file, parses it, and hands both
 * the parsed struct and the owning buffer back (free buffer after
 * d2r_dc6_free). On error nothing is allocated. */
int d2r_dc6_from_file(d2r_dc6 *out, const char *path,
                      uint8_t **out_bytes, size_t *out_len);

void d2r_dc6_free(d2r_dc6 *d);

/* Decode one frame into an 8-bit indexed canvas of width*height bytes.
 * Transparent pixels are set to 0; the canvas must hold w*h bytes.
 * Returns the number of pixels written (w*h) or -D2R_DC6_ERR_*.
 * Frame index = direction * frames_per_direction + frame. Output is
 * caller-owned and must not overlap the borrowed input; on decode error
 * it may be partially written. Bytes beyond w*h are left untouched. */
long d2r_dc6_decode_frame(const d2r_dc6 *d, uint32_t frame_index,
                          uint8_t *out_indices, size_t out_len);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DC6_H */
