/* town_palette_check_test.c — the palette tier on top of map_compose:
 * indexed composed surface -> d2r_palette_apply -> RGB, pinned and
 * decomposed (tests/glm_wave2/town_palette_check_test.c).
 *
 * Wave-44 lane-test convention (docs/fleet/outbox/glm2-map-compose.md):
 * this test lives under tests/glm_wave2/ and is NOT under the `make
 * runtime` per-module wildcard (every runtime/src/X_test.c). Build & run
 * directly with the full render-pipeline link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/town_palette_check_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
 *   ./out
 *
 * Real-smoke variant (explicit, SKIPs when the build/glm2-asset-sweep
 * staging is absent; READ-ONLY; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1>
 *
 * Fixtures reuse the map_compose_test byte-exact DT1 encoder and v18 DS1
 * stream layout (authored; no Blizzard bytes). The 2x2 "town" composes
 * 16 draws (4 floor / 4 shadow / 4 wall / 4 roof) = 50 px by hand-derivation.
 *
 * CONTRACT UNDER TEST (stated, then asserted — no wishful semantics):
 *  - d2r_map_compose/tile_blit never write index 0, so untouched pixels
 *    keep their background byte to the very end of the pipeline.
 *  - d2r_palette_apply(_row/_rect) are a PURE LUT: out = pal.c[in], for
 *    every index INCLUDING 0. There is no alpha keying at this stage;
 *    "transparency" upstream means index-0 pixels were never written and
 *    therefore carry whatever the caller pre-filled (0 or a sky index).
 *  - Because apply is pointwise, compose-then-apply == per-tile-apply-
 *    then-RGB-compose exactly: painting each tile's LUT-mapped opaque
 *    pixels onto an RGB canvas seeded with pal.c[bg], in compose's
 *    painter order (FLOOR -> SHADOW -> WALL -> ROOF, streams in index
 *    order, cells row-major), reproduces the whole-surface apply
 *    byte-for-byte. That equivalence is what this file proves (the
 *    equality holds because both paths agree pixel-for-pixel on which
 *    index wins each pixel; FNVs are pinned as regression guards).
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (vec + byte-exact DT1 encoder, per dt1_test /
 * map_compose_test conventions; standalone translation unit)
 * ------------------------------------------------------------------ */

static int g_checks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        g_checks++;                                                     \
        if (!(cond)) {                                                  \
            fprintf(stderr, "check %d FAILED: %s (%s:%d)\n", g_checks,  \
                    #cond, __FILE__, __LINE__);                         \
            exit(1);                                                    \
        }                                                               \
    } while (0)

typedef struct { uint8_t *buf; size_t len, cap; } vec;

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

static void vec_i32(vec *v, int32_t x) { vec_u32(v, (uint32_t)x); }

static void vec_zero(vec *v, size_t n) {
    uint8_t zeros[64] = { 0 };
    while (n) {
        size_t k = n < sizeof zeros ? n : sizeof zeros;
        vec_put(v, zeros, k);
        n -= k;
    }
}

static void vec_free(vec *v) { free(v->buf); v->buf = NULL; v->len = v->cap = 0; }

typedef struct { int16_t x, y; int16_t format; const uint8_t *data; uint32_t len; } test_block;
typedef struct { int32_t orientation, height, width, type, style, sequence;
                 const test_block *blocks; uint32_t nblocks; } test_tile;

/* Byte-exact DT1 fixture encoder (same wire layout as map_compose_test). */
static void build_dt1(vec *out, const test_tile *tiles, uint32_t ntiles) {
    vec_u32(out, 7);
    vec_u32(out, 6);
    vec_zero(out, 260);
    vec_u32(out, ntiles);
    vec_u32(out, 0x118);
    vec_zero(out, 4);
    if (out->len != 0x118) { fprintf(stderr, "fixture dt1 header\n"); exit(1); }

    const uint32_t tile_headers_at = (uint32_t)out->len;
    for (uint32_t i = 0; i < ntiles; i++) {
        const test_tile *t = &tiles[i];
        vec_u32(out, (uint32_t)t->orientation);
        uint8_t rh[4] = { 0, 0, 0, 0 };
        vec_put(out, rh, 4);
        vec_u32(out, (uint32_t)t->height);
        vec_u32(out, (uint32_t)t->width);
        vec_u32(out, 0);
        vec_u32(out, (uint32_t)t->type);
        vec_u32(out, (uint32_t)t->style);
        vec_u32(out, (uint32_t)t->sequence);
        vec_u32(out, 0);
        vec_u32(out, 0);
        vec_zero(out, 25);
        vec_zero(out, 7);
        vec_u32(out, 0); /* blockHeaderPointer, patched below            */
        vec_u32(out, 0);
        vec_u32(out, t->nblocks);
        vec_zero(out, 12);
    }
    const uint32_t block_headers_at = (uint32_t)out->len;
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
            h[6] = 32; h[7] = 32;
            put_i16(h + 8, bl->format);
            put_u32(h + 10, bl->len);
            h[14] = 0; h[15] = 0;
            put_u32(h + 16, 0);
            vec_put(out, h, 20);
        }
    }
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
    free(tile_bh);
}

