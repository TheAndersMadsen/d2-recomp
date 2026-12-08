/* cof_sprite_animate_test.c — animate a REAL COF-timed unit walking over
 * the REAL composed town render (wave-44 lane glm2-cof-sprite-animate).
 *
 * Dependencies (both LANDED, consumed as read-only production code):
 *   - glm2-cof-anim-timeline: COF/AnimData timeline facts; its corpus
 *     verified the shipped parsers on 528 real files (field agreement,
 *     rate==speed, frames==frames_per_dir, priority rows = permutations).
 *   - glm2-sprite-over-map: the DC6-over-town blit path and the town pin
 *     a700482d (townE1.ds1 + 4 TOWN DT1s, 1616x968 at view (-672,-64)).
 *
 * Build & run (NOT under make test/runtime — it composes production
 * modules; same convention as sprite_over_map_test.c):
 *
 *   cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/cof_sprite_animate_test.c runtime/src/cof.c \
 *     runtime/src/animdata.c runtime/src/dc6.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
 *   ./out                       # authored tier: timeline -> frames -> walk
 *
 * Real tier (explicit; sandbox assets staged READ-ONLY via reflink; PPMs
 * under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1_pal.dat> <floor.dt1> \
 *        <fence.dt1> <objects.dt1> <trees.dt1> <MPWLHTH.COF> \
 *        <AnimData.d2> <MPTRLITWLHTH.DC6> <MPLALITWLHTH.DC6> \
 *        <MPRALITWLHTH.DC6>
 *
 * WHAT IS PROVEN (stated, then asserted):
 *  - Frame sequencing comes from the COF/AnimData timeline: the COF's
 *    frames_per_dir and anim_rate are asserted equal to the AnimData
 *    record (frames, speed), the rendered frame count N == frames_per_dir
 *    (one full cycle), and the rate facts are derived as
 *    fps = speed*25/256 (truncated) and 256000/speed ms per frame — the
 *    model the cof-anim lane verified corpus-wide.
 *  - Draw order comes from the COF priority table per (direction, frame):
 *    d2r_cof_priority(cof, dir, frame, slot) orders the layer blits
 *    (slot 0 bottom). Every consumed row is asserted to be a permutation
 *    of the COF's layer component ids.
 *  - Per-frame DC6 decoding is real: frame k of DC6 direction 0 is
 *    decoded per frame (walk cycles have per-frame sizes/offsets), and
 *    the unit canvas for frame k provably contains frame k's pixels.
 *  - Direction honesty: MP is an 8-direction monster token, so the COF
 *    direction and the DC6 direction share the index space (asserted 8
 *    and 8); this lane implements DIRECTION 0 ONLY. The identity mapping
 *    is lane policy, not verified game math. All 8 COF direction orders
 *    are printed as evidence.
 *  - Per-frame verification: each rendered walk frame equals a SEQUENTIAL
 *    recompose (pristine town + that frame's unit canvas blitted by a
 *    hand-rolled pixel loop) over the WHOLE surface (memcmp) AND at 9
 *    explicit probe pixels (far-field / sprite-opaque / transparent),
 *    including the RGB LUT relation. Whole-surface FNV pins per frame
 *    (canvas, composite index, PPM file). Rerun is byte-identical.
 *  - Placement rule: bottom-left anchoring, the sprite-over-map lane's
 *    documented rule (frame w x h, offset ox,oy at anchor (ax,ay) covers
 *    cols [ax+ox, ax+ox+w), rows [ay-oy-h, ay-oy), y down). The walk path
 *    is LANE POLICY: one iso cell along +j per animation frame.
 *  - Pixel truth is INTRA-PIPELINE (this pipeline vs itself through an
 *    independent recomposition); it is NOT a claim against the original
 *    renderer.
 *
 * Pin derivation: build with -DCOF_SPRITE_PINS_UNVERIFIED to print the
 * actual FNVs instead of asserting them (how every pin below was got).
 */

#include "d2r/animdata.h"
#include "d2r/cof.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/map_compose.h"
#include "d2r/raster.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (vec + fixture encoders, per sprite_over_map /
 * map_compose_test / dc6_test conventions)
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

#ifdef COF_SPRITE_PINS_UNVERIFIED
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

static void vec_free(vec *v) {
    free(v->buf);
    v->buf = NULL;
    v->len = v->cap = 0;
}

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

/* Wrap a decoded frame as a blittable surface (borrowed pixels). */
static void frame_surf(const uint8_t *px, uint32_t w, uint32_t h, surf *sf) {
    sf->s.w = w;
    sf->s.h = h;
    sf->s.pitch = w;
    sf->s.indices = (uint8_t *)px;
    sf->buf = (uint8_t *)px; /* borrowed; never freed through this */
    sf->bytes = (size_t)w * h;
}

