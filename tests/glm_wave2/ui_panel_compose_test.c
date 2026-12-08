/* ui_panel_compose_test.c — REAL DC6 UI panel composited onto the REAL
 * composed town render, per-pixel verified (tests/glm_wave2/ui_panel_
 * compose_test.c; build/glm2-ui-panel-compose/).
 *
 * Wave-44 lane-test convention (see docs/fleet/outbox/glm2-map-compose.md):
 * this test is NOT under the `make runtime` per-module wildcard (that rule
 * links one module + address_space only; this lane composes six production
 * modules). Build & run the authored suite with the full link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/ui_panel_compose_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/dc6.c
 *   ./out
 *
 * Real-smoke variant (explicit, SKIPs when the build/glm2-ui-panel-compose
 * staging is absent; READ-ONLY inputs; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <menupanel.DC6> <ctrlpnl7.DC6> <floor.dt1> <fence.dt1> \
 *        <objects.dt1> <trees.dt1>
 *
 * MISSION CONTRACT (stated, then asserted — no wishful semantics):
 *  - Sequential compose == painter order: map first (d2r_map_compose_multi,
 *    never writes index 0), then UI panels over it (d2r_raster_blit with
 *    transparent_index 0: a panel pixel is written iff its decoded index
 *    is nonzero; DC6 decode sets transparent pixels to 0). Later opaque
 *    panel pixels overwrite; panel transparent pixels leave the map pixel.
 *    This is proven byte-for-byte TWO ways:
 *      path A: blit panel indices over the composed map, ONE palette apply
 *              over the combined index surface;
 *      path B: independent per-asset RGB compose — pal.c[map_idx] for the
 *              whole canvas, then pal.c[panel_idx] painted where nonzero.
 *    A == B whole-buffer on BOTH the authored fixtures and the real frame.
 *  - Per-pixel PPM truth: the final P6 PPM is written, CLOSED, re-opened,
 *    parsed back from disk, and >= 64 probe pixels are compared against
 *    the sequential-compose RGB (plus the whole-file FNV). The real smoke
 *    additionally checks the ENTIRE opaque panel rect pixel-exhaustively.
 *  - PALETTE HONESTY (which palette, and why): a single palette — the ACT1
 *    in-game palette (data/global/palette/ACT1/pal.dat, cross-checked
 *    entry-for-entry against the Pal.PL2 base) — is applied to BOTH the
 *    town surface AND the panel pixels. That is what the real game does:
 *    Diablo II renders through ONE 8-bit hardware palette; the act palette
 *    is active in-game and UI DC6s are authored to display correctly under
 *    it (the panel has no palette of its own in the file — a DC6 carries
 *    indices only). The panel-vs-ACT question is therefore not a choice
 *    but the display model; this lane pins the consequence instead of
 *    hand-waving it: with one LUT the indexed-then-apply path and the
 *    per-asset-apply path are algebraically identical, which is exactly
 *    what path A == path B asserts on real bytes. (A per-panel custom
 *    palette would break that identity; none exists in the DC6 format.)
 *
 * Authored fixtures (no Blizzard bytes) reuse the map_compose_test /
 * town_palette_check_test byte-exact DT1 encoder + v18 DS1 stream layout
 * and the dc6_test byte-exact DC6 encoder. Every authored expected pixel
 * is hand-derived from the RLE payloads and the panel image table — never
 * from the implementation.
 *
 * Real-frame facts this file pins (measured 2026-10-08, staging under
 * build/glm2-ui-panel-compose/sandbox/, extracted from priv/game/1.14d
 * d2data.mpq; hashes only — no game bytes in git):
 *   townE1.ds1   57,691 B v18 57x41 walls=2 floors=1 (sibling pins)
 *   4 DT1 sets   383 tiles total (144+31+91+117, per MAP_COMPOSE.md)
 *   town surface 1616x968 at view (-672,-64): 1,342,110 px, drawn=132,
 *                miss=9187, hidden=29, index FNV a700482d (sibling pin)
 *   menupanel.DC6 1 frame 120x96, FULLY OPAQUE (11520/11520 nonzero,
 *                87 distinct indices) — the in-game ESC menu panel
 *   ctrlpnl7.DC6 frame 0 of 6: 117x104, 5031/12168 transparent
 *                (a real 800x600 bottom-control-bar piece), 74 indices
 * Placement is LANE POLICY (stated; the game centers its ESC menu on the
 * screen — our surface is the full-preset window, not the 800x600 screen):
 *   menupanel  bottom-center-top? — centered both axes: (748, 436)
 *   ctrlpnl7-0 bottom-left with a 40 px margin: (40, 824)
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
 * Tiny test utilities (vec + byte-exact DT1/DS1/DC6 fixture encoders,
 * per dt1_test / map_compose_test / dc6_test conventions)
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

/* ---- byte-exact DT1 fixture encoder (same wire layout as prior art) -- */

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

/* ---- v18 DS1 fixture stream (same layout as prior art) --------------- */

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

static uint32_t word(uint32_t prop1, uint32_t seq, uint32_t style,
                     uint32_t hidden) {
    return prop1 | (seq << 8) | (style << 20) | (hidden << 31);
}

/* ---- byte-exact DC6 fixture encoder (same wire layout as dc6_test) --- */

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
        vec_put(&data, "\0\0\0", 3); /* frame terminator                  */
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
 * Fixture town (identical 6-tile set + 2x2 layout to
 * town_palette_check_test — the 50 hand-derived pixels were derived
 * there; reused here as the map-under-panel. Pins carry over.)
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

#define TOWN_W 112u
#define TOWN_H 64u
#define TOWN_VIEW_X (-32)
#define TOWN_VIEW_Y 0