/* v18 DS1 with the exact stream layout the parser expects. */
static void build_ds1(vec *f, uint32_t w, uint32_t h,
                      const uint32_t *wall_words, const uint32_t *orient_words,
                      uint32_t nwalls,
                      const uint32_t *floor_words, uint32_t nfloors,
                      const uint32_t *shadow_words) {
    size_t cells = (size_t)w * h;
    vec_i32(f, 18);
    vec_i32(f, (int32_t)w - 1);
    vec_i32(f, (int32_t)h - 1);
    vec_i32(f, 0);      /* act                                        */
    vec_i32(f, 0);      /* substitution type 0: no subst stream        */
    vec_i32(f, 0);      /* file count                                 */
    vec_i32(f, (int32_t)nwalls);
    vec_i32(f, (int32_t)nfloors);
    for (uint32_t s = 0; s < nwalls; s++) {
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, wall_words[s * cells + k]);
        for (size_t k = 0; k < cells; k++)
            vec_u32(f, orient_words[s * cells + k]);
    }
    for (uint32_t s = 0; s < nfloors; s++)
        for (size_t k = 0; k < cells; k++) vec_u32(f, floor_words[s * cells + k]);
    for (size_t k = 0; k < cells; k++) vec_u32(f, shadow_words[k]);
    vec_i32(f, 0);      /* object count; v18 npc count absent -> 0    */
}

/* DS1 layer word: prop1 [0:8) sequence [8:14) style [20:26) hidden [31]. */
static uint32_t word(uint32_t prop1, uint32_t seq, uint32_t style,
                     uint32_t hidden) {
    return prop1 | (seq << 8) | (style << 20) | (hidden << 31);
}

#define W_EMPTY word(0, 0x3F, 0x3F, 0) /* no tile has style 63: a miss  */

/* ------------------------------------------------------------------ *
 * Fixture tile patterns (hand-derived; identical 6-tile set to
 * map_compose_test — the pixel facts were derived there from the RLE)
 * ------------------------------------------------------------------ */

static const uint8_t rle_floor_a[] = {
    0x02, 0x03, 0x11, 0x12, 0x13,   /* row 0: x2..4                  */
    0x00, 0x00,                     /* row advance                   */
    0x00, 0x03, 0x21, 0x22, 0x23,   /* row 1: x0..2                  */
    0x00, 0x00,                     /* row advance                   */
    0x1D, 0x03, 0x31, 0x32, 0x33,   /* row 2: x29..31                */
};
static const uint8_t rle_floor_b[] = { 0x07, 0x01, 0xEE }; /* row0 x7 */
static const uint8_t rle_floor_c[] = {
    0x0A, 0x01, 0x77,               /* row 0: x10                    */
    0x00, 0x00,                     /* row advance                   */
    0x03, 0x02, 0x88, 0x89,         /* row 1: x3..4                  */
};
static const uint8_t rle_wall_a[] = {
    0x00, 0x02, 0x51, 0x52,         /* row 0: x0..1                  */
    0x02, 0x01, 0x53,               /* row 0: x4                     */
};
static const uint8_t rle_wall_b[] = { 0x04, 0x02, 0x61, 0x62 }; /* x4..5 */
static const uint8_t rle_roof[] = { 0x04, 0x01, 0x90 };        /* row0 x4 */
static const uint8_t rle_shadow[] = {
    0x00, 0x00,                     /* advance to row 1              */
    0x02, 0x01, 0x70,               /* row 1: x2                     */
};

