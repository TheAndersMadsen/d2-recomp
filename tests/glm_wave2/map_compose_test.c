/* map_compose_test.c — correctness for the DS1+DT1 map composer
 * (tests/glm_wave2/map_compose_test.c; d2r/map_compose.h).
 *
 * Wave-44 lane-test convention (see docs/fleet/outbox/glm2-font-raster.md):
 * this test is NOT under the `make runtime` per-module wildcard (that rule
 * links one module + address_space only, and map_compose composes four
 * production modules). Build & run directly with the full link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/map_compose_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c
 *
 * Authored fixtures only (no Blizzard bytes): a 6-tile DT1 built with the
 * dt1_test byte-exact encoder and v18 DS1 grids built with the ds1_test
 * stream layout. Every expected pixel below is hand-derived from the RLE
 * payloads on paper — (skip,run) pairs, the (j-i)*16 / (i+j)*8 stagger,
 * tile_blit's -min-block-y extent shift — never from the implementation:
 *
 *   floor A  key (0,0,0)   rows 0-2: x2..4=11 12 13; x0..2=21 22 23;
 *                                x29..31=31 32 33        (9 px)
 *   floor B  key (0,0,0)   row 0: x7=0xEE (variant dup of floor A)
 *   floor C  key (0,1,0)   row 0: x10=0x77; row 1: x3..4=0x88 0x89
 *   wall     key (1,0,0)   blocks (0,-8)+(0,24): after the +8 extent shift
 *                          row 0: x0..1=51 52, x4=53; row 32: x4..5=61 62
 *   roof     key (15,0,0)  row 0: x4=0x90
 *   shadow   key (13,0,0)  row 1: x2=0x70
 *
 * Matrix: exact full-surface bytes (1x1 map); prop1 variant tie-break;
 * 2x1 y-stagger; wall overhang; layer order floor<shadow<wall<roof with
 * deliberate pixel conflicts; hidden bit (per layer instance + toggle);
 * class/stream masks; miss policies (skip / fill / fill 0); sub-region
 * compose == full-compose-then-crop over 4 windows (incl. a crop fed only
 * by a wall whose cell anchor lies outside); determinism + idempotence;
 * per-class y offsets; flip mirroring; multi-set lookup; validation and
 * hostile-struct errors; errstr. Real-file smoke when staged:
 *   map_compose_test REAL MAP.DS1 TILES.DT1...   (build/ staging, opt-in)
 */
#include "d2r/map_compose.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (vec + byte-exact DT1 encoder, per dt1_test)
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

