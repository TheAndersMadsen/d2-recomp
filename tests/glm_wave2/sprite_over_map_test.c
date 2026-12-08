/* sprite_over_map_test.c — composite a REAL DC6 unit sprite frame over the
 * REAL composed town render (tests/glm_wave2/sprite_over_map_test.c).
 *
 * Wave-44 lane-test convention (see docs/fleet/outbox/glm2-town-palette-check.md):
 * this test is NOT under the `make runtime` per-module wildcard (it composes
 * many production modules). Build & run directly with the full link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/sprite_over_map_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/dc6.c
 *   ./out                      # authored tier (deterministic, no game bytes)
 *
 * Real-asset tier (explicit; READ-ONLY staging copied to the lane sandbox
 * with `cp --reflink=always`; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPLALITNUHTH.DC6> <MPRALITNUHTH.DC6> <MPTRLITNUHTH.DC6>
 *
 * WHAT IS PROVEN (stated, then asserted — no wishful semantics):
 *  - DC6 sprite path: d2r_dc6_decode_frame yields an indexed canvas whose
 *    nonzero pixels are the sprite; index 0 is transparent.
 *  - Sprite placement: the DC6 placement rule used here is BOTTOM-LEFT
 *    anchoring — a frame (w x h, offset ox,oy) around anchor (ax,ay)
 *    occupies cols [ax+ox, ax+ox+w) and rows [ay-oy-h, ay-oy) with y
 *    downward. This is a documented, deterministic, hand-verified rule;
 *    the game's exact screen-anchor math is NOT claimed.
 *  - Unit composite: three real MP-token component frames (LA/RA/TR,
 *    dir 0, frame 0, real offsets) stack into one unit canvas through
 *    the production d2r_raster_blit (transparent index 0). MP's COF is
 *    not staged, so the order TR (bottom), LA, RA (top) is a documented
 *    choice, not a game fact.
 *  - The normal draw is a NORMAL 256-COLOR BLIT (index copy, skip 0) —
 *    no shading. Labeled as such everywhere.
 *  - The blend draw is the PL2 INDEXED blend (out = blend50[src*256+dst],
 *    the 8-bit LUT convention from UNIT_ASSETS.md) + the palette LUT.
 *    LUT exactness is claimed; equality with arithmetic 50% RGB mixing
 *    is NOT — the mean channel delta is printed as characterization.
 *  - Per-pixel evidence: >= 64 probe pixels per composite are checked in
 *    memory AND re-read back from the written PPM files.
 *
 * Pin derivation: build with -DSPRITE_PINS_UNVERIFIED to print actual
 * FNVs instead of asserting them (how every PIN_* below was obtained).
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (vec + byte-exact DT1/DS1/DC6 encoders, per
 * map_compose_test / town_palette_check_test / dc6_test conventions)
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

/* Pin check: asserts in the verified build; prints the actual value in
 * the -DSPRITE_PINS_UNVERIFIED derivation run instead. */
#ifdef SPRITE_PINS_UNVERIFIED
#define PIN_EQ(actual, want)                                            \
    do {                                                                \
        g_checks++;                                                     \
        fprintf(stderr, "PIN %s: actual=%08x want=%08x\n", #actual,     \
                (unsigned)(actual), (unsigned)(want));                  \
    } while (0)
#else
#define PIN_EQ(actual, want) CHECK((uint32_t)(actual) == (uint32_t)(want))
#endif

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

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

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

static int blit_sprite(surf *dst, int32_t dx, int32_t dy, const surf *src) {
    /* raster_blit requires an explicit src_rect (NULL is ERR_ARG); the
     * full-source rect is the whole-canvas blit. */
    d2r_raster_rect full = { 0, 0, src->s.w, src->s.h };
    return d2r_raster_blit(&dst->s, dst->bytes, dx, dy, &src->s, src->bytes,
                           &full, &(d2r_raster_blit_options){ 0, 1, 0 });
}

/* ---- DT1 fixture encoder (same wire layout as map_compose_test) ---- */

typedef struct { int16_t x, y; int16_t format; const uint8_t *data; uint32_t len; } test_block;
typedef struct { int32_t orientation, height, width, type, style, sequence;
                 const test_block *blocks; uint32_t nblocks; } test_tile;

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

/* v18 DS1 stream layout (same as map_compose_test). */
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

/* ---- DC6 fixture encoder (same wire layout as dc6_test) ---- */

typedef struct {
    uint32_t flipped, w, h;
    int32_t  ox, oy;
    const uint8_t *img; /* w*h indices, row-major top-down             */
} test_frame;

static void rle_line(vec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        if (row[x] == 0) {
            uint32_t run = 0;
            while (x + run < w && row[x + run] == 0 && run < 0x7F) run++;
            vec_put(v, &(uint8_t){ (uint8_t)(0x80 | run) }, 1);
            x += run;
        } else {
            uint32_t run = 0;
            while (x + run < w && row[x + run] != 0 && run < 0x7F) run++;
            vec_put(v, &(uint8_t){ (uint8_t)run }, 1);
            vec_put(v, row + x, run);
            x += run;
        }
    }
    vec_put(v, &(uint8_t){ 0x80 }, 1); /* end of line                  */
}