static const test_block fb_blocks[]   = { { 0, 0, 0, rle_floor_a, sizeof rle_floor_a } };
static const test_block fb2_blocks[]  = { { 0, 0, 0, rle_floor_b, sizeof rle_floor_b } };
static const test_block fc_blocks[]   = { { 0, 0, 0, rle_floor_c, sizeof rle_floor_c } };
static const test_block wall_blocks[] = { { 0, -8, 0, rle_wall_a, sizeof rle_wall_a },
                                          { 0, 24, 0, rle_wall_b, sizeof rle_wall_b } };
static const test_block roof_blocks[] = { { 0, 0, 0, rle_roof, sizeof rle_roof } };
static const test_block sh_blocks[]   = { { 0, 0, 0, rle_shadow, sizeof rle_shadow } };

static const test_tile k_tiles[] = {
    { 0, -32, 160, 0, 0, 0, fb_blocks, 1 },    /* 0: floor A  (0,0,0) */
    { 1,  32,  96, 0, 0, 0, wall_blocks, 2 },  /* 1: wall     (1,0,0) */
    { 15, 32,  96, 0, 0, 0, roof_blocks, 1 },  /* 2: roof   (15,0,0) */
    { 13, -32, 160, 0, 0, 0, sh_blocks, 1 },   /* 3: shadow (13,0,0) */
    { 0, -32, 160, 0, 0, 0, fb2_blocks, 1 },   /* 4: floor B  (0,0,0) */
    { 0, -32, 160, 0, 0, 1, fc_blocks, 1 },    /* 5: floor C  (0,1,0) */
};

/* ------------------------------------------------------------------ *
 * The authored 2x2 town: every cell floors + shadow + wall + roof;
 * cell (1,0) resolves to floor B via prop1 = 1 (candidate tie-break).
 * Surface 112x64 at view (-32, 0); cell anchors (dst coords):
 *   (0,0)->(32,0)  (0,1)->(48,8)  (1,0)->(16,8)  (1,1)->(32,16)
 * Compose writes exactly 50 px (16+10+8+16 per cell), two deliberate
 * conflicts per overlapping cell: roof 0x90 over wall 0x53 at row-0
 * x+4, shadow 0x70 over floor 0x23/0x13 at row-1 x+2.
 * ------------------------------------------------------------------ */

#define TOWN_W 112u
#define TOWN_H 64u
#define TOWN_VIEW_X (-32)
#define TOWN_VIEW_Y 0
#define TOWN_BG 0x2Au /* nonzero background: proves untouched pixels   */

typedef struct { d2r_surface s; uint8_t *buf; size_t bytes; } surf;

static void surf_init(surf *sf, uint32_t w, uint32_t h) {
    sf->s.w = w;
    sf->s.h = h;
    sf->s.pitch = w;
    sf->bytes = (size_t)w * h;
    sf->buf = (uint8_t *)calloc(1, sf->bytes ? sf->bytes : 1);
    sf->s.indices = sf->buf;
}

static void surf_free(surf *sf) { free(sf->buf); sf->buf = NULL; }

static void parse_fixture_dt1(d2r_dt1 *d, vec *f) {
    f->buf = NULL; f->len = f->cap = 0;
    build_dt1(f, k_tiles, (uint32_t)(sizeof k_tiles / sizeof k_tiles[0]));
    int rc = d2r_dt1_parse(d, f->buf, f->len);
    if (rc != D2R_DT1_OK) {
        fprintf(stderr, "fixture dt1 parse failed: %s\n", d2r_dt1_errstr(rc));
        exit(1);
    }
}

static void build_town_ds1(vec *g) {
    /* floors: A, C (sequence 1 -> tile 5), B (prop1 tie-break), A   */
    const uint32_t floor_words[4] = { word(0, 0, 0, 0), word(0, 1, 0, 0),
                                      word(1, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t shadow_words[4] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                       word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t wall_words[8] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0) };
    /* stream 0 -> orientation 1 (WALL class), stream 1 -> 15 (ROOF)  */
    const uint32_t orient_words[8] = { 1, 1, 1, 1, 15, 15, 15, 15 };
    g->buf = NULL;
    g->len = g->cap = 0;
    build_ds1(g, 2, 2, wall_words, orient_words, 2, floor_words, 1,
              shadow_words);
}

