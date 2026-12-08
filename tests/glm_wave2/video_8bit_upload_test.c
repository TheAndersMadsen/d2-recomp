/* video_8bit_upload_test.c — composite -> 8-bit driver-surface upload path
 * (wave-44 lane glm2-video-8bit-upload; TOWN_PALETTE_CHECK.md PROPOSAL 2
 * extended to sprites per sprite-over-map PROPOSALS 3).
 *
 * Wave-44 lane-test convention: NOT under the `make runtime` per-module
 * wildcard (it composes many production modules + the guest plumbing).
 * Build & run directly with the full link set:
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/video_8bit_upload_test.c runtime/src/d2gfx_driver.c \
 *     runtime/src/cpu.c runtime/src/pe_image.c runtime/src/dispatch.c \
 *     runtime/src/address_space.c runtime/src/map_compose.c runtime/src/ds1.c \
 *     runtime/src/dt1.c runtime/src/tile_blit.c runtime/src/raster.c \
 *     runtime/src/palette.c runtime/src/d2pal.c runtime/src/dc6.c
 *   ./out                      # authored tier (deterministic, no game bytes)
 *
 * Real-asset tier (explicit; READ-ONLY staging copied to the lane sandbox
 * with `cp --reflink=always`; PPMs under build/ only; SKIPs if a file is
 * absent — build/<lane>/sandbox may be pruned per FLEET rule 5b):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPLALITNUHTH.DC6> <MPRALITNUHTH.DC6> <MPTRLITNUHTH.DC6>
 *
 * WHAT IS PROVEN (stated, then asserted — no wishful semantics):
 *  - Compose-to-driver wiring (PROPOSAL 2, zero copy): a d2r_surface whose
 *    .indices points AT the native driver's 8-bit guest framebuffer
 *    (d2r_mem_host_ptr of D2R_D2GFX_FB_VA) accepts d2r_map_compose and
 *    d2r_raster_blit writes directly; afterwards the framebuffer bytes ==
 *    the same compose/blit into a standalone buffer, byte-exact, per
 *    variant (FNV-pinned). This is the PORTABLE driver path — not the
 *    original game's DDraw/GDI backend; no on-screen claim of any kind.
 *  - Frame path: StartDraw/EndDraw/Blit (slots 6/7/8) through the REAL
 *    present_frame: palette LUT -> 32-bit shadow -> upload_indices ->
 *    present on a capturing backend. Captured 32-bit frame ==
 *    d2r_palette_apply of the framebuffer snapshot, byte-exact, per
 *    variant. The Mode A contract (src32 != NULL) is asserted on every
 *    upload the driver makes.
 *  - RGB sanity: GetBackBuffer (slot 10) packed R,G,B readback == the
 *    palette LUT of the same framebuffer, whole-buffer exact.
 *  - Mode B raw-index upload (DEFINED here, per video_driver.h's
 *    "src32==NULL contract, backend-defined"): the backend resolves raw
 *    index bytes from an index surface bound out-of-band (its own index
 *    store; here the driver framebuffer snapshot), copies the rect
 *    row-wise, and clamps rects to its surface. Verified at the portable
 *    vtable + d2r_dirty_flush level. d2gfx present_frame today always
 *    sends the Mode A shadow; wiring the one-line Mode B branch into
 *    slot 8 is a PROPOSAL, deliberately not done in this test-only lane.
 *  - Untouched background: compose/tile_blit never write index 0, so a
 *    0x2A-prefilled framebuffer keeps its background bytes through
 *    compose AND present (untouched px -> pal.c[0x2A] on the wire).
 *  - Determinism: every authored artifact is produced twice (independent
 *    passes) and compared byte-exact; the REAL tier recomposes and
 *    re-presents once and compares against the first frame.
 *
 * Cross-lane pins asserted (stable, from landed lanes): authored 2x2 town
 * a7cf1189 / RGB d6449ca1 / 0x2A bg 48b5eb6d (town-palette-check), authored
 * sprite decode 11c61822 (sprite-over-map), real town compose a700482d
 * (map-compose), real unit canvas 0ffbc399 + composite 1394edfe and the
 * three MP DC6 decode pins (sprite-over-map).
 *
 * Pin derivation: build with -DVUP_PINS_UNVERIFIED to print actual FNVs
 * instead of asserting them (how every PIN_* below was obtained).
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/d2gfx_driver.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (vec + byte-exact DT1/DS1/DC6 encoders, per
 * map_compose_test / sprite_over_map_test conventions)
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
 * the -DVUP_PINS_UNVERIFIED derivation run instead. */
#ifdef VUP_PINS_UNVERIFIED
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