static void build_dc6(vec *out, const test_frame *fr, uint32_t nframes) {
    vec data = { 0, 0, 0 };
    long *data_at = (long *)calloc(nframes, sizeof(long));

    vec head = { 0, 0, 0 };
    vec_u32(&head, 6);    /* version                                   */
    vec_u32(&head, 1);    /* flags                                     */
    vec_u32(&head, 1);    /* encoding                                  */
    vec_u32(&head, 0);    /* termination                               */
    vec_u32(&head, 1);    /* directions                                */
    vec_u32(&head, nframes);
    const uint32_t ptr_table_at = head.len;
    for (uint32_t i = 0; i < nframes; i++) vec_u32(&head, 0); /* patched */

    for (uint32_t i = 0; i < nframes; i++) {
        data_at[i] = (long)data.len;
        vec_u32(&data, fr[i].flipped);
        vec_u32(&data, fr[i].w);
        vec_u32(&data, fr[i].h);
        vec_u32(&data, (uint32_t)fr[i].ox);
        vec_u32(&data, (uint32_t)fr[i].oy);
        vec_u32(&data, 0);  /* unknown                                   */
        vec_u32(&data, 0);  /* next block                                */
        long count_at = (long)data.len;
        vec_u32(&data, 0);  /* length patched                            */
        long rle_at = (long)data.len;
        if (fr[i].flipped) {
            for (uint32_t y = 0; y < fr[i].h; y++)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        } else {
            for (long y = (long)fr[i].h - 1; y >= 0; y--)
                rle_line(&data, fr[i].img + (size_t)y * fr[i].w, fr[i].w);
        }
        uint32_t rle_len = (uint32_t)((long)data.len - rle_at);
        put_u32(data.buf + count_at, rle_len);
        vec_put(&data, "\0\0\0", 3); /* frame terminator                 */
    }

    vec_put(out, head.buf, head.len);
    for (uint32_t i = 0; i < nframes; i++) {
        uint32_t p = (uint32_t)(head.len + data_at[i]);
        put_u32(out->buf + ptr_table_at + (size_t)i * 4, p);
    }
    vec_put(out, data.buf, data.len);
    free(head.buf);
    free(data.buf);
    free(data_at);
}

/* ------------------------------------------------------------------ *
 * Authored fixture set: the 6-tile DT1 + 2x2 town of town_palette_check
 * (its index pin carries over as a cross-lane fact) plus a 9x7 authored
 * DC6 sprite and a 443,175-byte authored PL2.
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

/* 2x2 town geometry (town_palette_check facts): anchors
 * (0,0)->(32,0) (0,1)->(48,8) (1,0)->(16,8) (1,1)->(32,16); 50 px;
 * index pin a7cf1189.                                                    */
#define TOWN_W 112u
#define TOWN_H 64u
#define TOWN_VIEW_X (-32)
#define TOWN_VIEW_Y 0
#define PIN_TOWN_INDEX_FNV 0xa7cf1189u /* town_palette_check pin        */
#define PIN_TOWN_RGB_FNV   0xd6449ca1u /* town_palette_check pin        */

/* Authored 9x7 DC6 sprite: 18 opaque pixels, 0 = transparent.
 * row0: G1@(2,0)  row1: A1@(1,1) A2@(4,1) A3@(7,1)  row2: B1..B3
 * row3: C1 C2 C3   row4: D1..D4   row5: E1 E2   row6: F1 F2.          */
static const uint8_t sprite_img[9 * 7] = {
    0,    0, 0x99,    0,    0,    0,    0,    0,    0,
    0, 0xA1,    0,    0, 0xA2,    0,    0, 0xA3,    0,
    0,    0, 0xB1, 0xB2, 0xB3,    0,    0,    0,    0,
    0xC1,   0,    0, 0xC2,    0,    0, 0xC3,    0,    0,
    0,    0, 0xD1, 0xD2, 0xD3, 0xD4,    0,    0,    0,
    0, 0xE1,    0,    0,    0,    0, 0xE2,    0,    0,
    0,    0,    0, 0xF1,    0, 0xF2,    0,    0,    0,
};
#define SPR_W 9u
#define SPR_H 7u
#define SPR_OX (-3)
#define SPR_OY 2
/* bottom-left rule: sprite px (x,y) -> surface (ax+ox+x, ay-oy-h+y). */

/* Authored pins (see PIN_EQ / SPRITE_PINS_UNVERIFIED). */
#ifndef PIN_SPR_DECODE_FNV
#define PIN_SPR_DECODE_FNV  0x11c61822u /* 63-byte canvas               */
#endif
#ifndef PIN_AC_FNV
#define PIN_AC_FNV          0x4b19a402u /* composite, anchor A (32,16)  */
#endif
#ifndef PIN_AC_RGB_FNV
#define PIN_AC_RGB_FNV      0xec7f0a3eu /* composite RGB, anchor A      */
#endif
#ifndef PIN_BLEND_FNV
#define PIN_BLEND_FNV       0x66dc482eu /* blended index surface        */
#endif

static void parse_fixture_dt1(d2r_dt1 *d, vec *f) {
    f->buf = NULL; f->len = f->cap = 0;
    build_dt1(f, k_tiles, (uint32_t)(sizeof k_tiles / sizeof k_tiles[0]));
    int rc = d2r_dt1_parse(d, f->buf, f->len);
    if (rc != D2R_DT1_OK) {
        fprintf(stderr, "fixture dt1 parse failed: %s\n", d2r_dt1_errstr(rc));
        exit(1);
    }
}

