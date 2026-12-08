/* d2r/pl2_shade.c — PL2 shade/blend blits over palette-indexed pixels.
 * Exact promotion of the landed glm2-pl2-shade-blit lane's test-local
 * loops (tests/glm_wave2/pl2_shade_blit_test.c) with runtime-module
 * argument guards added; the pointwise contracts are unchanged and are
 * pinned byte-for-byte by runtime/src/pl2_shade_test.c. Self-contained:
 * no sibling .c symbols, only the d2r_palette type (video_driver.h).
 * No allocation, no globals, deterministic. */
#include "d2r/pl2_shade.h"

#include <limits.h>

long d2r_shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                           const uint8_t *lut) {
    if (!dst || !src || !lut) return -D2R_PL2_SHADE_ERR_ARG;
    if (n > (size_t)LONG_MAX) return -D2R_PL2_SHADE_ERR_RANGE;
    for (size_t i = 0; i < n; i++) dst[i] = lut[src[i]];
    return (long)n;
}

long d2r_shade_blit_transparent(uint8_t *dst, const uint8_t *src, size_t n,
                                const uint8_t *lut) {
    if (!dst || !src || !lut) return -D2R_PL2_SHADE_ERR_ARG;
    if (n > (size_t)LONG_MAX) return -D2R_PL2_SHADE_ERR_RANGE;
    long w = 0;
    for (size_t i = 0; i < n; i++) {
        if (src[i] == 0) continue;
        dst[i] = lut[src[i]];
        w++;
    }
    return w;
}

long d2r_blend_blit_total(uint8_t *dst, const uint8_t *src, size_t n,
                          const uint8_t *table) {
    if (!dst || !src || !table) return -D2R_PL2_SHADE_ERR_ARG;
    if (n > (size_t)LONG_MAX) return -D2R_PL2_SHADE_ERR_RANGE;
    for (size_t i = 0; i < n; i++)
        dst[i] = table[(size_t)src[i] * 256u + dst[i]];
    return (long)n;
}

long d2r_blend_blit_skip0(uint8_t *dst, const uint8_t *src, size_t n,
                          const uint8_t *table) {
    if (!dst || !src || !table) return -D2R_PL2_SHADE_ERR_ARG;
    if (n > (size_t)LONG_MAX) return -D2R_PL2_SHADE_ERR_RANGE;
    long w = 0;
    for (size_t i = 0; i < n; i++) {
        if (src[i] == 0) continue;
        dst[i] = table[(size_t)src[i] * 256u + dst[i]];
        w++;
    }
    return w;
}

int d2r_shade_palette(d2r_palette *out, const d2r_palette *base,
                      const uint8_t *lut) {
    if (!out || !base || !lut) return -D2R_PL2_SHADE_ERR_ARG;
    for (uint32_t j = 0; j < 256; j++) out->c[j] = base->c[lut[j]];
    return D2R_PL2_SHADE_OK;
}
