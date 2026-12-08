/* Synthetic pixel-exact tests; no game files/assets or other raster modules.
 * The reference scans destination pixels, independently of interval clipping. */
#include "d2r/raster.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void reference_fill(d2r_surface *dst, const d2r_raster_rect *rect,
                            uint8_t index) {
    for (uint32_t y = 0; y < dst->h; y++) {
        for (uint32_t x = 0; x < dst->w; x++) {
            int64_t tx = (int64_t)x - rect->x;
            int64_t ty = (int64_t)y - rect->y;
            if (tx >= 0 && ty >= 0 && tx < rect->w && ty < rect->h)
                dst->indices[(size_t)y * dst->pitch + x] = index;
        }
    }
}

/* src and translation here always refer to immutable BEFORE bytes. */
static void reference_blit(d2r_surface *dst, int32_t dx, int32_t dy,
                            const d2r_surface *src,
                            const d2r_raster_rect *rect,
                            const d2r_raster_blit_options *options) {
    for (uint32_t y = 0; y < dst->h; y++) {
        for (uint32_t x = 0; x < dst->w; x++) {
            int64_t tx = (int64_t)x - dx, ty = (int64_t)y - dy;
            if (tx < 0 || ty < 0 || tx >= rect->w || ty >= rect->h) continue;
            int64_t sx = (int64_t)rect->x + tx;
            int64_t sy = (int64_t)rect->y + ty;
            if (sx < 0 || sy < 0 || sx >= src->w || sy >= src->h) continue;
            uint8_t pixel = src->indices[(size_t)sy * src->pitch + (size_t)sx];
            if (options && options->transparent &&
                pixel == options->transparent_index) continue;
            dst->indices[(size_t)y * dst->pitch + x] =
                options && options->translation ? options->translation[pixel] : pixel;
        }
    }
}

static void test_fill_edges(void) {
    const d2r_raster_rect cases[] = {
        { -2, -1, 4, 3 }, { -1, 1, 3, 2 }, { 1, -1, 2, 3 },
        { 3, 1, 4, 2 }, { 1, 2, 2, 4 }, { -10, -10, 30, 30 },
        { 5, 0, 1, 1 }, { 0, 4, 1, 1 }, { -3, 0, 3, 1 },
        { 0, -3, 1, 3 }, { 1, 1, 0, 2 }, { 1, 1, 2, 0 },
        { INT32_MIN, INT32_MIN, UINT32_MAX, UINT32_MAX },
        { INT32_MAX, INT32_MAX, UINT32_MAX, UINT32_MAX },
        { -1, -1, UINT32_MAX, UINT32_MAX }
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        /* Four 5-pixel rows, pitch 8, with exactly the final visible span
         * and one guard byte at either end: no final padding allocated. */
        uint8_t actual[31], expected[31];
        memset(actual, 0xe7, sizeof actual);
        memcpy(expected, actual, sizeof actual);
        d2r_surface dst = { 5, 4, 8, actual + 1 };
        d2r_surface want = { 5, 4, 8, expected + 1 };
        reference_fill(&want, &cases[i], 23);
        assert(d2r_raster_fill(&dst, 29, &cases[i], 23) == D2R_RASTER_OK);
        assert(memcmp(actual, expected, sizeof actual) == 0);
    }
}

static void test_blit_explicit(void) {
    uint8_t source[] = { 1, 2, 3, 4, 99, 99, 5, 0, 7, 8 };
    uint8_t actual[12];
    const uint8_t expected[] = { 2, 3, 4, 88, 88, 88, 0, 7, 8, 88, 88, 88 };
    d2r_surface src = { 4, 2, 6, source };
    d2r_surface dst = { 4, 2, 6, actual };
    d2r_raster_rect rect = { 0, 0, 4, 2 };
    memset(actual, 88, sizeof actual);
    assert(d2r_raster_blit(&dst, sizeof actual, -1, 0, &src, sizeof source,
                           &rect, NULL) == D2R_RASTER_OK);
    assert(memcmp(actual, expected, sizeof actual) == 0);

    /* A negative source origin shifts the surviving pixels right. */
    rect = (d2r_raster_rect){ -1, -1, 4, 3 };
    memset(actual, 88, sizeof actual);
    const uint8_t shifted[] = { 88, 88, 88, 88, 88, 88, 88, 1, 2, 3, 88, 88 };
    assert(d2r_raster_blit(&dst, sizeof actual, 0, 0, &src, sizeof source,
                           &rect, NULL) == D2R_RASTER_OK);
    assert(memcmp(actual, shifted, sizeof actual) == 0);
}