static void compose_town(surf *sf, long *out_n) {
    /* floors: A, C (seq 1), B (prop1), A; shadow + wall + roof on all  */
    const uint32_t floor_words[4] = { word(0, 0, 0, 0), word(0, 1, 0, 0),
                                      word(1, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t shadow_words[4] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                       word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t wall_words[8] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t orient_words[8] = { 1, 1, 1, 1, 15, 15, 15, 15 };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 2, 2, wall_words, orient_words, 2, floor_words, 1,
              shadow_words);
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

/* Deterministic authored palette: a distinct RGB triple per index. */
static void authored_palette(d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t r = (uint8_t)(i * 7u + 13u);
        uint8_t g = (uint8_t)(255u - i);
        uint8_t b = (uint8_t)(i ^ 0x5Au);
        pal->c[i] = d2r_rgba_pack(r, g, b, 0xFF);
    }
}

/* Authored 443,175-byte PL2: recognizable base + blend50 LUT filled with
 * an arbitrary fixed function; everything else zero. The blend oracle in
 * the tests is the FIXTURE BUFFER ITSELF (read back), never a formula. */
#define PL2_BLEND50_OFF 0x13500u
static void authored_pl2(vec *v) {
    vec_free(v);
    v->buf = (uint8_t *)calloc(1, D2R_PL2_SIZE);
    v->len = v->cap = D2R_PL2_SIZE;
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t *e = v->buf + i * 4u; /* base, R,G,B,00 layout        */
        e[0] = (uint8_t)(i * 7u + 13u);
        e[1] = (uint8_t)(255u - i);
        e[2] = (uint8_t)(i ^ 0x5Au);
        e[3] = 0;
    }
    for (uint32_t s = 0; s < 256; s++)
        for (uint32_t b = 0; b < 256; b++)
            v->buf[PL2_BLEND50_OFF + s * 256u + b] =
                (uint8_t)((s * 5u + b * 3u) / 8u);
}

/* Decode an authored DC6 frame through the production decoder. */
static void decode_authored_sprite(surf *sf) {
    vec file;
    file.buf = NULL; file.len = file.cap = 0;
    test_frame fr = { 0, SPR_W, SPR_H, SPR_OX, SPR_OY, sprite_img };
    build_dc6(&file, &fr, 1);
    d2r_dc6 dc6;
    CHECK(d2r_dc6_parse(&dc6, file.buf, file.len) == D2R_DC6_OK);
    CHECK(dc6.directions == 1 && dc6.frames_per_direction == 1);
    CHECK(dc6.frames[0].width == SPR_W && dc6.frames[0].height == SPR_H);
    CHECK(dc6.frames[0].offset_x == SPR_OX &&
          dc6.frames[0].offset_y == SPR_OY);
    surf_init(sf, SPR_W, SPR_H);
    CHECK(d2r_dc6_decode_frame(&dc6, 0, sf->buf, sf->bytes) == (long)sf->bytes);
    d2r_dc6_free(&dc6);
    vec_free(&file);
}

/* ------------------------------------------------------------------ *
 * 1. authored: decode -> place -> normal 256-color blit over the town,
 *    exact composite bytes at two anchors (one top-clipped)
 * ------------------------------------------------------------------ */

static void test_authored_composite(void) {
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    CHECK(n == 50);
    CHECK(fnv1a(town.buf, town.bytes) == PIN_TOWN_INDEX_FNV);

    surf spr;
    decode_authored_sprite(&spr);
    PIN_EQ(fnv1a(spr.buf, spr.bytes), PIN_SPR_DECODE_FNV);

    d2r_palette pal;
    authored_palette(&pal);

    /* anchor A (32,16) = iso cell (1,1): cols [29,38) rows [7,14)    */
    surf comp;
    surf_init(&comp, TOWN_W, TOWN_H);
    memcpy(comp.buf, town.buf, town.bytes);
    CHECK(blit_sprite(&comp, 32 - 3, 16 - 2 - (int)SPR_H, &spr) ==
          D2R_RASTER_OK);
    uint8_t exp[TOWN_W * TOWN_H];
    memcpy(exp, town.buf, town.bytes); /* town verified by pin above   */
    for (uint32_t y = 0; y < SPR_H; y++)
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (s) exp[(7 + y) * TOWN_W + (29 + x)] = s;
        }
    CHECK(memcmp(comp.buf, exp, town.bytes) == 0);
    PIN_EQ(fnv1a(comp.buf, comp.bytes), PIN_AC_FNV);

    /* RGB: every pixel is pal.c[index] (pure LUT on both layers)     */
    uint32_t rgb[TOWN_W * TOWN_H];
    d2r_palette_apply(&pal, comp.buf, rgb, TOWN_W * TOWN_H);
    for (uint32_t i = 0; i < TOWN_W * TOWN_H; i++)
        CHECK(rgb[i] == pal.c[comp.buf[i]]);
    PIN_EQ(fnv1a((uint8_t *)rgb, sizeof rgb), PIN_AC_RGB_FNV);

    /* anchor B (16,8) = iso cell (1,0): sprite row 0 (G1 only) clips
     * off the top; 17 of 18 pixels land                              */
    surf town2, comp2;
    surf_init(&town2, TOWN_W, TOWN_H);
    long n2 = 0;
    compose_town(&town2, &n2);
    CHECK(n2 == 50);
    surf_init(&comp2, TOWN_W, TOWN_H);
    memcpy(comp2.buf, town2.buf, town2.bytes);
    CHECK(blit_sprite(&comp2, 16 - 3, 8 - 2 - (int)SPR_H, &spr) ==
          D2R_RASTER_OK);
    memcpy(exp, town2.buf, town2.bytes);
    for (uint32_t y = 1; y < SPR_H; y++) /* row 0 (G1) is clipped      */
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (s) exp[(y - 1) * TOWN_W + (13 + x)] = s;
        }
    CHECK(memcmp(comp2.buf, exp, town2.bytes) == 0);
    CHECK(comp2.buf[4 * TOWN_W + 14] == 0xE1); /* E1 sprite (1,5)      */
    CHECK(comp2.buf[0 * TOWN_W + 15] == 0); /* clipped G1 never lands  */

    /* transparency: untouched pixels keep the town byte              */
    CHECK(comp.buf[0] == 0 && comp2.buf[63 * TOWN_W + 111] == 0);

    surf_free(&comp2);
    surf_free(&town2);
    surf_free(&comp);
    surf_free(&spr);
    surf_free(&town);
    puts("sprite_over_map: authored DC6 over composed town "
         "(exact bytes, clip, transparency, RGB LUT)");
}

