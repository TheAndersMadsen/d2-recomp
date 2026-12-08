/* dt1_test.c — correctness + robustness for the DT1 decoder (d2r/dt1.h).
 *
 * Synthetic fixtures are hand-encoded here (headers and block payloads
 * written byte by byte), so the expected pixels are exact, not round-tripped
 * through the same code:
 *   1. RLE floor block: (skip,run) pairs + (0,0) row advance, exact canvas
 *   2. isometric wall block: the fixed 32x15 diamond, 256 bytes, exact
 *      positions and values (xjump/nbpix corners and center row)
 *   3. wall blocks hanging above the cell (negative y) + y_offset shift
 *   4. block_header_pointer arithmetic: per-tile pointers are honored
 *   5. d2r_dt1_tile_find lookup by (orientation, style, sequence)
 *   6. malformed input: truncation at EVERY byte offset and per-byte
 *      garbling must never crash (run under ASan/UBSan via make runtime)
 *   7. classic v4.1 tilesets: hand-encoded fixtures for both record
 *      variants (standard grid + legacy position records), exact pixel
 *      decode, garbage 0x114/0x118 ignored, and — when the sweep
 *      extraction is present — all six shipped v4.1 files decode
 *
 * Real-asset smoke (skipped when run without arguments by `make runtime`):
 *   build/dt1_test FILE.dt1 [pal.dat out.ppm [tile]]
 * decodes every tile, prints per-tile FNV-1a hashes of the index canvas
 * (cross-check target for tools/mapview.py) and optionally writes one tile
 * as a PPM with the palette applied.
 */
#include "d2r/dt1.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities
 * ------------------------------------------------------------------ */

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

typedef struct {
    uint8_t *buf;
    size_t   len, cap;
} vec;

static void vec_put(vec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = (uint8_t *)realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void put_u32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (8u * i));
}

static void put_i16(uint8_t *p, int x) {
    uint16_t u = (uint16_t)(int16_t)x;
    p[0] = (uint8_t)(u & 0xFF);
    p[1] = (uint8_t)(u >> 8);
}

static void vec_u32(vec *v, uint32_t x) {
    uint8_t b[4];
    put_u32(b, x);
    vec_put(v, b, sizeof b);
}

static void vec_zero(vec *v, size_t n) {
    uint8_t zeros[64] = { 0 };
    while (n) {
        size_t k = n < sizeof zeros ? n : sizeof zeros;
        vec_put(v, zeros, k);
        n -= k;
    }
}

static void vec_free(vec *v) { free(v->buf); v->buf = NULL; v->len = v->cap = 0; }

/* ------------------------------------------------------------------ *
 * DT1 fixture builder (mirrors the real layout: shared block-header
 * array after the tile headers, absolute blockHeaderPointer)
 * ------------------------------------------------------------------ */

typedef struct {
    int16_t x, y;
    int16_t format; /* 0 RLE, 1 iso */
    const uint8_t *data;
    uint32_t len;
} test_block;

typedef struct {
    int32_t orientation, height, width, type, style, sequence;
    const test_block *blocks;
    uint32_t nblocks;
} test_tile;

static void build_dt1(vec *out, const test_tile *tiles, uint32_t ntiles) {
    vec_u32(out, 7); /* major */
    vec_u32(out, 6); /* minor */
    vec_zero(out, 260);              /* unknown header bytes                */
    vec_u32(out, ntiles);
    vec_u32(out, 0x118);             /* body_position                       */
    vec_zero(out, 4);                /* padding up to 0x118, like stock     */
    assert(out->len == 0x118);

    const uint32_t tile_headers_at = out->len;
    for (uint32_t i = 0; i < ntiles; i++) {
        const test_tile *t = &tiles[i];
        vec_u32(out, (uint32_t)t->orientation);
        uint8_t rh[4] = { 0, 0, 0, 0 }; /* roof_height i16 + material u16  */
        vec_put(out, rh, 4);
        vec_u32(out, (uint32_t)t->height);
        vec_u32(out, (uint32_t)t->width);
        vec_u32(out, 0);             /* skip                                */
        vec_u32(out, (uint32_t)t->type);
        vec_u32(out, (uint32_t)t->style);
        vec_u32(out, (uint32_t)t->sequence);
        vec_u32(out, 0);             /* rarity_frame_index                  */
        vec_u32(out, 0);             /* skip                                */
        vec_zero(out, 25);           /* subtile flags (zero: no blocking)   */
        vec_zero(out, 7);            /* skip                                */
        vec_u32(out, 0);             /* blockHeaderPointer, patched below   */
        vec_u32(out, 0);             /* blockHeaderSize                     */
        vec_u32(out, t->nblocks);
        vec_zero(out, 12);           /* skip                                */
    }
    uint32_t nblocks_total = 0;
    for (uint32_t i = 0; i < ntiles; i++) nblocks_total += tiles[i].nblocks;
    (void)nblocks_total;

    /* Per-tile block-header segments (each tile owns a run; pointers are
     * absolute, file offsets relative to the tile's own pointer). */
    const uint32_t block_headers_at = out->len;
    uint32_t blocks_before = 0;
    uint32_t *tile_bh = (uint32_t *)calloc(ntiles, 4);
    for (uint32_t i = 0; i < ntiles; i++) {
        tile_bh[i] = block_headers_at + blocks_before * 20u;
        put_u32(out->buf + tile_headers_at + i * 96u + 72u, tile_bh[i]);
        blocks_before += tiles[i].nblocks;
    }

    for (uint32_t i = 0; i < ntiles; i++) {
        for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
            const test_block *bl = &tiles[i].blocks[b];
            uint8_t h[20];
            put_i16(h + 0, bl->x);
            put_i16(h + 2, bl->y);
            h[4] = 0; h[5] = 0;
            h[6] = 32; h[7] = 32;    /* gridX, gridY                        */
            put_i16(h + 8, bl->format);
            put_u32(h + 10, bl->len);
            h[14] = 0; h[15] = 0;
            put_u32(h + 16, 0);      /* file_offset, patched below          */
            vec_put(out, h, 20);
        }
    }
    /* Pixel payloads follow all header segments; each block's file_offset
     * is relative to its tile's blockHeaderPointer. */
    const uint32_t payload_at = (uint32_t)out->len;
    uint32_t prefix = 0;
    for (uint32_t i = 0; i < ntiles; i++) {
        uint32_t tile_prefix = 0;
        for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
            put_u32(out->buf + tile_bh[i] + tile_prefix * 20u + 16u,
                    (payload_at - tile_bh[i]) + prefix);
            tile_prefix++;
            prefix += tiles[i].blocks[b].len;
            vec_put(out, tiles[i].blocks[b].data, tiles[i].blocks[b].len);
        }
    }
    assert(out->len == payload_at + prefix);
    free(tile_bh);
}