static size_t test_blit_grid(void) {
    const int32_t positions[] = { -2, 0, 2, 5 };
    const uint32_t widths[] = { 0, 1, 3, 8, UINT32_MAX };
    const uint32_t heights[] = { 0, 1, 2, 7, UINT32_MAX };
    uint8_t source[21], saved[21], actual[32], expected[32], map[256];
    for (size_t i = 0; i < sizeof source; i++) source[i] = (uint8_t)(i % 7);
    memcpy(saved, source, sizeof saved);
    for (size_t i = 0; i < sizeof map; i++) map[i] = (uint8_t)(255u - i);
    d2r_surface src = { 4, 3, 7, source };
    d2r_surface dst = { 5, 4, 8, actual };
    d2r_surface want = { 5, 4, 8, expected };
    size_t count = 0;
    for (size_t sx = 0; sx < 4; sx++)
    for (size_t sy = 0; sy < 4; sy++)
    for (size_t dx = 0; dx < 4; dx++)
    for (size_t dy = 0; dy < 4; dy++)
    for (size_t w = 0; w < 5; w++)
    for (size_t h = 0; h < 5; h++)
    for (unsigned mode = 0; mode < 4; mode++) {
        d2r_raster_rect rect = { positions[sx], positions[sy], widths[w], heights[h] };
        d2r_raster_blit_options options = { (mode & 2u) ? map : NULL,
                                            (int)(mode & 1u), 0 };
        memset(actual, 0xa6, sizeof actual);
        memcpy(expected, actual, sizeof actual);
        reference_blit(&want, positions[dx], positions[dy], &src, &rect, &options);
        assert(d2r_raster_blit(&dst, sizeof actual, positions[dx], positions[dy],
                               &src, sizeof source, &rect, &options) == D2R_RASTER_OK);
        assert(memcmp(actual, expected, sizeof actual) == 0);
        assert(memcmp(source, saved, sizeof source) == 0);
        count++;
    }
    return count;
}

static void test_coordinate_extremes(void) {
    const int32_t positions[] = { INT32_MIN, INT32_MAX, -1, 0 };
    uint8_t source[] = { 11, 12, 13, 14 }, actual[4], expected[4];
    d2r_surface src = { 2, 2, 2, source };
    d2r_surface dst = { 2, 2, 2, actual }, want = { 2, 2, 2, expected };
    for (size_t s = 0; s < 4; s++) {
        for (size_t d = 0; d < 4; d++) {
            d2r_raster_rect rect = { positions[s], positions[s], UINT32_MAX, UINT32_MAX };
            memset(actual, 0xaa, sizeof actual);
            memcpy(expected, actual, sizeof actual);
            reference_blit(&want, positions[d], positions[d], &src, &rect, NULL);
            assert(d2r_raster_blit(&dst, sizeof actual, positions[d], positions[d],
                                   &src, sizeof source, &rect, NULL) == D2R_RASTER_OK);
            assert(memcmp(actual, expected, sizeof actual) == 0);
        }
    }
}

static void test_translation(void) {
    uint8_t source[256], map[256], actual[258];
    for (unsigned i = 0; i < 256; i++) {
        source[i] = (uint8_t)i;
        map[i] = (uint8_t)(i * 37u + 1u);
    }
    map[18] = 17; /* Remapping an opaque pixel to the key must write it. */
    map[17] = 9;  /* The original key must skip even when remapped opaque. */
    d2r_surface src = { 256, 1, 256, source };
    d2r_surface dst = { 256, 1, 258, actual + 1 };
    d2r_raster_rect rect = { 0, 0, 256, 1 };
    d2r_raster_blit_options options = { map, 1, 17 };
    memset(actual, 0xf7, sizeof actual);
    assert(d2r_raster_blit(&dst, 256, 0, 0, &src, sizeof source, &rect,
                           &options) == D2R_RASTER_OK);
    for (unsigned i = 0; i < 256; i++)
        assert(actual[i + 1u] == (i == 17 ? 0xf7 : map[i]));
    assert(actual[0] == 0xf7 && actual[257] == 0xf7);
}

