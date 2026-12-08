/* Independently authored, portable indexed software drawing primitives.
 * This is a native API, not a recovered game-driver ABI. */
#ifndef D2R_RASTER_H
#define D2R_RASTER_H

#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_raster_err {
    D2R_RASTER_OK = 0,
    D2R_RASTER_ERR_ARG,
    D2R_RASTER_ERR_PITCH,
    D2R_RASTER_ERR_OVERFLOW,
    D2R_RASTER_ERR_BOUNDS,
    D2R_RASTER_ERR_NOMEM
} d2r_raster_err;

/* Coordinates are signed, extents unsigned; rectangles are half-open.
 * (x,y) is always the top-left, with y increasing downward. */
typedef struct d2r_raster_rect {
    int32_t x, y;
    uint32_t w, h;
} d2r_raster_rect;

typedef struct d2r_raster_blit_options {
    /* NULL = identity; otherwise 256 readable index-to-index entries.
     * The map is snapshotted and may alias either pixel allocation. */
    const uint8_t *translation;
    int transparent;          /* nonzero enables transparent_index */
    uint8_t transparent_index;
} d2r_raster_blit_options;

/* Check pitch >= w and the entire visible span (h-1)*pitch+w against
 * SIZE_MAX, PTRDIFF_MAX and bytes_available. Final-row padding need not
 * be present. Empty surfaces (w==0 or h==0) may have indices==NULL.
 * Caller must truthfully supply the allocation's remaining byte length;
 * C cannot discover the allocation behind a pointer. No pixels are read. */
int d2r_raster_validate(const d2r_surface *surface, size_t bytes_available);

/* Validate first, then clip to dst. Zero-area/outside draws succeed with
 * no writes; invalid surfaces still return errors for empty rectangles.
 * On errors the destination allocation is unchanged. */
int d2r_raster_fill(d2r_surface *dst, size_t dst_bytes,
                    const d2r_raster_rect *rect, uint8_t index);

/* src_rect's top-left maps to (dst_x,dst_y). Clip both surfaces together:
 * clipping a source edge advances the corresponding destination edge.
 * NULL options means opaque identity copy. Transparency is tested on the
 * ORIGINAL source index, before translation; an opaque value remapped to
 * transparent_index is still written.
 *
 * Reads have whole-operation snapshot semantics for arbitrary overlap,
 * including different pointers/pitches into one allocation. A nonempty
 * blit allocates clipped_w*clipped_h scratch bytes, then releases them.
 * Errors (including allocation failure) make no destination writes.
 * Descriptors/rect/options must stay valid and outside writable pixels;
 * callers synchronize access (no concurrent pixel/map mutation). */
int d2r_raster_blit(d2r_surface *dst, size_t dst_bytes,
                    int32_t dst_x, int32_t dst_y,
                    const d2r_surface *src, size_t src_bytes,
                    const d2r_raster_rect *src_rect,
                    const d2r_raster_blit_options *options);

#ifdef __cplusplus
}
#endif
#endif /* D2R_RASTER_H */