/* Deterministic authored palette: a distinct RGB triple per index. */
static void authored_palette(d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t r = (uint8_t)(i * 7u + 13u);
        uint8_t g = (uint8_t)(255u - i);
        uint8_t b = (uint8_t)(i ^ 0x5Au);
        pal->c[i] = d2r_rgba_pack(r, g, b, 0xFF);
    }
}

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* ------------------------------------------------------------------ *
 * Pins (regression guards over deterministic bytes; stable across
 * compilers because every step is integer-exact)
 * ------------------------------------------------------------------ */

/* 2x2 town, zero background, authored palette */
#define PIN_TOWN_INDEX_FNV      0xa7cf1189u
#define PIN_TOWN_RGB_FNV        0xd6449ca1u
/* same town pre-filled with TOWN_BG (0x2A) before compose */
#define PIN_TOWN_BG_INDEX_FNV   0x48b5eb6du
#define PIN_TOWN_BG_RGB_FNV     0x85611011u

static void compose_town(surf *sf, long *out_n) {
    vec g;
    build_town_ds1(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    *out_n = d2r_map_compose(&map, &dt1, &sf->s, sf->bytes, &o, NULL);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
}

/* ------------------------------------------------------------------ *
 * 1. authored town: compose -> index pin -> apply -> RGB pin
 * ------------------------------------------------------------------ */

static void test_authored_pipeline(void) {
    surf sf;
    surf_init(&sf, TOWN_W, TOWN_H); /* zero background               */
    long n = 0;
    compose_town(&sf, &n);
    CHECK(n == 50); /* 22 floor + 4 shadow + 20 wall + 4 roof        */
    CHECK(fnv1a(sf.buf, sf.bytes) == PIN_TOWN_INDEX_FNV);

    /* conflict pixels hand-derived from the patterns                */
    CHECK(sf.buf[0 * TOWN_W + 36] == 0x90); /* roof over wall+floor  */
    CHECK(sf.buf[1 * TOWN_W + 34] == 0x70); /* shadow over floor     */
    CHECK(sf.buf[8 * TOWN_W + 23] == 0xEE); /* floor B (prop1 = 1)   */
    CHECK(sf.buf[8 * TOWN_W + 58] == 0x77); /* floor C               */
    CHECK(sf.buf[40 * TOWN_W + 52] == 0x61); /* wall B row 32        */
    CHECK(sf.buf[0 * TOWN_W + 0] == 0x00); /* untouched stays bg     */

    d2r_palette pal;
    authored_palette(&pal);
    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    d2r_palette_apply(&pal, sf.buf, rgb, npix);
    uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    CHECK(rgb_fnv == PIN_TOWN_RGB_FNV);

    /* pure-LUT spot facts: every pixel is pal.c[index], incl. bg 0  */
    CHECK(rgb[0] == pal.c[0]);
    CHECK(rgb[0 * TOWN_W + 36] == pal.c[0x90]);
    CHECK(rgb[1 * TOWN_W + 34] == pal.c[0x70]);
    for (uint32_t i = 0; i < npix; i += 7)
        CHECK(rgb[i] == pal.c[sf.buf[i]]);

    free(rgb);
    surf_free(&sf);
    puts("town_palette: authored town compose->apply pinned "
         "(index+RGB FNV, pure-LUT spots)");
}

/* ------------------------------------------------------------------ *
 * 2. apply is pointwise and path-independent (row/chunk/rect paths)
 * ------------------------------------------------------------------ */

static void test_apply_paths(void) {
    d2r_palette pal;
    authored_palette(&pal);

    /* padded source surface: pitch 56 over width 48, 8 rows         */
    const uint32_t W = 48, H = 8, PITCH = 56;
    surf sf;
    surf_init(&sf, PITCH, H);
    sf.s.w = W; /* pad columns 48..55 exist in memory, not in the
                 * surface logical width; fill everything anyway  */
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < PITCH; x++)
            sf.buf[(size_t)y * PITCH + x] = (uint8_t)(y * 31u + x * 17u + 3u);

    /* compacted rows: the exact logical pixels of the surface       */
    uint8_t compact[W * H];
    for (uint32_t y = 0; y < H; y++)
        memcpy(compact + (size_t)y * W, sf.buf + (size_t)y * PITCH, W);

    size_t npix = (size_t)W * H;
    uint32_t ref[W * H];
    d2r_palette_apply(&pal, compact, ref, npix); /* whole-buffer path */
    /* independent pointwise reference                                */
    for (uint32_t i = 0; i < npix; i++)
        CHECK(ref[i] == pal.c[compact[i]]);

    /* row path through d2r_palette_apply_row                        */
    uint32_t byrow[W * H];
    for (uint32_t y = 0; y < H; y++)
        d2r_palette_apply_row(&pal, compact + (size_t)y * W,
                              byrow + (size_t)y * W, W);
    CHECK(memcmp(ref, byrow, sizeof ref) == 0);

    /* odd chunk sizes: the bulk path's chunk splitting is invisible */
    for (uint32_t chunk = 1; chunk <= 7; chunk += 3) {
        uint32_t got[W * H];
        /* hand-split so the loop needs no size_t chunk max juggling */
        const uint8_t *s = compact;
        uint32_t *d = got;
        size_t left = npix;
        while (left) {
            size_t k = left < chunk ? left : chunk;
            d2r_palette_apply(&pal, s, d, k);
            s += k;
            d += k;
            left -= k;
        }
        CHECK(memcmp(ref, got, sizeof ref) == 0);
    }

    /* rect path: full rect on the padded surface == whole apply of
     * the logical pixels; pad columns never reach dst               */
    uint32_t byrect[W * H];
    d2r_rect full = { 0, 0, W, H };
    d2r_palette_apply_rect(&pal, &sf.s, byrect, W, &full);
    CHECK(memcmp(ref, byrect, sizeof ref) == 0);

    /* rect clipping: a window past x=16 clamps to the surface edge;
     * only the covered region maps 1:1, the rest keeps the sentinel  */
    uint32_t win[W * H];
    memset(win, 0xAA, sizeof win); /* sentinel = 0xAAAAAAAAu        */
    d2r_rect r = { 16, 2, W, 3 }; /* clamped: x 16..47, y 2..4         */
    d2r_palette_apply_rect(&pal, &sf.s, win, W, &r);
    for (uint32_t y = 2; y < 5; y++) {
        for (uint32_t x = 0; x < 16; x++)
            CHECK(win[(size_t)y * W + x] == 0xAAAAAAAAu);
        CHECK(memcmp(win + (size_t)y * W + 16, ref + (size_t)y * W + 16,
                     (W - 16) * sizeof(uint32_t)) == 0);
    }
    for (uint32_t y = 0; y < H; y++) {
        if (y >= 2 && y < 5) continue;
        for (uint32_t x = 0; x < W; x++)
            CHECK(win[(size_t)y * W + x] == 0xAAAAAAAAu);
    }

    surf_free(&sf);
    puts("town_palette: apply pointwise (row/chunk/rect paths identical)");
}