static void build_dt1(vec *out, const test_tile *tiles, uint32_t ntiles) {
    vec_u32(out, 7);
    vec_u32(out, 6);
    vec_zero(out, 260);
    vec_u32(out, ntiles);
    vec_u32(out, 0x118);
    vec_zero(out, 4);
    assert(out->len == 0x118);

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

/* v18 DS1 with the exact stream layout the parser expects: per wall layer
 * (wall words, orientation words), floor layers, shadow, object count. */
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
    /* layer-major streams, schema order: (Wall_i, Orientation_i) per
     * wall layer — each stream writes the WHOLE grid                  */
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
 * Fixture tile set + pixel pattern tables (hand-derived; see header)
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

/* Tile order matters for the prop1 tie-break: FLOOR_A precedes FLOOR_B. */
static const test_tile k_tiles[] = {
    { 0, -32, 160, 0, 0, 0, fb_blocks, 1 },    /* 0: floor A  (0,0,0) */
    { 1,  32,  96, 0, 0, 0, wall_blocks, 2 },  /* 1: wall     (1,0,0) */
    { 15, 32,  96, 0, 0, 0, roof_blocks, 1 },  /* 2: roof   (15,0,0) */
    { 13, -32, 160, 0, 0, 0, sh_blocks, 1 },   /* 3: shadow (13,0,0) */
    { 0, -32, 160, 0, 0, 0, fb2_blocks, 1 },   /* 4: floor B  (0,0,0) */
    { 0, -32, 160, 0, 0, 1, fc_blocks, 1 },    /* 5: floor C  (0,1,0) */
};

/* Hand-derived pattern pixels relative to each tile's cell anchor. */
typedef struct { uint32_t x, y; uint8_t v; } px;

static const px pat_floor_a[] = {
    { 2, 0, 0x11 }, { 3, 0, 0x12 }, { 4, 0, 0x13 },
    { 0, 1, 0x21 }, { 1, 1, 0x22 }, { 2, 1, 0x23 },
    { 29, 2, 0x31 }, { 30, 2, 0x32 }, { 31, 2, 0x33 },
};
static const px pat_floor_b[] = { { 7, 0, 0xEE } };
static const px pat_floor_c[] = { { 10, 0, 0x77 }, { 3, 1, 0x88 }, { 4, 1, 0x89 } };
static const px pat_wall[] = {
    { 0, 0, 0x51 }, { 1, 0, 0x52 }, { 4, 0, 0x53 },
    { 4, 32, 0x61 }, { 5, 32, 0x62 },
};
static const px pat_roof[] = { { 4, 0, 0x90 } };
static const px pat_shadow[] = { { 2, 1, 0x70 } };

static void expect_px(uint8_t *exp, uint32_t pitch, const px *pat,
                      uint32_t n, int32_t ax, int32_t ay) {
    for (uint32_t k = 0; k < n; k++)
        exp[(size_t)((int32_t)pat[k].y + ay) * pitch +
            (size_t)((int32_t)pat[k].x + ax)] = pat[k].v;
}

#define EXPECT(expr_px_list, expbuf, p, ax, ay) \
    expect_px((expbuf), (p), (expr_px_list), \
              (uint32_t)(sizeof (expr_px_list) / sizeof ((expr_px_list)[0])), \
              (ax), (ay))

/* Assert every pattern pixel landed, then the whole buffer equals the
 * hand-built expectation (catches stray/missing writes everywhere). */
static void verify_surface(const d2r_surface *s, const uint8_t *exp,
                           const char *what) {
    for (uint32_t y = 0; y < s->h; y++)
        for (uint32_t x = 0; x < s->w; x++) {
            uint8_t got = s->indices[(size_t)y * s->pitch + x];
            uint8_t want = exp[(size_t)y * s->pitch + x];
            if (got != want) {
                fprintf(stderr, "%s: pixel (%u,%u) got %02x want %02x\n",
                        what, x, y, got, want);
                exit(1);
            }
            g_checks++;
        }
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

/* Parse the fixture DT1 (once per test; freed by the caller). */
static void parse_fixture_dt1(d2r_dt1 *d, vec *f) {
    f->buf = NULL; f->len = f->cap = 0;
    build_dt1(f, k_tiles, (uint32_t)(sizeof k_tiles / sizeof k_tiles[0]));
    int rc = d2r_dt1_parse(d, f->buf, f->len);
    if (rc != D2R_DT1_OK) {
        fprintf(stderr, "fixture dt1 parse failed: %s\n", d2r_dt1_errstr(rc));
        exit(1);
    }
}

/* ------------------------------------------------------------------ *
 * 1. exact surface bytes: 1x1 map, floor only (shadow misses)
 * ------------------------------------------------------------------ */

static void test_exact_bytes(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    const uint32_t floor_words[1] = { word(0, 0, 0, 0) };
    const uint32_t shadow_words[1] = { W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 1, 1, NULL, NULL, 0, floor_words, 1, shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 8);
    d2r_map_compose_stats st;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 9);
    CHECK(st.cells_considered == 2); /* floor pass + shadow pass         */
    CHECK(st.tiles_drawn == 1);
    CHECK(st.misses == 1);           /* shadow key (13,63,63): no tile   */
    CHECK(st.fills == 0 && st.hidden_skipped == 0);

    uint8_t exp[40 * 8];
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "exact_bytes");
    /* spot the y-stagger absence: row 0 carries only x2..4             */
    CHECK(sf.buf[0 * 40 + 2] == 0x11 && sf.buf[1 * 40 + 0] == 0x21);

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: exact 1x1 surface bytes (floor pattern at (0,0))");
}

/* ------------------------------------------------------------------ *
 * 2. prop1 variant tie-break among duplicate-key tiles
 * ------------------------------------------------------------------ */

static void test_prop1_tiebreak(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    const uint32_t words[2] = { word(0, 0, 0, 0), word(1, 0, 0, 0) };
    const uint32_t shadow_words[1] = { W_EMPTY };
    uint8_t exp[40 * 4];
    for (int which = 0; which < 2; which++) {
        vec g;
        g.buf = NULL; g.len = g.cap = 0;
        build_ds1(&g, 1, 1, NULL, NULL, 0, &words[which], 1, shadow_words);
        d2r_ds1 map;
        CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
        surf sf;
        surf_init(&sf, 40, 4);
        long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, NULL);
        memset(exp, 0, sizeof exp);
        if (which == 0) {
            CHECK(n == 9);
            EXPECT(pat_floor_a, exp, 40, 0, 0);
        } else {
            CHECK(n == 1);
            EXPECT(pat_floor_b, exp, 40, 0, 0);
        }
        verify_surface(&sf.s, exp, "prop1_tiebreak");
        surf_free(&sf);
        d2r_ds1_free(&map);
        vec_free(&g);
    }
    d2r_dt1_free(&dt1);
    vec_free(&f);
    puts("map_compose: prop1 tie-break picks candidate[prop1 % count]");
}

/* ------------------------------------------------------------------ *
 * 3. y-stagger: cell (0,1) draws at (16,8)
 * ------------------------------------------------------------------ */

static void test_stagger(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    const uint32_t floor_words[2] = { word(0, 0, 0, 0), word(0, 1, 0, 0) };
    const uint32_t shadow_words[2] = { W_EMPTY, W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 2, 1, NULL, NULL, 0, floor_words, 1, shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
    CHECK(map.width == 2 && map.height == 1);

    surf sf;
    surf_init(&sf, 48, 16);
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, NULL);
    CHECK(n == 12); /* 9 (floor A at 0,0) + 3 (floor C at 16,8)         */

    uint8_t exp[48 * 16];
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 48, 0, 0);
    EXPECT(pat_floor_c, exp, 48, 16, 8);
    verify_surface(&sf.s, exp, "stagger");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: 2x1 y-stagger ((j-i)*16, (i+j)*8) exact placement");
}