/* ---- authored UI panel fixture ----------------------------------------
 * 12x10 menu-panel-shaped image: opaque 1-ring border, 2-ring, a
 * transparent window ring (0) and an opaque 4-core. Hand table; the
 * sequential expectation below is derived from THIS table + the town
 * pattern tables, never from the implementation.
 * ------------------------------------------------------------------ */
static const uint8_t panel_img[10 * 12] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,   /* row 0 */
    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,   /* row 1 */
    1, 0, 2, 2, 2, 2, 2, 2, 2, 2, 0, 1,   /* row 2 */
    1, 0, 2, 0, 0, 0, 0, 0, 0, 2, 0, 1,   /* row 3 */
    1, 0, 2, 0, 3, 3, 3, 3, 0, 2, 0, 1,   /* row 4 */
    1, 0, 2, 0, 3, 4, 4, 3, 0, 2, 0, 1,   /* row 5 */
    1, 0, 2, 0, 3, 4, 4, 3, 0, 2, 0, 1,   /* row 6 */
    1, 0, 2, 0, 3, 3, 3, 3, 0, 2, 0, 1,   /* row 7 */
    1, 0, 2, 2, 2, 2, 2, 2, 2, 2, 0, 1,   /* row 8 */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,   /* row 9 */
};
#define PANEL_W 12u
#define PANEL_H 10u

/* Panel draw sites for the authored sequential test (dst coords on the
 * 112x64 town surface):
 *   site 1 (30, 0): covers the town's conflict cluster — floor A row 0/1
 *     patterns land at (34..36,0) = 11 12 13 and (32..34,1) = 21 22 23,
 *     wall row 0 at (32,0)=51 (33,0)=52 (36,0)=53, roof over (36,0)=90,
 *     shadow (34,1)=70. The panel's opaque row-0 ring overwrites
 *     51/52/11/12/90 with index 1; its transparent row-1 window LEAVES
 *     21/22/70 visible — a deliberate hand-pinned conflict pair.
 *   site 2 (104, 50): sticks out past the right edge (cols 112..115 of a
 *     112-wide surface) — exercises blit clipping.
 *   site 3 (-20, 10): entirely off-surface — success, zero writes.       */
#define SITE1_X 30
#define SITE1_Y 0
#define SITE2_X 104
#define SITE2_Y 50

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

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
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
    /* floors: A, C (sequence 1 -> tile 5), B (prop1 tie-break), A      */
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

/* Compose the authored 2x2 town (50 px written; pins carried from
 * town_palette_check_test since the fixtures are byte-identical). */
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

/* Blit the authored panel fixture (already decoded into a surface) at a
 * site, transparent index 0 — the production panel-draw semantics. */
static long blit_panel(surf *dst, const surf *panel, int32_t dx, int32_t dy) {
    d2r_raster_blit_options opt;
    memset(&opt, 0, sizeof opt);
    opt.transparent = 1;
    opt.transparent_index = 0;
    d2r_raster_rect all = { 0, 0, PANEL_W, PANEL_H };
    return d2r_raster_blit(&dst->s, dst->bytes, dx, dy, &panel->s,
                           panel->bytes, &all, &opt);
}

/* ------------------------------------------------------------------ *
 * Pins (regression guards over deterministic bytes; stable across
 * compilers because every step is integer-exact)
 * ------------------------------------------------------------------ */

/* authored 2x2 town alone (sibling pin: town_palette_check_test)       */
#define PIN_TOWN_INDEX_FNV      0xa7cf1189u
#define PIN_TOWN_RGB_FNV        0xd6449ca1u
/* town + panel at site1 + clipped site2 (discovered; see VERIFY)       */
#define PIN_SEQ_INDEX_FNV       0x4b582bebu
#define PIN_SEQ_RGB_FNV         0x46da42e3u

/* real-frame pins (build/glm2-ui-panel-compose/sandbox staging; see
 * header for provenance). Panel decode FNVs are over the decoded index
 * canvas; combined/RGB/PPM pins are over the full sequential-compose
 * output at the pinned placement.                                      */
#define PIN_MENU_DECODE_FNV     0x82c5ff85u
#define PIN_CTRL_DECODE_FNV     0xb369fdbcu
#define PIN_COMBINED_INDEX_FNV  0xfdef2ecdu
#define PIN_COMBINED_RGB_FNV    0xd983d735u
#define PIN_PPM_FILE_FNV        0x90085daau

static void build_panel_surface(surf *panel) {
    vec f = { 0, 0, 0 };
    test_frame fr = { 0, PANEL_W, PANEL_H, -6, -5, panel_img };
    build_dc6(&f, &fr, 1);
    d2r_dc6 dc;
    CHECK(d2r_dc6_parse(&dc, f.buf, f.len) == D2R_DC6_OK);
    CHECK(dc.directions == 1 && dc.frames_per_direction == 1);
    CHECK(dc.frames[0].width == PANEL_W && dc.frames[0].height == PANEL_H);
    CHECK(dc.frames[0].offset_x == -6 && dc.frames[0].offset_y == -5);
    CHECK(dc.frames[0].flipped == 0);
    panel->bytes = PANEL_W * PANEL_H;
    panel->buf = (uint8_t *)malloc(panel->bytes);
    panel->s.w = PANEL_W;
    panel->s.h = PANEL_H;
    panel->s.pitch = PANEL_W;
    panel->s.indices = panel->buf;
    CHECK(d2r_dc6_decode_frame(&dc, 0, panel->buf, panel->bytes) ==
          (long)(PANEL_W * PANEL_H));
    /* decode honesty: the canvas must equal the hand table byte-exact  */
    CHECK(memcmp(panel->buf, panel_img, panel->bytes) == 0);
    d2r_dc6_free(&dc);
    vec_free(&f);
}