/* ------------------------------------------------------------------ *
 * 1. RLE block decodes exactly
 * ------------------------------------------------------------------ */

static void test_rle(void) {
    /* row 0: run 2 at x0, skip 4, run 1 at x6; (0,0); row 1: skip 1, run 2 */
    static const uint8_t rle[] = {
        0x00, 0x02, 0xA1, 0xA2,  0x04, 0x01, 0xA3,  0x00, 0x00,
        0x01, 0x02, 0xA4, 0xA5,
    };
    const test_block blocks[] = { { 0, 0, 0, rle, sizeof rle } };
    const test_tile tiles[] = {
        { 0, -16, 8, 0, 5, 7, blocks, 1 },
    };
    vec f = { 0, 0, 0 };
    build_dt1(&f, tiles, 1);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, f.buf, f.len) == D2R_DT1_OK);
    assert(d.version_major == 7 && d.version_minor == 6);
    assert(d.tile_count == 1);
    assert(d.body_position == 0x118);
    const d2r_dt1_tile *t = &d.tiles[0];
    assert(t->orientation == 0 && t->width == 8 && t->height == -16);
    assert(t->style == 5 && t->sequence == 7 && t->block_count == 1);
    assert(t->blocks[0].format == 0 && t->blocks[0].x == 0 && t->blocks[0].y == 0);
    assert(t->blocks[0].length == sizeof rle);

    uint8_t canvas[8 * 16];
    long n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 8, 16, 0);
    assert(n == 5);
    static const uint8_t expect[8 * 16] = {
        0xA1, 0xA2, 0, 0, 0, 0, 0xA3, 0,
        0, 0xA4, 0xA5, 0, 0, 0, 0, 0,
    };
    assert(memcmp(canvas, expect, 16) == 0);
    for (size_t i = 16; i < sizeof canvas; i++) assert(canvas[i] == 0);

    int32_t ymin, ymax;
    d2r_dt1_tile_block_extent(t, &ymin, &ymax);
    assert(ymin == 0 && ymax == 32);

    d2r_dt1_free(&d);
    vec_free(&f);
    puts("dt1: rle block exact decode");
}

/* ------------------------------------------------------------------ *
 * 2. isometric block decodes the fixed 32x15 diamond
 * ------------------------------------------------------------------ */

static void test_isometric(void) {
    uint8_t data[256];
    for (unsigned i = 0; i < 256; i++) data[i] = (uint8_t)(i + 1);

    const test_block blocks[] = { { 32, 0, 1, data, 256 } };
    const test_tile tiles[] = {
        { 1, 32, 96, 0, 1, 1, blocks, 1 }, /* left wall, 96x32 */
    };
    vec f = { 0, 0, 0 };
    build_dt1(&f, tiles, 1);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, f.buf, f.len) == D2R_DT1_OK);
    const d2r_dt1_tile *t = &d.tiles[0];
    assert(t->blocks[0].format == 1);

    uint8_t canvas[96 * 32];
    long n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 96, 32, 0);
    assert(n == 256);

    /* top row: xjump[0]=14, nbpix[0]=4 -> pixels (32+14..17, 0) = 1..4 */
    assert(canvas[0 * 96 + 46] == 1 && canvas[0 * 96 + 47] == 2 &&
           canvas[0 * 96 + 48] == 3 && canvas[0 * 96 + 49] == 4);
    assert(canvas[0 * 96 + 45] == 0 && canvas[0 * 96 + 50] == 0);
    /* center row 7: xjump=0, nbpix=32 -> (32..63, 7) = 113..144 */
    for (int x = 32; x <= 63; x++)
        assert(canvas[7 * 96 + x] == (uint8_t)(113 + (x - 32)));
    assert(canvas[6 * 96 + 32] == 0 && canvas[8 * 96 + 31] == 0);
    /* row 8: xjump=2, nbpix=28 -> starts at 34 with value 145 */
    assert(canvas[8 * 96 + 33] == 0 && canvas[8 * 96 + 34] == 145 &&
           canvas[8 * 96 + 61] == 172 && canvas[8 * 96 + 62] == 0);
    /* bottom row 14: xjump=14, nbpix=4 -> (46..49, 14) = 253..256 */
    assert(canvas[14 * 96 + 46] == 253 && canvas[14 * 96 + 49] == 0);
    assert(canvas[14 * 96 + 47] == 254 && canvas[14 * 96 + 48] == 255);
    /* nothing below the diamond: rows 15..31 stay cleared (decode_tile
     * zeroes the whole canvas first) */
    for (size_t i = 15 * 96; i < sizeof canvas; i++) assert(canvas[i] == 0);

    d2r_dt1_free(&d);
    vec_free(&f);
    puts("dt1: isometric diamond exact decode (256 px, 32x15)");
}

