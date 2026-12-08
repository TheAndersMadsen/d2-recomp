/* pl2_shade_blit_test.c — REAL PL2 shade tables (light levels) over the
 * composed town surface, verified per-pixel against direct table lookups
 * (tests/glm_wave2/pl2_shade_blit_test.c).
 *
 * Wave-44 lane-test convention (docs/fleet/outbox/glm2-town-palette-check.md):
 * this test is NOT under the `make runtime` per-module wildcard. Build & run
 * directly with the full render-pipeline link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/pl2_shade_blit_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
 *   ./out                      # authored tier (deterministic, no game bytes)
 *
 * Real-asset tier (explicit, READ-ONLY staging; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat|-> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1>
 *
 * WHAT IS PROVEN (stated, then asserted — no wishful semantics):
 *  - The PL2 light-level group (32 x 256-byte LUTs at 0x400) is the shade
 *    table family: shading is a pure pointwise index map
 *        shaded_index = light_lut[level][src_index],
 *    and folding it into a palette (pal_shaded.c[j] = base.c[lut[j]])
 *    commutes with blit-then-apply: d2r_palette_apply(pal_shaded, src)
 *    == d2r_palette_apply(base, shade_blit(src)) byte-for-byte. Asserted
 *    exhaustively on both the authored town and the real composed town.
 *  - NORMAL blend (total LUT): every source byte maps through the LUT,
 *    including index 0 — exactly the d2r_palette_apply contract; there is
 *    no transparency in a normal shade blit. Labeled as such.
 *  - TRANSPARENT blend (sprite-draw policy): src==0 leaves the destination
 *    byte untouched (the compose/tile_blit "index 0 is never written"
 *    contract applied at blit time); every other byte maps. Labeled.
 *  - INDEXED PL2 BLENDS (25/50/75): out = blend_table[src*256 + dst] from
 *    the real 256x256 tables at 0x03500/0x13500/0x23500, in both policies
 *    (total: every pixel blended; skip0: source-0 pixels keep the
 *    background — the sprite_over_map convention). The row=source /
 *    column=background operand order is the documented d2pal.h layout and
 *    is verified against the RAW file bytes with independent offsets; we
 *    do NOT claim binary-grade proof that the original engine passes its
 *    operands in this order (binary-side question, GFX_FORMATS.md).
 *  - Byte-truth of the real ACT1 Pal.PL2 asserted at runtime (facts
 *    probed from the real file, then pinned as regression guards): 32
 *    light LUTs all distinct; LUT 31 == identity (full bright); LUT k
 *    maps index 0 -> 0 for every k; aggregate mapped (R+G+B) luminance
 *    strictly increases with k (0 = darkest, 31 = full bright); the
 *    blend tables' diagonal (src == dst) is the identity for 25/50/75.
 *    Per-entry luminance monotonicity is NOT asserted: the real ramps
 *    carry 18 per-entry violations across k (nearest-index artifacts) —
 *    the honest statement is aggregate, not per-entry.
 *  - Acceptance metric (mission): per-pixel shaded output == direct
 *    table lookup for >= 128 probe pixels across >= 5 light levels.
 *    Implementation: EVERY pixel of the real composed town surface is
 *    probed (1,564,288 index comparisons + 1,564,288 RGB comparisons
 *    per level), across 8 levels — far above the bar; the printed probe
 *    count is the formal metric.
 *
 * Cross-lane pins reused (not re-derived): composed index surface FNV
 * a700482d == MAP_COMPOSE.md / town_palette; full-bright RGB FNV
 * db0743e9 and PPM file FNV fd31c706 == town_palette (LUT 31 is the
 * identity, so the level-31 frame must equal their plain-apply frame
 * byte-for-byte — asserted, not assumed).
 *
 * Pins marked 0 in the PIN table are discovery values: check_pin prints
 * them on the first run; once filled they are enforced every run (the
 * table below was filled from run-001 output and is enforced by the
 * run-002/run-003/gcc-vs-clang reruns).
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
 * map_compose_test / town_palette_check_test conventions; standalone
 * translation unit, encoders copied verbatim from town_palette_check)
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

/* Pin discovery/enforcement: a 0 pin prints on this run and gets filled
 * into the table below; a nonzero pin is enforced. */
static void check_pin(uint32_t fnv, uint32_t pin, const char *name) {
    if (pin == 0u) {
        printf("  pin-discovery %s = %08x\n", name, fnv);
        return;
    }
    CHECK(fnv == pin);
}

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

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