/* ------------------------------------------------------------------ *
 * 1. panel fixture: DC6 encode -> parse -> decode == hand table
 * ------------------------------------------------------------------ */

static void test_panel_fixture(void) {
    surf panel;
    build_panel_surface(&panel);
    /* spot facts straight off the hand table                          */
    CHECK(panel.buf[0] == 1 && panel.buf[11] == 1);       /* top ring  */
    CHECK(panel.buf[1 * PANEL_W + 1] == 0);               /* window    */
    CHECK(panel.buf[5 * PANEL_W + 5] == 4);               /* core      */
    CHECK(panel.buf[9 * PANEL_W + 11] == 1);              /* corner    */
    surf_free(&panel);
    puts("ui_panel: authored DC6 panel decode == hand table (12x10)");
}

/* ------------------------------------------------------------------ *
 * 2. sequential compose, hand-derived: town, then panels; painter
 *    conflicts + clipping + off-surface no-op; path A == path B
 * ------------------------------------------------------------------ */

static void test_sequential_authored(void) {
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    CHECK(n == 50);
    CHECK(fnv1a(town.buf, town.bytes) == PIN_TOWN_INDEX_FNV);

    surf panel;
    build_panel_surface(&panel);

    /* hand expectation: town bytes, then both panel sites painted per
     * the hand table (nonzero overwrites, zero = map pixel survives);
     * site 2 clips to cols 104..111 (8 of 12 columns visible).         */
    uint8_t exp[TOWN_W * TOWN_H];
    memcpy(exp, town.buf, sizeof exp);
    for (uint32_t py = 0; py < PANEL_H; py++) {
        for (uint32_t px = 0; px < PANEL_W; px++) {
            uint8_t idx = panel_img[py * PANEL_W + px];
            if (!idx) continue;
            int32_t sx1 = SITE1_X + (int32_t)px, sy1 = SITE1_Y + (int32_t)py;
            CHECK(sx1 >= 0 && sx1 < (int32_t)TOWN_W);
            CHECK(sy1 >= 0 && sy1 < (int32_t)TOWN_H);
            exp[(size_t)sy1 * TOWN_W + (size_t)sx1] = idx;
            int32_t sx2 = SITE2_X + (int32_t)px, sy2 = SITE2_Y + (int32_t)py;
            if (sx2 < (int32_t)TOWN_W) /* cols 112..115 clip away        */
                exp[(size_t)sy2 * TOWN_W + (size_t)sx2] = idx;
        }
    }

    CHECK(blit_panel(&town, &panel, SITE1_X, SITE1_Y) == 0);
    CHECK(blit_panel(&town, &panel, SITE2_X, SITE2_Y) == 0);
    CHECK(blit_panel(&town, &panel, -20, 10) == 0);   /* fully outside  */
    CHECK(blit_panel(&town, &panel, 200, 10) == 0);   /* fully outside  */
    CHECK(memcmp(town.buf, exp, sizeof exp) == 0);
    /* hand-pinned conflict pixels                                     */
    CHECK(town.buf[0 * TOWN_W + 36] == 1);  /* over roof 0x90           */
    CHECK(town.buf[0 * TOWN_W + 32] == 1);  /* over wall 0x51           */
    CHECK(town.buf[1 * TOWN_W + 32] == 0x21); /* survives window        */
    CHECK(town.buf[1 * TOWN_W + 34] == 0x70); /* shadow survives        */
    CHECK(town.buf[1 * TOWN_W + 30] == 1);  /* panel border             */
    CHECK(town.buf[(size_t)SITE2_Y * TOWN_W + 111] == 1); /* clipped col */
    printf("ui_panel: seq index fnv1a=%08x\n",
           fnv1a(town.buf, town.bytes));
    CHECK(fnv1a(town.buf, town.bytes) == PIN_SEQ_INDEX_FNV);

    /* path A: ONE palette apply over the combined index surface       */
    d2r_palette pal;
    authored_palette(&pal);
    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *rgbA = (uint32_t *)malloc(npix * sizeof *rgbA);
    d2r_palette_apply(&pal, town.buf, rgbA, npix);
    printf("ui_panel: seq rgb fnv1a=%08x\n",
           fnv1a((uint8_t *)rgbA, npix * sizeof *rgbA));
    CHECK(fnv1a((uint8_t *)rgbA, npix * sizeof *rgbA) == PIN_SEQ_RGB_FNV);

    /* path B: independent per-asset RGB sequential compose            */
    uint32_t *rgbB = (uint32_t *)malloc(npix * sizeof *rgbB);
    surf town2;
    surf_init(&town2, TOWN_W, TOWN_H);
    compose_town(&town2, &n);
    CHECK(n == 50);
    for (uint32_t i = 0; i < npix; i++) rgbB[i] = pal.c[town2.buf[i]];
    for (uint32_t py = 0; py < PANEL_H; py++)
        for (uint32_t px = 0; px < PANEL_W; px++) {
            uint8_t idx = panel_img[py * PANEL_W + px];
            if (!idx) continue;
            int32_t sx1 = SITE1_X + (int32_t)px, sy1 = SITE1_Y + (int32_t)py;
            rgbB[(size_t)sy1 * TOWN_W + (size_t)sx1] = pal.c[idx];
            int32_t sx2 = SITE2_X + (int32_t)px, sy2 = SITE2_Y + (int32_t)py;
            if (sx2 < (int32_t)TOWN_W)
                rgbB[(size_t)sy2 * TOWN_W + (size_t)sx2] = pal.c[idx];
        }
    CHECK(memcmp(rgbA, rgbB, npix * sizeof *rgbA) == 0);

    free(rgbB);
    free(rgbA);
    surf_free(&town2);
    surf_free(&town);
    surf_free(&panel);
    puts("ui_panel: sequential compose hand-exact (conflicts+clip+outside), "
         "path A == path B");
}