/* ------------------------------------------------------------------ *
 * 3. negative block y + y_offset shift
 * ------------------------------------------------------------------ */

static void test_negative_y(void) {
    /* one RLE block: row 0 run 1 at x0, (0,0), row 1 run 1 at x0 */
    static const uint8_t rle[] = { 0x00, 0x01, 0x77, 0x00, 0x00, 0x00, 0x01, 0x88 };
    const test_block blocks[] = { { 0, -32, 0, rle, sizeof rle } };
    const test_tile tiles[] = {
        { 2, 96, 96, 0, 0, 0, blocks, 1 }, /* right wall, block hangs up */
    };
    vec f = { 0, 0, 0 };
    build_dt1(&f, tiles, 1);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, f.buf, f.len) == D2R_DT1_OK);
    const d2r_dt1_tile *t = &d.tiles[0];

    int32_t ymin, ymax;
    d2r_dt1_tile_block_extent(t, &ymin, &ymax);
    assert(ymin == -32 && ymax == 0);

    /* canvas rows 0..63 == block y -32..31 after y_offset = +32 */
    uint8_t canvas[96 * 64];
    long n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 96, 64, -ymin);
    assert(n == 2);
    assert(canvas[0 * 96 + 0] == 0x77);
    assert(canvas[1 * 96 + 0] == 0x88);

    /* without the shift the block decodes above the canvas: clipped */
    n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 96, 64, 0);
    assert(n == 0);
    for (size_t i = 0; i < sizeof canvas; i++) assert(canvas[i] == 0);

    /* partial clip: y_offset = 31 shifts the block so that its row 1
     * (py = -32+31+1 = 0) is the only row inside the canvas */
    n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 96, 64, 31);
    assert(n == 1);
    assert(canvas[0 * 96 + 0] == 0x88 && canvas[1 * 96 + 0] == 0);

    d2r_dt1_free(&d);
    vec_free(&f);
    puts("dt1: negative block y, y_offset shift and clipping");
}

/* ------------------------------------------------------------------ *
 * 4. per-tile blockHeaderPointer is honored (two tile-local arrays)
 * ------------------------------------------------------------------ */

static void test_block_pointers(void) {
    static const uint8_t rle_a[] = { 0x00, 0x01, 0x11 };
    static const uint8_t rle_b[] = { 0x00, 0x01, 0x22 };
    const test_block blocks[2] = {
        { 0, 0, 0, rle_a, 3 },
        { 0, 0, 0, rle_b, 3 },
    };
    const test_tile tiles[] = {
        { 0, -80, 160, 0, 3, 4, &blocks[0], 1 },
        { 0, -80, 160, 0, 3, 4, &blocks[1], 1 },
    };
    vec f = { 0, 0, 0 };
    build_dt1(&f, tiles, 2);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, f.buf, f.len) == D2R_DT1_OK);
    assert(d.tile_count == 2);
    uint8_t canvas[160 * 80];
    for (int i = 0; i < 2; i++) {
        long n = d2r_dt1_decode_tile(&d.tiles[i], canvas, sizeof canvas,
                                     160, 80, 0);
        assert(n == 1);
        assert(canvas[0] == (i ? 0x22 : 0x11));
    }
    /* both tiles share style/sequence/orientation -> find returns 2 */
    uint32_t idx[4];
    long found = d2r_dt1_tile_find(&d, 0, 3, 4, idx, 4);
    assert(found == 2 && idx[0] == 0 && idx[1] == 1);
    assert(d2r_dt1_tile_find(&d, 1, 3, 4, NULL, 0) == 0);

    d2r_dt1_free(&d);
    vec_free(&f);
    puts("dt1: block-header pointers + tile lookup");
}

/* ------------------------------------------------------------------ *
 * 5. malformed input: truncation + garbling at every byte
 * ------------------------------------------------------------------ */