/* ------------------------------------------------------------------ *
 * 4. wall tile: extent shift hangs the body above the cell anchor
 * ------------------------------------------------------------------ */

static void test_wall(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    const uint32_t wall_words[1] = { word(0, 0, 0, 0) };
    const uint32_t orient_words[1] = { 1 };
    const uint32_t floor_words[1] = { W_EMPTY };
    const uint32_t shadow_words[1] = { W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 1, 1, wall_words, orient_words, 1, floor_words, 1,
              shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_stats st;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 5);
    CHECK(st.tiles_drawn == 1 && st.misses == 2);
    CHECK(st.cells_considered == 4); /* floor+shadow+wall pass+roof pass */

    uint8_t exp[40 * 40];
    memset(exp, 0, sizeof exp);
    EXPECT(pat_wall, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "wall");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: wall extent shift (row 0 + row 32 from one tile)");
}

/* ------------------------------------------------------------------ *
 * 5. layer order floor < shadow < wall < roof with pixel conflicts
 * ------------------------------------------------------------------ */

static void build_layer_map(vec *g) {
    /* 1x1: floor A + shadow + wall (orient 1) + roof layer (orient 15) */
    const uint32_t wall_words[2] = { word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t orient_words[2] = { 1, 15 };
    const uint32_t floor_words[1] = { word(0, 0, 0, 0) };
    const uint32_t shadow_words[1] = { word(0, 0, 0, 0) };
    g->buf = NULL; g->len = g->cap = 0;
    build_ds1(g, 1, 1, wall_words, orient_words, 2, floor_words, 1,
              shadow_words);
}

static void test_layer_order(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    vec g;
    build_layer_map(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
    CHECK(map.wall_count == 2);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_stats st;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, &st);
    /* writes: floor 9 + shadow 1 + wall 5 + roof 1                     */
    CHECK(n == 16);
    CHECK(st.tiles_drawn == 4 && st.misses == 0);
    CHECK(st.cells_considered == 6); /* f+s + (W1,W2)x(wall,roof passes) */

    /* conflicts: (4,0) floor 13 <- wall 53 <- roof 90; (2,1) floor 23
     * <- shadow 70                                                    */
    uint8_t exp[40 * 40];
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    EXPECT(pat_shadow, exp, 40, 0, 0);
    EXPECT(pat_wall, exp, 40, 0, 0);
    EXPECT(pat_roof, exp, 40, 0, 0);
    exp[0 * 40 + 4] = 0x90; /* roof wins over wall 53 and floor 13      */
    exp[1 * 40 + 2] = 0x70; /* shadow wins over floor 23                */
    verify_surface(&sf.s, exp, "layer_order");
    CHECK(sf.buf[0 * 40 + 0] == 0x51 && sf.buf[0 * 40 + 2] == 0x11);

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: layer order floor<shadow<wall<roof (conflict pixels)");
}

/* ------------------------------------------------------------------ *
 * 6. hidden bit (word bit 31) skips that layer instance
 * ------------------------------------------------------------------ */

static void test_hidden(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    /* wall layer hidden, floor+shadow+roof visible                     */
    const uint32_t wall_words[2] = { word(0, 0, 0, 1), word(0, 0, 0, 0) };
    const uint32_t orient_words[2] = { 1, 15 };
    const uint32_t floor_words[1] = { word(0, 0, 0, 0) };
    const uint32_t shadow_words[1] = { word(0, 0, 0, 0) };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 1, 1, wall_words, orient_words, 2, floor_words, 1,
              shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_stats st;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 11); /* 9 floor + 1 shadow + 1 roof (wall's 5 skipped)   */
    CHECK(st.hidden_skipped == 1 && st.tiles_drawn == 3);
    uint8_t exp[40 * 40];
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    EXPECT(pat_shadow, exp, 40, 0, 0);
    EXPECT(pat_roof, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "hidden_wall");

    /* draw_hidden=1 restores the wall                                  */
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.draw_hidden = 1;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, &st);
    CHECK(n == 16 && st.hidden_skipped == 0);
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    EXPECT(pat_shadow, exp, 40, 0, 0);
    EXPECT(pat_wall, exp, 40, 0, 0);
    EXPECT(pat_roof, exp, 40, 0, 0);
    exp[0 * 40 + 4] = 0x90;
    exp[1 * 40 + 2] = 0x70;
    verify_surface(&sf.s, exp, "hidden_wall_drawn");

    /* hidden floor: wall survives, floor pattern gone                  */
    const uint32_t fh_floor[1] = { word(0, 0, 0, 1) };
    const uint32_t fh_wall[1] = { word(0, 0, 0, 0) };
    const uint32_t fh_orient[1] = { 1 };
    const uint32_t fh_shadow[1] = { W_EMPTY };
    vec g2;
    g2.buf = NULL; g2.len = g2.cap = 0;
    build_ds1(&g2, 1, 1, fh_wall, fh_orient, 1, fh_floor, 1, fh_shadow);
    d2r_ds1 map2;
    CHECK(d2r_ds1_parse(&map2, g2.buf, g2.len) == D2R_DS1_OK);
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map2, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 5 && st.hidden_skipped == 1);
    memset(exp, 0, sizeof exp);
    EXPECT(pat_wall, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "hidden_floor");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_ds1_free(&map2);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    vec_free(&g2);
    puts("map_compose: hidden bit skips the layer instance (+draw_hidden)");
}