/* ------------------------------------------------------------------ *
 * PPM I/O shared with the real smoke: write P6 + FNV over the exact
 * file bytes; parse back strictly ("P6\n<w> <h>\n255\n").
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
    uint8_t *row = (uint8_t *)malloc((size_t)w * 3);
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = rgb32[(size_t)y * w + x];
            row[x * 3 + 0] = d2r_rgba_r(c);
            row[x * 3 + 1] = d2r_rgba_g(c);
            row[x * 3 + 2] = d2r_rgba_b(c);
        }
        size_t bytes = (size_t)w * 3;
        if (fwrite(row, 1, bytes, f) != bytes) {
            free(row); fclose(f); return -1;
        }
        for (size_t i = 0; i < bytes; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    free(row);
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

typedef struct {
    uint32_t w, h;
    uint8_t *bytes; /* w*h*3, as on disk                                */
    uint32_t file_fnv;
} ppm;

static int ppm_read(const char *path, ppm *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long sz = ftell(f);
    if (sz < 15) { fclose(f); return -1; }
    rewind(f);
    uint8_t *raw = (uint8_t *)malloc((size_t)sz);
    if (fread(raw, 1, (size_t)sz, f) != (size_t)sz) {
        free(raw); fclose(f); return -1;
    }
    fclose(f);
    /* strict header: "P6\n<w> <h>\n255\n"                             */
    size_t i = 0;
    if (raw[0] != 'P' || raw[1] != '6') { free(raw); return -1; }
    i = 2;
    uint32_t vals[2];
    for (int v = 0; v < 2; v++) {
        while (i < (size_t)sz && (raw[i] == '\n' || raw[i] == ' ' ||
                                  raw[i] == '\t' || raw[i] == '\r'))
            i++;
        if (i >= (size_t)sz || raw[i] < '0' || raw[i] > '9') {
            free(raw); return -1;
        }
        uint32_t x = 0;
        while (i < (size_t)sz && raw[i] >= '0' && raw[i] <= '9') {
            x = x * 10u + (uint32_t)(raw[i] - '0');
            i++;
        }
        vals[v] = x;
    }
    if (raw[i] != '\n') { free(raw); return -1; }
    i++;
    if (!(raw[i] == '2' && raw[i + 1] == '5' && raw[i + 2] == '5' &&
          raw[i + 3] == '\n')) {
        free(raw); return -1;
    }
    i += 4;
    size_t need = (size_t)vals[0] * vals[1] * 3;
    if ((size_t)sz - i < need) { free(raw); return -1; }
    out->w = vals[0];
    out->h = vals[1];
    out->bytes = raw + i; /* leaked with raw deliberately? NO — see free */
    out->file_fnv = fnv1a(raw, (size_t)sz);
    out->bytes = (uint8_t *)malloc(need);
    memcpy(out->bytes, raw + i, need);
    free(raw);
    return 0;
}

static void ppm_free(ppm *p) { free(p->bytes); p->bytes = NULL; }

static uint32_t ppm_px(const ppm *p, uint32_t x, uint32_t y) {
    const uint8_t *b = p->bytes + ((size_t)y * p->w + x) * 3;
    return d2r_rgba_pack(b[0], b[1], b[2], 0xFF);
}

/* Probe collector: deterministic strided scans classified against the
 * panel index canvases. Each probe is compared PPM-vs-reference RGB.    */
typedef struct { uint32_t x, y; uint32_t want; } probe;

static void check_probes(const ppm *disk, const probe *ps, uint32_t n,
                         const char *what) {
    for (uint32_t k = 0; k < n; k++) {
        uint32_t got = ppm_px(disk, ps[k].x, ps[k].y);
        if (got != ps[k].want) {
            fprintf(stderr,
                    "%s probe %u (%u,%u): ppm %08x want %08x\n", what, k,
                    ps[k].x, ps[k].y, got, ps[k].want);
            exit(1);
        }
        g_checks++;
    }
}

/* ------------------------------------------------------------------ *
 * 3. authored PPM roundtrip: write -> close -> reopen -> parse ->
 *    72 probes (40 opaque / 16 panel-transparent / 16 town-only) plus
 *    the exact-file FNV roundtrip
 * ------------------------------------------------------------------ */