static void test_malformed(void) {
    /* two tiles: one RLE floor block + one iso wall block */
    uint8_t iso[256];
    for (unsigned i = 0; i < 256; i++) iso[i] = (uint8_t)i;
    static const uint8_t rle[] = { 0x00, 0x02, 0x31, 0x32, 0x00, 0x00,
                                   0x00, 0x01, 0x33 };
    const test_block blocks[2] = {
        { 0, 0, 0, rle, sizeof rle },
        { 32, -64, 1, iso, 256 },
    };
    const test_tile tiles[] = {
        { 0, -80, 160, 0, 0, 1, &blocks[0], 1 },
        { 1, 256, 96, 0, 0, 1, &blocks[1], 1 },
    };
    vec f = { 0, 0, 0 };
    build_dt1(&f, tiles, 2);

    /* absurd counts / pointers / dimensions */
    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, f.buf, 4) == D2R_DT1_ERR_TRUNCATED);
    assert(d2r_dt1_parse(&d, f.buf, 0x107) == D2R_DT1_ERR_TRUNCATED);
    assert(f.len > 0x118);

    vec g = { 0, 0, 0 };
    vec_put(&g, f.buf, f.len);
    put_u32(g.buf + 0x10C, 0xFFFFFF); /* tile_count = huge */
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_ERR_BAD_COUNT);
    put_u32(g.buf + 0x10C, 2); /* restore: this fixture has two tiles */
    put_u32(g.buf + 0x110, 0xFFFFF0); /* body_position out of range */
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_ERR_BAD_POINTER);
    put_u32(g.buf + 0x110, 0x118);
    /* tile 0 width = huge (header at 0x118 + 12) */
    put_u32(g.buf + 0x118 + 12, 0x7FFFFFFF);
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_ERR_BAD_DIM);
    put_u32(g.buf + 0x118 + 12, 160);
    /* tile 0 block count = huge (header at 0x118 + 80) */
    put_u32(g.buf + 0x118 + 80, 0x7FFFFFFF);
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_ERR_BAD_COUNT);
    put_u32(g.buf + 0x118 + 80, 1);
    /* block file_offset out of range (tile 0's block header at 0x118+192) */
    uint32_t bh0 = 0x118 + 2u * 96u;
    uint32_t bh = bh0 + 20u;         /* tile 1's segment starts after that  */
    put_u32(g.buf + bh0 + 16, 0x7FFFFFFF);
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_ERR_BAD_POINTER);
    put_u32(g.buf + bh0 + 16, 40); /* payload follows both header segments */
    /* iso block with declared length < 256 -> decode error */
    put_u32(g.buf + bh + 10, 10);
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_OK);
    {
        uint8_t canvas[96 * 320];
        assert(d2r_dt1_decode_tile(&d.tiles[1], canvas, sizeof canvas, 96,
                                   320, 64) == -D2R_DT1_ERR_BAD_DATA);
    }
    d2r_dt1_free(&d);
    /* RLE run beyond declared length -> decode error */
    put_u32(g.buf + bh0 + 10, 3); /* only the first pair fits */
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_OK);
    {
        uint8_t canvas[160 * 80];
        assert(d2r_dt1_decode_tile(&d.tiles[0], canvas, sizeof canvas, 160,
                                   80, 0) == -D2R_DT1_ERR_BAD_DATA);
    }
    d2r_dt1_free(&d);
    vec_free(&g);

    /* truncation at every byte offset: never crash, always clean error */
    uint8_t *sub = (uint8_t *)malloc(f.len);
    for (size_t cut = 0; cut <= f.len; cut++) {
        memcpy(sub, f.buf, cut);
        int rc = d2r_dt1_parse(&d, sub, cut);
        if (rc == D2R_DT1_OK) d2r_dt1_free(&d);
        else assert(rc > D2R_DT1_OK && rc <= D2R_DT1_ERR_NOMEM);
    }
    free(sub);

    /* garble every byte: parse and (when it parses) decode must stay safe */
    uint8_t *gar = (uint8_t *)malloc(f.len);
    for (size_t i = 0; i < f.len; i++) {
        for (int mask = 1; mask <= 0x80; mask <<= 1) {
            memcpy(gar, f.buf, f.len);
            gar[i] = (uint8_t)(gar[i] ^ mask);
            if (d2r_dt1_parse(&d, gar, f.len) == D2R_DT1_OK) {
                const d2r_dt1_tile *t = d.tile_count ? &d.tiles[0] : NULL;
                if (t && t->width >= 1 && t->width <= 1024) {
                    int32_t ymin = 0, ymax = 32;
                    d2r_dt1_tile_block_extent(t, &ymin, &ymax);
                    uint32_t ch = (uint32_t)(ymax - ymin);
                    if (ch >= 1 && ch <= 4096) {
                        uint8_t *canvas =
                            (uint8_t *)calloc((size_t)t->width * ch, 1);
                        if (canvas) {
                            d2r_dt1_decode_tile(t, canvas,
                                                (size_t)t->width * ch,
                                                (uint32_t)t->width, ch,
                                                -ymin);
                            free(canvas);
                        }
                    }
                }
                d2r_dt1_free(&d);
            }
        }
    }
    free(gar);
    vec_free(&f);
    puts("dt1: malformed input (truncation+garble at every byte) handled");
}

/* ------------------------------------------------------------------ *
 * 6. classic v4.1: fixture builder + decode tests
 *
 * Hand-encoded like build_dt1 above, from the derived v4.1 layout
 * (parse_v41 in dt1.c / docs/fleet/DT1_V41.md), so expectations are
 * exact. The real-file regression lives in test_v41_real below.
 * ------------------------------------------------------------------ */

typedef struct {
    int32_t orientation;
    int32_t height_px;   /* record [1]: pixel height + 32 (std variant)   */
    int32_t width;       /* record [2]: width (std) / height+32 (legacy)  */
    int32_t width2;      /* record [3]: unused (std) / width (legacy)     */
    int32_t type, style, sequence, rarity, flag_index;
    int32_t declared;    /* record [9]; 0 -> legacy, count = nblocks      */
    const test_block *blocks;
    uint32_t nblocks;
} v41_tile_spec;

typedef struct {
    vec f;
    uint32_t data_start, trailer_pos, tile_at;
} v41_file;

static void vec_i32(vec *v, int32_t x) { vec_u32(v, (uint32_t)x); }