/* ------------------------------------------------------------------ *
 * 2. authored: PL2 indexed blend50 variant (oracle = fixture bytes)
 * ------------------------------------------------------------------ */

static void test_authored_blend(void) {
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    CHECK(n == 50);

    surf spr;
    decode_authored_sprite(&spr);

    vec pl2v = { 0, 0, 0 };
    authored_pl2(&pl2v);
    d2r_pl2 pl2;
    CHECK(d2r_pl2_parse(&pl2, pl2v.buf, pl2v.len) == D2R_PAL_OK);
    const uint8_t *lut50 = d2r_pl2_blend_row(&pl2, 50, 0);
    CHECK(lut50 == pl2v.buf + PL2_BLEND50_OFF); /* row 0 == table start */

    /* blend the sprite onto a copy: out = lut50[spr*256 + bg] on every
     * sprite-opaque pixel; map pixels keep their index. Anchor A
     * geometry: cols [29,38), rows [7,14).                           */
    uint8_t blended[TOWN_W * TOWN_H];
    memcpy(blended, town.buf, town.bytes);
    long blended_px = 0;
    for (uint32_t y = 0; y < SPR_H; y++)
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (!s) continue;
            size_t di = (7 + y) * TOWN_W + (29 + x);
            blended[di] =
                pl2v.buf[PL2_BLEND50_OFF + (size_t)s * 256u + blended[di]];
            blended_px++;
        }
    CHECK(blended_px == 18);

    /* oracle: read the expected LUT byte back out of the fixture     */
    for (uint32_t py = 0; py < TOWN_H; py++)
        for (uint32_t px = 0; px < TOWN_W; px++) {
            size_t i = (size_t)py * TOWN_W + px;
            uint8_t want = town.buf[i];
            if (px >= 29 && px < 38 && py >= 7 && py < 14) {
                uint8_t s = sprite_img[(py - 7) * SPR_W + (px - 29)];
                if (s)
                    want = pl2v.buf[PL2_BLEND50_OFF +
                                    (size_t)s * 256u + town.buf[i]];
            }
            CHECK(blended[i] == want);
        }
    PIN_EQ(fnv1a(blended, sizeof blended), PIN_BLEND_FNV);

    d2r_palette pal;
    authored_palette(&pal);
    uint32_t rgb[TOWN_W * TOWN_H];
    d2r_palette_apply(&pal, blended, rgb, TOWN_W * TOWN_H);
    for (uint32_t i = 0; i < TOWN_W * TOWN_H; i++)
        CHECK(rgb[i] == pal.c[blended[i]]);

    /* characterization (NOT a correctness claim): blend50 vs the true
     * 50/50 RGB mix, over the 18 blended pixels; report the spread.   */
    int dmin = 0, dmax = 0;
    for (uint32_t y = 0; y < SPR_H; y++)
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (!s) continue;
            size_t di = (7 + y) * TOWN_W + (29 + x);
            uint32_t c = pal.c[blended[di]];
            uint32_t cbg = pal.c[town.buf[di]];
            uint32_t csr = pal.c[s];
            int dr = (int)d2r_rgba_r(c) -
                     ((int)d2r_rgba_r(cbg) + (int)d2r_rgba_r(csr)) / 2;
            int dg = (int)d2r_rgba_g(c) -
                     ((int)d2r_rgba_g(cbg) + (int)d2r_rgba_g(csr)) / 2;
            int db = (int)d2r_rgba_b(c) -
                     ((int)d2r_rgba_b(cbg) + (int)d2r_rgba_b(csr)) / 2;
            int d = (dr + dg + db) / 3;
            if (d < dmin) dmin = d;
            if (d > dmax) dmax = d;
        }
    printf("sprite_over_map: authored blend50 vs 50%% mix delta per px "
           "in [%d, %d] (characterization)\n", dmin, dmax);

    vec_free(&pl2v);
    surf_free(&spr);
    surf_free(&town);
    puts("sprite_over_map: authored PL2 blend50 indexed composite "
         "(fixture-buffer oracle)");
}

/* ------------------------------------------------------------------ *
 * 3. authored: determinism (full pipeline twice) + arg errors
 * ------------------------------------------------------------------ */

static void test_authored_determinism(void) {
    surf a, b;
    surf_init(&a, TOWN_W, TOWN_H);
    surf_init(&b, TOWN_W, TOWN_H);
    long na = 0, nb = 0;
    compose_town(&a, &na);
    compose_town(&b, &nb);
    CHECK(na == 50 && na == nb);
    CHECK(memcmp(a.buf, b.buf, a.bytes) == 0);

    surf sa, sb;
    decode_authored_sprite(&sa);
    decode_authored_sprite(&sb);
    CHECK(memcmp(sa.buf, sb.buf, sa.bytes) == 0);
    CHECK(blit_sprite(&a, 29, 7, &sa) == D2R_RASTER_OK);
    CHECK(blit_sprite(&b, 29, 7, &sb) == D2R_RASTER_OK);
    CHECK(memcmp(a.buf, b.buf, a.bytes) == 0);

    /* hostile args: raster_blit and decode reject NULL input          */
    CHECK(d2r_raster_blit(NULL, 0, 0, 0, &sa.s, sa.bytes, NULL, NULL) !=
          D2R_RASTER_OK);
    CHECK(d2r_dc6_decode_frame(NULL, 0, sa.buf, sa.bytes) == -D2R_DC6_ERR_ARG);
    surf_free(&sa);
    surf_free(&sb);
    surf_free(&a);
    surf_free(&b);
    puts("sprite_over_map: deterministic double run + hostile args");
}

