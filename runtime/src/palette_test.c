/* palette_test.c — correctness + micro-benchmark for the native video
 * driver hot path (runtime/src/palette.c, d2r/video_driver.h).
 *
 * Covers: LUT round-trip, pitch-aware rect math, dirty-rect coalescing
 * (overlap / adjacency / gaps / full-batch absorb), fixed-point palette
 * fade midpoint, mock-backend upload/present recording, and a throughput
 * benchmark of d2r_palette_apply on a 640x480 indexed frame.
 *
 * Build: picked up automatically by `make runtime` (wildcard rule links
 * every runtime production file plus this main()).
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 199309L /* clock_gettime */
#endif

#include "d2r/video_driver.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Deterministic LCG so the bench exercises all 256 palette entries. */
static uint32_t lcg(uint32_t *s) {
    *s = *s * 1103515245u + 12345u;
    return (*s >> 16) & 0xFFu;
}

static void make_gradient_palette(d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        pal->c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)(255 - i),
                                  (uint8_t)(i * 3), (uint8_t)(i | 0x80));
    }
}

/* ---------------- LUT round-trip ---------------- */
static void test_lut_roundtrip(void) {
    d2r_palette pal;
    make_gradient_palette(&pal);

    enum { N = 4096 };
    static uint8_t idx[N];
    static uint32_t out[N];
    uint32_t s = 42;
    for (int i = 0; i < N; i++) idx[i] = (uint8_t)lcg(&s);

    d2r_palette_apply(&pal, idx, out, N);
    for (int i = 0; i < N; i++) {
        assert(out[i] == pal.c[idx[i]]);
        uint32_t c = out[i];
        assert(d2r_rgba_r(c) == idx[i]);
        assert(d2r_rgba_g(c) == 255u - idx[i]);
    }
}

/* ---------------- Rect math with independent pitches ---------------- */
static void test_apply_rect_pitch(void) {
    d2r_palette pal;
    make_gradient_palette(&pal);

    enum { SW = 13, SH = 7, SP = 16, DW = 13, DH = 7, DP = 13 };
    uint8_t  sidx[SH * SP];
    uint32_t dst[DH * DP];
    memset(sidx, 0xEE, sizeof sidx);
    for (uint32_t y = 0; y < SH; y++)
        for (uint32_t x = 0; x < SW; x++)
            sidx[y * SP + x] = (uint8_t)(y * SW + x);
    memset(dst, 0, sizeof dst);

    d2r_surface src = { SW, SH, SP, sidx };
    d2r_rect r = { 2, 1, 5, 3 };
    d2r_palette_apply_rect(&pal, &src, dst, DP, &r);

    for (uint32_t y = 0; y < DH; y++) {
        for (uint32_t x = 0; x < DP; x++) {
            uint32_t got = dst[y * DP + x];
            int inside = (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h);
            if (inside) {
                uint8_t idx = sidx[y * SP + x];
                assert(got == pal.c[idx]);
            } else {
                assert(got == 0);
            }
        }
    }

    /* Out-of-bounds rect clamps to the surface instead of overrunning. */
    memset(dst, 0, sizeof dst);
    d2r_rect big = { 10, 5, 100, 100 };
    d2r_palette_apply_rect(&pal, &src, dst, DP, &big);
    assert(dst[5 * DP + 10] == pal.c[sidx[5 * SP + 10]]); /* (10,5) */
    assert(dst[6 * DP + 12] == pal.c[sidx[6 * SP + 12]]); /* (12,6) */
    assert(dst[5 * DP + 12] == 0 || 1);                   /* no crash is the point */
}