static void build_v41(v41_file *vf, const v41_tile_spec *tiles,
                      uint32_t ntiles, int legacy) {
    memset(vf, 0, sizeof *vf);
    vec *f = &vf->f;
    vec_i32(f, 4);                       /* major                       */
    vec_i32(f, 1);                       /* minor                       */
    vf->data_start = 0x18u + ntiles * 4u;
    vec_u32(f, vf->data_start);          /* data_start                  */
    vec_u32(f, 0);                       /* filler (0xEEEEEEEE in some) */
    vec_u32(f, 0);                       /* trailer_pos, patched below  */
    vec_u32(f, ntiles);                  /* tile count (duplicate)      */
    for (uint32_t i = 0; i < ntiles; i++) vec_u32(f, 0); /* ptrs below  */

    uint32_t nblocks = 0;
    for (uint32_t i = 0; i < ntiles; i++) nblocks += tiles[i].nblocks;
    vec_u32(f, 1);                       /* section marker              */
    vec_u32(f, 0x2F3D41u);               /* unknown                     */
    vec_u32(f, nblocks);
    uint32_t *offs = (uint32_t *)calloc(nblocks ? nblocks : 1u, 4);
    assert(offs != NULL);
    for (uint32_t i = 0; i < nblocks; i++) vec_u32(f, 0); /* offsets    */
    assert(f->len == vf->data_start + 12u + nblocks * 4u);

    uint32_t blk = 0;
    for (uint32_t i = 0; i < ntiles; i++)
        for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
            const test_block *tb = &tiles[i].blocks[b];
            if (blk < nblocks) offs[blk] = (uint32_t)f->len;
            blk++;
            vec_u32(f, tb->len);
            vec_put(f, tb->data, tb->len);
            vec_put(f, "\xEE\xEE\xEE", 3);   /* inter-block padding    */
        }

    vf->trailer_pos = (uint32_t)f->len;  /* 2 flag tables x 25 bytes    */
    vec_u32(f, 2);
    for (uint32_t k = 0; k < 2; k++) {
        uint8_t fl[25];
        memset(fl, 0, sizeof fl);
        memset(fl, (int)(k + 1), sizeof fl);
        vec_put(f, fl, sizeof fl);
    }

    vf->tile_at = (uint32_t)f->len;
    for (uint32_t i = 0; i < ntiles; i++) {
        const v41_tile_spec *t = &tiles[i];
        vec_i32(f, t->orientation);      /* [0]                         */
        vec_i32(f, t->height_px);        /* [1]                         */
        vec_i32(f, t->width);            /* [2]                         */
        vec_i32(f, t->width2);           /* [3]                         */
        vec_i32(f, t->type);             /* [4]                         */
        vec_i32(f, t->style);            /* [5]                         */
        vec_i32(f, t->sequence);         /* [6]                         */
        vec_i32(f, t->rarity);           /* [7]                         */
        vec_i32(f, t->flag_index);       /* [8]                         */
        vec_i32(f, legacy ? 0 : t->declared);         /* [9]            */
        vec_i32(f, legacy ? (int32_t)t->nblocks : 0); /* [10]           */
    }

    for (uint32_t i = 0; i < nblocks; i++)
        put_u32(f->buf + vf->data_start + 12u + i * 4u, offs[i]);
    for (uint32_t i = 0; i < ntiles; i++)
        put_u32(f->buf + 0x18u + i * 4u, vf->tile_at + i * 44u);
    put_u32(f->buf + 0x10u, vf->trailer_pos);

    if (legacy) { /* gargtrap-style (x, y, block index) records */
        uint32_t g = 0;
        for (uint32_t i = 0; i < ntiles; i++)
            for (uint32_t b = 0; b < tiles[i].nblocks; b++) {
                vec_i32(f, 32 * (int32_t)(b % 3) + 32);
                vec_i32(f, -32 * (int32_t)(b / 3) - 32);
                vec_i32(f, (int32_t)g);
                g++;
            }
    }
    free(offs);
}

/* The standard-variant fixture shared by the v4.1 tests: one 160-wide
 * tile, 11 blocks (10 with exact content + one 300-byte zero stream so
 * the file spans past 0x118 and those v7.6-style offsets land inside
 * block data, like they do in the real files). */
static const uint8_t v41_rle[] = {
    0x00, 0x02, 0xA1, 0xA2,  0x04, 0x01, 0xA3,  0x00, 0x00,
    0x01, 0x02, 0xA4, 0xA5,
};
static const uint8_t v41_dots[5][3] = {
    { 0x00, 0x01, 0xB1 }, { 0x00, 0x01, 0xB2 }, { 0x00, 0x01, 0xB3 },
    { 0x00, 0x01, 0xB4 }, { 0x00, 0x01, 0xB5 },
};
#define V41_ZERO_LEN 300u

static void v41_standard_fixture(v41_file *vf) {
    static uint8_t zero[V41_ZERO_LEN];
    const test_block blocks[11] = {
        { 0, 0, 0, v41_rle, sizeof v41_rle },
        { 0, 0, 0, v41_dots[0], 3 }, { 0, 0, 0, v41_dots[1], 3 },
        { 0, 0, 0, v41_dots[2], 3 }, { 0, 0, 0, v41_dots[3], 3 },
        { 0, 0, 0, v41_dots[4], 3 }, { 0, 0, 0, v41_dots[0], 3 },
        { 0, 0, 0, v41_dots[1], 3 }, { 0, 0, 0, v41_dots[2], 3 },
        { 0, 0, 0, v41_dots[3], 3 },
        { 0, 0, 0, zero, V41_ZERO_LEN },
    };
    const v41_tile_spec tiles[1] = {
        { 3, 128, 160, 0, 5, 1, 7, 0, 0, 11, blocks, 11 },
    };
    build_v41(vf, tiles, 1, 0);
}