/* Same blit onto a raw surface view (the driver framebuffer alias). */
static int blit_surface(d2r_surface *dst, size_t dst_bytes, int32_t dx,
                        int32_t dy, const surf *src) {
    d2r_raster_rect full = { 0, 0, src->s.w, src->s.h };
    return d2r_raster_blit(dst, dst_bytes, dx, dy, &src->s, src->bytes,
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
 * (its index/RGB/0x2A pins carry over as cross-lane facts) plus its
 * 9x7 authored DC6 sprite.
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
 * (0,0)->(32,0) (0,1)->(48,8) (1,0)->(16,8) (1,1)->(32,16); 50 px.   */
#define TOWN_W 112u
#define TOWN_H 64u
#define TOWN_VIEW_X (-32)
#define TOWN_VIEW_Y 0

/* Authored 9x7 DC6 sprite: 18 opaque pixels, 0 = transparent.       */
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
/* bottom-left rule: sprite px (x,y) -> surface (ax+ox+x, ay-oy-h+y).
 * Anchor A (32,16) = iso cell (1,1): dst (29,7), cols [29,38) rows
 * [7,14) of the town canvas — inside the 640x480 fb too.            */
#define SPR_AX 32
#define SPR_AY 16

/* Cross-lane pins over the authored fixtures (landed lanes).        */
#define PIN_TOWN_INDEX_FNV  0xa7cf1189u /* 2x2 town, 0 bg               */
#define PIN_TOWN_2A_FNV     0x48b5eb6du /* 2x2 town, 0x2A bg            */
#define PIN_TOWN_RGB_FNV    0xd6449ca1u /* 2x2 town RGB, auth. palette  */
#define PIN_SPR_DECODE_FNV  0x11c61822u /* 63-byte sprite canvas        */

/* New pins (this lane): driver-framebuffer upload artifacts.
 * 640x480 authored fb: town/sprite at the 2x2-town origin; 1344x700
 * real fb: the town view rows [0,700) x cols [0,1344).               */
#ifndef PIN_FB_AUTH_TOWN_FNV
#define PIN_FB_AUTH_TOWN_FNV 0x4a2cd849u /* 640x480 fb, town, 0 bg          */
#endif
#ifndef PIN_FB_AUTH_SPR_FNV
#define PIN_FB_AUTH_SPR_FNV 0x2a4232c2u /* 640x480 fb, town+sprite, 0 bg   */
#endif
#ifndef PIN_CAP_AUTH_TOWN_FNV
#define PIN_CAP_AUTH_TOWN_FNV 0x16304e21u /* captured 32-bit frame, town     */
#endif
#ifndef PIN_CAP_AUTH_SPR_FNV
#define PIN_CAP_AUTH_SPR_FNV 0x6c6515beu /* captured 32-bit frame, +sprite  */
#endif
#ifndef PIN_FB_REAL_TOWN_FNV
#define PIN_FB_REAL_TOWN_FNV 0x2d9bb490u /* 1344x700 fb, real town, 0 bg    */
#endif
#ifndef PIN_FB_REAL_SPR_FNV
#define PIN_FB_REAL_SPR_FNV 0xa8170147u /* 1344x700 fb, real town+sprite   */
#endif
#ifndef PIN_CAP_REAL_TOWN_FNV
#define PIN_CAP_REAL_TOWN_FNV 0x8174d765u /* captured 32-bit frame, real town */
#endif
#ifndef PIN_CAP_REAL_SPR_FNV
#define PIN_CAP_REAL_SPR_FNV 0x7bf0907du /* captured 32-bit frame, +sprite  */
#endif
#ifndef PIN_RGB_REAL_SPR_FNV
#define PIN_RGB_REAL_SPR_FNV 0xcdcb9a55u /* slot-10 RGB readback, +sprite   */
#endif
#ifndef PIN_PPM_REAL_TOWN_FNV
#define PIN_PPM_REAL_TOWN_FNV 0x74ea6b86u /* town_uploaded.ppm file          */
#endif
#ifndef PIN_PPM_REAL_SPR_FNV
#define PIN_PPM_REAL_SPR_FNV 0x53dc6a76u /* town_sprite_uploaded.ppm file   */
#endif
#ifndef PIN_PPM_REAL_CROP_FNV
#define PIN_PPM_REAL_CROP_FNV 0x1a22e55bu /* unit_crop_uploaded.ppm file     */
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

/* Compose the authored 2x2 town onto ANY surface (the point of this
 * lane: dst may alias the driver framebuffer). */
static void compose_town_into(d2r_surface *dst, size_t dst_bytes, long *out_n) {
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
    *out_n = d2r_map_compose(&map, &dt1, dst, dst_bytes, &o, NULL);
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

/* Decode the authored DC6 sprite through the production decoder. */
static void decode_authored_sprite(surf *sf) {
    vec file;
    file.buf = NULL; file.len = file.cap = 0;
    test_frame fr = { 0, SPR_W, SPR_H, SPR_OX, SPR_OY, sprite_img };
    build_dc6(&file, &fr, 1);
    d2r_dc6 dc6;
    CHECK(d2r_dc6_parse(&dc6, file.buf, file.len) == D2R_DC6_OK);
    CHECK(dc6.directions == 1 && dc6.frames_per_direction == 1);
    CHECK(dc6.frames[0].width == SPR_W && dc6.frames[0].height == SPR_H);
    surf_init(sf, SPR_W, SPR_H);
    CHECK(d2r_dc6_decode_frame(&dc6, 0, sf->buf, sf->bytes) == (long)sf->bytes);
    d2r_dc6_free(&dc6);
    vec_free(&file);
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
    if (fprintf(f, "%s", hdr) != hl) { fclose(f); return -1; }
    uint32_t fnv = 2166136261u;
    for (int i = 0; i < hl; i++) {
        fnv ^= (uint8_t)hdr[i];
        fnv *= 16777619u;
    }
    uint8_t *row = (uint8_t *)malloc((size_t)w * 3);
    if (!row) { fclose(f); return -1; }
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = rgb32[(size_t)y * w + x];
            row[x * 3 + 0] = d2r_rgba_r(c);
            row[x * 3 + 1] = d2r_rgba_g(c);
            row[x * 3 + 2] = d2r_rgba_b(c);
        }
        size_t bytes = (size_t)w * 3;
        if (fwrite(row, 1, bytes, f) != bytes) {
            free(row);
            fclose(f);
            return -1;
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

/* Read a P6 file back; the header must equal "P6\n<w> <h>\n255\n" and
 * exactly w*h*3 pixel bytes must follow. */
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
 * Guest harness: call driver slots exactly as D2Gfx does (per
 * d2gfx_driver_test.c: fastcall regs + guest stack args + return
 * address, through d2r_dispatch at [[0x7C0D48] + 4*slot]).
 * ------------------------------------------------------------------ */

/* dispatch.c's thread hook needs a TEB provider (winshim in production). */
static d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) { d2r_teb *o = fake_teb; fake_teb = teb; return o; }

static int g_traps;
static char g_last_trap[256];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    g_traps++;
    snprintf(g_last_trap, sizeof g_last_trap, "%s", what ? what : "");
}

static d2r_memory *M;
static d2r_cpu C;

static uint32_t rd(uint32_t a) { return d2r_load32(M, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(M, a, v, 0); }

#define DATA_PAGE    0x0072C000u   /* settings, helpers, mode array */
#define SETTINGS     0x0072C098u
#define GFX_PAGE     0x007C0000u   /* 0x7C0D48 lives here */
#define HEAP         0x10000000u   /* fixture objects */
#define PAL_VA       (HEAP + 0x0000u)
#define RGB_VA       (HEAP + 0x40000u)  /* slot-10 readback target */
#define HEAP_SIZE    0x00400000u
#define RET_ADDR     0x00401234u        /* "caller" return address  */

static void dummy_fn(d2r_cpu *c) { (void)c; }
static const d2r_target g_game[1] = { { RET_ADDR, dummy_fn } };

static uint32_t slot(uint32_t idx, uint32_t ecx, uint32_t edx,
                     const uint32_t *stack, uint32_t n) {
    uint32_t table = rd(D2R_D2GFX_ACTIVE_PTR);
    uint32_t target = rd(table + 4u * idx);
    uint32_t esp0 = (uint32_t)d2r_reg_get(&C, D2R_REG_ESP, 4), esp = esp0;
    for (uint32_t i = n; i-- > 0;) { esp -= 4; wr(esp, stack[i]); }
    esp -= 4;
    wr(esp, RET_ADDR);
    d2r_reg_put(&C, D2R_REG_ESP, 4, esp);
    d2r_reg_put(&C, D2R_REG_ECX, 4, ecx);
    d2r_reg_put(&C, D2R_REG_EDX, 4, edx);
    d2r_reg_put(&C, D2R_REG_EIP, 4, target);
    d2r_dispatch(&C, target, 0x004F3000u);
    const d2r_d2gfx_slot_abi *abi = d2r_d2gfx_slot_info(idx);
    CHECK((uint32_t)d2r_reg_get(&C, D2R_REG_EIP, 4) == RET_ADDR);
    CHECK((uint32_t)d2r_reg_get(&C, D2R_REG_ESP, 4) ==
          esp + 4u + 4u * abi->stack_dwords); /* callee popped its args */
    d2r_reg_put(&C, D2R_REG_ESP, 4, esp0);
    return (uint32_t)d2r_reg_get(&C, D2R_REG_EAX, 4);
}
#define S(...) (const uint32_t[]){__VA_ARGS__}, (uint32_t)(sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
#define NOSTACK NULL, 0

static void setup_guest(void) {
    M = d2r_mem_reserve();
    CHECK(M != NULL);
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    CHECK(d2r_mem_map(M, DATA_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, GFX_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, HEAP, HEAP_SIZE, rw) == 0);
    /* the shipped per-mode array: {0, GDI, 0, DDraw, Glide, 0, D3D, 0} */
    const uint32_t modes[8] = {0, 0x747E00u, 0, 0x72D8E8u, 0x72D390u, 0, 0x747880u, 0};
    for (uint32_t m = 0; m < 8; m++) wr(D2R_D2GFX_MODE_TABLE + 4 * m, modes[m]);
    const uint32_t settings[6] = {0, 1, 0, 155, 1, 1};
    for (uint32_t i = 0; i < 6; i++) wr(SETTINGS + 4 * i, settings[i]);
    d2r_dispatch_init(M, g_game, 0);
    d2r_cpu_set_trap(count_trap, NULL);
    CHECK(d2r_thread_setup_main(&C, M) == 0);
}

static void install_driver(void) {
    int patched = d2r_d2gfx_install(M, g_game, 1, D2R_D2GFX_MODES_DEFAULT);
    CHECK(patched == 2);
    /* D2Gfx init selects the table for mode 1 into 0x7C0D48. */
    wr(D2R_D2GFX_ACTIVE_PTR, rd(D2R_D2GFX_MODE_TABLE + 4 * 1));
}

/* The driver's live 8-bit framebuffer (guest memory, host view). */
static uint8_t *fb_host_view(uint32_t *w, uint32_t *h) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.fb_va != 0 && in.width != 0 && in.height != 0);
    *w = in.width;
    *h = in.height;
    return d2r_mem_host_ptr(M, in.fb_va, in.width * in.height);
}

/* Push a d2r_palette through slot 28 (PALETTEENTRY {R,G,B,flags}). */
static void driver_set_palette(const d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = pal->c[i];
        wr(PAL_VA + 4 * i, (uint32_t)d2r_rgba_r(c) |
                           ((uint32_t)d2r_rgba_g(c) << 8) |
                           ((uint32_t)d2r_rgba_b(c) << 16) | 0x04000000u);
    }
    CHECK(slot(28, PAL_VA, 0, NOSTACK) == 0);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(memcmp(in.palette.c, pal->c, sizeof pal->c) == 0);
}