static void test_ppm_roundtrip_authored(void) {
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    CHECK(n == 50);
    surf panel;
    build_panel_surface(&panel);
    CHECK(blit_panel(&town, &panel, SITE1_X, SITE1_Y) == 0);

    d2r_palette pal;
    authored_palette(&pal);
    size_t npix = (size_t)TOWN_W * TOWN_H;
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    d2r_palette_apply(&pal, town.buf, rgb, npix);

    /* run from the repo root; fall back to CWD when the lane dir is
     * not reachable from wherever the binary was launched             */
    const char *path = "build/glm2-ui-panel-compose/authored.ppm";
    FILE *probe_f = fopen(path, "wb");
    if (!probe_f) path = "authored.ppm";
    else fclose(probe_f);
    uint32_t wfnv = 0;
    CHECK(write_ppm(path, rgb, TOWN_W, TOWN_H, &wfnv) == 0);

    ppm disk;
    CHECK(ppm_read(path, &disk) == 0);
    CHECK(disk.w == TOWN_W && disk.h == TOWN_H);
    CHECK(disk.file_fnv == wfnv); /* disk bytes == written bytes         */

    /* reference RGB for probes = the same sequential compose output;
     * probe classes: OP = panel opaque (idx != 0), TR = panel window
     * (idx == 0, town survives), TOWN = untouched town pixels.         */
    probe ps[56 + 16 + 16]; /* op + tr + town targets                    */
    uint32_t np = 0;
    for (uint32_t py = 0; py < PANEL_H && np < 56; py++)
        for (uint32_t px = 0; px < PANEL_W && np < 56; px += 1) {
            uint8_t idx = panel_img[py * PANEL_W + px];
            if (!idx) continue;
            uint32_t x = (uint32_t)SITE1_X + px, y = (uint32_t)SITE1_Y + py;
            ps[np++] = (probe){ x, y, pal.c[idx] };
        }
    uint32_t op = np;
    CHECK(op >= 40);
    for (int32_t py = 1; py < (int32_t)PANEL_H - 1 && np < op + 16; py += 2)
        for (int32_t px = 1; px < (int32_t)PANEL_W - 1 && np < op + 16; px += 2) {
            uint8_t idx = panel_img[py * PANEL_W + px];
            if (idx) continue;
            uint32_t x = (uint32_t)SITE1_X + (uint32_t)px,
                     y = (uint32_t)SITE1_Y + (uint32_t)py;
            ps[np++] = (probe){ x, y, pal.c[town.buf[(size_t)y * TOWN_W + x]] };
        }
    uint32_t tr = np - op;
    CHECK(tr >= 8);
    for (uint32_t y = 0; y < TOWN_H && np < op + tr + 16; y += 1)
        for (uint32_t x = 0; x < TOWN_W && np < op + tr + 16; x += 9) {
            int in_panel = (x >= (uint32_t)SITE1_X &&
                            x < (uint32_t)SITE1_X + PANEL_W &&
                            y < (uint32_t)SITE1_Y + PANEL_H);
            if (in_panel) continue;
            ps[np++] = (probe){ x, y, pal.c[town.buf[(size_t)y * TOWN_W + x]] };
        }
    CHECK(np >= 64);
    check_probes(&disk, ps, np, "authored");
    printf("ui_panel: authored PPM roundtrip %u probes (op=%u tr=%u "
           "town=%u), file FNV roundtrip OK\n", np, op, tr, np - op - tr);

    ppm_free(&disk);
    free(rgb);
    surf_free(&town);
    surf_free(&panel);
}

/* ------------------------------------------------------------------ *
 * 4. blit semantics: opaque option covers map (no index-0 skip);
 *    overlap painter order; empty src rect; NULL options identity
 * ------------------------------------------------------------------ */

static void test_blit_semantics(void) {
    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    surf panel;
    build_panel_surface(&panel);

    /* transparent=0 option: EVERY src pixel (incl. 0) is written      */
    d2r_raster_blit_options opaque_opt;
    memset(&opaque_opt, 0, sizeof opaque_opt);
    opaque_opt.transparent = 0;
    d2r_raster_rect all = { 0, 0, PANEL_W, PANEL_H };
    CHECK(d2r_raster_blit(&town.s, town.bytes, 0, 0, &panel.s, panel.bytes,
                          &all, &opaque_opt) == 0);
    for (uint32_t py = 0; py < PANEL_H; py++)
        for (uint32_t px = 0; px < PANEL_W; px++)
            CHECK(town.buf[py * TOWN_W + px] == panel_img[py * PANEL_W + px]);

    /* overlap: a second transparent blit at the same site leaves the
     * first draw exactly unchanged (0 pixels skip, others overwrite
     * with identical bytes — idempotence of the panel draw)           */
    surf snap;
    surf_init(&snap, TOWN_W, TOWN_H);
    memcpy(snap.buf, town.buf, snap.bytes);
    CHECK(blit_panel(&town, &panel, 0, 0) == 0);
    CHECK(memcmp(town.buf, snap.buf, snap.bytes) == 0);

    /* empty src rect: success, zero writes                            */
    d2r_raster_rect none = { 2, 2, 0, 0 };
    CHECK(d2r_raster_blit(&town.s, town.bytes, 5, 5, &panel.s, panel.bytes,
                          &none, NULL) == 0);
    CHECK(memcmp(town.buf, snap.buf, snap.bytes) == 0);

    /* invalid dst pitch still errors (raster contract preserved)      */
    town.s.pitch = TOWN_W - 1;
    CHECK(d2r_raster_blit(&town.s, town.bytes, 0, 0, &panel.s, panel.bytes,
                          &all, NULL) == D2R_RASTER_ERR_PITCH);
    town.s.pitch = TOWN_W;

    surf_free(&snap);
    surf_free(&town);
    surf_free(&panel);
    puts("ui_panel: blit semantics (opaque option, idempotent overlap, "
         "empty rect, pitch errors)");
}

/* ------------------------------------------------------------------ *
 * 5. determinism: full authored pipeline twice, byte-identical
 * ------------------------------------------------------------------ */

static void test_determinism_authored(void) {
    surf a, b;
    surf_init(&a, TOWN_W, TOWN_H);
    surf_init(&b, TOWN_W, TOWN_H);
    long na = 0, nb = 0;
    compose_town(&a, &na);
    compose_town(&b, &nb);
    surf pa, pb;
    build_panel_surface(&pa);
    build_panel_surface(&pb);
    CHECK(blit_panel(&a, &pa, SITE1_X, SITE1_Y) == 0);
    CHECK(blit_panel(&b, &pb, SITE1_X, SITE1_Y) == 0);
    CHECK(blit_panel(&a, &pa, SITE2_X, SITE2_Y) == 0);
    CHECK(blit_panel(&b, &pb, SITE2_X, SITE2_Y) == 0);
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
    CHECK(fnv1a((uint8_t *)ra, npix * sizeof *ra) == PIN_SEQ_RGB_FNV);

    free(rb);
    free(ra);
    surf_free(&pb);
    surf_free(&pa);
    surf_free(&b);
    surf_free(&a);
    puts("ui_panel: full pipeline deterministic (double run)");
}