/* ------------------------------------------------------------------ *
 * Fixture tile patterns (hand-derived in map_compose_test from the
 * RLE; identical 6-tile set as town_palette_check)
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
 * Authored 2x2 town (town_palette_check geometry): 112x64 at view
 * (-32,0), 16 draws, 50 px written, index 0 never written.
 * ------------------------------------------------------------------ */

#define TOWN_W 112u
#define TOWN_H 64u
#define TOWN_NPX ((size_t)TOWN_W * TOWN_H)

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
    const uint32_t floor_words[4] = { word(0, 0, 0, 0), word(0, 1, 0, 0),
                                      word(1, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t shadow_words[4] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                       word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t wall_words[8] = { word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0),
                                     word(0, 0, 0, 0), word(0, 0, 0, 0) };
    const uint32_t orient_words[8] = { 1, 1, 1, 1, 15, 15, 15, 15 };
    g->buf = NULL;
    g->len = g->cap = 0;
    build_ds1(g, 2, 2, wall_words, orient_words, 2, floor_words, 1,
              shadow_words);
}

/* Compose the authored town into sf (bytes pre-cleared); returns the
 * compose write count. */
static long compose_town(surf *sf) {
    vec g;
    build_town_ds1(&g);
    d2r_ds1 map;
    CHECK(d2r_ds1_parse(&map, g.buf, g.len) == D2R_DS1_OK);
    d2r_dt1 dt1;
    vec f;
    parse_fixture_dt1(&dt1, &f);
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = -32;
    o.view_y = 0;
    long n = d2r_map_compose(&map, &dt1, &sf->s, sf->bytes, &o, NULL);
    d2r_ds1_free(&map);
    d2r_dt1_free(&dt1);
    vec_free(&f);
    vec_free(&g);
    return n;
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

/* ------------------------------------------------------------------ *
 * Authored 443,175-byte PL2 fixture (modern exact size): authored
 * base palette; light-level LUTs shaped like the real file (31 ==
 * identity, 0 == all-black, index 0 fixed); blend tables with the
 * real diagonal-identity property, defined by closed formulas so the
 * blit oracle is independent of the table bytes.
 * ------------------------------------------------------------------ */

#define PL2_OFF_BLEND25 0x03500u
#define PL2_OFF_BLEND50 0x13500u
#define PL2_OFF_BLEND75 0x23500u

static uint8_t *authored_pl2(void) {
    uint8_t *b = (uint8_t *)calloc(1, D2R_PL2_SIZE);
    for (uint32_t i = 0; i < 256; i++) { /* base palette, R,G,B,00    */
        b[i * 4 + 0] = (uint8_t)(i * 7u + 13u);
        b[i * 4 + 1] = (uint8_t)(255u - i);
        b[i * 4 + 2] = (uint8_t)(i ^ 0x5Au);
        b[i * 4 + 3] = 0;
    }
    for (uint32_t k = 0; k < 32; k++) { /* light levels at 0x400      */
        uint8_t *lut = b + 0x400u + k * 256u;
        for (uint32_t i = 0; i < 256; i++)
            lut[i] = (uint8_t)((i * k) / 31u); /* 31=identity, 0=black */
    }
    for (uint32_t s = 0; s < 256; s++) /* blends; diagonal identity  */
        for (uint32_t d = 0; d < 256; d++) {
            b[PL2_OFF_BLEND25 + s * 256u + d] = (uint8_t)((s + 3u * d) / 4u);
            b[PL2_OFF_BLEND50 + s * 256u + d] = (uint8_t)((s + d) / 2u);
            b[PL2_OFF_BLEND75 + s * 256u + d] = (uint8_t)((3u * s + d) / 4u);
        }
    return b;
}

/* ------------------------------------------------------------------ *
 * The lane's blit implementations (whole-surface; the D2 light model
 * applies to the whole frame). Promotion into runtime/ = PROPOSAL.
 * ------------------------------------------------------------------ */

/* NORMAL (total LUT): every source byte maps, index 0 included — the
 * d2r_palette_apply contract. There is NO transparency here. */
static long shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                              const uint8_t *lut) {
    for (size_t i = 0; i < n; i++) dst[i] = lut[src[i]];
    return (long)n;
}

/* TRANSPARENT (sprite-draw policy): src==0 leaves the destination byte
 * untouched; every other byte maps through the LUT. */
static long shade_blit_transparent(uint8_t *dst, const uint8_t *src,
                                   size_t n, const uint8_t *lut) {
    long w = 0;
    for (size_t i = 0; i < n; i++) {
        if (src[i] == 0) continue;
        dst[i] = lut[src[i]];
        w++;
    }
    return w;
}

