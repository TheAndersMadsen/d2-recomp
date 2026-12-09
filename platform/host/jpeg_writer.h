/* jpeg_writer.h — minimal clean-room baseline DCT JPEG encoder (JFIF 4:4:4). */
#ifndef D2R_JPEG_WRITER_H
#define D2R_JPEG_WRITER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Encodes an RGB24 (or BGR24 when is_bgr != 0) image into a newly allocated
 * baseline JFIF JPEG buffer (*out_bytes, *out_len). Caller frees *out_bytes.
 * Returns 0 on success, -1 on error. */
int d2r_jpeg_encode_rgb24(const uint8_t *pixels, uint32_t width, uint32_t height,
                          uint32_t stride_bytes, int is_bgr, int bottom_up,
                          int quality, uint8_t **out_bytes, size_t *out_len);

#ifdef __cplusplus
}
#endif
#endif /* D2R_JPEG_WRITER_H */