/* One frame: StartDraw(no clear) / EndDraw / Blit(present). */
static void driver_frame(void) {
    CHECK(slot(6, 0, 0, S(0, 0)) == 1);
    CHECK(slot(7, 0, 0, NOSTACK) == 1);
    CHECK(slot(8, 0, 0, NOSTACK) == 1);
}

/* ------------------------------------------------------------------ *
 * Mode A capture backend: records every vtable call, snapshots the
 * uploaded 32-bit shadow, asserts the src32!=NULL contract.
 * ------------------------------------------------------------------ */

typedef struct cap {
    int created, destroyed, palettes, presents, uploads;
    uint32_t w, h;
    uint32_t *pix;
    d2r_palette pal;
} cap;

static int  cap_create(void *ctx, uint32_t w, uint32_t h);
static void cap_destroy(void *ctx, int h);
static void cap_palette(void *ctx, const d2r_palette *p);
static void cap_upload(void *ctx, int h, const uint32_t *src, uint32_t pitch,
                       const d2r_rect *r);
static void cap_present(void *ctx, int h);

static cap g_cap;
static d2r_video_backend g_cap_vb = {
    "capture32", &g_cap, cap_create, cap_destroy, cap_palette,
    cap_upload, cap_present
};

static int cap_create(void *ctx, uint32_t w, uint32_t h) {
    cap *k = ctx;
    k->created++;
    k->w = w; k->h = h;
    free(k->pix);
    k->pix = (uint32_t *)calloc((size_t)w * h + 1, 4);
    CHECK(k->pix != NULL);
    return 7;
}
static void cap_destroy(void *ctx, int h) { (void)h; ((cap *)ctx)->destroyed++; }
static void cap_palette(void *ctx, const d2r_palette *p) {
    cap *k = ctx;
    k->palettes++;
    k->pal = *p;
}
static void cap_upload(void *ctx, int h, const uint32_t *src, uint32_t pitch,
                       const d2r_rect *r) {
    cap *k = ctx;
    CHECK(h > 0);
    CHECK(src != NULL);          /* Mode A: the driver sends the shadow */
    CHECK(r->x + r->w <= k->w && r->y + r->h <= k->h);
    k->uploads++;
    for (uint32_t y = 0; y < r->h; y++)
        memcpy(k->pix + (size_t)(r->y + y) * k->w + r->x,
               src + (size_t)(r->y + y) * pitch + r->x, (size_t)r->w * 4);
}
static void cap_present(void *ctx, int h) { (void)h; ((cap *)ctx)->presents++; }

/* ------------------------------------------------------------------ *
 * Mode B raw-index backend (DEFINED here, per video_driver.h's
 * "src32==NULL contract, backend-defined"): the backend resolves raw
 * index bytes from the index surface bound below (its own index store;
 * here the driver framebuffer snapshot), copies the rect row-wise and
 * clamps rects to its surface (backend-defined clip).
 * ------------------------------------------------------------------ */

typedef struct mb8 {
    const uint8_t *indices;   /* bound raw-index surface               */
    uint32_t pitch;
    uint32_t w, h;
    uint8_t *frame;           /* backend's 8-bit store                 */
    uint32_t uploads, clamps, presents, palettes;
    uint64_t px;
} mb8;