/* ------------------------------------------------------------------ *
 * PPM write (P6) + independent read-back for the REAL tier
 * ------------------------------------------------------------------ */

static int write_ppm(const char *path, const uint32_t *rgb32,
                     uint32_t w, uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    fprintf(f, "%s", hdr);
    uint32_t fnv = 2166136261u;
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
        if (w > 4096 || fwrite(row, 1, bytes, f) != bytes) {
            fclose(f);
            return -1;
        }
        for (size_t i = 0; i < bytes; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

/* Read a P6 file back. *out_all receives the whole malloc'd file buffer
 * (free it); *out_px points at the first pixel byte inside it; the
 * header must equal "P6\n<w> <h>\n255\n" and w*h*3 bytes must follow.  */
static int read_ppm(const char *path, uint32_t want_w, uint32_t want_h,
                    uint8_t **out_all, size_t *out_all_len, uint8_t **out_px,
                    size_t *out_px_len) {
    *out_all = NULL;
    *out_px = NULL;
    *out_px_len = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    uint8_t *buf = (uint8_t *)malloc(sz ? (size_t)sz : 1);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    char hdr[64];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", want_w, want_h);
    if ((long)hl > sz || memcmp(buf, hdr, (size_t)hl) != 0) {
        free(buf);
        return -1;
    }
    size_t need = (size_t)want_w * want_h * 3;
    if ((long)hl + (long)need > sz) {
        free(buf);
        return -1;
    }
    *out_all = buf;
    *out_all_len = (size_t)sz;
    *out_px = buf + hl;
    *out_px_len = need;
    return 0;
}

/* ------------------------------------------------------------------ *
 * REAL tier (explicit): the real composed town + the real MP sprite
 * ------------------------------------------------------------------ */

/* Cross-lane pins over the REAL staging files (stable MPQ bytes):
 * map facts per MAP_COMPOSE.md / TOWN_PALETTE_CHECK.md; sprite facts
 * from the 1.14d d2data.mpq monster animation family (MP token,
 * LA/RA/TR components, LIT armor level, NU mode, HTH weapon class). */
#define PIN_MAP_INDEX_FNV   0xa700482du /* map-compose/town-palette pin */
#define PIN_MP_LA_DECODE_FNV 0x620c57d4u /* 54x120 canvas, 6480 B       */
#define PIN_MP_RA_DECODE_FNV 0x751e805du /* 75x99 canvas, 7425 B        */
#define PIN_MP_TR_DECODE_FNV 0xe5d297ffu /* 49x168 canvas, 8232 B       */
#define PIN_UNIT_CANVAS_FNV 0x0ffbc399u /* 151x227 union canvas         */
#define PIN_COMP_INDEX_FNV  0x1394edfeu /* composite index surface      */
#define PIN_COMP_RGB_FNV    0xf8ec7a71u /* composite RGB buffer         */
#define PIN_COMP_PPM_FNV    0x613393f6u /* town_mp_normal.ppm file      */
#define PIN_BLEND_INDEX_FNV 0x037974a3u /* blend50 index surface        */
#define PIN_BLEND_RGB_FNV   0xfd142fedu /* blend50 RGB buffer           */
#define PIN_CROP_NORMAL_FNV 0x1a22e55bu /* unit_crop_normal.ppm file    */
#define PIN_CROP_BLEND_FNV  0xfef2c62fu /* unit_crop_blend50.ppm file   */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)

/* Unit placement: iso cell (i=20, j=28) -> map px ((j-i)*16,(i+j)*8)
 * = (128,384) -> surface (800,448). Layers (dir 0, frame 0), offsets
 * pinned by the decode CHECKs below:
 *   LA 54x120 off (12,-18)   RA 75x99 off (-85,-56)   TR 49x168 off (-17,3)
 * bottom-left union: cols [800-85, 800+66) = [715,866)
 *                    rows [448-171, 448+56) = [277,504)
 * draw order TR, LA, RA (documented choice; MP COF not staged).      */
#define ANCHOR_SURF_X 800
#define ANCHOR_SURF_Y 448
#define UNIT_W 151u
#define UNIT_H 227u
#define UNIT_DX 715
#define UNIT_DY 277
#define CROP_X 670
#define CROP_Y 250
#define CROP_W 320u
#define CROP_H 320u

/* Decode one real frame into a fresh canvas. */
static void real_decode(const char *path, uint32_t exp_w, uint32_t exp_h,
                        int32_t exp_ox, int32_t exp_oy, uint32_t pin_fnv,
                        surf *sf, const char *label) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    d2r_dc6 dc6;
    int rc = d2r_dc6_from_file(&dc6, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        fprintf(stderr, "smoke: %s: %s\n", path, d2r_dc6_errstr(rc));
        exit(1);
    }
    CHECK(dc6.directions == 8 && dc6.frames_per_direction == 13);
    CHECK(dc6.frames[0].width == exp_w && dc6.frames[0].height == exp_h);
    CHECK(dc6.frames[0].offset_x == exp_ox &&
          dc6.frames[0].offset_y == exp_oy);
    surf_init(sf, exp_w, exp_h);
    CHECK(d2r_dc6_decode_frame(&dc6, 0, sf->buf, sf->bytes) ==
          (long)sf->bytes);
    uint32_t fnv = fnv1a(sf->buf, sf->bytes);
    PIN_EQ(fnv, pin_fnv);
    printf("  decode %s: %zu B, 8 dirs x 13 frames, dir0/frame0 %ux%u "
           "off (%d,%d) fnv1a=%08x\n", label, len, exp_w, exp_h, exp_ox,
           exp_oy, fnv);
    d2r_dc6_free(&dc6);
    free(bytes);
}

static int smoke_real(int argc, char **argv) {
    if (argc < 13) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> "
                        "<floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> "
                        "<LA.dc6> <RA.dc6> <TR.dc6>\n", argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }

    /* ---- the real composed town (cross-lane pinned) ---- */
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, argv[3], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[3], d2r_ds1_errstr(rc));
        return 1;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    const uint32_t nsets = 4;
    d2r_dt1 parsed[4];
    const d2r_dt1 *sets[4];
    uint8_t *set_bytes[4];
    size_t set_lens[4];
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[6 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[6 + s],
                    d2r_dt1_errstr(rc));
            return 1;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md      */

    const size_t npix = (size_t)MAP_W_PX * MAP_H_PX;
    uint8_t *compose = (uint8_t *)calloc(1, npix);
    uint8_t *composite = (uint8_t *)calloc(1, npix);
    uint8_t *blended = (uint8_t *)calloc(1, npix);
    uint8_t *compose2 = (uint8_t *)calloc(1, npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    uint32_t *rgb2 = (uint32_t *)malloc(npix * sizeof *rgb2);
    uint32_t *rgbb = (uint32_t *)malloc(npix * sizeof *rgbb);
    uint32_t *rgb0 = (uint32_t *)malloc(npix * sizeof *rgb0); /* compose-only */
    d2r_surface s_full;
    s_full.w = MAP_W_PX;
    s_full.h = MAP_H_PX;
    s_full.pitch = MAP_W_PX;
    s_full.indices = compose;

    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = MAP_VIEW_X;
    o.view_y = MAP_VIEW_Y;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s_full, npix, &o, &st);
    printf("smoke compose: %ux%u at view (%d,%d): %ld px written, "
           "drawn=%u miss=%u hidden=%u\n", MAP_W_PX, MAP_H_PX, o.view_x,
           o.view_y, n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    CHECK(fnv1a(compose, npix) == PIN_MAP_INDEX_FNV);
    printf("smoke map index fnv1a=%08x (pin a700482d)\n",
           fnv1a(compose, npix));

    /* ---- the real MP sprite: decode 3 layers, compose the unit ---- */
    printf("smoke sprite: MP token layers (dir 0, frame 0)\n");
    surf la, ra, tr;
    real_decode(argv[10], 54, 120, 12, -18, PIN_MP_LA_DECODE_FNV, &la, "LA");
    real_decode(argv[11], 75, 99, -85, -56, PIN_MP_RA_DECODE_FNV, &ra, "RA");
    real_decode(argv[12], 49, 168, -17, 3, PIN_MP_TR_DECODE_FNV, &tr, "TR");

    surf unit;
    surf_init(&unit, UNIT_W, UNIT_H);
    /* layer (ox,oy,w,h) -> unit-canvas dst:
     * left = ox+85, top = -oy-h+171  (union origin at (-85,-171))    */
    const struct { const surf *fr; int dx, dy; const char *name; } layers[] = {
        { &tr, -17 + 85, -3 - 168 + 171, "TR" }, /* torso bottom       */
        { &la, 12 + 85, -18 - 120 + 171, "LA" }, /* left arm over      */
        { &ra, -85 + 85, 56 - 99 + 171, "RA" },  /* right arm on top   */
    };
    for (size_t i = 0; i < sizeof layers / sizeof layers[0]; i++)
        CHECK(blit_sprite(&unit, layers[i].dx, layers[i].dy,
                          layers[i].fr) == D2R_RASTER_OK);
    /* opaque count recomputed independently for the blit-count claim */
    long opaque = 0;
    for (size_t i = 0; i < unit.bytes; i++)
        if (unit.buf[i]) opaque++;
    uint32_t unit_fnv = fnv1a(unit.buf, unit.bytes);
    PIN_EQ(unit_fnv, PIN_UNIT_CANVAS_FNV);
    printf("smoke unit canvas: %ux%u, %ld opaque px, fnv1a=%08x\n",
           UNIT_W, UNIT_H, opaque, unit_fnv);

    /* ---- normal 256-color blit (skip 0) over the town ---- */
    memcpy(composite, compose, npix);
    d2r_surface s_comp = s_full;
    s_comp.indices = composite;
    d2r_raster_rect unit_rect = { 0, 0, UNIT_W, UNIT_H };
    CHECK(d2r_raster_blit(&s_comp, npix, UNIT_DX, UNIT_DY, &unit.s,
                          unit.bytes, &unit_rect,
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    uint32_t comp_fnv = fnv1a(composite, npix);
    PIN_EQ(comp_fnv, PIN_COMP_INDEX_FNV);

    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[4], d2r_pal_errstr(rc));
        return 1;
    }
    d2r_palette_apply(&pal, compose, rgb0, npix); /* compose-only baseline */
    d2r_palette_apply(&pal, composite, rgb, npix);
    uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    PIN_EQ(rgb_fnv, PIN_COMP_RGB_FNV);
    for (size_t i = 0; i < npix; i += 11) /* strided pure-LUT proof     */
        CHECK(rgb[i] == pal.c[composite[i]]);

    /* ---- PL2 blend50 variant (indexed [src*256+dst] LUT) ---- */
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[5], d2r_pal_errstr(rc));
        return 1;
    }
    CHECK(pl2_len == D2R_PL2_SIZE);
    memcpy(blended, compose, npix);
    long blended_px = 0;
    double dsum = 0.0;
    for (uint32_t y = 0; y < UNIT_H; y++)
        for (uint32_t x = 0; x < UNIT_W; x++) {
            uint8_t s = unit.buf[(size_t)y * UNIT_W + x];
            if (!s) continue;
            size_t di = (size_t)(UNIT_DY + (int)y) * MAP_W_PX +
                        (size_t)(UNIT_DX + (int)x);
            uint8_t out = pl2.blend50[(size_t)s * 256u + blended[di]];
            uint32_t cbg = pal.c[blended[di]];
            uint32_t cout = pal.c[out];
            uint32_t csr = pal.c[s];
            double dr = (double)(int)d2r_rgba_r(cout) -
                        ((int)d2r_rgba_r(cbg) + (int)d2r_rgba_r(csr)) / 2.0;
            double dg = (double)(int)d2r_rgba_g(cout) -
                        ((int)d2r_rgba_g(cbg) + (int)d2r_rgba_g(csr)) / 2.0;
            double db = (double)(int)d2r_rgba_b(cout) -
                        ((int)d2r_rgba_b(cbg) + (int)d2r_rgba_b(csr)) / 2.0;
            dsum += (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) +
                    (db < 0 ? -db : db);
            blended[di] = out;
            blended_px++;
        }
    CHECK(blended_px == opaque);
    uint32_t blend_fnv = fnv1a(blended, npix);
    PIN_EQ(blend_fnv, PIN_BLEND_INDEX_FNV);
    d2r_palette_apply(&pal, blended, rgbb, npix);
    uint32_t rgbb_fnv = fnv1a((uint8_t *)rgbb, npix * sizeof *rgbb);
    PIN_EQ(rgbb_fnv, PIN_BLEND_RGB_FNV);
    printf("smoke blend50: %ld px, mean |delta vs 50%% RGB mix| = %.2f "
           "channel units (characterization, not a claim)\n", blended_px,
           dsum / ((double)blended_px * 3.0));

    /* ---- per-pixel probes (>= 64, in-memory + file read-back) ---- */
    uint32_t probes = 0;
    /* untouched map pixels far from the unit == compose-only         */
    static const uint32_t far_px[][2] = {
        { 5, 5 }, { 1610, 5 }, { 5, 960 }, { 1610, 960 }, { 100, 100 },
        { 1200, 150 }, { 300, 700 }, { 1500, 800 }, { 60, 500 },
        { 800, 50 }, { 900, 900 }, { 200, 300 }, { 1400, 400 },
        { 1000, 700 }, { 400, 150 }, { 80, 860 }, { 1550, 650 },
        { 640, 80 }, { 300, 940 }, { 1300, 120 },
    };
    for (size_t i = 0; i < sizeof far_px / sizeof far_px[0]; i++) {
        uint32_t x = far_px[i][0], y = far_px[i][1];
        size_t idx = (size_t)y * MAP_W_PX + x;
        CHECK(composite[idx] == compose[idx]);
        CHECK(rgb[idx] == pal.c[compose[idx]]);
        probes++;
    }
    /* sprite-opaque pixels: composite == sprite, RGB == LUT, blend   */
    uint32_t opaque_probes = 0;
    for (uint32_t y = 0; y < UNIT_H && opaque_probes < 30; y++)
        for (uint32_t x = 0; x < UNIT_W && opaque_probes < 30; x++) {
            uint8_t sv = unit.buf[(size_t)y * UNIT_W + x];
            if (!sv || (x + y) % 7u != 0) continue;
            size_t idx = (size_t)(UNIT_DY + (int)y) * MAP_W_PX +
                         (size_t)(UNIT_DX + (int)x);
            CHECK(composite[idx] == sv);
            CHECK(rgb[idx] == pal.c[sv]);
            CHECK(blended[idx] ==
                  pl2.blend50[(size_t)sv * 256u + compose[idx]]);
            CHECK(rgbb[idx] ==
                  pal.c[pl2.blend50[(size_t)sv * 256u + compose[idx]]]);
            opaque_probes++;
        }
    CHECK(opaque_probes >= 20);
    probes += opaque_probes;
    /* sprite-transparent pixels inside the bbox: map survives        */
    uint32_t trans_probes = 0;
    for (uint32_t y = 0; y < UNIT_H && trans_probes < 16; y++)
        for (uint32_t x = 0; x < UNIT_W && trans_probes < 16; x++) {
            if (unit.buf[(size_t)y * UNIT_W + x] != 0) continue;
            if ((x * 3u + y) % 5u != 0) continue;
            size_t idx = (size_t)(UNIT_DY + (int)y) * MAP_W_PX +
                         (size_t)(UNIT_DX + (int)x);
            CHECK(composite[idx] == compose[idx]);
            trans_probes++;
        }
    CHECK(trans_probes >= 10);
    probes += trans_probes;
    /* the 4 diagonal pixels just outside the bbox are untouched      */
    static const uint32_t outside_px[][2] = {
        { 714, 276 }, { 866, 276 }, { 714, 504 }, { 866, 504 },
    };
    for (size_t i = 0; i < sizeof outside_px / sizeof outside_px[0]; i++) {
        uint32_t x = outside_px[i][0], y = outside_px[i][1];
        size_t idx = (size_t)y * MAP_W_PX + x;
        CHECK(composite[idx] == compose[idx]);
        probes++;
    }
    printf("smoke probes: %u locations checked over untouched/opaque/"
           "transparent/outside pixels\n", probes);
    CHECK(probes >= 64);

    /* ---- PPMs + file read-back ---- */
    int bad = 0;
    char path[512];
    uint32_t pfnv = 0;
    snprintf(path, sizeof path, "%s/town_mp_normal.ppm", outdir);
    if (write_ppm(path, rgb, MAP_W_PX, MAP_H_PX, &pfnv) != 0) {
        fprintf(stderr, "smoke: %s: write failed\n", path);
        bad = 1;
    } else {
        PIN_EQ(pfnv, PIN_COMP_PPM_FNV);
        uint8_t *fb_all = NULL, *fb = NULL;
        size_t fb_all_len = 0, fb_len = 0;
        CHECK(read_ppm(path, MAP_W_PX, MAP_H_PX, &fb_all, &fb_all_len, &fb,
                       &fb_len) == 0);
        CHECK(fb_len == npix * 3);
        uint32_t back = 0;
        for (size_t i = 0; i < npix; i++) {
            const uint8_t *p3 = fb + i * 3;
            if (p3[0] == d2r_rgba_r(rgb[i]) &&
                p3[1] == d2r_rgba_g(rgb[i]) &&
                p3[2] == d2r_rgba_b(rgb[i]))
                back++;
        }
        CHECK(back == npix); /* every file pixel equals the memory RGB   */
        printf("smoke ppm %s: rgb fnv1a=%08x file fnv1a=%08x "
               "(read-back %u/%zu px exact)\n", path, rgb_fnv, pfnv, back,
               npix);
        free(fb_all);
    }

    /* crops: normal vs blend side by side                            */
    uint32_t *crop_n = (uint32_t *)malloc((size_t)CROP_W * CROP_H * 4);
    uint32_t *crop_b = (uint32_t *)malloc((size_t)CROP_W * CROP_H * 4);
    for (uint32_t y = 0; y < CROP_H; y++)
        for (uint32_t x = 0; x < CROP_W; x++) {
            size_t i = (size_t)(CROP_Y + (int)y) * MAP_W_PX +
                       (size_t)(CROP_X + (int)x);
            crop_n[(size_t)y * CROP_W + x] = rgb[i];
            crop_b[(size_t)y * CROP_W + x] = rgbb[i];
        }
    uint32_t cropn_fnv = 0, cropb_fnv = 0;
    snprintf(path, sizeof path, "%s/unit_crop_normal.ppm", outdir);
    if (write_ppm(path, crop_n, CROP_W, CROP_H, &cropn_fnv) != 0) bad = 1;
    PIN_EQ(cropn_fnv, PIN_CROP_NORMAL_FNV);
    snprintf(path, sizeof path, "%s/unit_crop_blend50.ppm", outdir);
    if (write_ppm(path, crop_b, CROP_W, CROP_H, &cropb_fnv) != 0) bad = 1;
    PIN_EQ(cropb_fnv, PIN_CROP_BLEND_FNV);

    uint8_t *fb_all = NULL, *fb = NULL;
    size_t fb_all_len = 0, fb_len = 0;
    snprintf(path, sizeof path, "%s/unit_crop_normal.ppm", outdir);
    CHECK(read_ppm(path, CROP_W, CROP_H, &fb_all, &fb_all_len, &fb,
                   &fb_len) == 0);
    CHECK(fb_len == (size_t)CROP_W * CROP_H * 3);
    for (size_t i = 0; i < (size_t)CROP_W * CROP_H; i += 3)
        CHECK(fb[i * 3] == d2r_rgba_r(crop_n[i]) &&
              fb[i * 3 + 1] == d2r_rgba_g(crop_n[i]) &&
              fb[i * 3 + 2] == d2r_rgba_b(crop_n[i]));
    free(fb_all);
    snprintf(path, sizeof path, "%s/unit_crop_blend50.ppm", outdir);
    CHECK(read_ppm(path, CROP_W, CROP_H, &fb_all, &fb_all_len, &fb,
                   &fb_len) == 0);
    CHECK(fb_len == (size_t)CROP_W * CROP_H * 3);
    for (size_t i = 0; i < (size_t)CROP_W * CROP_H; i += 3)
        CHECK(fb[i * 3] == d2r_rgba_r(crop_b[i]) &&
              fb[i * 3 + 1] == d2r_rgba_g(crop_b[i]) &&
              fb[i * 3 + 2] == d2r_rgba_b(crop_b[i]));
    free(fb_all);
    printf("smoke ppm crops: normal fnv1a=%08x blend50 fnv1a=%08x "
           "(both read back)\n", cropn_fnv, cropb_fnv);
    free(crop_n);
    free(crop_b);

    /* ---- determinism: second full pass, byte-identical ---- */
    d2r_surface s2 = s_full;
    s2.indices = compose2;
    long n2 = d2r_map_compose_multi(&map, sets, nsets, &s2, npix, &o, &st);
    CHECK(n2 == n);
    CHECK(memcmp(compose2, compose, npix) == 0);
    d2r_palette_apply(&pal, compose2, rgb2, npix);
    CHECK(memcmp(rgb0, rgb2, npix * sizeof *rgb0) == 0);

    free(rgbb);
    free(rgb0);
    free(rgb2);
    free(rgb);
    free(compose2);
    free(blended);
    free(composite);
    free(compose);
    surf_free(&unit);
    surf_free(&tr);
    surf_free(&ra);
    surf_free(&la);
    free(pl2_bytes);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("sprite_over_map smoke: %s\n", bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored_composite();
    test_authored_blend();
    test_authored_determinism();
    printf("sprite_over_map: PASS (%d checks)\n", g_checks);
    return 0;
}