/* ------------------------------------------------------------------ *
 * 7. class + stream masks
 * ------------------------------------------------------------------ */

static void test_masks(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    vec g;
    build_layer_map(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    uint8_t exp[40 * 40];
    d2r_map_compose_opts o;
    long n;

    /* floors only                                                      */
    d2r_map_compose_opts_init(&o);
    o.classes = D2R_MAP_CLASS_FLOOR;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 9);
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "classes_floor");

    /* everything except floors                                         */
    d2r_map_compose_opts_init(&o);
    o.classes = D2R_MAP_CLASS_SHADOW | D2R_MAP_CLASS_WALL | D2R_MAP_CLASS_ROOF;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 7);
    memset(exp, 0, sizeof exp);
    EXPECT(pat_shadow, exp, 40, 0, 0);
    EXPECT(pat_wall, exp, 40, 0, 0);
    EXPECT(pat_roof, exp, 40, 0, 0);
    exp[0 * 40 + 4] = 0x90; /* roof over wall at (4,0)                  */
    verify_surface(&sf.s, exp, "classes_no_floor");

    /* classes = 0 means all: identical to the NULL-opts compose        */
    surf sf2;
    surf_init(&sf2, 40, 40);
    d2r_map_compose_opts_init(&o);
    o.classes = 0;
    CHECK(d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, NULL) ==
          d2r_map_compose(&map, &dt1, &sf2.s, sf2.bytes, NULL, NULL));
    CHECK(memcmp(sf.buf, sf2.buf, sf.bytes) == 0);
    surf_free(&sf2);

    /* stream masks: two floor layers, draw only the second             */
    const uint32_t wall_words[1] = { word(0, 0, 0, 0) };
    const uint32_t orient_words[1] = { 1 };
    const uint32_t floor_words[2] = { word(0, 0, 0, 0), word(0, 1, 0, 0) };
    const uint32_t shadow_words[1] = { W_EMPTY };
    vec g2;
    g2.buf = NULL; g2.len = g2.cap = 0;
    build_ds1(&g2, 1, 1, wall_words, orient_words, 1, floor_words, 2,
              shadow_words);
    d2r_ds1 map2;
    CHECK(d2r_ds1_parse(&map2, g2.buf, g2.len) == D2R_DS1_OK);
    CHECK(map2.floor_count == 2);

    d2r_map_compose_opts_init(&o);
    o.floor_mask = 1u << 1;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map2, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 8); /* floor C 3 + wall 5                                */
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_c, exp, 40, 0, 0);
    EXPECT(pat_wall, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "floor_mask_2");

    d2r_map_compose_opts_init(&o);
    o.floor_mask = 1u << 0;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map2, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 14); /* floor A 9 + wall 5                               */
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    EXPECT(pat_wall, exp, 40, 0, 0);
    verify_surface(&sf.s, exp, "floor_mask_1");

    /* wall mask: only the second wall layer (the orient-15 roof)       */
    const uint32_t w2_words[2] = { word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t w2_orient[2] = { 1, 15 };
    const uint32_t w2_floor[1] = { word(0, 0, 0, 0) };
    const uint32_t w2_shadow[1] = { W_EMPTY };
    vec g3;
    g3.buf = NULL; g3.len = g3.cap = 0;
    build_ds1(&g3, 1, 1, w2_words, w2_orient, 2, w2_floor, 1, w2_shadow);
    d2r_ds1 map3;
    CHECK(d2r_ds1_parse(&map3, g3.buf, g3.len) == D2R_DS1_OK);
    d2r_map_compose_opts_init(&o);
    o.wall_mask = 1u << 1;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map3, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 10); /* floor 9 + roof 1, orient-1 wall stream excluded  */
    memset(exp, 0, sizeof exp);
    EXPECT(pat_floor_a, exp, 40, 0, 0);
    EXPECT(pat_roof, exp, 40, 0, 0);
    exp[0 * 40 + 4] = 0x90; /* roof over floor 13                       */
    verify_surface(&sf.s, exp, "wall_mask_roof_only");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_ds1_free(&map2);
    d2r_ds1_free(&map3);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    vec_free(&g2);
    vec_free(&g3);
    puts("map_compose: class + stream masks (0 = all convention)");
}

/* ------------------------------------------------------------------ *
 * 8. missing-tile fallback: SKIP vs FILL
 * ------------------------------------------------------------------ */