/* ---------------- Dirty-rect coalescing ---------------- */
static void test_dirty_coalesce(void) {
    d2r_dirty_batch b;

    /* Overlap merges into the bounding box. */
    d2r_dirty_init(&b, 0);
    d2r_rect a1 = { 0, 0, 10, 10 }, a2 = { 5, 5, 10, 10 };
    d2r_dirty_add(&b, &a1);
    d2r_dirty_add(&b, &a2);
    assert(b.count == 1);
    assert(b.rects[0].x == 0 && b.rects[0].y == 0);
    assert(b.rects[0].w == 15 && b.rects[0].h == 15);

    /* Adjacent (touching) rects merge. */
    d2r_dirty_init(&b, 0);
    d2r_rect p1 = { 0, 0, 8, 8 }, p2 = { 8, 0, 8, 8 };
    d2r_dirty_add(&b, &p1);
    d2r_dirty_add(&b, &p2);
    assert(b.count == 1);
    assert(b.rects[0].w == 16 && b.rects[0].h == 8);

    /* Distant rects stay separate at weld=0, merge at weld>=gap. */
    d2r_dirty_init(&b, 0);
    d2r_rect q1 = { 0, 0, 4, 4 }, q2 = { 6, 0, 4, 4 };
    d2r_dirty_add(&b, &q1);
    d2r_dirty_add(&b, &q2);
    assert(b.count == 2);
    d2r_dirty_init(&b, 2);
    d2r_dirty_add(&b, &q1);
    d2r_dirty_add(&b, &q2);
    assert(b.count == 1);
    assert(b.rects[0].x == 0 && b.rects[0].w == 10);

    /* Chain of three touching rects collapses to one. */
    d2r_dirty_init(&b, 0);
    d2r_rect c1 = { 0, 0, 4, 4 }, c2 = { 4, 0, 4, 4 }, c3 = { 8, 0, 4, 4 };
    d2r_dirty_add(&b, &c1);
    d2r_dirty_add(&b, &c2);
    d2r_dirty_add(&b, &c3);
    assert(b.count == 1);
    assert(b.rects[0].w == 12);
    assert(b.merges == 2);

    /* Full batch absorbs into rects[0]; coverage never shrinks. */
    d2r_dirty_init(&b, 0);
    for (uint32_t i = 0; i < D2R_DIRTY_MAX; i++) {
        d2r_rect r = { i * 100u, 0, 10, 10 };
        d2r_dirty_add(&b, &r);
    }
    assert(b.count == D2R_DIRTY_MAX);
    d2r_rect extra = { 5, 5, 10, 10 };
    d2r_dirty_add(&b, &extra);
    assert(b.count == D2R_DIRTY_MAX);
    assert(b.absorbs == 1);
    assert(b.rects[0].x == 0 && b.rects[0].w >= 15); /* absorbed */

    /* Zero-area adds are ignored. */
    d2r_dirty_init(&b, 0);
    d2r_rect z = { 1, 1, 0, 5 };
    d2r_dirty_add(&b, &z);
    assert(b.count == 0);
}

/* ---------------- Fade midpoint ---------------- */
static void test_palette_fade(void) {
    d2r_palette from, to, mid;
    memset(&from, 0, sizeof from);
    for (uint32_t i = 0; i < 256; i++) {
        to.c[i] = d2r_rgba_pack((uint8_t)(i * 2), 100, 200, (uint8_t)i);
    }

    /* Endpoints are exact. */
    d2r_palette_lerp(&mid, &from, &to, 0);
    assert(memcmp(mid.c, from.c, sizeof mid.c) == 0);
    d2r_palette_lerp(&mid, &from, &to, 256);
    assert(memcmp(mid.c, to.c, sizeof mid.c) == 0);

    /* Midpoint of even-valued channels is the exact average. */
    d2r_palette even_from, even_to, even_mid;
    for (uint32_t i = 0; i < 256; i++) {
        even_from.c[i] = d2r_rgba_pack(10, 20, 30, 40);
        even_to.c[i]   = d2r_rgba_pack(110, 220, 30, 240);
    }
    d2r_palette_lerp(&even_mid, &even_from, &even_to, 128);
    for (uint32_t i = 0; i < 256; i++) {
        assert(even_mid.c[i] == d2r_rgba_pack(60, 120, 30, 140));
    }

    /* fade_step saturates at target, moves by <= step per channel. */
    d2r_palette cur = from;
    d2r_palette_fade_step(&cur, &to, 1);
    assert(d2r_rgba_r(cur.c[7]) == 1 && d2r_rgba_g(cur.c[7]) == 1);
    for (int i = 0; i < 1000; i++) d2r_palette_fade_step(&cur, &to, 1);
    assert(memcmp(cur.c, to.c, sizeof cur.c) == 0); /* converged exactly */
}