static void mb8_bind(mb8 *k, const uint8_t *indices, uint32_t pitch,
                     uint32_t w, uint32_t h) {
    k->indices = indices;
    k->pitch = pitch;
    k->w = w;
    k->h = h;
}
static int mb8_create(void *ctx, uint32_t w, uint32_t h) {
    mb8 *k = ctx;
    k->w = w;
    k->h = h;
    free(k->frame);
    k->frame = (uint8_t *)calloc((size_t)w * h + 1, 1);
    CHECK(k->frame != NULL);
    return 9;
}
static void mb8_destroy(void *ctx, int h) { (void)ctx; (void)h; }
static void mb8_set_palette(void *ctx, const d2r_palette *p) {
    (void)p;
    ((mb8 *)ctx)->palettes++;
}
static void mb8_upload(void *ctx, int h, const uint32_t *src32,
                       uint32_t src_pitch_px, const d2r_rect *r) {
    mb8 *k = ctx;
    (void)h;
    (void)src_pitch_px;
    CHECK(src32 == NULL);        /* Mode B: raw-index upload contract   */
    CHECK(k->indices != NULL);   /* bound surface required              */
    d2r_rect c = *r;
    if (c.x >= k->w || c.y >= k->h) return; /* fully outside: no-op     */
    if (c.x + c.w > k->w) { c.w = k->w - c.x; k->clamps++; }
    if (c.y + c.h > k->h) { c.h = k->h - c.y; k->clamps++; }
    k->uploads++;
    k->px += (uint64_t)c.w * c.h;
    for (uint32_t y = 0; y < c.h; y++)
        memcpy(k->frame + (size_t)(c.y + y) * k->w + c.x,
               k->indices + (size_t)(c.y + y) * k->pitch + c.x, c.w);
}
static void mb8_present(void *ctx, int h) { (void)h; ((mb8 *)ctx)->presents++; }

static d2r_video_backend mb8_backend(mb8 *k) {
    d2r_video_backend vb = { "mode-b-raw8", k, mb8_create, mb8_destroy,
                             mb8_set_palette, mb8_upload, mb8_present };
    return vb;
}

/* Verify slot 10 (GetBackBuffer packed R,G,B) against an independent
 * apply+unpack of an fb snapshot. Returns the RGB buffer FNV. */
static uint32_t check_slot10_rgb(const d2r_palette *pal,
                                 const uint8_t *fb, uint32_t w, uint32_t h) {
    size_t n = (size_t)w * h;
    CHECK(slot(10, RGB_VA, 0, NOSTACK) == 1); /* fills RGB_VA, 3 B/px   */
    uint8_t *exp = (uint8_t *)malloc(n * 3);
    CHECK(exp != NULL);
    for (size_t i = 0; i < n; i++) {
        uint32_t c = pal->c[fb[i]];
        exp[i * 3 + 0] = d2r_rgba_r(c);
        exp[i * 3 + 1] = d2r_rgba_g(c);
        exp[i * 3 + 2] = d2r_rgba_b(c);
    }
    const uint8_t *got = d2r_mem_host_ptr(M, RGB_VA, (uint32_t)(n * 3));
    CHECK(memcmp(got, exp, n * 3) == 0);
    uint32_t fnv = fnv1a(got, n * 3);
    free(exp);
    return fnv;
}

/* ------------------------------------------------------------------ *
 * Authored tier: compose+sprite INTO the driver framebuffer (zero
 * copy), present through the real frame path, verify every stage.
 * Runs twice (independent passes); callers compare the snapshots.
 * ------------------------------------------------------------------ */

typedef struct auth_snap {
    uint8_t *fb_town, *fb_spr;        /* 640x480 driver fb snapshots   */
    uint32_t *cap_town, *cap_spr;     /* captured 32-bit frames        */
    uint8_t *rgb_town;                /* slot-10 RGB readback (town)   */
} auth_snap;

#define AUTH_FB_BYTES ((size_t)640 * 480)

static void snap_alloc(auth_snap *s) {
    s->fb_town = (uint8_t *)malloc(AUTH_FB_BYTES);
    s->fb_spr = (uint8_t *)malloc(AUTH_FB_BYTES);
    s->cap_town = (uint32_t *)malloc(AUTH_FB_BYTES * 4);
    s->cap_spr = (uint32_t *)malloc(AUTH_FB_BYTES * 4);
    s->rgb_town = (uint8_t *)malloc(AUTH_FB_BYTES * 3);
    CHECK(s->fb_town && s->fb_spr && s->cap_town && s->cap_spr &&
          s->rgb_town);
}

static void snap_free(auth_snap *s) {
    free(s->fb_town); free(s->fb_spr); free(s->cap_town); free(s->cap_spr);
    free(s->rgb_town);
}