/* INDEXED PL2 blend, TOTAL policy: out = table[src*256 + dst] for every
 * pixel (the raw 2D table contract — writes over source-0 pixels too). */
static long blend_blit_total(uint8_t *dst, const uint8_t *src, size_t n,
                             const uint8_t *table) {
    for (size_t i = 0; i < n; i++)
        dst[i] = table[(size_t)src[i] * 256u + dst[i]];
    return (long)n;
}

/* INDEXED PL2 blend, SKIP0 policy: source-0 pixels keep the background
 * (the sprite_over_map sprite-draw convention); the rest blends. */
static long blend_blit_skip0(uint8_t *dst, const uint8_t *src, size_t n,
                             const uint8_t *table) {
    long w = 0;
    for (size_t i = 0; i < n; i++) {
        if (src[i] == 0) continue;
        dst[i] = table[(size_t)src[i] * 256u + dst[i]];
        w++;
    }
    return w;
}

/* Fold a shade LUT into a palette: out.c[j] = base.c[lut[j]]. */
static void shade_palette(d2r_palette *out, const d2r_palette *base,
                          const uint8_t *lut) {
    for (uint32_t j = 0; j < 256; j++) out->c[j] = base->c[lut[j]];
}

/* ------------------------------------------------------------------ *
 * Pins (FNV-1a 32-bit over deterministic bytes; gcc == clang).
 * 0 = discovery: printed by check_pin, filled from run output.
 * ------------------------------------------------------------------ */

/* authored town (cross-lane: town_palette_check pin, encoders verbatim) */
#define PIN_AUTH_TOWN_INDEX_FNV 0xa7cf1189u
/* authored tier shade/blend frames (discovered run-001, enforced run-002+) */
#define PIN_AUTH_L00_RGB_FNV    0xfce32dc5u
#define PIN_AUTH_L15_RGB_FNV    0xb2840d7eu
#define PIN_AUTH_L31_RGB_FNV    0xd6449ca1u /* == town_palette RGB pin   */
#define PIN_AUTH_TRANS_L15_FNV  0xaeb09ec0u
#define PIN_AUTH_BLEND50_FNV    0xc54a8a33u
/* real town frames (cross-lane pins first: sibling lanes) */
#define PIN_REAL_INDEX_FNV      0xa700482du /* map_compose/town_palette */
#define PIN_REAL_L31_RGB_FNV    0xdb0743e9u /* town_palette pal.dat and
                                              * PL2-base apply — our
                                              * level-31 frame (LUT31 is
                                              * the identity)            */
#define PIN_REAL_L31_PPM_FNV    0xfd31c706u /* same PPM bytes           */
/* real per-level frames (levels 0,3,7,12,19,26,30; L31 pinned above);
 * discovered run-001 (gcc REAL run over the sweep-staged sandbox),
 * enforced on every later run                                      */
#define PIN_REAL_L00_INDEX_FNV  0x734fe184u
#define PIN_REAL_L00_RGB_FNV    0x3a04e605u
#define PIN_REAL_L00_PPM_FNV    0xa004c1fau
#define PIN_REAL_L03_INDEX_FNV  0xc0dd9394u
#define PIN_REAL_L03_RGB_FNV    0x93efd34du
#define PIN_REAL_L07_INDEX_FNV  0xc590ce74u
#define PIN_REAL_L07_RGB_FNV    0x9225e0f5u
#define PIN_REAL_L12_INDEX_FNV  0x0f2b379au
#define PIN_REAL_L12_RGB_FNV    0x0d50f749u
#define PIN_REAL_L12_PPM_FNV    0xa1c1199eu
#define PIN_REAL_L19_INDEX_FNV  0xdc1e1804u
#define PIN_REAL_L19_RGB_FNV    0x6f853111u
#define PIN_REAL_L26_INDEX_FNV  0x48e0bd79u
#define PIN_REAL_L26_RGB_FNV    0xe7db3b85u
#define PIN_REAL_L30_INDEX_FNV  0x3fb49f93u
#define PIN_REAL_L30_RGB_FNV    0x50fb00edu
#define PIN_REAL_TRANS_L12_FNV  0xc41a5a54u
#define PIN_REAL_BLEND25_FNV    0xda91b788u
#define PIN_REAL_BLEND50_FNV    0xaf3b3b70u
#define PIN_REAL_BLEND75_FNV    0xe2826729u

/* One real light level case: level + its pins (0 = discovery). */
typedef struct {
    uint32_t level;
    uint32_t pin_index, pin_rgb, pin_ppm;
} level_case;