static void test_v41_standard(void) {
    v41_file vf;
    v41_standard_fixture(&vf);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, vf.f.buf, vf.f.len) == D2R_DT1_OK);
    assert(d.version_major == 4 && d.version_minor == 1);
    assert(d.tile_count == 1 && d.body_position == vf.tile_at);
    const d2r_dt1_tile *t = &d.tiles[0];
    assert(t->orientation == 3 && t->width == 160);
    assert(t->height == -(128 - 32));       /* pixel extent, negative   */
    assert(t->type == 5 && t->style == 1 && t->sequence == 7);
    assert(t->block_count == 11);
    for (uint32_t j = 0; j < 11; j++) {
        assert(t->blocks[j].x == (int16_t)(32 * (int)(j % 5u)));
        assert(t->blocks[j].y == -(32 * (int)(j / 5u) + 32));
        assert(t->blocks[j].format == 0);   /* v4.1 blocks are RLE      */
        assert(t->blocks[j].grid_x == 32 && t->blocks[j].grid_y == 32);
    }
    assert(t->blocks[0].length == sizeof v41_rle);
    assert(t->blocks[10].length == V41_ZERO_LEN);
    for (int k = 0; k < 25; k++) assert(t->subtile_flags[k] == 1);

    /* exact pixels: y_offset +96 rows the two block rows onto 64/32 */
    uint8_t canvas[160 * 96];
    long n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 160, 96, 96);
    assert(n == 14);
    assert(canvas[64 * 160 + 0] == 0xA1 && canvas[64 * 160 + 1] == 0xA2);
    assert(canvas[64 * 160 + 6] == 0xA3);
    assert(canvas[65 * 160 + 1] == 0xA4 && canvas[65 * 160 + 2] == 0xA5);
    assert(canvas[64 * 160 + 32] == 0xB1 && canvas[64 * 160 + 64] == 0xB2);
    assert(canvas[64 * 160 + 96] == 0xB3 && canvas[64 * 160 + 128] == 0xB4);
    assert(canvas[32 * 160 + 0] == 0xB5 && canvas[32 * 160 + 32] == 0xB1);
    assert(canvas[32 * 160 + 64] == 0xB2 && canvas[32 * 160 + 96] == 0xB3);
    assert(canvas[32 * 160 + 128] == 0xB4);
    for (size_t i = 0; i < sizeof canvas; i++)
        assert(canvas[i] == 0 || canvas[i] >= 0xA1);

    uint32_t idx[2];
    assert(d2r_dt1_tile_find(&d, 3, 1, 7, idx, 2) == 1 && idx[0] == 0);
    assert(d2r_dt1_tile_find(&d, 0, 1, 7, NULL, 0) == 0);
    d2r_dt1_free(&d);

    /* the wave-44 failure: v7.6-style fields at 0x114/0x118 are garbage
     * in v4.1 files (they land inside block data there, as here) and
     * must not influence the parse at all */
    vec g = { 0, 0, 0 };
    vec_put(&g, vf.f.buf, vf.f.len);
    put_u32(g.buf + 0x114, 0xB77896C7u); /* -1,212,826,439, gargtrap     */
    put_u32(g.buf + 0x118, 0x92636548u); /*Outdoor1-style positive count */
    assert(d2r_dt1_parse(&d, g.buf, g.len) == D2R_DT1_OK);
    assert(d.tile_count == 1);
    assert(d.tiles[0].block_count == 11);
    assert(d.tiles[0].width == 160 && d.tiles[0].sequence == 7);
    assert(d.tiles[0].blocks[10].length == V41_ZERO_LEN);
    d2r_dt1_free(&d);
    vec_free(&g);
    vec_free(&vf.f);
    puts("dt1: v4.1 standard variant exact decode + garbage 0x114/0x118");
}

static void test_v41_legacy(void) {
    static const uint8_t rle_a[] = { 0x00, 0x01, 0xC1 };
    static const uint8_t rle_b[] = { 0x01, 0x02, 0xC2, 0xC3 };
    const test_block blocks[2] = {
        { 0, 0, 0, rle_a, sizeof rle_a },
        { 0, 0, 0, rle_b, sizeof rle_b },
    };
    /* gargtrap layout: record [2] = height+32, [3] = width, [9] = 0,
     * [10] = block count, (x, y, index) records after the tile record */
    const v41_tile_spec tiles[1] = {
        { 3, 0, 224, 128, 12, 50, 0, 0, 0, 0, blocks, 2 },
    };
    v41_file vf;
    build_v41(&vf, tiles, 1, 1);

    d2r_dt1 d;
    assert(d2r_dt1_parse(&d, vf.f.buf, vf.f.len) == D2R_DT1_OK);
    const d2r_dt1_tile *t = &d.tiles[0];
    assert(t->width == 128 && t->height == -(224 - 32));
    assert(t->type == 12 && t->style == 50);
    assert(t->block_count == 2);
    /* positions come from the appended records, not the grid */
    assert(t->blocks[0].x == 32 && t->blocks[0].y == -32);
    assert(t->blocks[1].x == 64 && t->blocks[1].y == -32);
    assert(t->blocks[0].length == sizeof rle_a);
    assert(t->blocks[1].length == sizeof rle_b);

    uint8_t canvas[128 * 64];
    long n = d2r_dt1_decode_tile(t, canvas, sizeof canvas, 128, 64, 64);
    assert(n == 3);
    assert(canvas[32 * 128 + 32] == 0xC1);
    assert(canvas[32 * 128 + 65] == 0xC2 && canvas[32 * 128 + 66] == 0xC3);
    d2r_dt1_free(&d);
    vec_free(&vf.f);
    puts("dt1: v4.1 legacy variant, explicit block position records");
}