static void test_authored(const auth_snap *snap) {
    /* -- the authored composed town, standalone (cross-lane pins) -- */
    surf town, town2a;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town_into(&town.s, town.bytes, &n);
    CHECK(n == 50);
    CHECK(fnv1a(town.buf, town.bytes) == PIN_TOWN_INDEX_FNV);
    surf_init(&town2a, TOWN_W, TOWN_H);
    memset(town2a.buf, 0x2A, town2a.bytes);
    compose_town_into(&town2a.s, town2a.bytes, &n);
    CHECK(n == 50);
    CHECK(fnv1a(town2a.buf, town2a.bytes) == PIN_TOWN_2A_FNV);

    d2r_palette pal;
    authored_palette(&pal);
    uint32_t *rgb = (uint32_t *)malloc((size_t)TOWN_W * TOWN_H * 4);
    CHECK(rgb != NULL);
    d2r_palette_apply(&pal, town.buf, rgb, (size_t)TOWN_W * TOWN_H);
    CHECK(fnv1a((uint8_t *)rgb, (size_t)TOWN_W * TOWN_H * 4) ==
          PIN_TOWN_RGB_FNV);
    free(rgb);

    surf spr;
    decode_authored_sprite(&spr);
    CHECK(fnv1a(spr.buf, spr.bytes) == PIN_SPR_DECODE_FNV);

    /* -- create the 640x480 driver surface, push the palette -- */
    CHECK(slot(3, 0x1234u, 0, NOSTACK) == 1); /* CreateSurface 640x480 */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.width == 640 && in.height == 480 && in.fb_va == D2R_D2GFX_FB_VA);
    driver_set_palette(&pal);

    uint32_t fw, fh;
    uint8_t *fbp = fb_host_view(&fw, &fh);
    CHECK(fw == 640 && fh == 480);
    d2r_surface alias;
    d2r_surface_init(&alias, TOWN_W, TOWN_H, fw, fbp); /* PROPOSAL 2   */
    d2r_surface fbview;
    d2r_surface_init(&fbview, fw, fh, fw, fbp);
    d2r_rect full = { 0, 0, fw, fh };
    uint32_t *exp32 = (uint32_t *)malloc((size_t)fw * fh * 4);
    uint8_t *expfb = (uint8_t *)malloc((size_t)fw * fh);
    CHECK(exp32 != NULL && expfb != NULL);

    /* == variant 1: plain town, composed INTO the driver fb ==      */
    memset(fbp, 0, (size_t)fw * fh);
    compose_town_into(&alias, (size_t)fw * fh, &n);
    CHECK(n == 50);
    for (uint32_t y = 0; y < TOWN_H; y++) /* zero-copy wiring: rows == */
        CHECK(memcmp(fbp + (size_t)y * fw, town.buf + (size_t)y * TOWN_W,
                     TOWN_W) == 0);
    PIN_EQ(fnv1a(fbp, (size_t)fw * fh), PIN_FB_AUTH_TOWN_FNV);

    int u0 = g_cap.uploads, p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    memcpy(snap->fb_town, fbp, (size_t)fw * fh);
    memcpy(snap->cap_town, g_cap.pix, (size_t)fw * fh * 4);
    d2r_palette_apply_rect(&pal, &fbview, exp32, fw, &full);
    CHECK(memcmp(snap->cap_town, exp32, (size_t)fw * fh * 4) == 0);
    PIN_EQ(fnv1a((uint8_t *)snap->cap_town, (size_t)fw * fh * 4),
           PIN_CAP_AUTH_TOWN_FNV);
    /* RGB sanity through the driver's own readback slot             */
    uint32_t rgbfnv = check_slot10_rgb(&pal, snap->fb_town, fw, fh);
    memcpy(snap->rgb_town, d2r_mem_host_ptr(M, RGB_VA, fw * fh * 3),
           (size_t)fw * fh * 3);
    CHECK(rgbfnv == fnv1a(snap->rgb_town, (size_t)fw * fh * 3));

    /* == untouched-background pass: 0x2A prefill survives ==        */
    memset(fbp, 0x2A, (size_t)fw * fh);
    compose_town_into(&alias, (size_t)fw * fh, &n);
    CHECK(n == 50);
    for (uint32_t y = 0; y < TOWN_H; y++)
        CHECK(memcmp(fbp + (size_t)y * fw, town2a.buf + (size_t)y * TOWN_W,
                     TOWN_W) == 0);
    driver_frame();
    CHECK(g_cap.pix[0] == pal.c[0x2A]);   /* untouched px on the wire */
    for (uint32_t y = 0; y < TOWN_H; y += 9) /* drawn + untouched px   */
        for (uint32_t x = 0; x < TOWN_W; x += 13)
            CHECK(g_cap.pix[(size_t)y * fw + x] ==
                  pal.c[town2a.buf[(size_t)y * TOWN_W + x]]);

    /* == variant 2: authored sprite blitted INTO the driver fb ==   */
    memset(fbp, 0, (size_t)fw * fh);
    compose_town_into(&alias, (size_t)fw * fh, &n);
    CHECK(blit_surface(&fbview, (size_t)fw * fh, SPR_AX + SPR_OX,
                       SPR_AY - SPR_OY - (int)SPR_H, &spr) == D2R_RASTER_OK);
    memcpy(expfb, snap->fb_town, (size_t)fw * fh);
    for (uint32_t y = 0; y < SPR_H; y++)
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (s)
                CHECK(fbp[(size_t)(7 + y) * fw + (29 + x)] == s);
            else
                CHECK(fbp[(size_t)(7 + y) * fw + (29 + x)] ==
                      snap->fb_town[(size_t)(7 + y) * fw + (29 + x)]);
        }
    for (uint32_t y = 0; y < SPR_H; y++) /* rebuild the exact expect   */
        for (uint32_t x = 0; x < SPR_W; x++) {
            uint8_t s = sprite_img[y * SPR_W + x];
            if (s) expfb[(size_t)(7 + y) * fw + (29 + x)] = s;
        }
    CHECK(memcmp(fbp, expfb, (size_t)fw * fh) == 0); /* whole-fb exact */
    PIN_EQ(fnv1a(fbp, (size_t)fw * fh), PIN_FB_AUTH_SPR_FNV);

    u0 = g_cap.uploads; p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    memcpy(snap->fb_spr, fbp, (size_t)fw * fh);
    memcpy(snap->cap_spr, g_cap.pix, (size_t)fw * fh * 4);
    d2r_surface_init(&fbview, fw, fh, fw, snap->fb_spr);
    d2r_palette_apply_rect(&pal, &fbview, exp32, fw, &full);
    CHECK(memcmp(snap->cap_spr, exp32, (size_t)fw * fh * 4) == 0);
    PIN_EQ(fnv1a((uint8_t *)snap->cap_spr, (size_t)fw * fh * 4),
           PIN_CAP_AUTH_SPR_FNV);
    (void)check_slot10_rgb(&pal, snap->fb_spr, fw, fh);

    /* == Mode B raw-index upload (defined contract, portable vtable) */
    mb8 m;
    memset(&m, 0, sizeof m);
    mb8_bind(&m, snap->fb_town, fw, fw, fh);
    d2r_video_backend vb = mb8_backend(&m);
    CHECK(vb.create_surface(vb.ctx, fw, fh) == 9);
    vb.set_palette(vb.ctx, &pal);
    CHECK(m.palettes == 1);
    d2r_dirty_batch b;
    d2r_dirty_init(&b, 0);
    d2r_dirty_add(&b, &full);
    CHECK(d2r_dirty_flush(&b, &vb, 1, NULL, fw) == 1); /* src32=NULL  */
    CHECK(m.uploads == 1 && m.px == (uint64_t)fw * fh);
    CHECK(fnv1a(m.frame, (size_t)fw * fh) ==
          fnv1a(snap->fb_town, (size_t)fw * fh)); /* 8-bit == source  */
    memset(m.frame, 0xEE, (size_t)fw * fh);
    d2r_rect sub = { 29, 7, SPR_W, SPR_H }; /* sprite bbox rect        */
    vb.upload_indices(vb.ctx, 1, NULL, fw, &sub);
    for (uint32_t y = 0; y < SPR_H; y++)
        CHECK(memcmp(m.frame + (size_t)(7 + y) * fw + 29,
                     snap->fb_town + (size_t)(7 + y) * fw + 29,
                     SPR_W) == 0);
    CHECK(m.frame[0] == 0xEE); /* rect-scoped: nothing else copied     */
    d2r_rect big = { 600, 400, 100, 200 }; /* clamps to 640x480       */
    vb.upload_indices(vb.ctx, 1, NULL, fw, &big);
    CHECK(m.clamps == 2 &&
          m.px == (uint64_t)fw * fh + (uint64_t)SPR_W * SPR_H +
                      40ull * 80ull);
    for (uint32_t y = 0; y < 80; y++)
        CHECK(memcmp(m.frame + (size_t)(400 + y) * fw + 600,
                     snap->fb_town + (size_t)(400 + y) * fw + 600,
                     40) == 0);
    vb.present(vb.ctx, 1);
    CHECK(m.presents == 1);
    free(m.frame);

    free(expfb);    free(exp32);
    surf_free(&spr);
    surf_free(&town2a);
    surf_free(&town);
}

/* ------------------------------------------------------------------ *
 * REAL tier: the real composed town + real MP sprite through the
 * driver surface at 1344x700 (res code 3), byte-compared against the
 * cross-lane-pinned standalone surfaces.
 * ------------------------------------------------------------------ */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)
#define FB_W 1344u                  /* res code 3 = 1344x700          */
#define FB_H 700u