static const level_case k_cases[] = {
    { 0,  PIN_REAL_L00_INDEX_FNV, PIN_REAL_L00_RGB_FNV, PIN_REAL_L00_PPM_FNV },
    { 3,  PIN_REAL_L03_INDEX_FNV, PIN_REAL_L03_RGB_FNV, 0 },
    { 7,  PIN_REAL_L07_INDEX_FNV, PIN_REAL_L07_RGB_FNV, 0 },
    { 12, PIN_REAL_L12_INDEX_FNV, PIN_REAL_L12_RGB_FNV, PIN_REAL_L12_PPM_FNV },
    { 19, PIN_REAL_L19_INDEX_FNV, PIN_REAL_L19_RGB_FNV, 0 },
    { 26, PIN_REAL_L26_INDEX_FNV, PIN_REAL_L26_RGB_FNV, 0 },
    { 30, PIN_REAL_L30_INDEX_FNV, PIN_REAL_L30_RGB_FNV, 0 },
    { 31, 0,                      PIN_REAL_L31_RGB_FNV, PIN_REAL_L31_PPM_FNV },
};
#define N_CASES (sizeof k_cases / sizeof k_cases[0])

/* ------------------------------------------------------------------ *
 * 1. authored tier: PL2 fixture API shape + blit contracts on the
 *    composed authored town, exhaustive per-pixel.
 * ------------------------------------------------------------------ */

