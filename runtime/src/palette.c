/* d2r/palette.c — portable hot path for the native video driver.
 *
 * Implements the Mode A pixel pipeline declared in d2r/video_driver.h:
 * bulk index->RGBA LUT application, pitch-aware rects, dirty-rect
 * coalescing, and fixed-point palette fade/animation. Also hosts the
 * mock backend used by palette_test.c (and later by headless tools).
 *
 * Performance notes:
 *  - The inner loop is a single dependent-free LUT gather + 32-bit store;
 *    it is the seam for NEON/SSE (vqtbl4q_u32-style palette shuffle).
 *  - restrict everywhere the contract allows it; row work is factored
 *    into d2r_palette_apply_row so callers can drive it row-parallel.
 */
#include "d2r/video_driver.h"

#include <string.h>

/* ------------------------------------------------------------------ *
 * LUT application
 * ------------------------------------------------------------------ */

void d2r_surface_init(d2r_surface *s, uint32_t w, uint32_t h, uint32_t pitch,
                      uint8_t *index_mem) {
    if (!s) return;
    s->w = w;
    s->h = h;
    s->pitch = pitch < w ? w : pitch; /* rows are at least w bytes */
    s->indices = index_mem;
}

void d2r_palette_apply_row(const d2r_palette *restrict pal,
                           const uint8_t *restrict src,
                           uint32_t *restrict dst, uint32_t count) {
    const uint32_t *restrict lut = pal->c;
    for (uint32_t i = 0; i < count; i++) {
        dst[i] = lut[src[i]];
    }
}

void d2r_palette_apply(const d2r_palette *restrict pal,
                       const uint8_t *restrict src_indices,
                       uint32_t *restrict dst32, size_t count) {
    /* Bulk path: process in uint32 chunks so huge frames don't overflow
     * the row counter; the loop body itself is identical. */
    while (count > 0) {
        uint32_t chunk = count > 0x1000000u ? 0x1000000u : (uint32_t)count;
        d2r_palette_apply_row(pal, src_indices, dst32, chunk);
        src_indices += chunk;
        dst32 += chunk;
        count -= chunk;
    }
}

void d2r_palette_apply_rect(const d2r_palette *restrict pal,
                            const d2r_surface *restrict src,
                            uint32_t *restrict dst32, uint32_t dst_pitch_px,
                            const d2r_rect *rect) {
    if (!pal || !src || !src->indices || !dst32 || !rect) return;

    /* Clamp against the surface; empty or fully-outside rects are no-ops. */
    uint32_t x0 = rect->x, y0 = rect->y;
    uint32_t w = rect->w, h = rect->h;
    if (x0 >= src->w || y0 >= src->h || w == 0 || h == 0) return;
    if (x0 + w > src->w) w = src->w - x0;
    if (y0 + h > src->h) h = src->h - y0;

    for (uint32_t row = 0; row < h; row++) {
        const uint8_t *sp = src->indices + (size_t)(y0 + row) * src->pitch + x0;
        uint32_t *dp = dst32 + (size_t)(y0 + row) * dst_pitch_px + x0;
        d2r_palette_apply_row(pal, sp, dp, w);
    }
}

/* ------------------------------------------------------------------ *
 * Dirty-rect coalescing
 *
 * Policy: merge two rects when their bounding boxes intersect or sit
 * within `weld` pixels of each other on both axes; repeats until stable.
 * When the batch is full the newcomer is absorbed into rects[0]
 * (coverage becomes a superset — pixels are never lost, only the upload
 * granularity degrades for one frame).
 * ------------------------------------------------------------------ */

void d2r_dirty_init(d2r_dirty_batch *b, uint32_t weld) {
    memset(b, 0, sizeof *b);
    b->weld = weld;
}

static void rect_union(d2r_rect *a, const d2r_rect *b) {
    uint32_t x1 = a->x + a->w, y1 = a->y + a->h;
    uint32_t bx1 = b->x + b->w, by1 = b->y + b->h;
    if (b->x < a->x) a->x = b->x;
    if (b->y < a->y) a->y = b->y;
    if (bx1 > x1) x1 = bx1;
    if (by1 > y1) y1 = by1;
    a->w = x1 - a->x;
    a->h = y1 - a->y;
}

static int rects_close(const d2r_rect *a, const d2r_rect *b, uint32_t weld) {
    /* Gap between boxes on each axis, saturating at 0 when overlapping. */
    uint32_t ax1 = a->x + a->w, ay1 = a->y + a->h;
    uint32_t bx1 = b->x + b->w, by1 = b->y + b->h;
    uint32_t gx = (a->x >= bx1) ? a->x - bx1 : (b->x >= ax1) ? b->x - ax1 : 0;
    uint32_t gy = (a->y >= by1) ? a->y - by1 : (b->y >= ay1) ? b->y - ay1 : 0;
    return gx <= weld && gy <= weld;
}