static void test_miss_policies(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    const uint32_t wall_words[1] = { word(0, 0, 0, 0) };
    const uint32_t orient_words[1] = { 1 };
    const uint32_t floor_words[1] = { W_EMPTY };
    const uint32_t shadow_words[1] = { W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 1, 1, wall_words, orient_words, 1, floor_words, 1,
              shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_stats st;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 5 && st.misses == 2 && st.fills == 0);

    /* FILL paints the 32x32 cell rect; later wall pixels overwrite     */
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.miss = D2R_MAP_MISS_FILL;
    o.fill_index = 0x7F;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, &st);
    /* floor AND shadow passes both miss on the cell: the rect is painted
     * twice (same bytes, each write counted) + wall 5                */
    CHECK(n == 2 * 1024 + 5);
    CHECK(st.misses == 2 && st.fills == 2);
    for (uint32_t y = 0; y < 32; y++)
        for (uint32_t x = 0; x < 32; x++) {
            uint8_t want = 0x7F;
            if (y == 0 && (x == 0 || x == 1 || x == 4))
                want = sf.buf[x]; /* wall wins over the fill            */
            CHECK(sf.buf[(size_t)y * 40 + x] == want);
        }
    CHECK(sf.buf[0] == 0x51 && sf.buf[1] == 0x52 && sf.buf[4] == 0x53);
    CHECK(sf.buf[2] == 0x7F && sf.buf[3] == 0x7F);
    CHECK(sf.buf[32 * 40 + 4] == 0x61 && sf.buf[32 * 40 + 5] == 0x62);
    for (uint32_t y = 0; y < 40; y++)
        for (uint32_t x = 32; x < 40; x++)
            CHECK(sf.buf[(size_t)y * 40 + x] == 0);

    /* fill_index 0 = DT1-transparent: FILL counts but writes nothing   */
    d2r_map_compose_opts_init(&o);
    o.miss = D2R_MAP_MISS_FILL;
    o.fill_index = 0;
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, &st);
    CHECK(n == 5 && st.fills == 2);
    CHECK(sf.buf[2] == 0 && sf.buf[31 * 40 + 31] == 0);

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: miss policies skip/fill (fill respects draws)");
}

/* ------------------------------------------------------------------ *
 * 9. sub-region compose == full compose then crop (3x3, wall overhang)
 * ------------------------------------------------------------------ */

