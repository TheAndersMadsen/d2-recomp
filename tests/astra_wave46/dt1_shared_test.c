/* Authored bytes only. Real assets are supplied as command-line paths.
 * A positive decode result is deliberately tested on an incomplete tile.
 * DT1_SHARED_BASELINE permits comparison with the frozen pre-metadata API. */
#include "d2r/dt1.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(uint8_t *b, size_t at, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[at + i] = (uint8_t)(v >> (8 * i));
}
static uint32_t get32(const uint8_t *b, size_t at) {
    return (uint32_t)b[at] | (uint32_t)b[at+1] << 8 |
           (uint32_t)b[at+2] << 16 | (uint32_t)b[at+3] << 24;
}
static void declared(const d2r_dt1_tile *t, uint32_t n) {
#ifndef DT1_SHARED_BASELINE
    assert(t->declared_block_count == n);
#else
    (void)t; (void)n;
#endif
}
static uint32_t hash(uint32_t h, const uint8_t *p, size_t n) {
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}
static void authored(void) {
    /* Four records, three blocks: counts 2,2,1,0. Header/data/payloads
     * occupy [0,100), tile records [100,276). */
    uint8_t b[276] = {0}, canvas[64 * 32];
    put32(b, 0, 4); put32(b, 4, 1); put32(b, 8, 40);
    put32(b, 20, 4); put32(b, 40, 1); put32(b, 48, 3);
    for (unsigned i = 0; i < 3; ++i) {
        size_t at = 64 + 12 * i;
        put32(b, 52 + 4 * i, (uint32_t)at); put32(b, at, 5);
        b[at+4] = 0; b[at+5] = 1; b[at+6] = (uint8_t)(11 * (i+1));
        b[at+9] = b[at+10] = b[at+11] = 0xee;
    }
    const uint32_t counts[] = {2, 2, 1, 0};
    for (unsigned i = 0; i < 4; ++i) {
        size_t at = 100 + 44 * i;
        put32(b, 24 + 4 * i, (uint32_t)at);
        put32(b, at+4, 64); put32(b, at+8, 64);
        put32(b, at+36, counts[i]);
    }
    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, b, sizeof b) == D2R_DT1_OK);
    const uint32_t available[] = {2, 1, 0, 0};
    for (unsigned i = 0; i < 4; ++i) {
        declared(&d.tiles[i], counts[i]);
        assert(d.tiles[i].block_count == available[i]);
        long n = d2r_dt1_decode_tile(&d.tiles[i], canvas, sizeof canvas, 64, 32, 32);
        assert(n == (long)available[i]);
        for (size_t k = 0; k < sizeof canvas; ++k) {
            unsigned want = i == 0 && k == 0 ? 11 :
                            i == 0 && k == 32 ? 22 :
                            i == 1 && k == 0 ? 33 : 0;
            assert(canvas[k] == want);
        }
    }
    d2r_dt1_free(&d);
    /* A v7.6 tile with one explicitly addressed RLE block. */
    uint8_t modern[397] = {0};
    put32(modern, 0, 7); put32(modern, 4, 6);
    put32(modern, 268, 1); put32(modern, 272, 276);
    put32(modern, 284, 32); put32(modern, 288, 32);
    put32(modern, 348, 372); put32(modern, 356, 1);
    put32(modern, 382, 5); put32(modern, 388, 20);
    modern[393] = 1; modern[394] = 77;
    assert(d2r_dt1_parse(&d, modern, sizeof modern) == D2R_DT1_OK);
    declared(&d.tiles[0], 1); assert(d.tiles[0].block_count == 1);
    assert(d2r_dt1_decode_tile(&d.tiles[0], canvas, sizeof canvas, 32, 32, 0) == 1);
    assert(canvas[0] == 77);
    d2r_dt1_free(&d);
    puts("authored: populated/partial/exhausted/zero-declared and v7.6 PASS");
}
static void real_file(const char *path) {
    uint8_t *b; size_t len; d2r_dt1 d;
    assert(d2r_dt1_from_file(&d, path, &b, &len) == D2R_DT1_OK);
    unsigned populated = 0, partial = 0, empty = 0, zero = 0;
    unsigned positive_partial = 0;
    uint32_t sum_declared = 0, sum_available = 0, h = 2166136261u;
    for (uint32_t i = 0; i < d.tile_count; ++i) {
        const d2r_dt1_tile *t = &d.tiles[i];
        uint32_t n;
        if (d.version_major == 4 && d.version_minor == 1) {
            size_t at = get32(b, 24 + 4 * i);
            n = get32(b, at + 36);
            if (!n) n = get32(b, at + 40);
        } else n = get32(b, d.body_position + 96 * i + 80);
        declared(t, n); assert(t->block_count <= n);
        sum_declared += n; sum_available += t->block_count;
        if (!n) ++zero;
        else if (!t->block_count) ++empty;
        else if (t->block_count < n) ++partial;
        else ++populated;
        int32_t lo, hi;
        d2r_dt1_tile_block_extent(t, &lo, &hi);
        size_t size = (size_t)t->width * (unsigned)(hi-lo);
        uint8_t *pixels = malloc(size ? size : 1); assert(pixels);
        long written = d2r_dt1_decode_tile(t, pixels, size, (uint32_t)t->width,
                                         (uint32_t)(hi-lo), -lo);
        assert(written >= 0);
        if (written > 0 && t->block_count < n) ++positive_partial;
        h = hash(h, pixels, size); free(pixels);
    }
    printf("%s tiles=%u populated=%u partial=%u empty=%u zero=%u "
           "positive_partial=%u declared=%u available=%u canvas_fnv=%08x\n",
           path, d.tile_count, populated, partial, empty, zero,
           positive_partial, sum_declared, sum_available, h);
    d2r_dt1_free(&d); free(b);
}
int main(int argc, char **argv) {
    authored();
    for (int i = 1; i < argc; ++i) real_file(argv[i]);
    if (argc == 1) puts("real: NOT RUN (supply private asset paths)");
    return 0;
}