static void test_overlap_directions(void) {
    const int32_t shifts[][2] = {
        { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 },
        { -1, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { 0, 0 }
    };
    uint8_t before[40], actual[40], expected[40], map[256];
    for (size_t i = 0; i < sizeof before; i++) before[i] = (uint8_t)(i % 9);
    for (size_t i = 0; i < sizeof map; i++) map[i] = (uint8_t)(i + 1u);
    for (size_t i = 0; i < sizeof shifts / sizeof shifts[0]; i++) {
        for (unsigned mode = 0; mode < 4; mode++) {
            memcpy(actual, before, sizeof actual);
            memcpy(expected, before, sizeof expected);
            d2r_surface src = { 6, 5, 8, before };
            d2r_surface dst = { 6, 5, 8, actual }, want = { 6, 5, 8, expected };
            d2r_raster_rect rect = { 0, 0, 6, 5 };
            d2r_raster_blit_options options = { (mode & 2u) ? map : NULL,
                                                (int)(mode & 1u), 0 };
            reference_blit(&want, shifts[i][0], shifts[i][1], &src, &rect, &options);
            assert(d2r_raster_blit(&dst, sizeof actual, shifts[i][0], shifts[i][1],
                                   &dst, sizeof actual, &rect, &options) == D2R_RASTER_OK);
            assert(memcmp(actual, expected, sizeof actual) == 0);
        }
    }
}

static uint32_t random_u32(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static void test_overlapping_views(void) {
    uint32_t state = 0x7319u;
    uint8_t actual[96], before[96], expected[96], map[256];
    size_t changed = 0, different_pitches = 0, shifted_origins = 0;
    for (size_t i = 0; i < sizeof map; i++) map[i] = (uint8_t)(i ^ 0x59u);
    for (unsigned trial = 0; trial < 4096; trial++) {
        for (size_t i = 0; i < sizeof actual; i++)
            actual[i] = (uint8_t)(random_u32(&state) >> 24);
        memcpy(before, actual, sizeof before);
        memcpy(expected, actual, sizeof expected);
        size_t so = random_u32(&state) % 16u, dest_offset = random_u32(&state) % 16u;
        uint32_t sw = 1u + random_u32(&state) % 6u;
        uint32_t sh = 1u + random_u32(&state) % 5u;
        uint32_t sp = sw + random_u32(&state) % 4u;
        uint32_t dw = 1u + random_u32(&state) % 6u;
        uint32_t dh = 1u + random_u32(&state) % 5u;
        uint32_t dp = dw + random_u32(&state) % 4u;
        d2r_surface src = { sw, sh, sp, actual + so };
        d2r_surface original = { sw, sh, sp, before + so };
        d2r_surface dst = { dw, dh, dp, actual + dest_offset };
        d2r_surface want = { dw, dh, dp, expected + dest_offset };
        d2r_raster_rect rect;
        rect.x = (int32_t)(random_u32(&state) % 9u) - 3;
        rect.y = (int32_t)(random_u32(&state) % 8u) - 3;
        rect.w = random_u32(&state) % 10u;
        rect.h = random_u32(&state) % 9u;
        int32_t dx = (int32_t)(random_u32(&state) % 9u) - 3;
        int32_t dy = (int32_t)(random_u32(&state) % 8u) - 3;
        d2r_raster_blit_options options = { (trial & 2u) ? map : NULL,
                                            (int)(trial & 1u), actual[so] };
        reference_blit(&want, dx, dy, &original, &rect, &options);
        if (memcmp(before, expected, sizeof before) != 0) changed++;
        if (sp != dp) different_pitches++;
        if (so != dest_offset) shifted_origins++;
        assert(d2r_raster_blit(&dst, sizeof actual - dest_offset, dx, dy,
                               &src, sizeof actual - so, &rect, &options) == D2R_RASTER_OK);
        assert(memcmp(actual, expected, sizeof actual) == 0);
    }
    /* Ensure the deterministic view trials exercise real writes, as well
     * as differing layouts, rather than merely thousands of empty clips. */
    assert(changed > 100 && different_pitches > 100 && shifted_origins > 100);
}

static void test_aliased_translation(void) {
    uint8_t actual[320], before[320], expected[320];
    const uint8_t pixels[] = { 1, 0, 3, 2, 0, 1, 255, 2 };
    const size_t source_offsets[] = { 270, 0, 0 };
    const size_t dest_offsets[] = { 0, 270, 0 };
    for (size_t trial = 0; trial < 3; trial++) {
        /* Map aliases destination, source, and both respectively. */
        memset(actual, 0x88, sizeof actual);
        for (size_t i = 0; i < 256; i++) actual[i] = (uint8_t)(i ^ 0xa5u);
        memcpy(actual + 270, pixels, sizeof pixels);
        memcpy(before, actual, sizeof before);
        memcpy(expected, actual, sizeof expected);
        size_t so = source_offsets[trial], dest_offset = dest_offsets[trial];
        d2r_surface src = { 4, 2, 4, actual + so };
        d2r_surface original = { 4, 2, 4, before + so };
        d2r_surface dst = { 4, 2, 4, actual + dest_offset };
        d2r_surface want = { 4, 2, 4, expected + dest_offset };
        d2r_raster_rect rect = { 0, 0, 4, 2 };
        d2r_raster_blit_options options = { actual, 1, 1 };
        d2r_raster_blit_options old_options = { before, 1, 1 };
        reference_blit(&want, 0, 0, &original, &rect, &old_options);
        assert(d2r_raster_blit(&dst, sizeof actual - dest_offset, 0, 0,
                               &src, sizeof actual - so, &rect, &options) == D2R_RASTER_OK);
        assert(memcmp(actual, expected, sizeof actual) == 0);
    }
}

static void test_validation_and_empty(void) {
    uint8_t pixels[12], before[12];
    memset(pixels, 0x77, sizeof pixels);
    memcpy(before, pixels, sizeof before);
    d2r_surface good = { 3, 2, 6, pixels };
    d2r_surface bad_pitch = { 3, 2, 2, pixels };
    d2r_surface missing = { 3, 2, 6, NULL };
    d2r_surface huge = { UINT32_MAX, UINT32_MAX, UINT32_MAX, pixels };
    d2r_surface empty_width = { 0, UINT32_MAX, 0, NULL };
    d2r_surface empty_height = { 3, 0, 3, NULL };
    d2r_raster_rect rect = { 0, 0, 3, 2 }, zero = { INT32_MIN, INT32_MAX, 0, 2 };
    assert(d2r_raster_validate(NULL, 0) == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_validate(&bad_pitch, sizeof pixels) == D2R_RASTER_ERR_PITCH);
    assert(d2r_raster_validate(&missing, sizeof pixels) == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_validate(&huge, SIZE_MAX) == D2R_RASTER_ERR_OVERFLOW);
    assert(d2r_raster_validate(&good, 8) == D2R_RASTER_ERR_BOUNDS);
    assert(d2r_raster_validate(&good, 9) == D2R_RASTER_OK);
    assert(d2r_raster_validate(&empty_width, 0) == D2R_RASTER_OK);
    assert(d2r_raster_validate(&empty_height, 0) == D2R_RASTER_OK);
    assert(d2r_raster_fill(NULL, 0, &rect, 1) == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_fill(&good, sizeof pixels, NULL, 1) == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_fill(&good, 8, &zero, 1) == D2R_RASTER_ERR_BOUNDS);
    assert(d2r_raster_fill(&bad_pitch, sizeof pixels, &rect, 1) == D2R_RASTER_ERR_PITCH);
    assert(d2r_raster_fill(&huge, SIZE_MAX, &rect, 1) == D2R_RASTER_ERR_OVERFLOW);
    assert(d2r_raster_fill(&empty_width, 0, &rect, 1) == D2R_RASTER_OK);
    assert(d2r_raster_fill(&empty_height, 0, &rect, 1) == D2R_RASTER_OK);
    assert(d2r_raster_fill(&good, sizeof pixels, &zero, 1) == D2R_RASTER_OK);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, NULL, 0, &zero, NULL)
           == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_blit(NULL, 0, 0, 0, &good, sizeof pixels, &rect, NULL)
           == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &good, sizeof pixels, NULL, NULL)
           == D2R_RASTER_ERR_ARG);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &good, 8, &rect, NULL)
           == D2R_RASTER_ERR_BOUNDS);
    assert(d2r_raster_blit(&good, 8, 0, 0, &good, sizeof pixels, &rect, NULL)
           == D2R_RASTER_ERR_BOUNDS);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &bad_pitch, sizeof pixels,
                           &rect, NULL) == D2R_RASTER_ERR_PITCH);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &huge, SIZE_MAX, &rect, NULL)
           == D2R_RASTER_ERR_OVERFLOW);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &empty_width, 0, &rect, NULL)
           == D2R_RASTER_OK);
    assert(d2r_raster_blit(&empty_height, 0, 0, 0, &good, sizeof pixels, &rect, NULL)
           == D2R_RASTER_OK);
    assert(d2r_raster_blit(&good, sizeof pixels, 0, 0, &good, sizeof pixels, &zero, NULL)
           == D2R_RASTER_OK);
    assert(memcmp(pixels, before, sizeof pixels) == 0);
}

int main(void) {
    test_fill_edges();
    test_blit_explicit();
    size_t grid_cases = test_blit_grid();
    test_coordinate_extremes();
    test_translation();
    test_overlap_directions();
    test_overlapping_views();
    test_aliased_translation();
    test_validation_and_empty();
    printf("runtime raster: PASS (%zu grid cases, 4096 overlapping-view cases; "
           "edges, padding, transparency, maps, extremes, validation, empty)\n", grid_cases);
    return 0;
}