static void test_region_equivalence(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    /* 3x3: floor A + orient-1 wall on every cell, shadow missing       */
    const uint32_t floor_words[9] = {
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
    };
    const uint32_t wall_words[9] = {
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
        word(0, 0, 0, 0), word(0, 0, 0, 0), word(0, 0, 0, 0),
    };
    const uint32_t orient_words[9] = { 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    const uint32_t shadow_words[9] = { W_EMPTY, W_EMPTY, W_EMPTY, W_EMPTY,
                                       W_EMPTY, W_EMPTY, W_EMPTY, W_EMPTY,
                                       W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 3, 3, wall_words, orient_words, 1, floor_words, 1,
              shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    /* full map: px in [-32,32] -> view x -48; py to 32 + wall B row 32 */
    const int32_t fx = -48, fy = 0;
    const uint32_t fw = 112, fh = 80;
    surf full;
    surf_init(&full, fw, fh);
    d2r_map_compose_opts vo;
    d2r_map_compose_opts_init(&vo);
    vo.view_x = fx;
    vo.view_y = fy;
    long n = d2r_map_compose(&map, &dt1, &full.s, full.bytes, &vo, NULL);
    CHECK(n == 9 * 14); /* 9 cells x (floor 9 + wall 5)                 */

    /* hand expectation: every cell (i,j) at ((j-i)*16+48, (i+j)*8)     */
    uint8_t fexp[112 * 80];
    memset(fexp, 0, sizeof fexp);
    for (uint32_t i = 0; i < 3; i++)
        for (uint32_t j = 0; j < 3; j++) {
            int32_t ax = (int32_t)(j - i) * 16 - fx;
            int32_t ay = (int32_t)(i + j) * 8 - fy;
            EXPECT(pat_floor_a, fexp, fw, ax, ay);
            EXPECT(pat_wall, fexp, fw, ax, ay);
        }
    verify_surface(&full.s, fexp, "region_full");
    /* the overhang pixel: cell (0,2)'s wall B block; map pixel (36,48)
     * -> dst x 36+48, i.e. surface (84,48)                            */
    CHECK(full.buf[(size_t)48 * fw + 84] == 0x61 &&
          full.buf[(size_t)48 * fw + 85] == 0x62);

    /* crops must equal the full compose cropped to the same window     */
    const struct { int32_t x, y; uint32_t w, h; } views[] = {
        { -48, 0, 112, 80 },  /* identity window                       */
        { -32, 8, 64, 48 },   /* interior                              */
        { 32, 40, 32, 16 },   /* wall B of cell (0,2), anchor above    */
        { -100, -50, 300, 200 }, /* superset, mostly outside           */
    };
    for (size_t v = 0; v < sizeof views / sizeof views[0]; v++) {
        surf crop;
        surf_init(&crop, views[v].w, views[v].h);
        d2r_map_compose_opts co;
        d2r_map_compose_opts_init(&co);
        co.view_x = views[v].x;
        co.view_y = views[v].y;
        long cn = d2r_map_compose(&map, &dt1, &crop.s, crop.bytes, &co, NULL);
        (void)cn;
        for (uint32_t y = 0; y < views[v].h; y++) {
            int64_t sy = (int64_t)views[v].y + (int64_t)y - fy;
            for (uint32_t x = 0; x < views[v].w; x++) {
                int64_t sx = (int64_t)views[v].x + (int64_t)x - fx;
                uint8_t want = 0;
                if (sx >= 0 && sy >= 0 && sx < (int64_t)fw &&
                    sy < (int64_t)fh)
                    want = fexp[(size_t)sy * fw + (size_t)sx];
                CHECK(crop.buf[(size_t)y * crop.s.pitch + x] == want);
            }
        }
        surf_free(&crop);
    }

    surf_free(&full);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: region == full-then-crop over 4 windows (overhang)");
}

/* ------------------------------------------------------------------ *
 * 10. determinism + idempotence
 * ------------------------------------------------------------------ */

static void test_determinism(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    vec g;
    build_layer_map(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf a, b;
    surf_init(&a, 40, 40);
    surf_init(&b, 40, 40);
    CHECK(d2r_map_compose(&map, &dt1, &a.s, a.bytes, NULL, NULL) == 16);
    CHECK(d2r_map_compose(&map, &dt1, &b.s, b.bytes, NULL, NULL) == 16);
    CHECK(memcmp(a.buf, b.buf, a.bytes) == 0);

    /* idempotence: recomposing into an already-composed surface is a
     * no-op (opaque indices overwrite, transparent never written)     */
    surf c;
    surf_init(&c, 40, 40);
    CHECK(d2r_map_compose(&map, &dt1, &c.s, c.bytes, NULL, NULL) == 16);
    uint8_t *snap = (uint8_t *)malloc(c.bytes);
    memcpy(snap, c.buf, c.bytes);
    CHECK(d2r_map_compose(&map, &dt1, &c.s, c.bytes, NULL, NULL) == 16);
    CHECK(memcmp(c.buf, snap, c.bytes) == 0);
    /* an untouched (transparent) pixel keeps its prior byte           */
    CHECK(c.buf[39 * 40 + 39] == 0);
    free(snap);

    surf_free(&a);
    surf_free(&b);
    surf_free(&c);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: deterministic + idempotent (double compose)");
}

/* ------------------------------------------------------------------ *
 * 11. per-class y offsets
 * ------------------------------------------------------------------ */

static void test_offsets(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    vec g;
    build_layer_map(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.floor_y_offset = 1;
    o.shadow_y_offset = 0;
    o.wall_y_offset = 4;
    o.roof_y_offset = -3; /* roof row 0 -> row -3: clipped away         */
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 15); /* floor 9 + shadow 1 + wall 5 + roof 0             */

    uint8_t exp[40 * 40];
    memset(exp, 0, sizeof exp);
    /* floor shifted +1                                                 */
    exp[1 * 40 + 2] = 0x11; exp[1 * 40 + 3] = 0x12; exp[1 * 40 + 4] = 0x13;
    exp[2 * 40 + 0] = 0x21; exp[2 * 40 + 1] = 0x22; exp[2 * 40 + 2] = 0x23;
    exp[3 * 40 + 29] = 0x31; exp[3 * 40 + 30] = 0x32; exp[3 * 40 + 31] = 0x33;
    /* shadow unmoved: overwrites the shifted floor 0x11 at (2,1)       */
    exp[1 * 40 + 2] = 0x70;
    /* wall shifted +4                                                  */
    exp[4 * 40 + 0] = 0x51; exp[4 * 40 + 1] = 0x52; exp[4 * 40 + 4] = 0x53;
    exp[36 * 40 + 4] = 0x61; exp[36 * 40 + 5] = 0x62;
    verify_surface(&sf.s, exp, "offsets");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: per-class y offsets (roof clipped when negative)");
}

/* ------------------------------------------------------------------ *
 * 12. flip mirror (caller policy; DS1/DT1 carry no flip bit)
 * ------------------------------------------------------------------ */

static void test_flip(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    const uint32_t floor_words[1] = { word(0, 0, 0, 0) };
    const uint32_t shadow_words[1] = { W_EMPTY };
    vec g;
    g.buf = NULL; g.len = g.cap = 0;
    build_ds1(&g, 1, 1, NULL, NULL, 0, floor_words, 1, shadow_words);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 8);
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.flip = 1;
    long n = d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, &o, NULL);
    CHECK(n == 9);
    uint8_t exp[40 * 8];
    memset(exp, 0, sizeof exp);
    /* local x -> 31 - x inside the block cell                          */
    exp[0 * 40 + 29] = 0x11; exp[0 * 40 + 28] = 0x12; exp[0 * 40 + 27] = 0x13;
    exp[1 * 40 + 31] = 0x21; exp[1 * 40 + 30] = 0x22; exp[1 * 40 + 29] = 0x23;
    exp[2 * 40 + 2] = 0x31; exp[2 * 40 + 1] = 0x32; exp[2 * 40 + 0] = 0x33;
    verify_surface(&sf.s, exp, "flip");

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    puts("map_compose: flip mirrors pixels inside the 32px cell");
}

/* ------------------------------------------------------------------ *
 * 13. multi tile-set lookup
 * ------------------------------------------------------------------ */

static void test_multi_set(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);

    /* a second set carrying one more (0,0,0) floor candidate           */
    vec f2 = { 0, 0, 0 };
    build_dt1(&f2, &k_tiles[4], 1);
    d2r_dt1 dt1b;
    CHECK(d2r_dt1_parse(&dt1b, f2.buf, f2.len) == D2R_DT1_OK);

    /* candidates for (0,0,0): A, B (set 1), B (set 2) -> 3 candidates  */
    const uint32_t words[4] = { word(0, 0, 0, 0), word(1, 0, 0, 0),
                                word(2, 0, 0, 0), word(3, 0, 0, 0) };
    const uint32_t shadow_words[1] = { W_EMPTY };
    for (int which = 0; which < 4; which++) {
        vec g;
        g.buf = NULL; g.len = g.cap = 0;
        build_ds1(&g, 1, 1, NULL, NULL, 0, &words[which], 1, shadow_words);
        d2r_ds1 map;
        CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
        surf sf;
        surf_init(&sf, 40, 4);
        const d2r_dt1 *sets[2] = { &dt1, &dt1b };
        long n = d2r_map_compose_multi(&map, sets, 2, &sf.s, sf.bytes,
                                       NULL, NULL);
        if (which == 0 || which == 3) {
            /* prop1 0 and 3 (3 % 3 = 0) both land on floor A        */
            CHECK(n == 9); /* A */
            CHECK(sf.buf[2] == 0x11 && sf.buf[7] == 0);
        } else {
            CHECK(n == 1); /* B (whichever duplicate) */
            CHECK(sf.buf[7] == 0xEE && sf.buf[2] == 0);
        }
        surf_free(&sf);
        d2r_ds1_free(&map);
        vec_free(&g);
    }
    d2r_dt1_free(&dt1);
    d2r_dt1_free(&dt1b);
    vec_free(&f);
    vec_free(&f2);
    puts("map_compose: multi-set candidates concatenate in set order");
}