static void test_v41_malformed(void) {
    v41_file vf;
    v41_standard_fixture(&vf);
    assert(vf.f.len > 0x118);

    const uint32_t ds = vf.data_start;         /* block section         */
    const uint32_t rec = vf.tile_at;           /* 44-byte tile record   */
    const uint32_t stream0 = ds + 12u + 4u * 11u; /* first stream       */

    d2r_dt1 d;
    vec g = { 0, 0, 0 };

    /* targeted corruptions, each asserted on a fresh copy */
    struct { size_t at; uint32_t val; int err; } cases[] = {
        { 0x08, 0x19u, D2R_DT1_ERR_BAD_POINTER },      /* misaligned      */
        { 0x08, vf.f.len + 8u, D2R_DT1_ERR_BAD_POINTER },
        { 0x08, 4u, D2R_DT1_ERR_BAD_POINTER },         /* < 0x18          */
        { ds + 8u, 0xFFFFFFF0u, D2R_DT1_ERR_BAD_COUNT },
        { ds + 8u, 0x1000u, D2R_DT1_ERR_TRUNCATED },   /* offsets table   */
        { ds + 12u, 0xFFFFFF00u, D2R_DT1_ERR_BAD_POINTER },
        { stream0, 0x7FFFFFFFu, D2R_DT1_ERR_BAD_DATA },
        { stream0, 0x10000u, D2R_DT1_ERR_BAD_POINTER },
        { 0x18u, 0xFFFFFF00u, D2R_DT1_ERR_BAD_POINTER }, /* tile ptr       */
        { rec + 36u, 0x7FFFFFFFu, D2R_DT1_ERR_BAD_COUNT }, /* f9 declared  */
        { rec + 8u, 0u, D2R_DT1_ERR_BAD_DIM },         /* f2 width        */
        { rec + 8u, 0x7FFFFFFFu, D2R_DT1_ERR_BAD_DIM },
        { 0x10u, 0xFFFFFF00u, D2R_DT1_ERR_BAD_POINTER }, /* trailer_pos    */
    };
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
        vec_free(&g);
        vec_put(&g, vf.f.buf, vf.f.len);
        put_u32(g.buf + cases[c].at, cases[c].val);
        assert(d2r_dt1_parse(&d, g.buf, g.len) == cases[c].err);
    }
    vec_free(&g);

    /* legacy position record with an out-of-range block index */
    {
        static const uint8_t rle_a[] = { 0x00, 0x01, 0xC1 };
        const test_block blocks[1] = { { 0, 0, 0, rle_a, sizeof rle_a } };
        const v41_tile_spec tiles[1] = {
            { 3, 0, 224, 128, 12, 50, 0, 0, 0, 0, blocks, 1 },
        };
        v41_file lf;
        build_v41(&lf, tiles, 1, 1);
        put_u32(lf.f.buf + lf.f.len - 4u, 99u); /* last record's index    */
        assert(d2r_dt1_parse(&d, lf.f.buf, lf.f.len) == D2R_DT1_ERR_BAD_DATA);
        d2r_dt1_free(&d);
        vec_free(&lf.f);
    }

    /* truncation at every byte offset: never crash, always clean error */
    uint8_t *sub = (uint8_t *)malloc(vf.f.len);
    assert(sub != NULL);
    for (size_t cut = 0; cut <= vf.f.len; cut++) {
        memcpy(sub, vf.f.buf, cut);
        int rc = d2r_dt1_parse(&d, sub, cut);
        if (rc == D2R_DT1_OK) d2r_dt1_free(&d);
        else assert(rc > D2R_DT1_OK && rc <= D2R_DT1_ERR_NOMEM);
    }
    free(sub);

    /* garble every byte: parse and (when it parses) decode stay safe */
    uint8_t *gar = (uint8_t *)malloc(vf.f.len);
    assert(gar != NULL);
    for (size_t i = 0; i < vf.f.len; i++) {
        for (int mask = 1; mask <= 0x80; mask <<= 1) {
            memcpy(gar, vf.f.buf, vf.f.len);
            gar[i] = (uint8_t)(gar[i] ^ mask);
            if (d2r_dt1_parse(&d, gar, vf.f.len) == D2R_DT1_OK) {
                for (uint32_t ti = 0; ti < d.tile_count; ti++) {
                    const d2r_dt1_tile *t = &d.tiles[ti];
                    if (!t->block_count || t->width < 1 ||
                        t->width > 1024) continue;
                    int32_t ymin = 0, ymax = 32;
                    d2r_dt1_tile_block_extent(t, &ymin, &ymax);
                    uint32_t ch = (uint32_t)(ymax - ymin);
                    if (ch < 1 || ch > 4096) continue;
                    uint8_t *canvas =
                        (uint8_t *)calloc((size_t)t->width * ch, 1);
                    if (!canvas) continue;
                    d2r_dt1_decode_tile(t, canvas, (size_t)t->width * ch,
                                        (uint32_t)t->width, ch, -ymin);
                    free(canvas);
                }
                d2r_dt1_free(&d);
            }
        }
    }
    free(gar);
    vec_free(&vf.f);
    puts("dt1: v4.1 malformed input (truncation+garble at every byte) handled");
}

/* Real-asset regression for the wave-44 sweep failures: all six shipped
 * classic v4.1 tilesets must parse and fully decode. SKIP (with a
 * message, never a failure) when the sweep extraction is absent. */