static void test_authored_pl2_blits(void) {
    uint8_t *pl2raw = authored_pl2();
    d2r_pl2 pl2;
    CHECK(d2r_pl2_parse_variant(&pl2, pl2raw, D2R_PL2_SIZE,
                                D2R_PL2_VARIANT_MODERN) == D2R_PAL_OK);

    /* light-LUT API shape: 31 identity, 0 black, index 0 fixed,
     * bounds return NULL                                             */
    const uint8_t *lut31 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 31);
    const uint8_t *lut0 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 0);
    const uint8_t *lut15 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 15);
    CHECK(lut31 && lut0 && lut15);
    for (uint32_t i = 0; i < 256; i++) {
        CHECK(lut31[i] == (uint8_t)i);              /* identity         */
        CHECK(lut0[i] == 0);                        /* all-black        */
    }
    CHECK(lut0[0] == 0);                            /* slot 0 fixed     */
    CHECK(d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 32) == NULL);
    CHECK(d2r_pl2_lut(&pl2, -1, 0) == NULL);

    /* blend API rows == raw fixture offsets (API offset math)        */
    const uint8_t *r25 = d2r_pl2_blend_row(&pl2, 25, 200);
    const uint8_t *r50 = d2r_pl2_blend_row(&pl2, 50, 100);
    const uint8_t *r75 = d2r_pl2_blend_row(&pl2, 75, 3);
    CHECK(r25 == pl2raw + PL2_OFF_BLEND25 + 200u * 256u);
    CHECK(r50 == pl2raw + PL2_OFF_BLEND50 + 100u * 256u);
    CHECK(r75 == pl2raw + PL2_OFF_BLEND75 + 3u * 256u);
    CHECK(d2r_pl2_blend_row(&pl2, 60, 0) == NULL); /* only 25/50/75   */

    /* blend tables match their closed formulas (fixture sanity)      */
    for (uint32_t s = 0; s < 256; s += 5)
        for (uint32_t d = 0; d < 256; d += 5) {
            CHECK(pl2raw[PL2_OFF_BLEND25 + s * 256u + d] ==
                  (uint8_t)((s + 3u * d) / 4u));
            CHECK(pl2raw[PL2_OFF_BLEND50 + s * 256u + d] ==
                  (uint8_t)((s + d) / 2u));
            CHECK(pl2raw[PL2_OFF_BLEND75 + s * 256u + d] ==
                  (uint8_t)((3u * s + d) / 4u));
        }

    /* compose the authored town (byte-identical encoders to the
     * sibling lane -> their index pin must hold here too)            */
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = compose_town(&town);
    CHECK(n == 50);
    CHECK(fnv1a(town.buf, town.bytes) == PIN_AUTH_TOWN_INDEX_FNV);

    d2r_palette base;
    authored_palette(&base);

    /* NORMAL blit at three levels: exhaustive lut[src], RGB ==
     * base.c[lut[src]] pixelwise (the mission identity), and the
     * shaded-palette commutation                                     */
    surf shaded, shaded_b;
    surf_init(&shaded, TOWN_W, TOWN_H);
    surf_init(&shaded_b, TOWN_W, TOWN_H);
    static uint32_t rgb[TOWN_NPX], rgb2[TOWN_NPX];
    const uint32_t lvl3[3] = { 0, 15, 31 };
    for (unsigned li = 0; li < 3; li++) {
        uint32_t lvl = lvl3[li];
        const uint8_t *lut =
            d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, lvl);
        long w = shade_blit_normal(shaded.buf, town.buf, TOWN_NPX, lut);
        CHECK(w == (long)TOWN_NPX); /* total: every byte written       */
        for (size_t i = 0; i < TOWN_NPX; i++)
            CHECK(shaded.buf[i] == lut[town.buf[i]]);
        d2r_palette_apply(&base, shaded.buf, rgb, TOWN_NPX);
        for (size_t i = 0; i < TOWN_NPX; i++)
            CHECK(rgb[i] == base.c[lut[town.buf[i]]]);
        /* apply(pal_shaded, town) == apply(base, shade_blit(town))   */
        d2r_palette psh;
        shade_palette(&psh, &base, lut);
        d2r_palette_apply(&psh, town.buf, rgb2, TOWN_NPX);
        CHECK(memcmp(rgb, rgb2, sizeof rgb) == 0);
        uint32_t rgbfnv = fnv1a((uint8_t *)rgb, sizeof rgb);
        if (lvl == 0) check_pin(rgbfnv, PIN_AUTH_L00_RGB_FNV, "auth L00 rgb");
        if (lvl == 15) check_pin(rgbfnv, PIN_AUTH_L15_RGB_FNV, "auth L15 rgb");
        if (lvl == 31) check_pin(rgbfnv, PIN_AUTH_L31_RGB_FNV, "auth L31 rgb");
    }

    /* TRANSPARENT blit over a 0x2A sky: exactly the composed pixels
     * are written; sky bytes survive; painted bytes map. Compose
     * reports 50 WRITES but the surface has 42 distinct nonzero
     * pixels (8 writes land on already-painted pixels — the
     * deliberate layer conflicts), so a transparent blit writes 42. */
    memset(shaded.buf, 0x2A, shaded.bytes);
    long nz = 0;
    for (size_t i = 0; i < TOWN_NPX; i++)
        if (town.buf[i]) nz++;
    CHECK(nz == 42);
    long w = shade_blit_transparent(shaded.buf, town.buf, TOWN_NPX, lut15);
    CHECK(w == nz);
    for (size_t i = 0; i < TOWN_NPX; i++) {
        if (town.buf[i] == 0)
            CHECK(shaded.buf[i] == 0x2A);
        else
            CHECK(shaded.buf[i] == lut15[town.buf[i]]);
    }
    check_pin(fnv1a(shaded.buf, shaded.bytes), PIN_AUTH_TRANS_L15_FNV,
              "auth transparent L15");

    /* INDEXED blend50, TOTAL policy, over a 0x2A background: every
     * pixel == raw fixture table bytes == the closed formula        */
    const uint8_t *tbl50 = pl2raw + PL2_OFF_BLEND50;
    memset(shaded.buf, 0x2A, shaded.bytes);
    w = blend_blit_total(shaded.buf, town.buf, TOWN_NPX, tbl50);
    CHECK(w == (long)TOWN_NPX);
    for (size_t i = 0; i < TOWN_NPX; i++) {
        uint8_t s = town.buf[i];
        CHECK(shaded.buf[i] == tbl50[(size_t)s * 256u + 0x2A]);
        CHECK(shaded.buf[i] == (uint8_t)((s + 0x2Au) / 2u));
    }
    check_pin(fnv1a(shaded.buf, shaded.bytes), PIN_AUTH_BLEND50_FNV,
              "auth blend50 total");

    /* SKIP0 blend policy over the same sky: source-0 pixels keep it */
    memset(shaded.buf, 0x2A, shaded.bytes);
    w = blend_blit_skip0(shaded.buf, town.buf, TOWN_NPX, tbl50);
    CHECK(w == nz);
    for (size_t i = 0; i < TOWN_NPX; i++) {
        uint8_t s = town.buf[i];
        if (s == 0)
            CHECK(shaded.buf[i] == 0x2A);
        else
            CHECK(shaded.buf[i] == tbl50[(size_t)s * 256u + 0x2A]);
    }

    /* determinism: the L15 normal blit twice, byte-identical         */
    shade_blit_normal(shaded.buf, town.buf, TOWN_NPX, lut15);
    shade_blit_normal(shaded_b.buf, town.buf, TOWN_NPX, lut15);
    CHECK(memcmp(shaded.buf, shaded_b.buf, TOWN_NPX) == 0);

    surf_free(&shaded_b);
    surf_free(&shaded);
    surf_free(&town);
    free(pl2raw);
    puts("pl2_shade_blit: authored PL2 fixture — normal/transparent/"
         "blend total+skip0 exhaustive vs table+formula, shaded-palette "
         "commutation, determinism");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke (opt-in; build/<lane>/sandbox staging READ-ONLY)
 *   pl2_shade_blit_test REAL <outdir> <DS1> <pal.dat|-> <PL2> <DT1>...
 * Composes the real town, shade-blits the REAL ACT1 Pal.PL2 light
 * tables at 8 levels, blend25/50/75 over the shaded surface; every
 * pixel verified against direct table lookups; P6 PPMs + FNVs.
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