/* ------------------------------------------------------------------ *
 * 14. validation, hostile structs, errstr, opts defaults
 * ------------------------------------------------------------------ */

static void test_errors(void) {
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    vec g;
    build_layer_map(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);

    surf sf;
    surf_init(&sf, 40, 40);
    d2r_map_compose_stats st;

    CHECK(d2r_map_compose(NULL, &dt1, &sf.s, sf.bytes, NULL, NULL) ==
          -D2R_MAP_COMPOSE_ERR_ARG);
    CHECK(d2r_map_compose(&map, &dt1, NULL, 0, NULL, NULL) ==
          -D2R_MAP_COMPOSE_ERR_ARG);
    CHECK(d2r_map_compose_multi(&map, NULL, 2, &sf.s, sf.bytes, NULL,
                                NULL) == -D2R_MAP_COMPOSE_ERR_ARG);

    sf.s.pitch = 39;
    CHECK(d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, NULL) ==
          -D2R_MAP_COMPOSE_ERR_PITCH);
    sf.s.pitch = 40;
    CHECK(d2r_map_compose(&map, &dt1, &sf.s, sf.bytes - 1, NULL, NULL) ==
          -D2R_MAP_COMPOSE_ERR_BOUNDS);
    CHECK(d2r_map_compose(&map, &dt1, &sf.s, sf.bytes, NULL, NULL) == 16);

    /* empty surfaces succeed writing nothing (indices may be NULL)     */
    d2r_surface empty;
    empty.w = 0;
    empty.h = 0;
    empty.pitch = 0;
    empty.indices = NULL;
    CHECK(d2r_map_compose(&map, &dt1, &empty, 0, NULL, NULL) == 0);
    empty.w = 10;
    empty.h = 0;
    empty.pitch = 10; /* pitch is validated before the empty short-cut  */
    CHECK(d2r_map_compose(&map, &dt1, &empty, 0, NULL, NULL) == 0);

    /* span overflow: lying dims with a real pointer; the span check
     * fires before any pixel access                                   */
    d2r_surface huge;
    huge.w = 2;
    huge.h = 0xFFFFFFFFu;
    huge.pitch = 0xFFFFFFFFu;
    huge.indices = sf.buf;
    CHECK(d2r_map_compose(&map, &dt1, &huge, sf.bytes, NULL, NULL) ==
          -D2R_MAP_COMPOSE_ERR_OVERFLOW);

    /* hostile hand-built structs: NULL grids/tiles never crash         */
    d2r_ds1 hostile;
    memset(&hostile, 0, sizeof hostile);
    hostile.width = 1;
    hostile.height = 1;
    hostile.wall_count = 1;
    hostile.floor_count = 1;
    long n = d2r_map_compose(&hostile, &dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 0);
    CHECK(st.cells_considered == 0 && st.tiles_drawn == 0 &&
          st.misses == 0 && st.hidden_skipped == 0);

    d2r_dt1 hostile_dt1;
    memset(&hostile_dt1, 0, sizeof hostile_dt1);
    hostile_dt1.tile_count = 1; /* tiles NULL: every lookup misses      */
    const uint32_t fw1[1] = { word(0, 0, 0, 0) };
    const uint32_t sw1[1] = { W_EMPTY };
    vec g2;
    g2.buf = NULL; g2.len = g2.cap = 0;
    build_ds1(&g2, 1, 1, NULL, NULL, 0, fw1, 1, sw1);
    d2r_ds1 map2;
    CHECK(d2r_ds1_parse(&map2, g2.buf, g2.len) == D2R_DS1_OK);
    memset(sf.buf, 0, sf.bytes);
    n = d2r_map_compose(&map2, &hostile_dt1, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 0 && st.misses == 2 && st.tiles_drawn == 0);

    /* zero tile sets: every cell misses                                */
    n = d2r_map_compose_multi(&map2, NULL, 0, &sf.s, sf.bytes, NULL, &st);
    CHECK(n == 0 && st.misses == 2);

    /* errstr + house codes                                             */
    CHECK(d2r_map_compose_errstr(0) != NULL);
    CHECK(strcmp(d2r_map_compose_errstr(D2R_MAP_COMPOSE_ERR_BOUNDS),
                 "surface bytes too short") == 0);
    CHECK(strcmp(d2r_map_compose_errstr(-D2R_TILE_BLIT_ERR_FORMAT),
                 "malformed tile graphics data") == 0);
    CHECK(strcmp(d2r_map_compose_errstr(-99), "unknown error") == 0);

    /* opts_init: zeroed opts == defaults == explicit init              */
    d2r_map_compose_opts def;
    d2r_map_compose_opts_init(&def);
    CHECK(def.classes == 0 && def.floor_mask == 0 && def.wall_mask == 0);
    CHECK(def.miss == D2R_MAP_MISS_SKIP && def.flip == 0 &&
          def.draw_hidden == 0 && def.fill_index == 0);
    CHECK(def.view_x == 0 && def.view_y == 0);
    CHECK(def.floor_y_offset == 0 && def.shadow_y_offset == 0 &&
          def.wall_y_offset == 0 && def.roof_y_offset == 0);

    surf_free(&sf);
    d2r_ds1_free(&map);
    d2r_ds1_free(&map2);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    vec_free(&g2);
    puts("map_compose: validation, hostile structs, errstr, opts defaults");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke (opt-in; build/glm2-asset-sweep staging, READ-ONLY)
 *   map_compose_test REAL MAP.DS1 TILES.DT1...
 * Composes the whole preset and prints dims/stats + an FNV-1a over the
 * composed surface (twice: determinism). Hashes only — no game bytes.
 * ------------------------------------------------------------------ */

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s REAL MAP.DS1 TILES.DT1...\n", argv[0]);
        return 2;
    }
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    d2r_ds1 map;
    int rc = d2r_ds1_from_file(&map, argv[2], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[2], d2r_ds1_errstr(rc));
        return 1;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[2],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);

    uint32_t nsets = (uint32_t)(argc - 3);
    if (nsets > 16) nsets = 16; /* smoke budget: first 16 tile sets      */
    d2r_dt1 parsed[16];
    const d2r_dt1 *sets[16];
    uint8_t *set_bytes[16];
    size_t set_lens[16];
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[3 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[3 + s],
                    d2r_dt1_errstr(rc));
            return 1;
        }
        sets[s] = &parsed[s];
        printf("  dt1 %s: %zu B, %u tiles\n", argv[3 + s], set_lens[s],
               parsed[s].tile_count);
    }

    /* whole-map window: px in [-(h-1)*16, (w-1)*16], walls hang above  */
    int64_t min_px = -(int64_t)(map.height - 1) * 16 - 32;
    uint64_t w_px64 = (uint64_t)(map.width + map.height - 1) * 16 + 64;
    uint64_t h_px64 = (uint64_t)(map.width + map.height - 1) * 8 + 192;
    if (w_px64 * h_px64 > 64u << 20) {
        printf("smoke: %ux%u surface exceeds the 64 MiB smoke budget, "
               "composing a 128x128 view instead\n", (unsigned)w_px64,
               (unsigned)h_px64);
        w_px64 = 128;
        h_px64 = 128;
        min_px = -32;
    }
    uint32_t w_px = (uint32_t)w_px64, h_px = (uint32_t)h_px64;
    uint8_t *buf = (uint8_t *)calloc(1, (size_t)w_px * h_px);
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
    long n = d2r_map_compose_multi(&map, sets, nsets, &s,
                                   (size_t)w_px * h_px, &o, &st);
    uint32_t h1 = fnv1a(buf, (size_t)w_px * h_px);
    long n2 = d2r_map_compose_multi(&map, sets, nsets, &s,
                                    (size_t)w_px * h_px, &o, &st);
    uint32_t h2 = fnv1a(buf, (size_t)w_px * h_px);
    printf("smoke compose: %ux%u at view (%d,%d): %ld px written, "
           "drawn=%u miss=%u hidden=%u\n", w_px, h_px, o.view_x, o.view_y,
           n, st.tiles_drawn, st.misses, st.hidden_skipped);
    printf("smoke determinism: %s fnv1a=%08x\n",
           n == n2 && h1 == h2 ? "OK" : "MISMATCH", h1);
    int bad = !(n == n2 && h1 == h2);

    free(buf);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("map_compose smoke: %s\n", bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_exact_bytes();
    test_prop1_tiebreak();
    test_stagger();
    test_wall();
    test_layer_order();
    test_hidden();
    test_masks();
    test_miss_policies();
    test_region_equivalence();
    test_determinism();
    test_offsets();
    test_flip();
    test_multi_set();
    test_errors();
    printf("runtime map_compose: PASS (%d checks)\n", g_checks);
    return 0;
}