void d2r_dirty_add(d2r_dirty_batch *b, const d2r_rect *r) {
    if (!r || r->w == 0 || r->h == 0) return;

    if (b->count >= D2R_DIRTY_MAX) {
        rect_union(&b->rects[0], r);
        b->absorbs++;
        return;
    }

    d2r_rect nr = *r;
    for (;;) {
        int merged = 0;
        for (uint32_t i = 0; i < b->count; i++) {
            if (rects_close(&b->rects[i], &nr, b->weld)) {
                rect_union(&b->rects[i], &nr);
                nr = b->rects[i];
                /* Compact: replace slot i with the last live rect. */
                b->rects[i] = b->rects[b->count - 1];
                b->count--;
                b->merges++;
                merged = 1;
                break;
            }
        }
        if (!merged) break;
    }
    b->rects[b->count++] = nr;
}

uint32_t d2r_dirty_flush(d2r_dirty_batch *b, d2r_video_backend *vb,
                         int surface, const uint32_t *src32,
                         uint32_t src_pitch_px) {
    if (!vb || !vb->upload_indices) {
        b->count = 0;
        return 0;
    }
    uint32_t n = b->count;
    for (uint32_t i = 0; i < n; i++) {
        vb->upload_indices(vb->ctx, surface, src32, src_pitch_px,
                           &b->rects[i]);
    }
    b->count = 0;
    return n;
}

/* ------------------------------------------------------------------ *
 * Palette fade / animation (fixed point)
 * ------------------------------------------------------------------ */

static inline uint32_t lerp_channel(uint32_t a, uint32_t b, uint32_t t) {
    /* t in 0..256; result = round_half_up((a*(256-t) + b*t) / 256). */
    return (a * (256u - t) + b * t + 128u) >> 8;
}

void d2r_palette_lerp(d2r_palette *restrict out, const d2r_palette *restrict a,
                      const d2r_palette *restrict b, uint32_t t) {
    if (!out || !a || !b) return;
    if (t > 256u) t = 256u;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t ca = a->c[i], cb = b->c[i];
        out->c[i] = d2r_rgba_pack(
            (uint8_t)lerp_channel(d2r_rgba_r(ca), d2r_rgba_r(cb), t),
            (uint8_t)lerp_channel(d2r_rgba_g(ca), d2r_rgba_g(cb), t),
            (uint8_t)lerp_channel(d2r_rgba_b(ca), d2r_rgba_b(cb), t),
            (uint8_t)lerp_channel(d2r_rgba_a(ca), d2r_rgba_a(cb), t));
    }
}

void d2r_palette_fade_step(d2r_palette *restrict cur,
                           const d2r_palette *restrict target, int32_t step) {
    if (!cur || !target || step <= 0) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = cur->c[i], t = target->c[i];
        int32_t cr[4], ct[4], d[4];
        cr[0] = (int32_t)d2r_rgba_r(c); ct[0] = (int32_t)d2r_rgba_r(t);
        cr[1] = (int32_t)d2r_rgba_g(c); ct[1] = (int32_t)d2r_rgba_g(t);
        cr[2] = (int32_t)d2r_rgba_b(c); ct[2] = (int32_t)d2r_rgba_b(t);
        cr[3] = (int32_t)d2r_rgba_a(c); ct[3] = (int32_t)d2r_rgba_a(t);
        for (int k = 0; k < 4; k++) {
            d[k] = cr[k] - ct[k];       /* + means cur is above target    */
            if (d[k] > step)            d[k] = step;
            else if (d[k] < -step)      d[k] = -step;
            cr[k] -= d[k];              /* move cur toward target by <= step */
        }
        cur->c[i] = d2r_rgba_pack((uint8_t)cr[0], (uint8_t)cr[1],
                                  (uint8_t)cr[2], (uint8_t)cr[3]);
    }
}

/* ------------------------------------------------------------------ *
 * Mock backend — records every call for tests.
 * ------------------------------------------------------------------ */

static int mock_create_surface(void *ctx, uint32_t w, uint32_t h) {
    d2r_mock_video *m = ctx;
    m->surfaces_created++;
    m->has_surface = 1;
    m->w = w;
    m->h = h;
    return 1;
}

static void mock_destroy_surface(void *ctx, int handle) {
    d2r_mock_video *m = ctx;
    (void)handle;
    m->surfaces_destroyed++;
    m->has_surface = 0;
}

static void mock_set_palette(void *ctx, const d2r_palette *pal) {
    d2r_mock_video *m = ctx;
    (void)pal;
    m->palette_sets++;
}

static void mock_upload(void *ctx, int handle, const uint32_t *src32,
                        uint32_t src_pitch_px, const d2r_rect *r) {
    d2r_mock_video *m = ctx;
    (void)handle;
    (void)src32;
    (void)src_pitch_px;
    if (m->upload_count < D2R_MOCK_MAX_UPLOADS) {
        m->uploaded[m->upload_count++] = *r;
    }
    m->upload_pixels += (uint64_t)r->w * r->h;
}

static void mock_present(void *ctx, int handle) {
    d2r_mock_video *m = ctx;
    (void)handle;
    m->presents++;
}

d2r_video_backend *d2r_video_mock(d2r_mock_video *mv) {
    static d2r_video_backend vt = {
        "mock", NULL,
        mock_create_surface, mock_destroy_surface,
        mock_set_palette, mock_upload, mock_present,
    };
    memset(mv, 0, sizeof *mv);
    vt.ctx = mv;
    return &vt;
}