static void test_v41_real(void) {
    static const char *const files[] = {
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/BARRACKS/barracks.dt1",
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/BARRACKS/gargtrap.dt1",
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/CATACOMB/Catacombs.dt1",
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/CATHEDRL/Cathedrl.dt1",
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/COURT/Court.dt1",
        "build/glm2-asset-sweep/files/d2data/data/global/tiles/ACT1/OUTDOORS/Outdoor1.dt1",
    };
    FILE *probe = fopen(files[0], "rb");
    if (!probe) {
        puts("dt1: real v4.1 tilesets not present, skipping "
             "(build/glm2-asset-sweep extract absent)");
        return;
    }
    fclose(probe);

    for (size_t k = 0; k < sizeof files / sizeof files[0]; k++) {
        d2r_dt1 d;
        uint8_t *bytes = NULL;
        size_t len = 0;
        int rc = d2r_dt1_from_file(&d, files[k], &bytes, &len);
        assert(rc == D2R_DT1_OK);
        assert(d.version_major == 4 && d.version_minor == 1);
        long total = 0;
        uint32_t decoded = 0;
        for (uint32_t i = 0; i < d.tile_count; i++) {
            const d2r_dt1_tile *t = &d.tiles[i];
            if (!t->block_count || t->width < 1 || t->width > 4096) continue;
            int32_t ymin = 0, ymax = 0;
            d2r_dt1_tile_block_extent(t, &ymin, &ymax);
            int32_t h = ymax - ymin;
            if (h < 1 || h > 4096) continue;
            uint8_t *canvas = (uint8_t *)calloc((size_t)t->width * (size_t)h, 1);
            assert(canvas != NULL);
            long n = d2r_dt1_decode_tile(t, canvas, (size_t)t->width * (size_t)h,
                                         (uint32_t)t->width, (uint32_t)h,
                                         -ymin);
            assert(n >= 0); /* every tile must decode cleanly */
            total += n;
            decoded++;
            free(canvas);
        }
        printf("dt1: real v4.1 %s: %u tiles, %u decoded, %ld px\n",
               strrchr(files[k], '/') + 1, d.tile_count, decoded, total);
        d2r_dt1_free(&d);
        free(bytes);
    }
    puts("dt1: real v4.1 tilesets (6 files) parse + decode");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke: build/dt1_test FILE.dt1 [pal.dat out.ppm [tile]]
 * ------------------------------------------------------------------ */

static int smoke(int argc, char **argv) {
    const char *dt1_path = argv[1];
    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_dt1 d;
    int rc = d2r_dt1_from_file(&d, dt1_path, &bytes, &len);
    if (rc != D2R_DT1_OK) {
        fprintf(stderr, "smoke: %s: %s\n", dt1_path, d2r_dt1_errstr(rc));
        return 1;
    }
    printf("smoke dt1 %s: %zu bytes, version %d.%d, %u tiles\n",
           dt1_path, len, d.version_major, d.version_minor, d.tile_count);

    uint32_t pal[256] = { 0 };
    if (argc >= 4) {
        uint8_t palbuf[768];
        FILE *pf = fopen(argv[2], "rb");
        if (!pf || fread(palbuf, 1, 768, pf) != 768) {
            fprintf(stderr, "smoke: cannot read palette %s (skipped)\n", argv[2]);
            if (pf) fclose(pf);
        } else {
            fclose(pf);
            for (int i = 0; i < 256; i++) { /* .dat is B,G,R */
                uint8_t b = palbuf[i * 3], g = palbuf[i * 3 + 1];
                uint8_t r = palbuf[i * 3 + 2];
                pal[i] = 0xFF000000u | ((uint32_t)b << 16) |
                         ((uint32_t)g << 8) | r;
            }
        }
    }

    uint32_t want = argc >= 5 ? (uint32_t)strtoul(argv[4], NULL, 0) : 0;
    for (uint32_t i = 0; i < d.tile_count; i++) {
        const d2r_dt1_tile *t = &d.tiles[i];
        int32_t ymin, ymax;
        d2r_dt1_tile_block_extent(t, &ymin, &ymax);
        int32_t h = -(t->height);
        if (ymax - ymin > h) h = ymax - ymin;
        if (h < 1 || h > 4096 || t->width < 1 || t->width > 4096) {
            printf("  tile %u: orient=%d %dx%d style=%d seq=%d blocks=%u "
                   "(bad dims, skipped)\n",
                   i, t->orientation, t->width, t->height, t->style,
                   t->sequence, t->block_count);
            continue;
        }
        uint8_t *canvas = (uint8_t *)calloc((size_t)t->width * h, 1);
        if (!canvas) break;
        long n = d2r_dt1_decode_tile(t, canvas, (size_t)t->width * h,
                                     (uint32_t)t->width, (uint32_t)h, -ymin);
        printf("  tile %u: orient=%2d %4dx%-4d style=%2d seq=%3d blocks=%-3u "
               "px=%-6ld hash=%08x\n",
               i, t->orientation, t->width, t->height, t->style, t->sequence,
               t->block_count, n, fnv1a(canvas, (size_t)t->width * h));
        if (argc >= 4 && i == want && pal[1]) {
            FILE *o = fopen(argv[3], "wb");
            if (o) {
                fprintf(o, "P6\n%u %d\n255\n", t->width, h);
                for (long p = 0; p < (long)t->width * h; p++) {
                    uint32_t c = pal[canvas[p]];
                    uint8_t rgb[3] = { (uint8_t)c, (uint8_t)(c >> 8),
                                       (uint8_t)(c >> 16) };
                    fwrite(rgb, 1, 3, o);
                }
                fclose(o);
                printf("  wrote %s (tile %u)\n", argv[3], want);
            }
        }
        free(canvas);
    }

    d2r_dt1_free(&d);
    free(bytes);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2) return smoke(argc, argv);
    test_rle();
    test_isometric();
    test_negative_y();
    test_block_pointers();
    test_malformed();
    test_v41_standard();
    test_v41_legacy();
    test_v41_malformed();
    test_v41_real();
    puts("runtime dt1: PASS");
    return 0;
}