/* ------------------------------------------------------------------ *
 * 3. transparency contract: index 0 is a pure LUT entry; untouched
 *    pixels keep their background byte through compose AND apply
 * ------------------------------------------------------------------ */

static void test_transparency_contract(void) {
    d2r_palette pal;
    authored_palette(&pal);
    /* index 0 and the background index map to distinct colors       */
    CHECK(pal.c[0] != pal.c[TOWN_BG]);

    surf sf;
    surf_init(&sf, TOWN_W, TOWN_H);
    memset(sf.buf, TOWN_BG, sf.bytes); /* pre-filled sky             */
    long n = 0;
    compose_town(&sf, &n);
    CHECK(n == 50);
    /* compose never wrote index 0: untouched pixels still TOWN_BG   */
    CHECK(sf.buf[0] == TOWN_BG && sf.buf[63 * TOWN_W + 111] == TOWN_BG);
    /* pattern pixels overwrote the background                       */
    CHECK(sf.buf[0 * TOWN_W + 36] == 0x90);
    CHECK(fnv1a(sf.buf, sf.bytes) == PIN_TOWN_BG_INDEX_FNV);

    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    d2r_palette_apply(&pal, sf.buf, rgb, npix);
    CHECK(fnv1a((uint8_t *)rgb, npix * sizeof *rgb) == PIN_TOWN_BG_RGB_FNV);
    /* untouched pixel -> c[TOWN_BG]; there is no alpha keying here:
     * had the caller left index 0, it would have mapped to c[0]
     * (asserted in test_authored_pipeline) — the contract is stated,
     * not extrapolated                                             */
    CHECK(rgb[0] == pal.c[TOWN_BG]);
    CHECK(rgb[63 * TOWN_W + 111] == pal.c[TOWN_BG]);

    free(rgb);
    surf_free(&sf);
    puts("town_palette: transparency = compose never writes index 0; "
         "apply is a pure LUT (bg survives end to end)");
}