static int blit_sprite(surf *dst, int32_t dx, int32_t dy, const surf *src) {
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

static uint32_t word(uint32_t prop1, uint32_t seq, uint32_t style,
                     uint32_t hidden) {
    return prop1 | (seq << 8) | (style << 20) | (hidden << 31);
}

/* ---- DC6 fixture encoder (multi-direction; wire layout as dc6_test) -- */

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

static void build_dc6(vec *out, const test_frame *fr, uint32_t ndirs,
                      uint32_t nfd) {
    uint32_t nframes = ndirs * nfd;
    vec data = { 0, 0, 0 };
    long *data_at = (long *)calloc(nframes, sizeof(long));

    vec head = { 0, 0, 0 };
    vec_u32(&head, 6);    /* version                                   */
    vec_u32(&head, 1);    /* flags                                     */
    vec_u32(&head, 1);    /* encoding                                  */
    vec_u32(&head, 0);    /* termination                               */
    vec_u32(&head, ndirs);
    vec_u32(&head, nfd);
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
 * Authored COF + AnimData fixtures (synthetic bytes; the invariants the
 * real tier asserts are checkable by hand here).
 * ------------------------------------------------------------------ */

/* Authored COF "XXWLHTH": 3 layers (TR=1, LA=4, RA=3), 4 frames, 2 dirs,
 * anim_rate 192. Per-frame priority rows ROTATE the top layer so the
 * per-frame table consumption is observable in the composited pixels:
 *   dir0: f0 [LA,TR,RA]  f1 [RA,LA,TR]  f2 [TR,RA,LA]  f3 [LA,TR,RA]
 *   dir1: every frame [TR,LA,RA]
 * (slot 0 draws first = bottom). Keyframes: trigger 9 on frame 2.      */
#define AX_FRAMES 4u
#define AX_DIRS   2u
#define AX_RATE   192u
static const uint8_t ax_layers[3] = { 1, 4, 3 }; /* TR LA RA comp ids   */
static const uint8_t ax_prio[AX_DIRS][AX_FRAMES][3] = {
    { { 4, 1, 3 }, { 3, 4, 1 }, { 1, 3, 4 }, { 4, 1, 3 } },
    { { 1, 4, 3 }, { 1, 4, 3 }, { 1, 4, 3 }, { 1, 4, 3 } },
};
static const uint8_t ax_keyframes[AX_FRAMES] = { 0, 0, 9, 0 };

static void build_cof_fixture(vec *v) {
    memset(v, 0, sizeof *v);
    uint8_t hdr[28] = { 0 };
    hdr[0] = 3;
    hdr[1] = (uint8_t)AX_FRAMES;
    hdr[2] = (uint8_t)AX_DIRS;
    hdr[3] = 20;
    put_u32(hdr + 4, 0x9C00u); /* unknown1, opaque                        */
    put_u32(hdr + 8, (uint32_t)-56); /* x_min                              */
    put_u32(hdr + 12, 35);     /* x_max                                   */
    put_u32(hdr + 16, (uint32_t)-80); /* y_min                             */
    put_u32(hdr + 20, 10);     /* y_max                                   */
    put_u32(hdr + 24, AX_RATE | 0u); /* u16 rate + u16 zero pad           */
    vec_put(v, hdr, sizeof hdr);
    for (unsigned i = 0; i < 3; i++) {
        uint8_t rec[9] = { ax_layers[i], 0, 1, 0, 0, 'h', 't', 'h', 0 };
        vec_put(v, rec, sizeof rec);
    }
    vec_put(v, ax_keyframes, AX_FRAMES);
    for (uint32_t d = 0; d < AX_DIRS; d++)
        for (uint32_t f = 0; f < AX_FRAMES; f++)
            vec_put(v, ax_prio[d][f], 3);
}

/* Authored AnimData.d2: one record "XXWLHTH" (frames 4, speed 192,
 * events [0,0,9,0]) in its hash bucket; every other bucket empty.      */
static void build_animdata_fixture(vec *v) {
    const char *name = "XXWLHTH";
    uint8_t bucket = d2r_animdata_hash(name);
    memset(v, 0, sizeof *v);
    for (unsigned b = 0; b < 256; b++) {
        uint32_t cnt = (uint8_t)b == bucket ? 1u : 0u;
        vec_u32(v, cnt);
        if (b != bucket) continue;
        uint8_t nm[8] = { 0 };
        memcpy(nm, name, 7);
        vec_put(v, nm, sizeof nm);
        vec_u32(v, AX_FRAMES);
        vec_u32(v, AX_RATE); /* u16 speed + u16 zero pad                  */
        uint8_t ev[144] = { 0 };
        memcpy(ev, ax_keyframes, AX_FRAMES);
        vec_put(v, ev, sizeof ev);
    }
}

/* ------------------------------------------------------------------ *
 * Authored tier: the 6-tile DT1 + 2x2 town of town_palette_check (its
 * index pin carries over as a cross-lane fact), three authored 2-dir x
 * 4-frame component DC6s with per-frame content marks, a 4-position
 * walk. Frame k's pixels carry index (comp_base + k) so sequencing is
 * provable per-pixel; the rotating priority table decides who wins
 * overlaps, so draw-order consumption is provable per-pixel too.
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
#define PIN_TOWN_INDEX_FNV 0xa7cf1189u /* town_palette_check cross-lane pin */

/* Authored component frames: fixed geometry per component, per-frame
 * index marks (comp_base + frame). LA carries parity holes.
 * Geometry (ox, oy, w, h):  TR (-3,2) 9x7   LA (0,3) 5x5   RA (2,4) 3x3.
 * Bottom-left union around an anchor (ax,ay):
 *   cols [ax-3, ax+6), rows [ay-9, ay-2)  ->  canvas 9x7 at (-3,-9).
 * Canvas-relative coverage:
 *   TR x'[0,9)  y'[0,7)   LA x'[3,8) y'[1,6)   RA x'[5,8) y'[2,5).
 * Overlap probes (x',y'):
 *   (0,0): TR only                    -> 0x10+k every frame
 *   (3,1): TR+LA (LA parity-opaque)   -> top of {LA,TR}  per frame
 *   (5,3): TR+LA+RA (LA opaque)       -> top of all three per frame
 *   (4,1): LA parity hole             -> 0x10+k (transparency survives) */
#define A_TR_W 9u
#define A_TR_H 7u
#define A_LA_W 5u
#define A_LA_H 5u
#define A_RA_W 3u
#define A_RA_H 3u
#define A_CANVAS_W 9u
#define A_CANVAS_H 7u
#define A_CANVAS_X0 (-3)
#define A_CANVAS_Y0 (-9)
#define AX_N 4u /* rendered frames == AX_FRAMES: one full COF cycle       */
static const int32_t ax_anchor[AX_N][2] = {
    { 32, 16 }, { 40, 18 }, { 48, 20 }, { 56, 22 },
};
/* Expected top-layer winner marks at (5,3) and (3,1), by frame
 * (winner = top of frame k's COF row; mark = comp_base + k):
 *   k=0 [LA,TR,RA] top RA 0x30   k=1 [RA,LA,TR] top TR 0x11
 *   k=2 [TR,RA,LA] top LA 0x22   k=3 [LA,TR,RA] top RA 0x33
 * and at (3,1) RA is absent, so the winner is TR except frame 2 (LA).  */
static const uint8_t ax_top533[AX_N] = { 0x30u, 0x11u, 0x22u, 0x33u };
static const uint8_t ax_top311[AX_N] = { 0x10u, 0x11u, 0x22u, 0x13u };

/* Authored pins (see PIN_EQ / COF_SPRITE_PINS_UNVERIFIED). */
#ifndef PIN_A_CANVAS
#define PIN_A_CANVAS { 0x33ad8437u, 0x08a97c16u, 0x87988aa5u, 0x3ea16eb4u }
#endif
#ifndef PIN_A_COMP
#define PIN_A_COMP   { 0x1d873079u, 0xebf55f4au, 0xebab66e3u, 0xa4c7afb7u }
#endif
#ifndef PIN_A_PPM
#define PIN_A_PPM    { 0x47924177u, 0x7b18cfd2u, 0x1c86c955u, 0xaffac161u }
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

/* ------------------------------------------------------------------ *
 * Unit-canvas machinery shared by both tiers: union box -> priority-
 * ordered canvas through the production raster_blit + an INDEPENDENT
 * hand-rolled oracle recomposition.
 * ------------------------------------------------------------------ */

/* One decoded layer frame: w x h indices at offsets (ox, oy). */
typedef struct {
    uint32_t w, h;
    int32_t ox, oy;
    const uint8_t *px; /* w*h bytes, 0 = transparent; NULL = header only */
} lframe;

/* Bottom-left union box: frame list is layer-indexed per frame with
 * stride `nl` (frame k layer i at fr[k*nl + i]). x0 = min(ox),
 * y0 = min(-oy-h), w = max(ox+w)-x0, h = max(-oy)-y0.                  */
typedef struct { int32_t x0, y0; uint32_t w, h; } ubox;

static void union_box(const lframe *fr, uint32_t nl, uint32_t nframes,
                      ubox *b) {
    int first = 1;
    int32_t xmin = 0, ymin = 0, xmax = 0, ymax = 0;
    for (uint32_t k = 0; k < nframes; k++) {
        for (uint32_t i = 0; i < nl; i++) {
            const lframe *l = &fr[k * nl + i];
            int32_t x0 = l->ox, x1 = l->ox + (int32_t)l->w;
            int32_t y0 = -l->oy - (int32_t)l->h, y1 = -l->oy;
            if (first) {
                xmin = x0; xmax = x1; ymin = y0; ymax = y1;
                first = 0;
            } else {
                if (x0 < xmin) xmin = x0;
                if (x1 > xmax) xmax = x1;
                if (y0 < ymin) ymin = y0;
                if (y1 > ymax) ymax = y1;
            }
        }
    }
    b->x0 = xmin;
    b->y0 = ymin;
    b->w = (uint32_t)(xmax - xmin);
    b->h = (uint32_t)(ymax - ymin);
}

/* Production compositor: blit the nl layer frames (layer-indexed array
 * `fr` for ONE frame) onto the union canvas in the given draw order
 * (order[slot] = layer index; slot 0 bottom) through raster_blit with
 * transparent index 0. Canvas pixels start at 0 (transparent).         */
static void compose_unit_canvas(surf *canvas, const ubox *b, const lframe *fr,
                                uint32_t nl, const uint8_t *order) {
    memset(canvas->buf, 0, canvas->bytes);
    for (uint32_t s = 0; s < nl; s++) {
        const lframe *l = &fr[order[s]];
        surf wrap;
        frame_surf(l->px, l->w, l->h, &wrap);
        int32_t dx = l->ox - b->x0;              /* canvas-relative      */
        int32_t dy = (-l->oy - (int32_t)l->h) - b->y0;
        CHECK(blit_sprite(canvas, dx, dy, &wrap) == D2R_RASTER_OK);
    }
}

/* Independent oracle: recompute the same canvas with plain array writes
 * scanning slots bottom -> top (last opaque wins), no raster_blit. Must
 * equal compose_unit_canvas byte for byte.                             */
static void oracle_unit_canvas(uint8_t *out, size_t out_len, const ubox *b,
                               const lframe *fr, uint32_t nl,
                               const uint8_t *order) {
    memset(out, 0, out_len);
    for (uint32_t y = 0; y < b->h; y++) {
        for (uint32_t x = 0; x < b->w; x++) {
            for (uint32_t s = 0; s < nl; s++) {
                const lframe *l = &fr[order[s]];
                int32_t lx = (int32_t)x + b->x0 - l->ox;
                int32_t ly = (int32_t)y + b->y0 - (-l->oy - (int32_t)l->h);
                if (lx < 0 || ly < 0 ||
                    (uint32_t)lx >= l->w || (uint32_t)ly >= l->h)
                    continue;
                uint8_t v = l->px[(size_t)ly * l->w + (uint32_t)lx];
                if (v) out[(size_t)y * b->w + x] = v;
            }
        }
    }
}

/* ------------------------------------------------------------------ *
 * PPM write (P6) + independent read-back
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
 * Timeline join (both tiers): the COF/AnimData invariants the cof-anim
 * lane verified corpus-wide, re-asserted on the COF actually consumed.
 * ------------------------------------------------------------------ */

static uint32_t timeline_join(const d2r_cof *cof, const d2r_animdata *ad,
                              const char *cof_name, int real_tier) {
    uint32_t cnt = d2r_animdata_count(ad, cof_name);
    CHECK(cnt >= 1);
    long ri = d2r_animdata_find(ad, cof_name, 0);
    CHECK(ri >= 0);
    const d2r_animdata_record *rec = &ad->records[ri];
    CHECK(cof->anim_rate == rec->speed);               /* rate == speed   */
    CHECK(cof->frames_per_dir == rec->frames_per_dir); /* frames == fpd   */
    CHECK(rec->frames_per_dir <= 144);
    for (uint32_t f = 0; f < cof->frames_per_dir; f++)
        CHECK(cof->keyframes[f] == rec->events[f]);    /* keyframes==events */
    uint32_t fps = D2R_ANIMDATA_FPS(rec->speed);
    printf("%s timeline %s: COF frames_per_dir=%u dirs=%u anim_rate=%u == "
           "AnimData frames=%u speed=%u; fps=%u (speed*25/256), "
           "frame=%.2f ms (256000/speed), cycle=%.2f ms; events nonzero: ",
           real_tier ? "cof_sprite_animate" : "authored", cof_name,
           cof->frames_per_dir, cof->direction_count, cof->anim_rate,
           rec->frames_per_dir, rec->speed, fps,
           256000.0 / (double)rec->speed,
           256000.0 / (double)rec->speed * (double)cof->frames_per_dir);
    int nz = 0;
    for (uint32_t f = 0; f < rec->frames_per_dir; f++)
        if (rec->events[f]) {
            printf("%u->%u ", f, rec->events[f]);
            nz++;
        }
    if (!nz) printf("none");
    printf("\n");
    return fps;
}

/* Every (dir, frame) priority row must be a permutation of the COF's
 * layer component ids (corpus row: held 528/528). Prints the dir-0
 * frame-0 order plus, for the real tier, every direction's frame-0
 * order (direction-handling evidence).                                 */
static void priority_check(const d2r_cof *cof, int real_tier) {
    uint8_t want[16] = { 0 };
    for (uint32_t i = 0; i < cof->layer_count; i++)
        want[cof->layer[i].component]++;
    uint32_t rows = cof->direction_count * cof->frames_per_dir;
    uint32_t bad = 0, distinct = 0;
    uint8_t seen[64][D2R_COF_MAX_LAYERS];
    for (uint32_t d = 0; d < cof->direction_count; d++) {
        for (uint32_t f = 0; f < cof->frames_per_dir; f++) {
            uint8_t used[16] = { 0 };
            uint8_t row[D2R_COF_MAX_LAYERS];
            for (uint32_t s = 0; s < cof->layer_count; s++) {
                int c = d2r_cof_priority(cof, d, f, s);
                CHECK(c >= 0);
                row[s] = (uint8_t)c;
                used[(unsigned)c]++;
            }
            if (memcmp(used, want, sizeof used) != 0) bad++;
            uint32_t v;
            for (v = 0; v < distinct; v++)
                if (memcmp(seen[v], row, cof->layer_count) == 0) break;
            if (v == distinct && distinct < 64) {
                memcpy(seen[distinct], row, cof->layer_count);
                distinct++;
            }
        }
    }
    CHECK(bad == 0);
    printf("%s priority: %u rows (%u dirs x %u frames) all permutations of "
           "the layer set; %u distinct order(s); dir0/frame0 draw order "
           "(bottom->top):",
           real_tier ? "cof_sprite_animate" : "authored", rows,
           cof->direction_count, cof->frames_per_dir, distinct);
    for (uint32_t s = 0; s < cof->layer_count; s++)
        printf(" %s", d2r_cof_component_name(
                          (unsigned)d2r_cof_priority(cof, 0, 0, s)));
    if (real_tier) {
        printf("; per-dir frame-0 orders:");
        for (uint32_t d = 0; d < cof->direction_count; d++) {
            printf(" d%u=", d);
            for (uint32_t s = 0; s < cof->layer_count; s++)
                printf("%s", d2r_cof_component_name(
                                 (unsigned)d2r_cof_priority(cof, d, 0, s)));
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------ *
 * Authored tier pipeline: run the whole walk twice over freshly built
 * fixtures; compare runs byte-for-byte; verify canvases, composites,
 * the RGB LUT, PPM files; per-frame sequencing + priority winner
 * probes. When ppm_dir is non-NULL, the walk PPMs are written there.
 * ------------------------------------------------------------------ */

typedef struct {
    surf canvas[AX_N];      /* 9x7 union canvas per frame               */
    surf comp[AX_N];        /* 112x64 composite per frame               */
    uint32_t rgb[AX_N][TOWN_W * TOWN_H];
    uint32_t ppm_fnv[AX_N];
    uint32_t canvas_fnv[AX_N];
    uint32_t comp_fnv[AX_N];
} authored_run;

static void run_authored_pipeline(authored_run *run, const surf *town,
                                  const d2r_palette *pal, const vec *cof_v,
                                  const vec *ad_v, const vec *tr_v,
                                  const vec *la_v, const vec *ra_v,
                                  const char *ppm_dir) {
    d2r_cof cof;
    d2r_animdata ad;
    d2r_dc6 tr, la, ra;
    memset(&cof, 0, sizeof cof);   /* parse frees the prior state        */
    memset(&ad, 0, sizeof ad);
    memset(&tr, 0, sizeof tr);
    memset(&la, 0, sizeof la);
    memset(&ra, 0, sizeof ra);
    CHECK(d2r_cof_parse(&cof, cof_v->buf, cof_v->len) == D2R_COF_OK);
    CHECK(d2r_animdata_parse(&ad, ad_v->buf, ad_v->len) == D2R_ANIMDATA_OK);
    CHECK(d2r_dc6_parse(&tr, tr_v->buf, tr_v->len) == D2R_DC6_OK);
    CHECK(d2r_dc6_parse(&la, la_v->buf, la_v->len) == D2R_DC6_OK);
    CHECK(d2r_dc6_parse(&ra, ra_v->buf, ra_v->len) == D2R_DC6_OK);
    CHECK(timeline_join(&cof, &ad, "XXWLHTH", 0) == AX_RATE * 25u / 256u);
    CHECK(cof.layer_count == 3);
    priority_check(&cof, 0);

    CHECK(tr.directions == AX_DIRS && tr.frames_per_direction == AX_FRAMES);
    CHECK(la.directions == AX_DIRS && la.frames_per_direction == AX_FRAMES);
    CHECK(ra.directions == AX_DIRS && ra.frames_per_direction == AX_FRAMES);
    CHECK(tr.frames_per_direction == cof.frames_per_dir); /* DC6 == COF   */

    static uint8_t buf_tr[AX_FRAMES][A_TR_W * A_TR_H];
    static uint8_t buf_la[AX_FRAMES][A_LA_W * A_LA_H];
    static uint8_t buf_ra[AX_FRAMES][A_RA_W * A_RA_H];
    ubox b;
    {
        /* union box over the cycle from the decoded headers            */
        lframe hdrs[AX_FRAMES * 3];
        for (uint32_t k = 0; k < AX_FRAMES; k++) {
            const d2r_dc6_frame *t = &tr.frames[k];
            const d2r_dc6_frame *l = &la.frames[k];
            const d2r_dc6_frame *r = &ra.frames[k];
            hdrs[k * 3 + 0] = (lframe){ t->width, t->height, t->offset_x,
                                        t->offset_y, NULL };
            hdrs[k * 3 + 1] = (lframe){ l->width, l->height, l->offset_x,
                                        l->offset_y, NULL };
            hdrs[k * 3 + 2] = (lframe){ r->width, r->height, r->offset_x,
                                        r->offset_y, NULL };
        }
        union_box(hdrs, 3, AX_FRAMES, &b);
        CHECK(b.x0 == A_CANVAS_X0 && b.y0 == A_CANVAS_Y0);
        CHECK(b.w == A_CANVAS_W && b.h == A_CANVAS_H);
    }

    for (uint32_t k = 0; k < AX_N; k++) {
        /* decode dir-0 frame k of every component                      */
        CHECK(d2r_dc6_decode_frame(&tr, 0 * tr.frames_per_direction + k,
                                   buf_tr[k], sizeof buf_tr[k]) ==
              (long)sizeof buf_tr[k]);
        CHECK(d2r_dc6_decode_frame(&la, 0 * la.frames_per_direction + k,
                                   buf_la[k], sizeof buf_la[k]) ==
              (long)sizeof buf_la[k]);
        CHECK(d2r_dc6_decode_frame(&ra, 0 * ra.frames_per_direction + k,
                                   buf_ra[k], sizeof buf_ra[k]) ==
              (long)sizeof buf_ra[k]);
        lframe fr[3] = {
            { A_TR_W, A_TR_H, -3, 2, buf_tr[k] },
            { A_LA_W, A_LA_H, 0, 3, buf_la[k] },
            { A_RA_W, A_RA_H, 2, 4, buf_ra[k] },
        };

        /* consumed draw order at (dir 0, frame k), from the COF table:
         * priority bytes are component ids; map them to layer indexes
         * (fr[] is TR, LA, RA at 0, 1, 2 — same comp_to_layer map the
         * real tier builds from its staged files).                      */
        static const int ax_comp_to_layer[16] = {
            -1, 0, -1, 2, 1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
        };
        uint8_t order[3];
        for (uint32_t s = 0; s < 3; s++) {
            int c = d2r_cof_priority(&cof, 0, k, s);
            CHECK(c >= 0 && ax_comp_to_layer[c] >= 0);
            order[s] = (uint8_t)ax_comp_to_layer[c];
        }

        surf *canvas = &run->canvas[k];
        surf_init(canvas, b.w, b.h);
        compose_unit_canvas(canvas, &b, fr, 3, order);
        uint8_t oracle[A_CANVAS_W * A_CANVAS_H];
        oracle_unit_canvas(oracle, sizeof oracle, &b, fr, 3, order);
        CHECK(memcmp(canvas->buf, oracle, sizeof oracle) == 0);

        /* frame-sequencing + priority truth, per-pixel:
         *   (0,0) TR-only corner carries frame k's TR mark             */
        CHECK(canvas->buf[0] == (uint8_t)(0x10 + k));
        /*   (5,3) triple overlap: the TOP layer of frame k's row wins  */
        CHECK(canvas->buf[3 * A_CANVAS_W + 5] == ax_top533[k]);
        /*   (3,1) TR+LA overlap: winner flips only when LA is top      */
        CHECK(canvas->buf[1 * A_CANVAS_W + 3] == ax_top311[k]);
        /*   (4,1) LA parity hole: TR shows through (transparency)      */
        CHECK(canvas->buf[1 * A_CANVAS_W + 4] == (uint8_t)(0x10 + k));

        /* composite over the town + sequential-recompose oracle        */
        int32_t ax = ax_anchor[k][0], ay = ax_anchor[k][1];
        surf *comp = &run->comp[k];
        surf_init(comp, TOWN_W, TOWN_H);
        memcpy(comp->buf, town->buf, town->bytes);
        CHECK(blit_sprite(comp, ax + b.x0, ay + b.y0, canvas) ==
              D2R_RASTER_OK);
        uint8_t *seq = (uint8_t *)malloc(town->bytes);
        CHECK(seq);
        memcpy(seq, town->buf, town->bytes);
        for (uint32_t y = 0; y < b.h; y++)
            for (uint32_t x = 0; x < b.w; x++) {
                uint8_t v = canvas->buf[(size_t)y * b.w + x];
                if (v)
                    seq[(size_t)(ay + b.y0 + (int32_t)y) * TOWN_W +
                        (size_t)(ax + b.x0 + (int32_t)x)] = v;
            }
        CHECK(memcmp(comp->buf, seq, comp->bytes) == 0);
        /* untouched map pixels just outside the footprint survive      */
        CHECK(comp->buf[(size_t)(ay + b.y0 - 1) * TOWN_W +
                        (size_t)(ax + b.x0)] == town->buf[(size_t)(ay + b.y0 - 1) * TOWN_W +
                                                          (size_t)(ax + b.x0)]);
        free(seq);

        d2r_palette_apply(pal, comp->buf, run->rgb[k], TOWN_W * TOWN_H);
        for (size_t i = 0; i < (size_t)TOWN_W * TOWN_H; i++)
            CHECK(run->rgb[k][i] == pal->c[comp->buf[i]]);

        run->canvas_fnv[k] = fnv1a(canvas->buf, canvas->bytes);
        run->comp_fnv[k] = fnv1a(comp->buf, comp->bytes);

        if (ppm_dir) {
            char path[512];
            uint32_t pfnv = 0;
            snprintf(path, sizeof path, "%s/axwl_%02u.ppm", ppm_dir,
                     (unsigned)k);
            CHECK(write_ppm(path, run->rgb[k], TOWN_W, TOWN_H, &pfnv) == 0);
            run->ppm_fnv[k] = pfnv;
            uint8_t *fb_all = NULL, *fb = NULL;
            size_t fb_all_len = 0, fb_len = 0;
            CHECK(read_ppm(path, TOWN_W, TOWN_H, &fb_all, &fb_all_len, &fb,
                           &fb_len) == 0);
            CHECK(fb_len == (size_t)TOWN_W * TOWN_H * 3);
            for (size_t i = 0; i < (size_t)TOWN_W * TOWN_H; i++)
                CHECK(fb[i * 3] == d2r_rgba_r(run->rgb[k][i]) &&
                      fb[i * 3 + 1] == d2r_rgba_g(run->rgb[k][i]) &&
                      fb[i * 3 + 2] == d2r_rgba_b(run->rgb[k][i]));
            free(fb_all);
        }

        printf("authored frame %u: anchor (%d,%d) order %s>%s>%s canvas "
               "fnv1a=%08x comp fnv1a=%08x\n", (unsigned)k, ax, ay,
               d2r_cof_component_name(ax_layers[order[0]]),
               d2r_cof_component_name(ax_layers[order[1]]),
               d2r_cof_component_name(ax_layers[order[2]]),
               run->canvas_fnv[k], run->comp_fnv[k]);
    }

    d2r_dc6_free(&tr);
    d2r_dc6_free(&la);
    d2r_dc6_free(&ra);
    d2r_animdata_free(&ad);
    d2r_cof_free(&cof);
}

static void test_authored(const char *ppm_dir) {
    vec cof_v, ad_v, tr_v, la_v, ra_v;
    build_cof_fixture(&cof_v);
    build_animdata_fixture(&ad_v);

    /* authored component DC6s: 2 dirs x 4 frames, per-frame index marks */
    static uint8_t img_tr[AX_DIRS][AX_FRAMES][A_TR_W * A_TR_H];
    static uint8_t img_la[AX_DIRS][AX_FRAMES][A_LA_W * A_LA_H];
    static uint8_t img_ra[AX_DIRS][AX_FRAMES][A_RA_W * A_RA_H];
    test_frame fr_tr[AX_DIRS * AX_FRAMES], fr_la[AX_DIRS * AX_FRAMES],
        fr_ra[AX_DIRS * AX_FRAMES];
    for (uint32_t d = 0; d < AX_DIRS; d++)
        for (uint32_t k = 0; k < AX_FRAMES; k++) {
            uint32_t i = d * AX_FRAMES + k;
            memset(img_tr[d][k], (uint8_t)(0x10 + k), sizeof img_tr[d][k]);
            for (uint32_t y = 0; y < A_LA_H; y++)
                for (uint32_t x = 0; x < A_LA_W; x++)
                    img_la[d][k][y * A_LA_W + x] =
                        (uint8_t)(((x + y) % 2u == 0) ? (0x20 + k) : 0);
            memset(img_ra[d][k], (uint8_t)(0x30 + k), sizeof img_ra[d][k]);
            fr_tr[i] = (test_frame){ 0, A_TR_W, A_TR_H, -3, 2, img_tr[d][k] };
            fr_la[i] = (test_frame){ 0, A_LA_W, A_LA_H, 0, 3, img_la[d][k] };
            fr_ra[i] = (test_frame){ 0, A_RA_W, A_RA_H, 2, 4, img_ra[d][k] };
        }
    build_dc6(&tr_v, fr_tr, AX_DIRS, AX_FRAMES);
    build_dc6(&la_v, fr_la, AX_DIRS, AX_FRAMES);
    build_dc6(&ra_v, fr_ra, AX_DIRS, AX_FRAMES);

    surf town;
    surf_init(&town, TOWN_W, TOWN_H);
    long n = 0;
    compose_town(&town, &n);
    CHECK(n == 50);
    CHECK(fnv1a(town.buf, town.bytes) == PIN_TOWN_INDEX_FNV);

    d2r_palette pal;
    authored_palette(&pal);

    authored_run run1, run2;
    memset(&run1, 0, sizeof run1);
    memset(&run2, 0, sizeof run2);
    run_authored_pipeline(&run1, &town, &pal, &cof_v, &ad_v, &tr_v, &la_v,
                          &ra_v, ppm_dir);
    run_authored_pipeline(&run2, &town, &pal, &cof_v, &ad_v, &tr_v, &la_v,
                          &ra_v, NULL); /* second pass: no PPM rewrite     */

    static const uint32_t pin_canvas[AX_N] = PIN_A_CANVAS;
    static const uint32_t pin_comp[AX_N] = PIN_A_COMP;
    static const uint32_t pin_ppm[AX_N] = PIN_A_PPM;
    for (uint32_t k = 0; k < AX_N; k++) {
        /* determinism: two in-process pipeline runs identical          */
        CHECK(memcmp(run1.canvas[k].buf, run2.canvas[k].buf,
                     run1.canvas[k].bytes) == 0);
        CHECK(memcmp(run1.comp[k].buf, run2.comp[k].buf,
                     run1.comp[k].bytes) == 0);
        CHECK(memcmp(run1.rgb[k], run2.rgb[k], sizeof run1.rgb[k]) == 0);
        /* whole-surface pins                                           */
        PIN_EQ(run1.canvas_fnv[k], pin_canvas[k]);
        PIN_EQ(run1.comp_fnv[k], pin_comp[k]);
        PIN_EQ(run1.ppm_fnv[k], pin_ppm[k]);
        surf_free(&run1.canvas[k]);
        surf_free(&run2.canvas[k]);
        surf_free(&run1.comp[k]);
        surf_free(&run2.comp[k]);
    }

    vec_free(&cof_v);
    vec_free(&ad_v);
    vec_free(&tr_v);
    vec_free(&la_v);
    vec_free(&ra_v);
    surf_free(&town);
    printf("cof_sprite_animate: authored walk tier PASS (%d checks; N=%u "
           "frames from the COF/AnimData timeline, %u walk positions)\n",
           g_checks, AX_N, AX_N);
}

/* ------------------------------------------------------------------ *
 * REAL tier: the real town + the real MP walk animation over a
 * 13-position path, one PPM per animation frame.
 * ------------------------------------------------------------------ */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)
#define PIN_MAP_INDEX_FNV 0xa700482du /* map-compose/town-palette pin    */

/* MP WL HTH facts (asserted from the real bytes; see the lane doc).    */
#define MPW_FRAMES 13u
#define MPW_DIRS   8u
#define MPW_RATE   184u

/* Dir-0/frame-0 decode pins (per-frame canvases pinned in the arrays). */
#ifndef PIN_MPW_F0
#define PIN_MPW_F0 { 0x741caaecu, 0xce9a3e25u, 0xfdc2d62eu } /* TR LA RA */
#endif

/* Walk path (lane policy): start at the sprite-over-map anchor
 * (iso cell i=20,j=28 -> surface (800,448)), advance exactly one iso
 * cell along +j ((map +16,+8) px) per animation frame.                 */
#define WALK_X0 800
#define WALK_Y0 448
#define WALK_DX 16
#define WALK_DY 8
#define WALK_N  MPW_FRAMES /* N = frames_per_dir: one full COF cycle     */

/* Whole-surface pins per walk frame (canvas / composite / PPM file).   */
#ifndef PIN_R_CANVAS
#define PIN_R_CANVAS                                                               \
    {                                                                              \
        0xa712e717u, 0xc79b604fu, 0x0eda03d2u, 0x81ec89f0u, 0xed26aa9bu,           \
            0xe3d911e1u, 0xbe5ee0ebu, 0xa5bcc62au, 0x8de71eafu, 0x2654ab52u,       \
            0xd57c6168u, 0x6166ceaau, 0x13320922u                                  \
    }
#endif
#ifndef PIN_R_COMP
#define PIN_R_COMP                                                                 \
    {                                                                              \
        0x3c9671fcu, 0xb728095eu, 0x3b922378u, 0x518dadebu, 0x8ea26de9u,           \
            0x32aee911u, 0x9a72221eu, 0x10b3106eu, 0xc87f6640u, 0x0b205f98u,       \
            0xf11bc35fu, 0x462407d7u, 0x93fd3464u                                  \
    }
#endif
#ifndef PIN_R_PPM
#define PIN_R_PPM                                                                  \
    {                                                                              \
        0x2056d72eu, 0x2dc7c9c6u, 0xe99251c2u, 0x7bbb90b2u, 0xda12466au,           \
            0x73fa6fcau, 0x2d5f97d6u, 0x794acd06u, 0x9eceb1bau, 0x27b2f986u,       \
            0x14f60822u, 0x40ce29d2u, 0xd9543c56u                                  \
    }
#endif

static int smoke_real(int argc, char **argv) {
    if (argc < 14) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <floor.dt1> "
                "<fence.dt1> <objects.dt1> <trees.dt1> <MPWLHTH.COF> "
                "<AnimData.d2> <TR.dc6> <LA.dc6> <RA.dc6>\n", argv[0]);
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
    memset(&map, 0, sizeof map);
    int rc = d2r_ds1_from_file(&map, argv[3], &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[3], d2r_ds1_errstr(rc));
        return 1;
    }
    printf("cof_sprite_animate: ds1 %s: %zu B, v%d %ux%u walls=%u "
           "floors=%u\n", argv[3], ds1_len, map.version, map.width,
           map.height, map.wall_count, map.floor_count);
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    const uint32_t nsets = 4;
    d2r_dt1 parsed[4];
    memset(parsed, 0, sizeof parsed);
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
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md      */

    const size_t npix = (size_t)MAP_W_PX * MAP_H_PX;
    uint8_t *town = (uint8_t *)calloc(1, npix);
    uint8_t *composite = (uint8_t *)calloc(1, npix);
    uint8_t *seq = (uint8_t *)calloc(1, npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    d2r_surface s_full;
    s_full.w = MAP_W_PX;
    s_full.h = MAP_H_PX;
    s_full.pitch = MAP_W_PX;
    s_full.indices = town;    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = MAP_VIEW_X;
    o.view_y = MAP_VIEW_Y;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s_full, npix, &o, &st);
    printf("cof_sprite_animate: compose %ux%u at view (%d,%d): %ld px, "
           "drawn=%u miss=%u hidden=%u\n", MAP_W_PX, MAP_H_PX, o.view_x,
           o.view_y, n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    CHECK(fnv1a(town, npix) == PIN_MAP_INDEX_FNV);
    printf("cof_sprite_animate: town index fnv1a=%08x (pin a700482d, "
           "cross-lane)\n", fnv1a(town, npix));

    /* ---- the real COF timeline (the frame-selection source) ---- */
    d2r_cof cof;
    memset(&cof, 0, sizeof cof); /* parse frees the prior state          */
    uint8_t *cof_bytes = NULL;
    size_t cof_len = 0;
    rc = d2r_cof_from_file(&cof, argv[9], &cof_bytes, &cof_len);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[9], d2r_cof_errstr(rc));
        return 1;
    }
    printf("cof_sprite_animate: COF %s: %zu B, layers=%u frames_per_dir=%u "
           "dirs=%u ver=%u rate=%u box=(%d,%d,%d,%d)\n", argv[9], cof_len,
           cof.layer_count, cof.frames_per_dir, cof.direction_count,
           cof.version, cof.anim_rate, cof.x_min, cof.x_max, cof.y_min,
           cof.y_max);
    CHECK(cof.layer_count == 3);
    CHECK(cof.frames_per_dir == MPW_FRAMES);
    CHECK(cof.direction_count == MPW_DIRS);
    CHECK(cof.version == 20);
    CHECK(cof.anim_rate == MPW_RATE);
    CHECK(cof.x_min == -85 && cof.x_max == 86 && cof.y_min == -161 &&
          cof.y_max == 20);
    CHECK(cof.layer[0].component == D2R_COF_TR);
    CHECK(cof.layer[1].component == D2R_COF_LA);
    CHECK(cof.layer[2].component == D2R_COF_RA);
    for (uint32_t i = 0; i < 3; i++)
        CHECK(cof.layer[i].override_trans_lvl == 0); /* opaque layers    */

    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    rc = d2r_animdata_from_file(&ad, argv[10]);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[10],
                d2r_animdata_errstr(rc));
        return 1;
    }
    CHECK(d2r_animdata_count(&ad, "MPWLHTH") == 1);
    CHECK(timeline_join(&cof, &ad, "MPWLHTH", 1) ==
          MPW_RATE * 25u / 256u);
    priority_check(&cof, 1);

    /* ---- the real walk-mode DC6 components (TR / LA / RA) ---- */
    d2r_dc6 dc6[3];
    memset(dc6, 0, sizeof dc6);
    uint8_t *dc6_bytes[3] = { NULL, NULL, NULL };
    size_t dc6_lens[3] = { 0, 0, 0 };
    const char *dc6_label[3] = { "TR", "LA", "RA" };
    for (uint32_t i = 0; i < 3; i++) {
        rc = d2r_dc6_from_file(&dc6[i], argv[11 + i], &dc6_bytes[i],
                               &dc6_lens[i]);
        if (rc != D2R_DC6_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[11 + i],
                    d2r_dc6_errstr(rc));
            return 1;
        }
        CHECK(dc6[i].directions == MPW_DIRS); /* == COF dirs (8-dir token)*/
        CHECK(dc6[i].frames_per_direction == MPW_FRAMES);
        CHECK(dc6[i].frames_per_direction == cof.frames_per_dir);
        printf("cof_sprite_animate: dc6 %s %s: %zu B, %u dirs x %u frames "
               "(dirs match the COF 1:1)\n", dc6_label[i], argv[11 + i],
               dc6_lens[i], dc6[i].directions,
               dc6[i].frames_per_direction);
    }
    /* dir-0/frame-0 decode pins (per-frame walk canvases pinned below) */
    {
        static const uint32_t pin_f0[3] = PIN_MPW_F0;
        for (uint32_t i = 0; i < 3; i++) {
            uint32_t w = dc6[i].frames[0].width;
            uint32_t h = dc6[i].frames[0].height;
            uint8_t *px = (uint8_t *)calloc(1, (size_t)w * h);
            CHECK(d2r_dc6_decode_frame(&dc6[i], 0, px, (size_t)w * h) ==
                  (long)((size_t)w * h));
            PIN_EQ(fnv1a(px, (size_t)w * h), pin_f0[i]);
            free(px);
        }
    }

    /* ---- full-cycle union box from the real per-frame headers ---- */
    ubox bfull;
    {
        static lframe hdrs[WALK_N * 3];
        for (uint32_t k = 0; k < WALK_N; k++)
            for (uint32_t i = 0; i < 3; i++) {
                const d2r_dc6_frame *f =
                    &dc6[i].frames[0 * dc6[i].frames_per_direction + k];
                hdrs[k * 3 + i] = (lframe){ f->width, f->height,
                                            f->offset_x, f->offset_y,
                                            NULL };
            }
        union_box(hdrs, 3, WALK_N, &bfull);
    }
    CHECK(bfull.x0 == -81 && bfull.y0 == -137);
    CHECK(bfull.w == 147 && bfull.h == 197);
    printf("cof_sprite_animate: walk: token MP mode WL HTH, dir 0 (of %u; "
           "the only direction implemented), N=%u frames (= "
           "frames_per_dir, one full COF cycle), union canvas %ux%u at "
           "(%d,%d)\n", MPW_DIRS, WALK_N, bfull.w, bfull.h, bfull.x0,
           bfull.y0);
    printf("cof_sprite_animate: walk path (lane policy): anchor_k = "
           "(%d+%d*k, %d+%d*k), k=0..%u — one iso cell along +j per "
           "animation frame\n", WALK_X0, WALK_DX, WALK_Y0, WALK_DY,
           WALK_N - 1);

    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[4], d2r_pal_errstr(rc));
        return 1;
    }

    /* comp-id -> layer index for the staged TR/LA/RA files             */
    int comp_to_layer[16];
    for (unsigned c = 0; c < 16; c++) comp_to_layer[c] = -1;
    comp_to_layer[D2R_COF_TR] = 0;
    comp_to_layer[D2R_COF_LA] = 1;
    comp_to_layer[D2R_COF_RA] = 2;

    surf canvas, comp_surf;
    surf_init(&canvas, bfull.w, bfull.h);
    /* comp_surf ALIASES the composite buffer (the blit target), the same
     * way the sprite-over-map lane aliases its output surface.         */
    comp_surf.s.w = MAP_W_PX;
    comp_surf.s.h = MAP_H_PX;
    comp_surf.s.pitch = MAP_W_PX;
    comp_surf.s.indices = composite;
    comp_surf.buf = composite;
    comp_surf.bytes = npix;

    static const uint32_t pin_r_canvas[WALK_N] = PIN_R_CANVAS;
    static const uint32_t pin_r_comp[WALK_N] = PIN_R_COMP;
    static const uint32_t pin_r_ppm[WALK_N] = PIN_R_PPM;

    uint32_t probes_total = 0;
    int bad = 0;
    for (uint32_t k = 0; k < WALK_N; k++) {
        /* decode the three dir-0 frame-k layers (sizes vary per frame) */
        lframe fr[3];
        uint8_t *lpx[3] = { NULL, NULL, NULL };
        for (uint32_t i = 0; i < 3; i++) {
            const d2r_dc6_frame *f =
                &dc6[i].frames[0 * dc6[i].frames_per_direction + k];
            uint32_t w = f->width, h = f->height;
            lpx[i] = (uint8_t *)calloc(1, (size_t)w * h);
            CHECK(d2r_dc6_decode_frame(&dc6[i],
                                       0 * dc6[i].frames_per_direction + k,
                                       lpx[i], (size_t)w * h) ==
                  (long)((size_t)w * h));
            fr[i].w = w;
            fr[i].h = h;
            fr[i].ox = f->offset_x;
            fr[i].oy = f->offset_y;
            fr[i].px = lpx[i];
        }

        /* production compositor: COF priority order at (dir 0, k)      */
        uint8_t order[3];
        for (uint32_t s = 0; s < 3; s++) {
            int c = d2r_cof_priority(&cof, 0, k, s);
            CHECK(c >= 0 && comp_to_layer[c] >= 0);
            order[s] = (uint8_t)comp_to_layer[c];
        }
        compose_unit_canvas(&canvas, &bfull, fr, 3, order);

        /* independent oracle over the same frame slice                 */
        uint8_t *oracle = (uint8_t *)malloc(canvas.bytes);
        CHECK(oracle);
        oracle_unit_canvas(oracle, canvas.bytes, &bfull, fr, 3, order);
        CHECK(memcmp(canvas.buf, oracle, canvas.bytes) == 0);
        free(oracle);

        /* composite + sequential town+canvas recompose, full memcmp    */
        int32_t ax = WALK_X0 + WALK_DX * (int32_t)k;
        int32_t ay = WALK_Y0 + WALK_DY * (int32_t)k;
        CHECK(ax + bfull.x0 >= 0 && ay + bfull.y0 >= 0);
        CHECK((uint32_t)(ax + bfull.x0) + bfull.w <= MAP_W_PX);
        CHECK((uint32_t)(ay + bfull.y0) + bfull.h <= MAP_H_PX);
        memcpy(composite, town, npix);
        CHECK(blit_sprite(&comp_surf, ax + bfull.x0, ay + bfull.y0,
                          &canvas) == D2R_RASTER_OK);
        memcpy(seq, town, npix);
        for (uint32_t y = 0; y < bfull.h; y++)
            for (uint32_t x = 0; x < bfull.w; x++) {
                uint8_t v = canvas.buf[(size_t)y * bfull.w + x];
                if (v)
                    seq[(size_t)(ay + bfull.y0 + (int32_t)y) * MAP_W_PX +
                        (size_t)(ax + bfull.x0 + (int32_t)x)] = v;
            }
        CHECK(memcmp(composite, seq, npix) == 0);

        d2r_palette_apply(&pal, composite, rgb, npix);
        for (size_t i = 0; i < npix; i += 97)
            CHECK(rgb[i] == pal.c[composite[i]]);

        /* 9 probes per frame: 3 far + 4 sprite-opaque + 2 transparent  */
        uint32_t probes = 0;
        static const uint32_t far_px[3][2] = {
            { 5, 5 }, { 1600, 960 }, { 100, 800 },
        };
        for (unsigned i = 0; i < 3; i++) {
            size_t idx = (size_t)far_px[i][1] * MAP_W_PX + far_px[i][0];
            CHECK(composite[idx] == town[idx]);
            CHECK(seq[idx] == town[idx]);
            CHECK(rgb[idx] == pal.c[town[idx]]);
            probes++;
        }
        uint32_t got = 0;
        for (uint32_t y = 0; y < bfull.h && got < 4; y += 3)
            for (uint32_t x = 0; x < bfull.w && got < 4; x += 5) {
                uint8_t v = canvas.buf[(size_t)y * bfull.w + x];
                if (!v || (x + y) % 2u == 0) continue;
                size_t idx = (size_t)(ay + bfull.y0 + (int32_t)y) *
                                 MAP_W_PX +
                             (size_t)(ax + bfull.x0 + (int32_t)x);
                CHECK(composite[idx] == v);
                CHECK(seq[idx] == v);
                CHECK(rgb[idx] == pal.c[v]);
                got++;
                probes++;
            }
        CHECK(got == 4);
        got = 0;
        for (uint32_t y = 0; y < bfull.h && got < 2; y += 2)
            for (uint32_t x = 0; x < bfull.w && got < 2; x += 3) {
                if (canvas.buf[(size_t)y * bfull.w + x] != 0) continue;
                size_t idx = (size_t)(ay + bfull.y0 + (int32_t)y) *
                                 MAP_W_PX +
                             (size_t)(ax + bfull.x0 + (int32_t)x);
                CHECK(composite[idx] == town[idx]);
                CHECK(seq[idx] == town[idx]);
                got++;
                probes++;
            }
        CHECK(got == 2);
        CHECK(probes == 9);
        probes_total += probes;

        uint32_t canvas_fnv = fnv1a(canvas.buf, canvas.bytes);
        uint32_t comp_fnv = fnv1a(composite, npix);
        PIN_EQ(canvas_fnv, pin_r_canvas[k]);
        PIN_EQ(comp_fnv, pin_r_comp[k]);

        char path[512];
        uint32_t pfnv = 0;
        snprintf(path, sizeof path, "%s/walk_%02u.ppm", outdir,
                 (unsigned)k);
        if (write_ppm(path, rgb, MAP_W_PX, MAP_H_PX, &pfnv) != 0) {
            fprintf(stderr, "smoke: %s: write failed\n", path);
            bad = 1;
        } else {
            PIN_EQ(pfnv, pin_r_ppm[k]);
            uint8_t *fb_all = NULL, *fb = NULL;
            size_t fb_all_len = 0, fb_len = 0;
            CHECK(read_ppm(path, MAP_W_PX, MAP_H_PX, &fb_all, &fb_all_len,
                           &fb, &fb_len) == 0);
            CHECK(fb_len == npix * 3);
            uint32_t back = 0;
            for (size_t i = 0; i < npix; i++) {
                const uint8_t *p3 = fb + i * 3;
                if (p3[0] == d2r_rgba_r(rgb[i]) &&
                    p3[1] == d2r_rgba_g(rgb[i]) &&
                    p3[2] == d2r_rgba_b(rgb[i]))
                    back++;
            }
            CHECK(back == npix);
            free(fb_all);
        }
        printf("cof_sprite_animate: frame %2u: anchor (%4d,%4d) canvas "
               "fnv1a=%08x composite fnv1a=%08x ppm fnv1a=%08x probes=%u\n",
               (unsigned)k, ax, ay, canvas_fnv, comp_fnv, pfnv, probes);

        for (uint32_t i = 0; i < 3; i++) free(lpx[i]);
    }
    CHECK(probes_total == WALK_N * 9);
    printf("cof_sprite_animate: %u frames, %u probe pixels (>= 8/frame), "
           "each frame vs sequential town+canvas recompose (full memcmp "
           "+ probes)\n", (unsigned)WALK_N, probes_total);

    surf_free(&canvas);
    free(rgb); /* comp_surf aliases `composite` — freed below, not here  */
    free(seq);
    free(composite);
    free(town);
    for (uint32_t i = 0; i < 3; i++) {
        d2r_dc6_free(&dc6[i]);
        free(dc6_bytes[i]);
    }
    d2r_animdata_free(&ad);
    d2r_cof_free(&cof);
    free(cof_bytes);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("cof_sprite_animate smoke: %s\n", bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    /* authored tier writes its PPMs to a per-run dir (fleet rule 6).   */
    if (mkdir("build/glm2-cof-sprite-animate", 0755) != 0 &&
        errno != EEXIST) {
        fprintf(stderr, "mkdir build/glm2-cof-sprite-animate: %s\n",
                strerror(errno));
        return 2;
    }
    char dir[256];
    snprintf(dir, sizeof dir, "build/glm2-cof-sprite-animate/authored-%ld",
             (long)getpid());
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", dir, strerror(errno));
        return 2;
    }
    test_authored(dir);
    printf("cof_sprite_animate: PASS (%d checks)\n", g_checks);
    return 0;
}