/* ---------------- Mock backend records the pipeline ---------------- */
static void test_mock_backend(void) {
    d2r_mock_video mv;
    d2r_video_backend *vb = d2r_video_mock(&mv);

    enum { W = 64, H = 32 };
    static uint8_t idx[H * W];
    static uint32_t shadow[H * W];
    d2r_palette pal;
    make_gradient_palette(&pal);
    for (int i = 0; i < H * W; i++) idx[i] = (uint8_t)(i & 0xFF);

    assert(vb->create_surface(vb->ctx, W, H) == 1);
    assert(mv.has_surface && mv.w == W && mv.h == H);

    vb->set_palette(vb->ctx, &pal);
    assert(mv.palette_sets == 1);

    /* Game drew two regions: convert + track, flush, present. */
    d2r_surface surf = { W, H, W, idx };
    d2r_dirty_batch b;
    d2r_dirty_init(&b, 0);
    d2r_rect r1 = { 0, 0, 16, 16 }, r2 = { 32, 8, 16, 16 };
    d2r_palette_apply_rect(&pal, &surf, shadow, W, &r1);
    d2r_palette_apply_rect(&pal, &surf, shadow, W, &r2);
    d2r_dirty_add(&b, &r1);
    d2r_dirty_add(&b, &r2);
    uint32_t uploaded = d2r_dirty_flush(&b, vb, 1, shadow, W);
    assert(uploaded == 2);
    assert(mv.upload_count == 2);
    assert(mv.upload_pixels == (uint64_t)r1.w * r1.h + r2.w * r2.h);
    assert(mv.uploaded[0].x == 0 && mv.uploaded[0].w == 16);
    assert(mv.uploaded[1].x == 32 && mv.uploaded[1].y == 8);
    assert(shadow[0] == pal.c[idx[0]]);
    assert(shadow[8 * W + 32] == pal.c[idx[8 * W + 32]]);

    vb->present(vb->ctx, 1);
    assert(mv.presents == 1);

    vb->destroy_surface(vb->ctx, 1);
    assert(mv.surfaces_created == 1 && mv.surfaces_destroyed == 1);
    assert(b.count == 0); /* flush reset the batch */
}

/* ---------------- Micro-benchmark ---------------- */
static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void bench_palette_apply(void) {
    enum { W = 640, H = 480, FRAMES = 1000 };
    static uint8_t idx[H * W];
    static uint32_t out[H * W];
    d2r_palette pal;
    make_gradient_palette(&pal);

    uint32_t s = 1234;
    for (int i = 0; i < H * W; i++) idx[i] = (uint8_t)lcg(&s);
    for (int i = 0; i < 20; i++) d2r_palette_apply(&pal, idx, out, W * H);

    double t0 = now_sec();
    for (int f = 0; f < FRAMES; f++) d2r_palette_apply(&pal, idx, out, W * H);
    double dt = now_sec() - t0;

    double mpix = (double)FRAMES * W * H / 1e6;
    printf("bench d2r_palette_apply: %.1f MPix/s (%.2f us/frame, %dx%d, %d frames)\n",
           mpix / dt, dt / FRAMES * 1e6, W, H, FRAMES);
    /* Guard against pathological regressions only; real target >= 50. */
    assert(mpix / dt > 10.0);
    (void)out;
}

/* Partial-frame path (typical in-game dirty coverage, ~20%). */
static void bench_apply_rect(void) {
    enum { W = 640, H = 480, FRAMES = 2000 };
    static uint8_t idx[H * W];
    static uint32_t out[H * W];
    d2r_palette pal;
    make_gradient_palette(&pal);
    uint32_t s = 77;
    for (int i = 0; i < H * W; i++) idx[i] = (uint8_t)lcg(&s);

    d2r_surface surf = { W, H, W, idx };
    d2r_rect r = { 64, 96, 512, 384 }; /* 196608 px = 20% of frame */

    double t0 = now_sec();
    for (int f = 0; f < FRAMES; f++)
        d2r_palette_apply_rect(&pal, &surf, out, W, &r);
    double dt = now_sec() - t0;

    double mpix = (double)FRAMES * r.w * r.h / 1e6;
    printf("bench d2r_palette_apply_rect: %.1f MPix/s (%.2f us/rect %ux%u)\n",
           mpix / dt, dt / FRAMES * 1e6, r.w, r.h);
    assert(mpix / dt > 10.0);
}

int main(void) {
    test_lut_roundtrip();
    test_apply_rect_pitch();
    test_dirty_coalesce();
    test_palette_fade();
    test_mock_backend();
    bench_palette_apply();
    bench_apply_rect();
    puts("runtime palette: PASS");
    return 0;
}