/* ------------------------------------------------------------------ *
 * 4. per-tile decomposition: per-tile-apply-then-RGB-compose ==
 *    compose-then-apply (byte-exact), in compose's painter order
 * ------------------------------------------------------------------ */

typedef struct { uint32_t tile; int32_t ax, ay; } draw;

/* dst anchors (view (-32,0)); order = FLOOR(stream 0, row-major)
 * -> SHADOW -> WALL(stream 0) -> ROOF(stream 1), exactly map_compose's
 * documented class/stream/cell tie-break.                            */
static const draw k_draws[] = {
    { 0, 32, 0 },  { 5, 48, 8 },  { 4, 16, 8 },  { 0, 32, 16 }, /* floor */
    { 3, 32, 0 },  { 3, 48, 8 },  { 3, 16, 8 },  { 3, 32, 16 }, /* shadow*/
    { 1, 32, 0 },  { 1, 48, 8 },  { 1, 16, 8 },  { 1, 32, 16 }, /* wall  */
    { 2, 32, 0 },  { 2, 48, 8 },  { 2, 16, 8 },  { 2, 32, 16 }, /* roof  */
};

static void test_tile_decomposition(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    d2r_palette pal;
    authored_palette(&pal);

    /* reference: compose (zero bg) then apply whole                 */
    surf sf;
    surf_init(&sf, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&sf, &n);
    CHECK(n == 50);
    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *ref = (uint32_t *)malloc(npix * sizeof *ref);
    d2r_palette_apply(&pal, sf.buf, ref, npix);

    /* decomposition: each tile blitted alone, LUT-mapped, painted
     * onto an RGB canvas seeded with pal.c[0] (the zero background) */
    uint32_t *canvas = (uint32_t *)malloc(npix * sizeof *canvas);
    for (uint32_t i = 0; i < npix; i++) canvas[i] = pal.c[0];
    surf scratch;
    surf_init(&scratch, TOWN_W, TOWN_H);
    long painted = 0;
    for (size_t d = 0; d < sizeof k_draws / sizeof k_draws[0]; d++) {
        memset(scratch.buf, 0, scratch.bytes);
        long w = d2r_tile_blit_tile(&scratch.s, scratch.bytes,
                                    k_draws[d].ax, k_draws[d].ay,
                                    &dt1.tiles[k_draws[d].tile], 0);
        CHECK(w > 0);
        painted += w;
        for (uint32_t y = 0; y < TOWN_H; y++)
            for (uint32_t x = 0; x < TOWN_W; x++) {
                uint8_t idx = scratch.buf[(size_t)y * TOWN_W + x];
                if (idx != 0) /* tile_blit writes only nonzero indices */
                    canvas[(size_t)y * TOWN_W + x] = pal.c[idx];
            }
    }
    CHECK(painted == 50); /* same writes compose reports              */
    CHECK(memcmp(ref, canvas, npix * sizeof *ref) == 0);
    CHECK(fnv1a((uint8_t *)canvas, npix * sizeof *canvas) ==
          PIN_TOWN_RGB_FNV);

    free(ref);
    free(canvas);
    surf_free(&scratch);
    surf_free(&sf);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    puts("town_palette: per-tile-apply-then-compose == compose-then-apply "
         "(16 draws, byte-exact)");
}

/* ------------------------------------------------------------------ *
 * 5. determinism: the full pipeline twice, byte-identical
 * ------------------------------------------------------------------ */