/* ------------------------------------------------------------------ *
 * Real-asset smoke (opt-in; build/glm2-ui-panel-compose/sandbox
 * READ-ONLY inputs, PPMs under <outdir>):
 *   ui_panel_compose_test REAL <outdir> <DS1> <pal.dat> <PL2>
 *        <menupanel.DC6> <ctrlpnl7.DC6> <DT1>...
 * Sequential compose of the REAL town + TWO REAL UI panels; the final
 * PPM is re-opened from disk and >=64 probe pixels are verified against
 * the sequential-compose reference (plus the exhaustive opaque-panel
 * rect and whole-file FNV). SKIPs honestly when staging is absent.
 * ------------------------------------------------------------------ */

/* Panel placement (LANE POLICY, see header): the game centers its ESC
 * menu on the screen; this surface is the whole 1616x968 preset window,
 * so the panel is centered on it. The bottom-bar piece sits lower-left
 * with a 40 px margin. Both are deterministic constants.               */
#define MENU_X 748u /* (1616-120)/2                                       */
#define MENU_Y 436u /* (968-96)/2                                         */
#define CTRL_X 40u
#define CTRL_Y 824u /* 968-104-40                                         */

#define PROBE_OP 56u  /* opaque menupanel pixels (rect is 11520 opaque)   */
#define PROBE_TR 24u  /* ctrlpnl7 transparent-over-town pixels (5031 avail)*/
#define PROBE_TOWN 24u /* map-only pixels above the menu panel            */