/* Aggregate integer luminance of a light LUT's mapped output (sum of
 * base R+G+B over the 256 mapped entries) — byte-truth metric. */
static uint32_t lut_lum_sum(const uint8_t *lut, const uint8_t *base_rgb0) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t j = lut[i];
        sum += (uint32_t)base_rgb0[j * 4] + base_rgb0[j * 4 + 1] +
               base_rgb0[j * 4 + 2];
    }
    return sum;
}

static const struct { int pct; uint32_t off; } k_blends[3] = {
    { 25, PL2_OFF_BLEND25 }, { 50, PL2_OFF_BLEND50 }, { 75, PL2_OFF_BLEND75 },
};

/* One real light level: shade-blit the whole composed town, verify
 * every pixel against direct table lookups, pin FNVs, write a PPM.
 * Returns probes performed (index + RGB comparisons). */
static long real_level(const d2r_pl2 *pl2, const d2r_palette *base,
                       const uint8_t *town, size_t npix,
                       const level_case *tc, uint32_t w_px, uint32_t h_px,
                       uint8_t *shaded, uint32_t *rgb, uint32_t *rgb_ref,
                       const char *outdir) {
    const uint8_t *lut = d2r_pl2_lut(pl2, D2R_PL2_LIGHT_LEVEL, tc->level);
    CHECK(lut != NULL);

    /* oracle RGB: direct table lookup, independent of the blit       */
    for (size_t i = 0; i < npix; i++)
        rgb_ref[i] = base->c[lut[town[i]]];

    long w = shade_blit_normal(shaded, town, npix, lut);
    CHECK(w == (long)npix);
    if (tc->pin_index)
        check_pin(fnv1a(shaded, npix), tc->pin_index, "real level index");
    long probes = 0;
    for (size_t i = 0; i < npix; i++) {
        CHECK(shaded[i] == lut[town[i]]);
        probes++;
    }

    d2r_palette_apply(base, shaded, rgb, npix);
    for (size_t i = 0; i < npix; i++) {
        CHECK(rgb[i] == base->c[lut[town[i]]]);
        CHECK(rgb[i] == rgb_ref[i]);
        probes++;
    }
    CHECK(memcmp(rgb, rgb_ref, npix * sizeof *rgb) == 0);

    uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    char path[512];
    snprintf(path, sizeof path, "%s/shade_L%02u.ppm", outdir,
             (unsigned)tc->level);
    uint32_t pfnv = 0;
    CHECK(write_ppm(path, rgb, w_px, h_px, &pfnv) == 0);
    check_pin(rgb_fnv, tc->pin_rgb, "real level rgb");
    if (tc->pin_ppm) check_pin(pfnv, tc->pin_ppm, "real level ppm");
    if (tc->level == 31) /* identity LUT: the frame IS the town       */
        CHECK(memcmp(shaded, town, npix) == 0);
    printf("smoke level %2u: idx=%08x rgb=%08x ppm=%08x probes=%ld "
           "(all == direct lookup)\n", (unsigned)tc->level,
           fnv1a(shaded, npix), rgb_fnv, pfnv, probes);
    return probes;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 10) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat|-> "
                        "<PL2> <floor.dt1> <fence.dt1> <objects.dt1> "
                        "<trees.dt1>\n", argv[0]);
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
        printf("pl2_shade_blit smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    uint32_t nsets = (uint32_t)(argc - 6);
    if (nsets > 4) nsets = 4;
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
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[6 + s],
                   d2r_dt1_errstr(rc));
            printf("pl2_shade_blit smoke: SKIP (no real evidence "
                   "this run)\n");
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    int64_t min_px = -(int64_t)(map.height - 1) * 16 - 32;
    uint64_t w_px64 = (uint64_t)(map.width + map.height - 1) * 16 + 64;
    uint64_t h_px64 = (uint64_t)(map.width + map.height - 1) * 8 + 192;
    CHECK(w_px64 == 1616 && h_px64 == 968);
    uint32_t w_px = (uint32_t)w_px64, h_px = (uint32_t)h_px64;
    size_t npix = (size_t)w_px * h_px;
    uint8_t *town = (uint8_t *)calloc(1, npix);
    d2r_surface s;
    s.w = w_px;
    s.h = h_px;
    s.pitch = w_px;
    s.indices = town;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = (int32_t)min_px;
    o.view_y = -64;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s, npix, &o, &st);
    printf("smoke compose: %ux%u at view (%d,%d): %ld px written, "
           "drawn=%u miss=%u hidden=%u\n", w_px, h_px, o.view_x, o.view_y,
           n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    uint32_t idx_fnv = fnv1a(town, npix);
    check_pin(idx_fnv, PIN_REAL_INDEX_FNV, "real town index (cross-lane)");
    printf("smoke town index fnv1a=%08x (pin a700482d, "
           "map_compose/town_palette)\n", idx_fnv);

    /* real PL2 (modern 443,175 B) — SKIP honestly when absent        */
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        printf("smoke: %s: %s — PL2 absent, SKIP\n", argv[5],
               d2r_pal_errstr(rc));
        printf("pl2_shade_blit smoke: SKIP (no real evidence this run)\n");
        free(town);
        for (uint32_t s2 = 0; s2 < nsets; s2++) {
            d2r_dt1_free(&parsed[s2]);
            free(set_bytes[s2]);
        }
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    CHECK(pl2_len == D2R_PL2_SIZE);
    printf("smoke pl2 %s: %zu B (modern)\n", argv[5], pl2_len);

    d2r_palette base;
    CHECK(d2r_pl2_base_palette(&pl2, &base) == D2R_PAL_OK);

    /* light-table family byte-truth (asserted from the real bytes)   */
    const uint8_t *luts[32];
    for (uint32_t k = 0; k < 32; k++) {
        luts[k] = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, k);
        CHECK(luts[k] != NULL);
        CHECK(luts[k][0] == 0); /* transparent slot maps to itself     */
    }
    for (uint32_t i = 0; i < 256; i++) CHECK(luts[31][i] == (uint8_t)i);
    for (uint32_t a = 0; a < 32; a++)
        for (uint32_t b = a + 1; b < 32; b++)
            CHECK(memcmp(luts[a], luts[b], 256) != 0); /* all distinct */
    for (uint32_t k = 0; k + 1 < 32; k++) /* strictly brightening     */
        CHECK(lut_lum_sum(luts[k], pl2.base_rgb0) <
              lut_lum_sum(luts[k + 1], pl2.base_rgb0));

    /* blend API rows == raw file bytes for ALL rows of all three, and
     * the diagonal (src == dst) is the identity — real-byte facts    */
    for (unsigned bi = 0; bi < 3; bi++) {
        for (uint32_t src = 0; src < 256; src++) {
            const uint8_t *row =
                d2r_pl2_blend_row(&pl2, k_blends[bi].pct, src);
            CHECK(row == pl2_bytes + k_blends[bi].off +
                               (size_t)src * 256u);
        }
        for (uint32_t i = 0; i < 256; i++)
            CHECK(pl2_bytes[k_blends[bi].off + (size_t)i * 256u + i] ==
                  (uint8_t)i);
    }

    uint8_t *shaded = (uint8_t *)malloc(npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    uint32_t *rgb_ref = (uint32_t *)malloc(npix * sizeof *rgb_ref);

    /* ---- 8 light levels, every pixel probed (mission metric) ----- */
    long total_probes = 0;
    uint8_t *l07_saved = NULL, *b50_saved = NULL;
    for (size_t li = 0; li < N_CASES; li++) {
        long p = real_level(&pl2, &base, town, npix, &k_cases[li], w_px,
                            h_px, shaded, rgb, rgb_ref, outdir);
        total_probes += p;
        if (k_cases[li].level == 7) { /* keep one level for the rerun  */
            l07_saved = (uint8_t *)malloc(npix);
            memcpy(l07_saved, shaded, npix);
        }
    }
    printf("smoke total probes: %ld across %u levels (>=128 x >=5 "
           "required)\n", total_probes, (unsigned)N_CASES);
    CHECK(total_probes >= 128 * 5);

    /* TRANSPARENT shade blit over a 0x2A sky at level 12: exactly the
     * town's nonzero pixels are written (compose's write count n
     * includes overlapping re-writes); sky survives                 */
    long nz = 0;
    for (size_t i = 0; i < npix; i++)
        if (town[i]) nz++;
    {
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 12);
        memset(shaded, 0x2A, npix);
        long w = shade_blit_transparent(shaded, town, npix, lut12);
        CHECK(w == nz);
        for (size_t i = 0; i < npix; i++) {
            if (town[i] == 0)
                CHECK(shaded[i] == 0x2A);
            else
                CHECK(shaded[i] == lut12[town[i]]);
        }
        check_pin(fnv1a(shaded, npix), PIN_REAL_TRANS_L12_FNV,
                  "real transparent L12");
        printf("smoke transparent L12 over 0x2A sky: %ld px blitted "
               "(%ld distinct nonzero of %ld writes), sky preserved, "
               "idx=%08x\n", w, nz, n, fnv1a(shaded, npix));
    }

    /* INDEXED blend25/50/75 (skip0): background = the level-12 shaded
     * town, source = the full-bright town; every output == raw PL2  */
    {
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 12);
        uint8_t *bg = (uint8_t *)malloc(npix);
        shade_blit_normal(bg, town, npix, lut12);
        for (unsigned bi = 0; bi < 3; bi++) {
            const uint8_t *tbl = pl2_bytes + k_blends[bi].off;
            memcpy(shaded, bg, npix);
            long w = blend_blit_skip0(shaded, town, npix, tbl);
            CHECK(w == nz); /* skip0: exactly the nonzero pixels       */
            for (size_t i = 0; i < npix; i++) {
                uint8_t src = town[i];
                if (src == 0)
                    CHECK(shaded[i] == bg[i]); /* background kept      */
                else
                    CHECK(shaded[i] ==
                          tbl[(size_t)src * 256u + bg[i]]);
            }
            uint32_t fnv = fnv1a(shaded, npix);
            check_pin(fnv,
                      bi == 0 ? PIN_REAL_BLEND25_FNV
                              : bi == 1 ? PIN_REAL_BLEND50_FNV
                                        : PIN_REAL_BLEND75_FNV,
                      bi == 0 ? "real blend25"
                              : bi == 1 ? "real blend50" : "real blend75");
            char path[512];
            snprintf(path, sizeof path, "%s/blend%u.ppm", outdir,
                     k_blends[bi].pct);
            d2r_palette_apply(&base, shaded, rgb, npix);
            uint32_t pfnv = 0;
            CHECK(write_ppm(path, rgb, w_px, h_px, &pfnv) == 0);
            if (bi == 1) { /* keep blend50 for the rerun                */
                b50_saved = (uint8_t *)malloc(npix);
                memcpy(b50_saved, shaded, npix);
            }
            printf("smoke blend%u: %ld px blended (skip0), every out == "
                   "raw PL2 table, idx=%08x ppm=%08x\n",
                   k_blends[bi].pct, w, fnv, pfnv);
        }
        free(bg);
    }

    /* x2 stability: rerun compose + one shade level + one blend;
     * all bytes byte-identical to the first pass                    */
    {
        uint8_t *town2 = (uint8_t *)calloc(1, npix);
        d2r_surface s2;
        s2.w = w_px;
        s2.h = h_px;
        s2.pitch = w_px;
        s2.indices = town2;
        long n2 = d2r_map_compose_multi(&map, sets, nsets, &s2, npix, &o,
                                        &st);
        CHECK(n2 == n);
        CHECK(memcmp(town2, town, npix) == 0);
        const uint8_t *lut7 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 7);
        shade_blit_normal(shaded, town2, npix, lut7);
        CHECK(memcmp(shaded, l07_saved, npix) == 0);
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 12);
        uint8_t *bg2 = (uint8_t *)malloc(npix);
        shade_blit_normal(bg2, town2, npix, lut12);
        memcpy(shaded, bg2, npix); /* blend dst starts at the background */
        blend_blit_skip0(shaded, town2, npix,
                         pl2_bytes + PL2_OFF_BLEND50);
        CHECK(memcmp(shaded, b50_saved, npix) == 0);
        printf("smoke rerun: compose, L07 shade, blend50 all "
               "byte-identical (x2 stable)\n");
        free(bg2);
        free(town2);
    }

    free(b50_saved);
    free(l07_saved);
    free(rgb_ref);
    free(rgb);
    free(shaded);
    free(pl2_bytes);
    free(town);
    for (uint32_t s2 = 0; s2 < nsets; s2++) {
        d2r_dt1_free(&parsed[s2]);
        free(set_bytes[s2]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("pl2_shade_blit smoke: OK\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored_pl2_blits();
    printf("pl2_shade_blit: PASS (%d checks)\n", g_checks);
    return 0;
}