/* Cross-lane pins over the REAL staging files (sprite-over-map).    */
#define PIN_MAP_INDEX_FNV    0xa700482du /* map-compose/town-palette  */
#define PIN_MP_LA_DECODE_FNV 0x620c57d4u /* 54x120 canvas             */
#define PIN_MP_RA_DECODE_FNV 0x751e805du /* 75x99 canvas              */
#define PIN_MP_TR_DECODE_FNV 0xe5d297ffu /* 49x168 canvas             */
#define PIN_UNIT_CANVAS_FNV  0x0ffbc399u /* 151x227 union canvas      */
#define PIN_COMP_INDEX_FNV   0x1394edfeu /* composite index surface   */

/* Unit placement (sprite-over-map facts): iso cell (20,28) ->
 * map px (128,384) -> surface (800,448); bbox cols [715,866)
 * rows [277,504) — fully inside the 1344x700 driver fb.             */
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
    printf("  decode %s: %zu B, dir0/frame0 %ux%u off (%d,%d) fnv1a=%08x\n",
           label, len, exp_w, exp_h, exp_ox, exp_oy, fnv);
    d2r_dc6_free(&dc6);
    free(bytes);
}

static int file_exists(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 12) {
        fprintf(stderr, "usage: %s REAL <outdir> <DS1> <pal.dat> "
                        "<floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> "
                        "<LA.dc6> <RA.dc6> <TR.dc6>\n", argv[0]);
        return 2;
    }
    for (int i = 3; i <= 11; i++) {
        if (!file_exists(argv[i])) {
            printf("video_8bit_upload REAL: SKIP (%s absent; re-stage the "
                   "sandbox per docs/fleet/VIDEO_8BIT_UPLOAD.md)\n", argv[i]);
            return 0;
        }
    }
    const char *outdir = argv[2];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "smoke: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }
    int bad = 0;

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
        rc = d2r_dt1_from_file(&parsed[s], argv[5 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[5 + s],
                    d2r_dt1_errstr(rc));
            return 1;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[5 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    const size_t npix = (size_t)MAP_W_PX * MAP_H_PX;
    uint8_t *compose = (uint8_t *)calloc(1, npix);
    uint8_t *compose2a = (uint8_t *)calloc(1, npix);
    uint8_t *composite = (uint8_t *)calloc(1, npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    CHECK(compose && compose2a && composite && rgb);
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

    /* 0x2A-background twin for the fb background-survival pass       */
    d2r_surface s_2a = s_full;
    s_2a.indices = compose2a;
    memset(compose2a, 0x2A, npix);
    long n2a = d2r_map_compose_multi(&map, sets, nsets, &s_2a, npix, &o,
                                     &st);
    CHECK(n2a == n);
    for (size_t i = 0; i < npix; i++) /* bg invariance of the compose  */
        CHECK(compose2a[i] == (compose[i] ? compose[i] : 0x2A));

    /* ---- the real MP sprite: decode 3 layers, compose the unit ---- */
    printf("smoke sprite: MP token layers (dir 0, frame 0)\n");
    surf la, ra, tr;
    real_decode(argv[9], 54, 120, 12, -18, PIN_MP_LA_DECODE_FNV, &la, "LA");
    real_decode(argv[10], 75, 99, -85, -56, PIN_MP_RA_DECODE_FNV, &ra, "RA");
    real_decode(argv[11], 49, 168, -17, 3, PIN_MP_TR_DECODE_FNV, &tr, "TR");

    surf unit;
    surf_init(&unit, UNIT_W, UNIT_H);
    const struct { const surf *fr; int dx, dy; const char *name; } layers[] = {
        { &tr, -17 + 85, -3 - 168 + 171, "TR" }, /* torso bottom       */
        { &la, 12 + 85, -18 - 120 + 171, "LA" }, /* left arm over      */
        { &ra, -85 + 85, 56 - 99 + 171, "RA" },  /* right arm on top   */
    };
    for (size_t i = 0; i < sizeof layers / sizeof layers[0]; i++)
        CHECK(blit_sprite(&unit, layers[i].dx, layers[i].dy,
                          layers[i].fr) == D2R_RASTER_OK);
    long opaque = 0;
    for (size_t i = 0; i < unit.bytes; i++)
        if (unit.buf[i]) opaque++;
    uint32_t unit_fnv = fnv1a(unit.buf, unit.bytes);
    PIN_EQ(unit_fnv, PIN_UNIT_CANVAS_FNV);
    printf("smoke unit canvas: %ux%u, %ld opaque px, fnv1a=%08x\n",
           UNIT_W, UNIT_H, opaque, unit_fnv);

    /* standalone composite (cross-lane pin 1394edfe)                 */
    memcpy(composite, compose, npix);
    d2r_surface s_comp = s_full;
    s_comp.indices = composite;
    CHECK(blit_surface(&s_comp, npix, UNIT_DX, UNIT_DY, &unit) ==
          D2R_RASTER_OK);
    CHECK(fnv1a(composite, npix) == PIN_COMP_INDEX_FNV);
    printf("smoke composite index fnv1a=%08x (pin 1394edfe)\n",
           fnv1a(composite, npix));

    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[4], d2r_pal_errstr(rc));
        return 1;
    }
    d2r_palette_apply(&pal, composite, rgb, npix);
    for (size_t i = 0; i < npix; i += 11) /* strided pure-LUT proof    */
        CHECK(rgb[i] == pal.c[composite[i]]);

    /* ---- driver surface at 1344x700 (res code 3) ---- */
    setup_guest();
    install_driver();
    d2r_d2gfx_set_backend(&g_cap_vb);
    CHECK(slot(3, 0x1234u, 3, NOSTACK) == 1); /* CreateSurface 1344x700 */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.width == FB_W && in.height == FB_H);
    driver_set_palette(&pal);

    uint32_t fw, fh;
    uint8_t *fbp = fb_host_view(&fw, &fh);
    CHECK(fw == FB_W && fh == FB_H);
    const size_t fbpx = (size_t)fw * fh;
    uint8_t *fb_town = (uint8_t *)malloc(fbpx);
    uint8_t *fb_spr = (uint8_t *)malloc(fbpx);
    uint32_t *exp32 = (uint32_t *)malloc(fbpx * 4);
    uint32_t *cap_town = (uint32_t *)malloc(fbpx * 4);
    uint32_t *cap_spr = (uint32_t *)malloc(fbpx * 4);
    uint8_t *expbytes = (uint8_t *)malloc(fbpx * 3);
    CHECK(fb_town && fb_spr && exp32 && cap_town && cap_spr && expbytes);

    /* == variant 1: plain town composed INTO the driver fb ==       */
    memset(fbp, 0, fbpx);
    d2r_surface alias;
    d2r_surface_init(&alias, fw, fh, fw, fbp);
    d2r_map_compose_stats stfb;
    long nfb = d2r_map_compose_multi(&map, sets, nsets, &alias, fbpx, &o,
                                     &stfb);
    printf("smoke fb compose (zero-copy alias): %ld px, drawn=%u miss=%u "
           "hidden=%u\n", nfb, stfb.tiles_drawn, stfb.misses,
           stfb.hidden_skipped);
    /* map_compose.h: a sub-region compose is byte-identical to
     * composing the whole map and cropping — here on REAL bytes.    */
    for (uint32_t y = 0; y < fh; y++)
        CHECK(memcmp(fbp + (size_t)y * fw, compose + (size_t)y * MAP_W_PX,
                     fw) == 0);
    uint32_t fbtown_fnv = fnv1a(fbp, fbpx);
    PIN_EQ(fbtown_fnv, PIN_FB_REAL_TOWN_FNV);
    printf("smoke fb town fnv1a=%08x (== the a700482d compose crop)\n",
           fbtown_fnv);

    /* == 0x2A background survives the fb compose ==                 */
    memset(fbp, 0x2A, fbpx);
    d2r_map_compose_multi(&map, sets, nsets, &alias, fbpx, &o, &stfb);
    for (uint32_t y = 0; y < fh; y++)
        CHECK(memcmp(fbp + (size_t)y * fw, compose2a + (size_t)y * MAP_W_PX,
                     fw) == 0);
    long untouched = 0;
    for (size_t i = 0; i < fbpx; i++)
        if (fbp[i] == 0x2A) untouched++;
    CHECK(untouched > 0);
    printf("smoke fb 0x2A background: %ld untouched px survive the "
           "compose\n", untouched);

    /* back to the 0-bg variant and present it                       */
    memset(fbp, 0, fbpx);
    d2r_map_compose_multi(&map, sets, nsets, &alias, fbpx, &o, &stfb);
    int u0 = g_cap.uploads, p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    memcpy(fb_town, fbp, fbpx);
    memcpy(cap_town, g_cap.pix, fbpx * 4);
    d2r_surface fbview;
    d2r_surface_init(&fbview, fw, fh, fw, fb_town);
    d2r_rect full = { 0, 0, fw, fh };
    d2r_palette_apply_rect(&pal, &fbview, exp32, fw, &full);
    CHECK(memcmp(cap_town, exp32, fbpx * 4) == 0);
    uint32_t captown_fnv = fnv1a((uint8_t *)cap_town, fbpx * 4);
    PIN_EQ(captown_fnv, PIN_CAP_REAL_TOWN_FNV);
    printf("smoke present town: upload 1x full rect, captured32 "
           "fnv1a=%08x == palette_apply(fb)\n", captown_fnv);
    (void)check_slot10_rgb(&pal, fb_town, fw, fh);

    /* == variant 2: real sprite blitted INTO the driver fb ==       */
    memset(fbp, 0, fbpx);
    d2r_map_compose_multi(&map, sets, nsets, &alias, fbpx, &o, &stfb);
    CHECK(blit_surface(&alias, fbpx, UNIT_DX, UNIT_DY, &unit) ==
          D2R_RASTER_OK);
    /* whole-fb exactness vs the pinned standalone composite crop    */
    for (uint32_t y = 0; y < fh; y++)
        CHECK(memcmp(fbp + (size_t)y * fw,
                     composite + (size_t)y * MAP_W_PX, fw) == 0);
    long op_hit = 0, tr_hit = 0;
    for (uint32_t y = 0; y < UNIT_H; y++)
        for (uint32_t x = 0; x < UNIT_W; x++) {
            uint8_t s = unit.buf[(size_t)y * UNIT_W + x];
            size_t di = (size_t)(UNIT_DY + (int)y) * fw +
                        (size_t)(UNIT_DX + (int)x);
            if (s) { CHECK(fbp[di] == s); op_hit++; }
            else if (fbp[di] == fb_town[di]) tr_hit++;
        }
    CHECK(op_hit == opaque);
    uint32_t fbspr_fnv = fnv1a(fbp, fbpx);
    PIN_EQ(fbspr_fnv, PIN_FB_REAL_SPR_FNV);
    printf("smoke fb sprite: %ld opaque px verified, %ld transparent px "
           "kept the town byte, fb fnv1a=%08x (== composite crop)\n",
           op_hit, tr_hit, fbspr_fnv);

    u0 = g_cap.uploads; p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    memcpy(fb_spr, fbp, fbpx);
    memcpy(cap_spr, g_cap.pix, fbpx * 4);
    d2r_surface_init(&fbview, fw, fh, fw, fb_spr);
    d2r_palette_apply_rect(&pal, &fbview, exp32, fw, &full);
    CHECK(memcmp(cap_spr, exp32, fbpx * 4) == 0);
    uint32_t capspr_fnv = fnv1a((uint8_t *)cap_spr, fbpx * 4);
    PIN_EQ(capspr_fnv, PIN_CAP_REAL_SPR_FNV);
    printf("smoke present town+sprite: captured32 fnv1a=%08x == "
           "palette_apply(fb)\n", capspr_fnv);

    uint32_t rgbspr_fnv = check_slot10_rgb(&pal, fb_spr, fw, fh);
    PIN_EQ(rgbspr_fnv, PIN_RGB_REAL_SPR_FNV);
    printf("smoke slot-10 RGB readback: fnv1a=%08x == LUT(fb) "
           "whole-buffer\n", rgbspr_fnv);

    /* == Mode B raw upload of the real sprite frame ==              */
    mb8 m;
    memset(&m, 0, sizeof m);
    mb8_bind(&m, fb_spr, fw, fw, fh);
    d2r_video_backend vb = mb8_backend(&m);
    CHECK(vb.create_surface(vb.ctx, fw, fh) == 9);
    d2r_dirty_batch b;
    d2r_dirty_init(&b, 0);
    d2r_dirty_add(&b, &full);
    CHECK(d2r_dirty_flush(&b, &vb, 1, NULL, fw) == 1);
    CHECK(fnv1a(m.frame, fbpx) == fnv1a(fb_spr, fbpx));
    printf("smoke mode-b raw8 upload: full frame fnv1a=%08x == fb "
           "(src32=NULL contract)\n", fnv1a(m.frame, fbpx));
    free(m.frame);

    /* ---- frame-ready PPMs from the CAPTURED 32-bit frames ----    */
    char path[512];
    uint32_t pfnv = 0;
    uint8_t *all = NULL, *px = NULL;
    size_t all_len = 0, px_len = 0;

    /* expected PPM pixel bytes for read-back comparisons            */
    for (size_t i = 0; i < fbpx; i++) {
        uint32_t c = cap_town[i];
        expbytes[i * 3 + 0] = d2r_rgba_r(c);
        expbytes[i * 3 + 1] = d2r_rgba_g(c);
        expbytes[i * 3 + 2] = d2r_rgba_b(c);
    }
    snprintf(path, sizeof path, "%s/town_uploaded.ppm", outdir);
    if (write_ppm(path, cap_town, fw, fh, &pfnv) != 0) {
        fprintf(stderr, "smoke: %s: write failed\n", path);
        bad = 1;
    } else {
        PIN_EQ(pfnv, PIN_PPM_REAL_TOWN_FNV);
        CHECK(read_ppm(path, fw, fh, &all, &all_len, &px, &px_len) == 0);
        CHECK(px_len == fbpx * 3);
        CHECK(memcmp(px, expbytes, fbpx * 3) == 0);
        printf("smoke ppm %s: file fnv1a=%08x (read-back %zu B exact)\n",
               path, pfnv, px_len);
        free(all);
    }

    for (size_t i = 0; i < fbpx; i++) {
        uint32_t c = cap_spr[i];
        expbytes[i * 3 + 0] = d2r_rgba_r(c);
        expbytes[i * 3 + 1] = d2r_rgba_g(c);
        expbytes[i * 3 + 2] = d2r_rgba_b(c);
    }
    snprintf(path, sizeof path, "%s/town_sprite_uploaded.ppm", outdir);
    if (write_ppm(path, cap_spr, fw, fh, &pfnv) != 0) {
        fprintf(stderr, "smoke: %s: write failed\n", path);
        bad = 1;
    } else {
        PIN_EQ(pfnv, PIN_PPM_REAL_SPR_FNV);
        CHECK(read_ppm(path, fw, fh, &all, &all_len, &px, &px_len) == 0);
        CHECK(px_len == fbpx * 3);
        CHECK(memcmp(px, expbytes, fbpx * 3) == 0);
        printf("smoke ppm %s: file fnv1a=%08x (read-back %zu B exact)\n",
               path, pfnv, px_len);
        free(all);
    }

    /* unit crop from the captured sprite frame                      */
    uint32_t *crop = (uint32_t *)malloc((size_t)CROP_W * CROP_H * 4);
    CHECK(crop != NULL);
    for (uint32_t y = 0; y < CROP_H; y++)
        for (uint32_t x = 0; x < CROP_W; x++)
            crop[(size_t)y * CROP_W + x] =
                cap_spr[(size_t)(CROP_Y + (int)y) * fw + (CROP_X + (int)x)];
    snprintf(path, sizeof path, "%s/unit_crop_uploaded.ppm", outdir);
    if (write_ppm(path, crop, CROP_W, CROP_H, &pfnv) != 0) {
        fprintf(stderr, "smoke: %s: write failed\n", path);
        bad = 1;
    } else {
        PIN_EQ(pfnv, PIN_PPM_REAL_CROP_FNV);
        CHECK(read_ppm(path, CROP_W, CROP_H, &all, &all_len, &px,
                       &px_len) == 0);
        CHECK(px_len == (size_t)CROP_W * CROP_H * 3);
        uint8_t *exp3 = (uint8_t *)malloc((size_t)CROP_W * CROP_H * 3);
        CHECK(exp3 != NULL);
        for (size_t i = 0; i < (size_t)CROP_W * CROP_H; i++) {
            exp3[i * 3 + 0] = d2r_rgba_r(crop[i]);
            exp3[i * 3 + 1] = d2r_rgba_g(crop[i]);
            exp3[i * 3 + 2] = d2r_rgba_b(crop[i]);
        }
        CHECK(memcmp(px, exp3, px_len) == 0);
        printf("smoke ppm %s: file fnv1a=%08x (read-back exact)\n", path,
               pfnv);
        free(exp3);
        free(all);
    }
    free(crop);

    /* ---- determinism: recompose + re-present, byte-identical ----  */
    memset(fbp, 0, fbpx);
    d2r_map_compose_multi(&map, sets, nsets, &alias, fbpx, &o, &stfb);
    CHECK(memcmp(fbp, fb_town, fbpx) == 0);
    driver_frame();
    CHECK(memcmp(g_cap.pix, cap_town, fbpx * 4) == 0);
    printf("smoke determinism: recomposed fb + re-presented frame "
           "byte-identical\n");

    /* ---- cleanup ---- */
    free(expbytes);
    free(cap_spr);
    free(cap_town);
    free(exp32);
    free(fb_spr);
    free(fb_town);
    free(rgb);
    free(composite);
    free(compose2a);
    free(compose);
    surf_free(&unit);
    surf_free(&tr);
    surf_free(&ra);
    surf_free(&la);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    CHECK(slot(4, 0, 0, NOSTACK) == 1); /* CloseSurface */
    d2r_d2gfx_set_backend(NULL);
    CHECK(g_cap.destroyed == g_cap.created);
    d2r_d2gfx_uninstall(M);
    CHECK(g_traps == 0);
    if (g_traps) fprintf(stderr, "last trap: %s\n", g_last_trap);
    printf("video_8bit_upload REAL: %s (%d checks)\n",
           bad ? "FAIL" : "OK", g_checks);
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    setup_guest();
    install_driver();
    d2r_d2gfx_set_backend(&g_cap_vb);

    auth_snap s1, s2;
    snap_alloc(&s1);
    test_authored(&s1);
    printf("video_8bit_upload: authored pass 1 complete (%d checks)\n",
           g_checks);

    /* independent second pass (fresh fb, fresh compose) for the
     * rerun-stability gate — every artifact byte-identical          */
    CHECK(slot(4, 0, 0, NOSTACK) == 1); /* CloseSurface */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.fb_va == 0);
    CHECK(slot(3, 0x1234u, 0, NOSTACK) == 1); /* fresh 640x480 surface */
    snap_alloc(&s2);
    test_authored(&s2);
    CHECK(memcmp(s1.fb_town, s2.fb_town, AUTH_FB_BYTES) == 0);
    CHECK(memcmp(s1.fb_spr, s2.fb_spr, AUTH_FB_BYTES) == 0);
    CHECK(memcmp(s1.cap_town, s2.cap_town, AUTH_FB_BYTES * 4) == 0);
    CHECK(memcmp(s1.cap_spr, s2.cap_spr, AUTH_FB_BYTES * 4) == 0);
    CHECK(memcmp(s1.rgb_town, s2.rgb_town, AUTH_FB_BYTES * 3) == 0);
    printf("video_8bit_upload: determinism pass 2 == pass 1 "
           "(fb + captured32 + rgb)\n");
    snap_free(&s2);
    snap_free(&s1);

    CHECK(slot(4, 0, 0, NOSTACK) == 1);
    d2r_d2gfx_set_backend(NULL);
    CHECK(g_cap.destroyed == g_cap.created);
    d2r_d2gfx_uninstall(M);
    CHECK(g_traps == 0);
    if (g_traps) fprintf(stderr, "last trap: %s\n", g_last_trap);
    printf("video_8bit_upload: PASS (%d checks)\n", g_checks);
    return 0;
}
