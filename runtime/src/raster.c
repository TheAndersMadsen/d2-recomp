/* Generic indexed raster operations; no game binary/code dependencies. */
#include "d2r/raster.h"

#include <stdlib.h>
#include <string.h>

typedef struct raster_axis {
    uint32_t src, dst, count;
} raster_axis;

int d2r_raster_validate(const d2r_surface *surface, size_t bytes_available) {
    if (!surface) return D2R_RASTER_ERR_ARG;
    if (surface->pitch < surface->w) return D2R_RASTER_ERR_PITCH;
    if (surface->w == 0 || surface->h == 0) return D2R_RASTER_OK;
    if (!surface->indices) return D2R_RASTER_ERR_ARG;

    /* Three uint32 fields make this expression fit uint64 even at maxima.
     * Never multiply in size_t before checking the representation limits. */
    uint64_t span = (uint64_t)(surface->h - 1u) * surface->pitch + surface->w;
    if (span > SIZE_MAX || span > (uintmax_t)PTRDIFF_MAX)
        return D2R_RASTER_ERR_OVERFLOW;
    if (span > bytes_available) return D2R_RASTER_ERR_BOUNDS;
    return D2R_RASTER_OK;
}

/* Parameter t in [0,extent) names corresponding pixels in both views.
 * Intersect that interval with 0 <= src+t < src_bound and dst likewise.
 * Widen before negation/subtraction: INT32_MIN and UINT32_MAX are valid. */
static raster_axis clip_axis(int32_t src, int32_t dst, uint32_t extent,
                             uint32_t src_bound, uint32_t dst_bound) {
    int64_t lo = 0, hi = extent;
    int64_t source_low = -(int64_t)src, dest_low = -(int64_t)dst;
    int64_t source_high = (int64_t)src_bound - src;
    int64_t dest_high = (int64_t)dst_bound - dst;
    raster_axis out = { 0, 0, 0 };
    if (source_low > lo) lo = source_low;
    if (dest_low > lo) lo = dest_low;
    if (source_high < hi) hi = source_high;
    if (dest_high < hi) hi = dest_high;
    if (hi <= lo) return out;
    out.src = (uint32_t)((int64_t)src + lo);
    out.dst = (uint32_t)((int64_t)dst + lo);
    out.count = (uint32_t)(hi - lo);
    return out;
}

int d2r_raster_fill(d2r_surface *dst, size_t dst_bytes,
                    const d2r_raster_rect *rect, uint8_t index) {
    if (!rect) return D2R_RASTER_ERR_ARG;
    int err = d2r_raster_validate(dst, dst_bytes);
    if (err != D2R_RASTER_OK) return err;
    raster_axis x = clip_axis(0, rect->x, rect->w, rect->w, dst->w);
    raster_axis y = clip_axis(0, rect->y, rect->h, rect->h, dst->h);
    if (x.count == 0 || y.count == 0) return D2R_RASTER_OK;
    for (uint32_t row = 0; row < y.count; row++) {
        size_t offset = (size_t)(y.dst + row) * dst->pitch + x.dst;
        memset(dst->indices + offset, index, x.count);
    }
    return D2R_RASTER_OK;
}

int d2r_raster_blit(d2r_surface *dst, size_t dst_bytes,
                    int32_t dst_x, int32_t dst_y,
                    const d2r_surface *src, size_t src_bytes,
                    const d2r_raster_rect *src_rect,
                    const d2r_raster_blit_options *options) {
    if (!src_rect) return D2R_RASTER_ERR_ARG;
    int err = d2r_raster_validate(dst, dst_bytes);
    if (err != D2R_RASTER_OK) return err;
    err = d2r_raster_validate(src, src_bytes);
    if (err != D2R_RASTER_OK) return err;

    raster_axis x = clip_axis(src_rect->x, dst_x, src_rect->w, src->w, dst->w);
    raster_axis y = clip_axis(src_rect->y, dst_y, src_rect->h, src->h, dst->h);
    if (x.count == 0 || y.count == 0) return D2R_RASTER_OK;
    /* Surface validation bounds each dimension; nevertheless check the
     * scratch multiplication explicitly before doing it in size_t. */
    if ((uint64_t)x.count * y.count > SIZE_MAX ||
        (uint64_t)x.count * y.count > (uintmax_t)PTRDIFF_MAX)
        return D2R_RASTER_ERR_OVERFLOW;
    size_t scratch_bytes = (size_t)x.count * y.count;
    uint8_t *snapshot = malloc(scratch_bytes);
    if (!snapshot) return D2R_RASTER_ERR_NOMEM;

    uint8_t translation[256];
    int remap = options && options->translation;
    int transparent = options && options->transparent;
    uint8_t key = options ? options->transparent_index : 0;
    if (remap) memcpy(translation, options->translation, sizeof translation);
    for (uint32_t row = 0; row < y.count; row++) {
        size_t offset = (size_t)(y.src + row) * src->pitch + x.src;
        memcpy(snapshot + (size_t)row * x.count, src->indices + offset,
                x.count);
    }
    for (uint32_t row = 0; row < y.count; row++) {
        const uint8_t *sp = snapshot + (size_t)row * x.count;
        size_t offset = (size_t)(y.dst + row) * dst->pitch + x.dst;
        uint8_t *dp = dst->indices + offset;
        if (!remap && !transparent) {
            memcpy(dp, sp, x.count);
        } else {
            for (uint32_t col = 0; col < x.count; col++) {
                uint8_t pixel = sp[col];
                if (!transparent || pixel != key)
                    dp[col] = remap ? translation[pixel] : pixel;
            }
        }
    }
    free(snapshot);
    return D2R_RASTER_OK;
}