static void test_determinism(void) {
    surf a, b;
    surf_init(&a, TOWN_W, TOWN_H);
    surf_init(&b, TOWN_W, TOWN_H);
    memset(a.buf, TOWN_BG, a.bytes);
    memset(b.buf, TOWN_BG, b.bytes);
    long na = 0, nb = 0;
    compose_town(&a, &na);
    compose_town(&b, &nb);
    CHECK(na == nb);
    CHECK(memcmp(a.buf, b.buf, a.bytes) == 0);

    d2r_palette pal;
    authored_palette(&pal);
    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *ra = (uint32_t *)malloc(npix * sizeof *ra);
    uint32_t *rb = (uint32_t *)malloc(npix * sizeof *rb);
    d2r_palette_apply(&pal, a.buf, ra, npix);
    d2r_palette_apply(&pal, b.buf, rb, npix);
    CHECK(memcmp(ra, rb, npix * sizeof *ra) == 0);
    CHECK(fnv1a((uint8_t *)ra, npix * sizeof *ra) == PIN_TOWN_BG_RGB_FNV);

    free(ra);
    free(rb);
    surf_free(&a);
    surf_free(&b);
    puts("town_palette: full pipeline deterministic (double run)");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke (opt-in; build/glm2-asset-sweep staging READ-ONLY)
 *   town_palette_check_test REAL <outdir> <DS1> <pal.dat|-> <PL2|-> <DT1>...
 * Composes the real preset, applies the real ACT1 palettes, writes
 * viewable P6 PPMs under <outdir> and prints FNVs (hashes only).
 * SKIPs honestly when staging is absent.
 * ------------------------------------------------------------------ */

static int write_ppm(const char *path, const uint32_t *rgb32,
                     uint32_t w, uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    fprintf(f, "%s", hdr);
    uint32_t fnv = 2166136261u; /* FNV-1a over the exact file bytes   */
    for (int i = 0; i < hl; i++) {
        fnv ^= (uint8_t)hdr[i];
        fnv *= 16777619u;
    }
    uint8_t row[4096 * 3];
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = rgb32[(size_t)y * w + x];
            row[x * 3 + 0] = d2r_rgba_r(c);
            row[x * 3 + 1] = d2r_rgba_g(c);
            row[x * 3 + 2] = d2r_rgba_b(c);
        }
        size_t bytes = (size_t)w * 3;
        if (fwrite(row, 1, bytes, f) != bytes) { fclose(f); return -1; }
        for (size_t i = 0; i < bytes; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 7) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat|-> "
                        "<PL2|-> <DT1>...\n", argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }

    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, argv[3], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[3],
               d2r_ds1_errstr(rc));
        printf("town_palette_check smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);

    /* cross-lane pins: the exact files map_compose's smoke used     */
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    uint32_t nsets = (uint32_t)(argc - 6);
    if (nsets > 16) nsets = 16;
    d2r_dt1 parsed[16];
    const d2r_dt1 *sets[16];
    uint8_t *set_bytes[16];
    size_t set_lens[16];
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[6 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[6 + s],
                   d2r_dt1_errstr(rc));
            printf("town_palette_check smoke: SKIP (no real evidence "
                   "this run)\n");
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144 floor + 31 fence + 91 objects
                                * + 117 trees, per MAP_COMPOSE.md    */

    /* whole-map window (same math as the map_compose smoke)         */
    int64_t min_px = -(int64_t)(map.height - 1) * 16 - 32;
    uint64_t w_px64 = (uint64_t)(map.width + map.height - 1) * 16 + 64;
    uint64_t h_px64 = (uint64_t)(map.width + map.height - 1) * 8 + 192;
    CHECK(w_px64 == 1616 && h_px64 == 968);
    uint32_t w_px = (uint32_t)w_px64, h_px = (uint32_t)h_px64;
    size_t npix = (size_t)w_px * h_px;
    uint8_t *buf = (uint8_t *)calloc(1, npix);
    d2r_surface s;
    s.w = w_px;
    s.h = h_px;
    s.pitch = w_px;
    s.indices = buf;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = (int32_t)min_px;
    o.view_y = -64;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s, npix, &o, &st);
    uint32_t h1 = fnv1a(buf, npix);
    long n2 = d2r_map_compose_multi(&map, sets, nsets, &s, npix, &o, &st);
    uint32_t h2 = fnv1a(buf, npix);
    printf("smoke compose: %ux%u at view (%d,%d): %ld px written, "
           "drawn=%u miss=%u hidden=%u\n", w_px, h_px, o.view_x, o.view_y,
           n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == n2 && h1 == h2);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 && st.hidden_skipped == 29);
    /* sibling pin: MAP_COMPOSE.md / outbox glm2-map-compose         */
    CHECK(h1 == 0xa700482du);
    printf("smoke index fnv1a=%08x (matches map-compose pin a700482d)\n",
           h1);

    /* real palettes; "-" skips a tier                               */
    int bad = 0;
    uint32_t rgb_fnv_dat = 0, rgb_fnv_pl2 = 0;
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    uint32_t *rgb2 = (uint32_t *)malloc(npix * sizeof *rgb2);

    if (strcmp(argv[4], "-") != 0) {
        d2r_palette pal;
        rc = d2r_pal_from_dat_file(&pal, argv[4]);
        if (rc != D2R_PAL_OK) {
            printf("smoke: %s: %s — palette tier SKIP\n", argv[4],
                   d2r_pal_errstr(rc));
        } else {
            d2r_palette_apply(&pal, buf, rgb, npix);
            rgb_fnv_dat = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
            /* determinism: reapply byte-identical                  */
            d2r_palette_apply(&pal, buf, rgb2, npix);
            CHECK(memcmp(rgb, rgb2, npix * sizeof *rgb) == 0);
            /* pointwise proof on a strided sample of the REAL map  */
            for (size_t i = 0; i < npix; i += 7)
                CHECK(rgb[i] == pal.c[buf[i]]);
            /* rect path over the real surface == whole apply       */
            d2r_palette_apply_rect(&pal, &s, rgb2, w_px,
                                   &(d2r_rect){ 0, 0, w_px, h_px });
            CHECK(memcmp(rgb, rgb2, npix * sizeof *rgb) == 0);

            char path[512];
            snprintf(path, sizeof path, "%s/townE1_act1_pal.ppm", outdir);
            uint32_t pfnv = 0;
            if (write_ppm(path, rgb, w_px, h_px, &pfnv) != 0) {
                fprintf(stderr, "smoke: %s: write failed\n", path);
                bad = 1;
            } else {
                printf("smoke ppm %s: rgb fnv1a=%08x file fnv1a=%08x\n",
                       path, rgb_fnv_dat, pfnv);
            }
            printf("smoke pal.dat tier: %s fnv1a=%08x\n", argv[4],
                   rgb_fnv_dat);
        }
    }
    if (strcmp(argv[5], "-") != 0) {
        d2r_pl2 pl2;
        uint8_t *pl2_bytes = NULL;
        size_t pl2_len = 0;
        rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
        if (rc != D2R_PAL_OK) {
            printf("smoke: %s: %s — pl2 tier SKIP\n", argv[5],
                   d2r_pal_errstr(rc));
        } else {
            CHECK(pl2_len == D2R_PL2_SIZE);
            d2r_palette base;
            CHECK(d2r_pl2_base_palette(&pl2, &base) == D2R_PAL_OK);
            d2r_palette_apply(&base, buf, rgb, npix);
            rgb_fnv_pl2 = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
            d2r_palette_apply(&base, buf, rgb2, npix);
            CHECK(memcmp(rgb, rgb2, npix * sizeof *rgb) == 0);
            for (size_t i = 0; i < npix; i += 7)
                CHECK(rgb[i] == base.c[buf[i]]);

            char path[512];
            snprintf(path, sizeof path, "%s/townE1_act1_pl2base.ppm",
                     outdir);
            uint32_t pfnv = 0;
            if (write_ppm(path, rgb, w_px, h_px, &pfnv) != 0) {
                fprintf(stderr, "smoke: %s: write failed\n", path);
                bad = 1;
            } else {
                printf("smoke ppm %s: rgb fnv1a=%08x file fnv1a=%08x\n",
                       path, rgb_fnv_pl2, pfnv);
            }
            /* cross-format fact (pinned): ACT1 pal.dat (256 x B,G,R)
             * and the Pal.PL2 base (256 x R,G,B,00) agree entry for
             * entry, so the two independent parsers produce the
             * identical d2r_palette and identical render output.     */
            if (rgb_fnv_dat)
                CHECK(rgb_fnv_dat == rgb_fnv_pl2);
            printf("smoke pl2 base tier: %s fnv1a=%08x\n", argv[5],
                   rgb_fnv_pl2);
            free(pl2_bytes);
        }
    }

    free(rgb2);
    free(rgb);
    free(buf);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("town_palette_check smoke: %s\n", bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored_pipeline();
    test_apply_paths();
    test_transparency_contract();
    test_tile_decomposition();
    test_determinism();
    printf("town_palette_check: PASS (%d checks)\n", g_checks);
    return 0;
}