static int smoke_real(int argc, char **argv) {
    if (argc < 9) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> "
                "<menupanel.DC6> <ctrlpnl7.DC6> <DT1>...\n", argv[0]);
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
        printf("ui_panel_compose smoke: SKIP (no real evidence this run)\n");
        return 0;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);
    /* sibling pins (map_compose / town_palette staging)               */
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    uint32_t nsets = (uint32_t)(argc - 8);
    if (nsets > 16) nsets = 16;
    d2r_dt1 parsed[16];
    const d2r_dt1 *sets[16];
    uint8_t *set_bytes[16];
    size_t set_lens[16];
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        rc = d2r_dt1_from_file(&parsed[s], argv[8 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[8 + s],
                   d2r_dt1_errstr(rc));
            printf("ui_panel_compose smoke: SKIP (no real evidence "
                   "this run)\n");
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[8 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    /* real panels: parse + decode + structural facts (measured)       */
    d2r_dc6 menu_dc, ctrl_dc;
    uint8_t *menu_bytes = NULL, *ctrl_bytes = NULL;
    size_t menu_len = 0, ctrl_len = 0;
    rc = d2r_dc6_from_file(&menu_dc, argv[6], &menu_bytes, &menu_len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[6],
               d2r_dc6_errstr(rc));
        printf("ui_panel_compose smoke: SKIP (no real evidence this run)\n");
        free(ds1_bytes);
        return 0;
    }
    rc = d2r_dc6_from_file(&ctrl_dc, argv[7], &ctrl_bytes, &ctrl_len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[7],
               d2r_dc6_errstr(rc));
        printf("ui_panel_compose smoke: SKIP (no real evidence this run)\n");
        free(menu_bytes); free(ds1_bytes);
        return 0;
    }
    CHECK(menu_dc.directions * menu_dc.frames_per_direction == 1);
    const d2r_dc6_frame *mf = &menu_dc.frames[0];
    CHECK(mf->width == 120 && mf->height == 96);
    surf menu;
    menu.s.w = mf->width; menu.s.h = mf->height; menu.s.pitch = mf->width;
    menu.bytes = (size_t)mf->width * mf->height;
    menu.buf = (uint8_t *)malloc(menu.bytes);
    menu.s.indices = menu.buf;
    CHECK(d2r_dc6_decode_frame(&menu_dc, 0, menu.buf, menu.bytes) ==
          (long)menu.bytes);
    uint32_t menu_zeros = 0;
    uint8_t menu_seen[256] = { 0 };
    for (size_t i = 0; i < menu.bytes; i++) {
        if (!menu.buf[i]) menu_zeros++;
        menu_seen[menu.buf[i]] = 1;
    }
    uint32_t menu_distinct = 0;
    for (int i = 0; i < 256; i++) menu_distinct += menu_seen[i] != 0;
    /* measured facts of this exact frame (pins; see header)           */
    CHECK(menu_zeros == 0);        /* fully opaque                    */
    CHECK(menu_distinct == 87);
    uint32_t menu_fnv = fnv1a(menu.buf, menu.bytes);
    CHECK(menu_fnv == PIN_MENU_DECODE_FNV);
    printf("smoke panel %s frame0: %ux%u opaque=%u/%zu distinct=%u "
           "decode fnv1a=%08x\n", argv[6], mf->width, mf->height,
           (unsigned)menu.bytes - menu_zeros, menu.bytes, menu_distinct,
           menu_fnv);

    CHECK(ctrl_dc.directions * ctrl_dc.frames_per_direction == 6);
    const d2r_dc6_frame *cf = &ctrl_dc.frames[0];
    CHECK(cf->width == 117 && cf->height == 104);
    surf ctrl;
    ctrl.s.w = cf->width; ctrl.s.h = cf->height; ctrl.s.pitch = cf->width;
    ctrl.bytes = (size_t)cf->width * cf->height;
    ctrl.buf = (uint8_t *)malloc(ctrl.bytes);
    ctrl.s.indices = ctrl.buf;
    CHECK(d2r_dc6_decode_frame(&ctrl_dc, 0, ctrl.buf, ctrl.bytes) ==
          (long)ctrl.bytes);
    uint32_t ctrl_zeros = 0;
    for (size_t i = 0; i < ctrl.bytes; i++)
        if (!ctrl.buf[i]) ctrl_zeros++;
    CHECK(ctrl_zeros == 5031); /* measured, this exact frame           */
    uint32_t ctrl_fnv = fnv1a(ctrl.buf, ctrl.bytes);
    CHECK(ctrl_fnv == PIN_CTRL_DECODE_FNV);
    printf("smoke panel %s frame0: %ux%u transparent=%u/%zu "
           "decode fnv1a=%08x\n", argv[7], cf->width, cf->height,
           ctrl_zeros, ctrl.bytes, ctrl_fnv);

    /* real town compose (sibling geometry + pins)                     */
    int64_t min_px = -(int64_t)(map.height - 1) * 16 - 32;
    uint64_t w_px64 = (uint64_t)(map.width + map.height - 1) * 16 + 64;
    uint64_t h_px64 = (uint64_t)(map.width + map.height - 1) * 8 + 192;
    CHECK(w_px64 == 1616 && h_px64 == 968);
    uint32_t w_px = (uint32_t)w_px64, h_px = (uint32_t)h_px64;
    size_t npix = (size_t)w_px * h_px;

    surf town[2];
    memset(town, 0, sizeof town);
    long wr[2] = { 0, 0 };
    uint32_t town_fnv[2] = { 0, 0 };
    for (int rep = 0; rep < 2; rep++) { /* the whole pipeline x2       */
        surf_init(&town[rep], w_px, h_px);
        d2r_map_compose_opts o;
        d2r_map_compose_opts_init(&o);
        o.view_x = (int32_t)min_px;
        o.view_y = -64;
        d2r_map_compose_stats st;
        wr[rep] = d2r_map_compose_multi(&map, sets, nsets, &town[rep].s,
                                        npix, &o, &st);
        if (rep == 0) {
            CHECK(wr[0] == 1342110);
            CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
                  st.hidden_skipped == 29);
        } else {
            CHECK(wr[1] == wr[0]);
        }
        town_fnv[rep] = fnv1a(town[rep].buf, npix);
        CHECK(town_fnv[rep] == 0xa700482du); /* sibling pin            */

        /* panels over the map: sequential painter order               */
        d2r_raster_blit_options t_opt;
        memset(&t_opt, 0, sizeof t_opt);
        t_opt.transparent = 1;
        t_opt.transparent_index = 0;
        d2r_raster_rect menu_all = { 0, 0, mf->width, mf->height };
        d2r_raster_rect ctrl_all = { 0, 0, cf->width, cf->height };
        CHECK(d2r_raster_blit(&town[rep].s, npix, (int32_t)MENU_X,
                              (int32_t)MENU_Y, &menu.s, menu.bytes,
                              &menu_all, &t_opt) == 0);
        CHECK(d2r_raster_blit(&town[rep].s, npix, (int32_t)CTRL_X,
                              (int32_t)CTRL_Y, &ctrl.s, ctrl.bytes,
                              &ctrl_all, &t_opt) == 0);
    }
    CHECK(town_fnv[1] == town_fnv[0]);
    CHECK(memcmp(town[0].buf, town[1].buf, npix) == 0); /* full x2       */
    uint32_t combined_fnv = fnv1a(town[0].buf, npix);
    CHECK(combined_fnv == PIN_COMBINED_INDEX_FNV);
    CHECK(combined_fnv != 0xa700482du); /* the panels must have landed    */
    printf("smoke sequential compose: menupanel@(%u,%u) ctrlpnl7@(%u,%u) "
           "over 1616x968 town (town-only index fnv1a=%08x, sibling pin); "
           "combined index fnv1a=%08x\n", MENU_X, MENU_Y, CTRL_X, CTRL_Y,
           town_fnv[0], combined_fnv);

    /* ONE real palette (ACT1 pal.dat) for map AND panels; PL2 base
     * cross-check (prior-art identity, re-proven on this staging)     */
    d2r_palette pal;
    CHECK(d2r_pal_from_dat_file(&pal, argv[4]) == D2R_PAL_OK);
    uint32_t *rgbA = (uint32_t *)malloc(npix * sizeof *rgbA);
    uint32_t *rgbB = (uint32_t *)malloc(npix * sizeof *rgbB);
    d2r_palette_apply(&pal, town[0].buf, rgbA, npix);
    uint32_t rgb_fnv = fnv1a((uint8_t *)rgbA, npix * sizeof *rgbA);
    CHECK(rgb_fnv == PIN_COMBINED_RGB_FNV);
    d2r_palette_apply(&pal, town[1].buf, rgbB, npix);
    CHECK(memcmp(rgbA, rgbB, npix * sizeof *rgbA) == 0); /* rep x2     */

    /* path B: independent per-asset RGB sequential compose            */
    surf town_ref;
    surf_init(&town_ref, w_px, h_px);
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = (int32_t)min_px;
    o.view_y = -64;
    long wr2 = d2r_map_compose_multi(&map, sets, nsets, &town_ref.s, npix,
                                     &o, NULL);
    CHECK(wr2 == wr[0]);
    for (size_t i = 0; i < npix; i++) rgbB[i] = pal.c[town_ref.buf[i]];
    for (uint32_t py = 0; py < mf->height; py++)
        for (uint32_t px = 0; px < mf->width; px++) {
            uint8_t idx = menu.buf[(size_t)py * mf->width + px];
            if (idx) rgbB[(size_t)(MENU_Y + py) * w_px + MENU_X + px] =
                          pal.c[idx];
        }
    for (uint32_t py = 0; py < cf->height; py++)
        for (uint32_t px = 0; px < cf->width; px++) {
            uint8_t idx = ctrl.buf[(size_t)py * cf->width + px];
            if (idx) rgbB[(size_t)(CTRL_Y + py) * w_px + CTRL_X + px] =
                          pal.c[idx];
        }
    CHECK(memcmp(rgbA, rgbB, npix * sizeof *rgbA) == 0); /* A == B     */
    printf("smoke path A == path B: indexed-blit-then-apply == per-asset "
           "RGB sequential compose (whole %ux%u buffer)\n", w_px, h_px);

    /* PL2 base tier: identical palette -> identical render            */
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    CHECK(d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len) ==
          D2R_PAL_OK);
    CHECK(pl2_len == D2R_PL2_SIZE);
    d2r_palette base;
    CHECK(d2r_pl2_base_palette(&pl2, &base) == D2R_PAL_OK);
    uint32_t *rgb2 = (uint32_t *)malloc(npix * sizeof *rgb2);
    d2r_palette_apply(&base, town[0].buf, rgb2, npix);
    CHECK(memcmp(rgb2, rgbA, npix * sizeof *rgb2) == 0);
    free(pl2_bytes);
    printf("smoke palette honesty: ONE ACT1 palette (pal.dat; PL2 base "
           "identical) applied to map AND panels; rgb fnv1a=%08x\n",
           rgb_fnv);

    /* final PPM: write, close, RE-OPEN from disk, verify probes       */
    char path[512];
    snprintf(path, sizeof path, "%s/townE1_menupanel_ctrlpnl7.ppm", outdir);
    uint32_t wfnv = 0;
    CHECK(write_ppm(path, rgbA, w_px, h_px, &wfnv) == 0);
    CHECK(wfnv == PIN_PPM_FILE_FNV);
    ppm disk;
    CHECK(ppm_read(path, &disk) == 0);
    CHECK(disk.w == w_px && disk.h == h_px);
    CHECK(disk.file_fnv == wfnv); /* disk roundtrip byte-truth          */
    printf("smoke ppm %s: file fnv1a=%08x (read-back matches)\n", path,
           wfnv);

    /* exhaustive: the whole opaque menupanel rect, at index level AND
     * on the PPM strided sample, plus >=64 classified probes vs the
     * sequential reference                                            */
    for (uint32_t py = 0; py < mf->height; py++)
        for (uint32_t px = 0; px < mf->width; px++) {
            uint8_t idx = menu.buf[(size_t)py * mf->width + px];
            CHECK(idx != 0); /* the pinned full-opacity fact             */
            CHECK(rgbA[(size_t)(MENU_Y + py) * w_px + MENU_X + px] ==
                  pal.c[idx]);
        }
    printf("smoke menupanel rect exhaustive: %u/%u pixels == pal.c[panel "
           "index]\n", (unsigned)menu.bytes, (unsigned)menu.bytes);

    probe ps[PROBE_OP + PROBE_TR + PROBE_TOWN];
    uint32_t np = 0;
    for (uint32_t py = 0; py < mf->height && np < PROBE_OP; py += 3)
        for (uint32_t px = 0; px < mf->width && np < PROBE_OP; px += 5) {
            uint8_t idx = menu.buf[(size_t)py * mf->width + px];
            if (!idx) continue;
            ps[np++] = (probe){ MENU_X + px, MENU_Y + py, pal.c[idx] };
        }
    CHECK(np == PROBE_OP);
    for (uint32_t py = 0; py < cf->height && np < PROBE_OP + PROBE_TR;
         py += 2)
        for (uint32_t px = 0; px < cf->width && np < PROBE_OP + PROBE_TR;
             px += 2) {
            uint8_t idx = ctrl.buf[(size_t)py * cf->width + px];
            if (idx) continue;
            uint32_t x = CTRL_X + px, y = CTRL_Y + py;
            /* panel transparent -> the map pixel must survive         */
            ps[np++] = (probe){
                x, y,
                pal.c[town_ref.buf[(size_t)y * w_px + x]] };
        }
    uint32_t ntr = np - PROBE_OP;
    CHECK(ntr == PROBE_TR);
    for (uint32_t y = 100; y < 400 && np < PROBE_OP + PROBE_TR + PROBE_TOWN;
         y += 53)
        for (uint32_t x = 200; x < 1400 &&
                             np < PROBE_OP + PROBE_TR + PROBE_TOWN;
             x += 97)
            ps[np++] = (probe){
                x, y, pal.c[town_ref.buf[(size_t)y * w_px + x]] };
    CHECK(np == PROBE_OP + PROBE_TR + PROBE_TOWN);
    CHECK(np >= 64); /* the mission bar (104 probes here)               */
    check_probes(&disk, ps, np, "real");
    printf("smoke ppm probes: %u/%u match (op=%u panelB-transparent=%u "
           "town-only=%u)\n", np, np, PROBE_OP, ntr, PROBE_TOWN);

    ppm_free(&disk);
    free(rgb2);
    free(rgbB);
    free(rgbA);
    surf_free(&town_ref);
    surf_free(&town[1]);
    surf_free(&town[0]);
    free(ctrl.buf);
    free(menu.buf);
    d2r_dc6_free(&ctrl_dc);
    d2r_dc6_free(&menu_dc);
    free(ctrl_bytes);
    free(menu_bytes);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("ui_panel_compose smoke: OK\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_panel_fixture();
    test_sequential_authored();
    test_ppm_roundtrip_authored();
    test_blit_semantics();
    test_determinism_authored();
    printf("ui_panel_compose: PASS (%d checks)\n", g_checks);
    return 0;
}
