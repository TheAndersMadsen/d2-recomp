/* attack_mode_triggers_test.c — animate a REAL attack mode with NONZERO
 * AnimData trigger events over the REAL composed town render (wave-44 lane
 * glm2-attack-mode-triggers). Successor to cof_sprite_animate (walk: all
 * zero events); this lane proves the trigger tier: MP (greater mummy)
 * attack modes carry real trigger bytes and real per-frame priority flips.
 *
 * Dependencies (all LANDED, consumed as read-only production code):
 *   - glm2-cof-anim-timeline: COF/AnimData facts; the 144-byte event
 *     convention (one byte per frame index, 0 = no event, nonzero =
 *     trigger code) and the corpus invariants (events beyond
 *     frames_per_dir all zero 528/528; keyframes == events 528/528;
 *     rate == speed 528/528).
 *   - glm2-sprite-over-map / glm2-cof-sprite-animate: the DC6-over-town
 *     blit path and the town pin a700482d (townE1.ds1 + 4 TOWN DT1s,
 *     1616x968 at view (-672,-64)).
 *
 * Build & run (NOT under make test/runtime — it composes production
 * modules; same lane-test convention as cof_sprite_animate_test.c):
 *
 *   cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/attack_mode_triggers_test.c runtime/src/cof.c \
 *     runtime/src/animdata.c runtime/src/dc6.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
 *   ./out                       # authored tier: trigger table -> frames
 *
 * Real tier (explicit; sandbox assets staged READ-ONLY via reflink/extract
 * under build/glm2-attack-mode-triggers/; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1_pal.dat> <floor.dt1> \
 *        <fence.dt1> <objects.dt1> <trees.dt1> <MPA1HTH.COF> \
 *        <MPA2HTH.COF> <AnimData.d2> <MPTRLITA1HTH.DC6> \
 *        <MPLALITA1HTH.DC6> <MPRALITA1HTH.DC6>
 *
 * WHAT IS PROVEN (stated, then asserted):
 *  - The AnimData trigger table is EXTRACTED and ASSERTED from real bytes:
 *    MPA1HTH fires exactly one event (frame 6, code 0x01); MPA2HTH fires
 *    exactly one event (frame 7, code 0x02). Events beyond frames_per_dir
 *    are zero (the 144-byte convention, corpus-verified by cof-anim). The
 *    COF keyframe row equals the AnimData event row for both modes.
 *  - Timeline math re-asserted: fps = speed*25/256 (truncated),
 *    frame ms = 256000/speed. A1: speed 192 -> 18 fps, 1333.33 ms/frame,
 *    24000.00 ms cycle (exact whole ms). A2: speed 184 -> 17 fps,
 *    1391.30 ms/frame, 23652.17 ms cycle (non-integral, printed only).
 *  - Per-frame priority-table consumption is provable IN PIXELS on real
 *    data: A1 dir 0 draws [TR,RA,LA] on frames 0-5/12-17 but [LA,TR,RA]
 *    on frames 6-11 (the dir-0 flip onset equals the trigger frame — an
 *    observation on real bytes, NOT a rule: other dirs flip at 3/7/8 or
 *    never, all printed). For every frame the canvas composed under the
 *    real order differs from the counterfcanvas under the other phase
 *    row, and equals a hand-rolled oracle under the real order.
 *  - Per-frame DC6 decoding is real: all 18 A1 frames have DISTINCT
 *    (w,h,ox,oy) per layer (size/offset variance asserted per layer).
 *  - Direction honesty: MP is an 8-direction token; COF dirs == DC6 dirs
 *    (asserted 8 == 8). DIRECTION 0 ONLY is rendered; the COF-dir to
 *    DC6-dir identity is lane policy, not verified game math.
 *  - Placement: attack IN PLACE at the sprite-over-map anchor (800,448)
 *    for every frame — lane policy (no walk path). Attack modes are
 *    in-place swings; the pixel truth does not depend on the anchor.
 *  - A2 is characterized at the DATA tier only (COF+AnimData): its S5/S6
 *    layers carry override_trans_lvl=1 / draw_effect=3 (screen blend),
 *    which this lane does not implement (palette-index blend tables are
 *    out of scope; see pl2-shade-blit/unitcomp). Animating A2 opaquely
 *    would misdraw the spell layers, so only its trigger row is claimed.
 *  - Per-frame verification: each rendered attack frame equals a
 *    SEQUENTIAL recompose (pristine town + that frame's unit canvas via
 *    a hand-rolled pixel loop) over the WHOLE surface (memcmp) AND at 9
 *    explicit probe pixels (far / sprite-opaque / transparent), including
 *    the RGB LUT relation. Whole-surface FNV pins per frame (canvas,
 *    composite index, PPM file). Rerun x2 is byte-identical.
 *  - Pixel truth is INTRA-PIPELINE (this pipeline vs itself through an
 *    independent recomposition); it is NOT a claim against the original
 *    renderer. Frame-sequencing truth is vs the COF/AnimData data; the
 *    rate facts are derived, not measured (no clock).
 *
 * Pin derivation: build with -DATTACK_PINS_UNVERIFIED to print the actual
 * FNVs instead of asserting them (how every pin below was got).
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
 * Tiny test utilities (vec + fixture encoders, per cof_sprite_animate /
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

#ifdef ATTACK_PINS_UNVERIFIED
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
 * THE TRIGGER TABLE (the tier this lane proves): extract the nonzero
 * event bytes of one AnimData record as (frame, code) pairs. Asserts the
 * 144-byte convention: events at indices >= frames_per_dir are zero
 * (corpus row: 528/528 in COF_ANIM_TIMELINE.md). Returns the nonzero
 * count (<= max written to `out`).
 * ------------------------------------------------------------------ */

typedef struct { uint32_t frame; uint8_t code; } trig;

static uint32_t extract_triggers(const d2r_animdata_record *rec, trig *out,
                                 uint32_t max) {
    uint32_t n = 0;
    for (uint32_t f = 0; f < D2R_ANIMDATA_EVENT_COUNT; f++) {
        if (!rec->events[f]) continue;
        CHECK(f < rec->frames_per_dir); /* events beyond fpd all zero    */
        if (n < max) {
            out[n].frame = f;
            out[n].code = rec->events[f];
        }
        n++;
    }
    return n;
}

static void print_trigger_table(const char *token,
                                const d2r_animdata_record *rec,
                                const trig *t, uint32_t n) {
    uint32_t fps = D2R_ANIMDATA_FPS(rec->speed);
    printf("attack_mode_triggers trigger table %s: frames=%u speed=%u "
           "fps=%u (speed*25/256) frame=%.2f ms (256000/speed)",
           token, rec->frames_per_dir, rec->speed, fps,
           256000.0 / (double)rec->speed);
    uint64_t cycle_num = (uint64_t)256000u * rec->frames_per_dir;
    if (cycle_num % rec->speed == 0)
        printf(" cycle=%llu ms (exact)", (unsigned long long)(cycle_num / rec->speed));
    else
        printf(" cycle=%.2f ms",
               (double)cycle_num / (double)rec->speed);
    printf("; events[144] nonzero: ");
    if (n == 0) printf("none");
    for (uint32_t i = 0; i < n && i < 16; i++)
        printf("%u->0x%02x ", t[i].frame, t[i].code);
    printf("\n");
}

/* ------------------------------------------------------------------ *
 * Authored COF + AnimData fixtures (synthetic bytes; the invariants the
 * real tier asserts are checkable by hand here).
 * ------------------------------------------------------------------ */

/* Authored COF "XXA1HTH": 3 layers (TR=1, LA=4, RA=3), 4 frames, 2 dirs,
 * anim_rate 128. Mirrors the REAL A1 structure: the priority table has
 * two phase rows and flips exactly at the trigger frame.
 *   base  (frames 0,1,3): [TR,RA,LA]  (slot 0 bottom)
 *   phase (frame 2):      [LA,TR,RA]
 * Keyframes: trigger code 7 on frame 2 (and nothing else).           */
#define AX_FRAMES 4u
#define AX_DIRS   2u
#define AX_RATE   128u
#define AX_TRIGGER_FRAME 2u
#define AX_TRIGGER_CODE       7u
static const uint8_t ax_layers[3] = { 1, 4, 3 }; /* TR LA RA comp ids   */
static const uint8_t ax_base_row[3]  = { 1, 3, 4 }; /* TR RA LA         */
static const uint8_t ax_phase_row[3] = { 4, 1, 3 }; /* LA TR RA         */
static const uint8_t ax_keyframes[AX_FRAMES] = { 0, 0, 7, 0 };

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
        for (uint32_t f = 0; f < AX_FRAMES; f++) {
            const uint8_t *row = (d == 0 && f == AX_TRIGGER_FRAME)
                                     ? ax_phase_row : ax_base_row;
            vec_put(v, row, 3);
        }
}

/* Authored AnimData.d2: one record "XXA1HTH" (frames 4, speed 128,
 * events [0,0,7,0]) in its hash bucket; every other bucket empty.      */
static void build_animdata_fixture(vec *v) {
    const char *name = "XXA1HTH";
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
 * 4-frame component DC6s with per-frame content marks, a 4-frame attack
 * IN PLACE. Frame k's pixels carry index (comp_base + k) so sequencing
 * is provable per-pixel; the trigger-frame priority flip decides who
 * wins overlaps on frame 2 only, so the phase consumption is provable
 * per-pixel too.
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
 * Bottom-left union around the anchor: canvas 9x7 at (-3,-9).
 * Canvas-relative coverage:
 *   TR x'[0,9)  y'[0,7)   LA x'[3,8) y'[1,6)   RA x'[5,8) y'[2,5).
 * Overlap probes (x',y'):
 *   (0,0): TR only                    -> 0x10+k every frame
 *   (3,1): TR+LA (LA parity-opaque)   -> base: LA top (0x20+k);
 *                                        phase: TR top (0x10+2)
 *   (5,3): TR+LA+RA (LA opaque)       -> base: LA top (0x20+k);
 *                                        phase: RA top (0x30+2)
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
#define AX_ANCHOR_X 32 /* attack IN PLACE: fixed anchor, all frames      */
#define AX_ANCHOR_Y 16
/* Expected top-layer winner marks, by frame:
 *   (5,3): base frames 0,1,3 -> LA 0x20+k;  phase frame 2 -> RA 0x32
 *   (3,1): base frames 0,1,3 -> LA 0x20+k;  phase frame 2 -> TR 0x12   */
static const uint8_t ax_top533[AX_N] = { 0x20u, 0x21u, 0x32u, 0x23u };
static const uint8_t ax_top311[AX_N] = { 0x20u, 0x21u, 0x12u, 0x23u };

/* Authored pins (see PIN_EQ / ATTACK_PINS_UNVERIFIED). */
#ifndef PIN_A_CANVAS
#define PIN_A_CANVAS { 0x80a51647u, 0x138f1086u, 0x05796535u, 0x0e72b004u }
#endif
#ifndef PIN_A_COMP
#define PIN_A_COMP   { 0x722726c9u, 0x1643dd8eu, 0xf57f3557u, 0x239ecc74u }
#endif
#ifndef PIN_A_PPM
#define PIN_A_PPM    { 0x0c4422e7u, 0x8b83be8eu, 0x47c27769u, 0xaf20beb0u }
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

/* Layer index -> component name for the staged trio (0=TR, 1=LA, 2=RA). */
static const char *lname(uint8_t layer_idx) {
    static const char *n[3] = { "TR", "LA", "RA" };
    return layer_idx < 3 ? n[layer_idx] : "?";
}

/* Top-layer winner at one canvas pixel (top slot downwards, first opaque
 * wins); 0 = transparent. Same placement math as the oracle, written
 * top-down — used to cite the exact winner at diff pixels.             */
static uint8_t topmost_at(const ubox *b, const lframe *fr, uint32_t nl,
                          const uint8_t *order, uint32_t x, uint32_t y) {
    for (uint32_t s = nl; s-- > 0;) {
        const lframe *l = &fr[order[s]];
        int32_t lx = (int32_t)x + b->x0 - l->ox;
        int32_t ly = (int32_t)y + b->y0 - (-l->oy - (int32_t)l->h);
        if (lx < 0 || ly < 0 || (uint32_t)lx >= l->w || (uint32_t)ly >= l->h)
            continue;
        uint8_t v = l->px[(size_t)ly * l->w + (uint32_t)lx];
        if (v) return v;
    }
    return 0;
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
 * Returns the AnimData record for the token. Also prints the extracted
 * trigger table — the tier THIS lane adds over the walk lane.
 * ------------------------------------------------------------------ */

static const d2r_animdata_record *timeline_join(const d2r_cof *cof,
                                                const d2r_animdata *ad,
                                                const char *cof_name) {
    uint32_t cnt = d2r_animdata_count(ad, cof_name);
    CHECK(cnt == 1); /* stock MP tokens: exactly one record each         */
    long ri = d2r_animdata_find(ad, cof_name, 0);
    CHECK(ri >= 0);
    const d2r_animdata_record *rec = &ad->records[ri];
    CHECK(cof->anim_rate == rec->speed);               /* rate == speed   */
    CHECK(cof->frames_per_dir == rec->frames_per_dir); /* frames == fpd   */
    CHECK(rec->frames_per_dir <= D2R_ANIMDATA_EVENT_COUNT);
    CHECK(d2r_animdata_hash(cof_name) == (uint8_t)rec->block);
    for (uint32_t f = 0; f < cof->frames_per_dir; f++)
        CHECK(cof->keyframes[f] == rec->events[f]);    /* keyframes==events */
    return rec;
}

/* Every (dir, frame) priority row must be a permutation of the COF's
 * layer component ids (corpus row: held 528/528). Prints distinct-row
 * count and dir-0 evidence.                                            */
static uint32_t priority_permutation_check(const d2r_cof *cof) {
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
    printf("attack_mode_triggers priority: %u rows (%u dirs x %u frames) "
           "all permutations of the layer set; %u distinct order(s); "
           "dir0/frame0 draw order (bottom->top):", rows,
           cof->direction_count, cof->frames_per_dir, distinct);
    for (uint32_t s = 0; s < cof->layer_count; s++)
        printf(" %s", d2r_cof_component_name(
                          (unsigned)d2r_cof_priority(cof, 0, 0, s)));
    printf("\n");
    return distinct;
}

/* ------------------------------------------------------------------ *
 * Authored tier pipeline: run the whole attack twice over freshly built
 * fixtures; compare runs byte-for-byte; verify canvases, composites,
 * the RGB LUT, PPM files; per-frame sequencing + phase-winner probes.
 * When ppm_dir is non-NULL, the attack PPMs are written there.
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
    CHECK(d2r_animdata_parse(&ad, ad_v->buf, ad_v->len) ==
          D2R_ANIMDATA_OK);
    CHECK(d2r_dc6_parse(&tr, tr_v->buf, tr_v->len) == D2R_DC6_OK);
    CHECK(d2r_dc6_parse(&la, la_v->buf, la_v->len) == D2R_DC6_OK);
    CHECK(d2r_dc6_parse(&ra, ra_v->buf, ra_v->len) == D2R_DC6_OK);
    const d2r_animdata_record *rec = timeline_join(&cof, &ad, "XXA1HTH");

    /* THE trigger table, authored and hand-checkable: {2 -> 0x07}.     */
    trig t[8];
    uint32_t nt = extract_triggers(rec, t, 8);
    CHECK(nt == 1);
    CHECK(t[0].frame == AX_TRIGGER_FRAME);
    CHECK(t[0].code == AX_TRIGGER_CODE);
    print_trigger_table("XXA1HTH", rec, t, nt);
    CHECK(D2R_ANIMDATA_FPS(AX_RATE) == 12u); /* 128*25/256 = 12.5 -> 12  */
    CHECK(((uint64_t)256000u * AX_FRAMES) % AX_RATE == 0);
    CHECK(((uint64_t)256000u * AX_FRAMES) / AX_RATE == 8000u); /* ms     */
    CHECK(priority_permutation_check(&cof) == 2); /* base + phase       */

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
         * (fr[] is TR, LA, RA at 0, 1, 2).                             */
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

        /* counterfactual: the OTHER phase row must change pixels (the
         * per-frame priority table is not vacuous)                     */
        {
            const uint8_t *other = (k == AX_TRIGGER_FRAME) ? ax_base_row
                                                           : ax_phase_row;
            uint8_t co[3], counter[A_CANVAS_W * A_CANVAS_H];
            for (uint32_t s = 0; s < 3; s++)
                co[s] = (uint8_t)ax_comp_to_layer[other[s]];
            oracle_unit_canvas(counter, sizeof counter, &b, fr, 3, co);
            CHECK(memcmp(canvas->buf, counter, sizeof counter) != 0);
        }

        /* frame-sequencing + phase truth, per-pixel:
         *   (0,0) TR-only corner carries frame k's TR mark             */
        CHECK(canvas->buf[0] == (uint8_t)(0x10 + k));
        /*   (5,3) triple overlap: winner flips LA->RA on the trigger   */
        CHECK(canvas->buf[3 * A_CANVAS_W + 5] == ax_top533[k]);
        /*   (3,1) TR+LA overlap: winner flips LA->TR on the trigger    */
        CHECK(canvas->buf[1 * A_CANVAS_W + 3] == ax_top311[k]);
        /*   (4,1) LA parity hole: TR shows through (transparency)      */
        CHECK(canvas->buf[1 * A_CANVAS_W + 4] == (uint8_t)(0x10 + k));

        /* composite over the town + sequential-recompose oracle        */
        int32_t ax = AX_ANCHOR_X, ay = AX_ANCHOR_Y; /* IN PLACE         */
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
                        (size_t)(ax + b.x0)] ==
              town->buf[(size_t)(ay + b.y0 - 1) * TOWN_W +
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
            snprintf(path, sizeof path, "%s/axa1_%02u.ppm", ppm_dir,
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
    printf("attack_mode_triggers: authored attack tier PASS (%d checks; "
           "N=%u frames from the COF/AnimData timeline, attack IN PLACE at "
           "(%d,%d))\n", g_checks, AX_N, AX_ANCHOR_X, AX_ANCHOR_Y);
}

/* ------------------------------------------------------------------ *
 * REAL tier: the real town + the real MP A1 attack animation rendered
 * IN PLACE, one PPM per animation frame; A2 characterized at the data
 * tier (trigger row + layer facts; its S5/S6 blend is out of scope).
 * ------------------------------------------------------------------ */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)
#define PIN_MAP_INDEX_FNV 0xa700482du /* map-compose/town-palette pin    */

/* MP A1/A2 HTH facts (asserted from the real bytes; see the lane doc). */
#define MPA1_FRAMES 18u
#define MPA1_DIRS    8u
#define MPA1_RATE  192u
#define MPA1_TRIGGER_FRAME 6u
#define MPA1_TRIGGER_CODE  0x01u
#define MPA2_FRAMES 17u
#define MPA2_DIRS    8u
#define MPA2_RATE  184u
#define MPA2_TRIGGER_FRAME 7u
#define MPA2_TRIGGER_CODE  0x02u

/* Dir-0/frame-0 decode pins (per-frame canvases pinned in the arrays). */
#ifndef PIN_MP_F0
#define PIN_MP_F0 { 0xa5072f68u, 0x7e167e9au, 0x751e805du } /* TR LA RA */
#endif

/* Attack IN PLACE (lane policy): the sprite-over-map anchor (iso cell
 * i=20,j=28 -> surface (800,448)) for EVERY frame — no walk path.      */
#define ATK_X0 800
#define ATK_Y0 448
#define ATK_N  MPA1_FRAMES /* N = frames_per_dir: one full COF cycle      */

/* Whole-surface pins per attack frame (canvas / composite / PPM file). */
#ifndef PIN_R_CANVAS
#define PIN_R_CANVAS                                                               \
    {                                                                              \
        0x74140a1fu, 0xefc68ddau, 0xe29fbf19u, 0x328a92ccu, 0x3c3ed70eu,           \
            0xe3b6dc23u, 0x828b3c26u, 0x973f170fu, 0xbd6dc324u, 0x8ece350du,       \
            0xe37e56d1u, 0xca9837fbu, 0x09be2614u, 0x1cdca9bau, 0xe07c86b4u,       \
            0xa134ce6au, 0x307c08d7u, 0x426cfeaau                                  \
    }
#endif
#ifndef PIN_R_COMP
#define PIN_R_COMP                                                                 \
    {                                                                              \
        0x944784acu, 0x874fae77u, 0x2231726fu, 0x102e5eadu, 0x96e99ac0u,           \
            0xb9a378ddu, 0xd2a43b92u, 0x60851e04u, 0x6d01d0fcu, 0xd55ebd6bu,       \
            0xd5be0327u, 0x45701dfcu, 0xc6ff82c9u, 0x72a87dddu, 0x53949ef9u,       \
            0xcd902e10u, 0x6bc7e362u, 0x424a1e3fu                                  \
    }
#endif
#ifndef PIN_R_PPM
#define PIN_R_PPM                                                                  \
    {                                                                              \
        0x917973bau, 0xbae090d2u, 0x1a841ec6u, 0x3c4f87feu, 0xc35a48f6u,           \
            0x7a756edau, 0x23941b56u, 0x2d51701au, 0x0c0e8ed6u, 0xe9713956u,       \
            0xe60efd1au, 0x98bbd2dau, 0x8c0ee77au, 0x1e7ebf1eu, 0x7eb64b16u,       \
            0xe108c75eu, 0x70eecbaeu, 0x47ece446u                                  \
    }
#endif

static int smoke_real(int argc, char **argv) {
    if (argc < 15) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <floor.dt1> "
                "<fence.dt1> <objects.dt1> <trees.dt1> <MPA1HTH.COF> "
                "<MPA2HTH.COF> <AnimData.d2> <TR.dc6> <LA.dc6> <RA.dc6>\n",
                argv[0]);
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
    printf("attack_mode_triggers: ds1 %s: %zu B, v%d %ux%u walls=%u "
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
    s_full.indices = town;
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = MAP_VIEW_X;
    o.view_y = MAP_VIEW_Y;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s_full, npix, &o, &st);
    printf("attack_mode_triggers: compose %ux%u at view (%d,%d): %ld px, "
           "drawn=%u miss=%u hidden=%u\n", MAP_W_PX, MAP_H_PX, o.view_x,
           o.view_y, n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    CHECK(fnv1a(town, npix) == PIN_MAP_INDEX_FNV);
    printf("attack_mode_triggers: town index fnv1a=%08x (pin a700482d, "
           "cross-lane)\n", fnv1a(town, npix));

    /* ---- the real A1 COF timeline (the frame-selection source) ---- */
    d2r_cof a1;
    memset(&a1, 0, sizeof a1); /* parse frees the prior state            */
    uint8_t *a1_bytes = NULL;
    size_t a1_len = 0;
    rc = d2r_cof_from_file(&a1, argv[9], &a1_bytes, &a1_len);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[9], d2r_cof_errstr(rc));
        return 1;
    }
    printf("attack_mode_triggers: COF %s: %zu B, layers=%u frames_per_dir=%u "
           "dirs=%u ver=%u rate=%u box=(%d,%d,%d,%d)\n", argv[9], a1_len,
           a1.layer_count, a1.frames_per_dir, a1.direction_count,
           a1.version, a1.anim_rate, a1.x_min, a1.x_max, a1.y_min, a1.y_max);
    CHECK(a1_len == 505);
    CHECK(a1.layer_count == 3);
    CHECK(a1.frames_per_dir == MPA1_FRAMES);
    CHECK(a1.direction_count == MPA1_DIRS);
    CHECK(a1.version == 20);
    CHECK(a1.anim_rate == MPA1_RATE);
    CHECK(a1.x_min == -140 && a1.x_max == 136 && a1.y_min == -191 &&
          a1.y_max == 29);
    CHECK(a1.layer[0].component == D2R_COF_LA);
    CHECK(a1.layer[1].component == D2R_COF_RA);
    CHECK(a1.layer[2].component == D2R_COF_TR);
    for (uint32_t i = 0; i < 3; i++) {
        CHECK(a1.layer[i].override_trans_lvl == 0); /* all opaque        */
        CHECK(a1.layer[i].draw_effect == 5);        /* never consulted   */
    }

    /* ---- the real A2 COF: DATA tier only (blend honesty) ---- */
    d2r_cof a2;
    memset(&a2, 0, sizeof a2);
    uint8_t *a2_bytes = NULL;
    size_t a2_len = 0;
    rc = d2r_cof_from_file(&a2, argv[10], &a2_bytes, &a2_len);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[10], d2r_cof_errstr(rc));
        return 1;
    }
    printf("attack_mode_triggers: COF %s: %zu B, layers=%u frames_per_dir=%u "
           "dirs=%u ver=%u rate=%u box=(%d,%d,%d,%d)\n", argv[10], a2_len,
           a2.layer_count, a2.frames_per_dir, a2.direction_count,
           a2.version, a2.anim_rate, a2.x_min, a2.x_max, a2.y_min, a2.y_max);
    CHECK(a2_len == 770);
    CHECK(a2.layer_count == 5);
    CHECK(a2.frames_per_dir == MPA2_FRAMES);
    CHECK(a2.direction_count == MPA2_DIRS);
    CHECK(a2.version == 20);
    CHECK(a2.anim_rate == MPA2_RATE);
    CHECK(a2.x_min == -152 && a2.x_max == 152 && a2.y_min == -208 &&
          a2.y_max == 41);
    CHECK(a2.layer[0].component == D2R_COF_LA);
    CHECK(a2.layer[1].component == D2R_COF_RA);
    CHECK(a2.layer[2].component == D2R_COF_S5);
    CHECK(a2.layer[3].component == D2R_COF_S6);
    CHECK(a2.layer[4].component == D2R_COF_TR);
    /* A2 blend honesty: S5/S6 carry ovr=1/eff=3 (screen); TR/LA/RA are
     * opaque (ovr=0, eff=5 never consulted). A2 is NOT pixel-animated. */
    for (uint32_t i = 0; i < 5; i++) {
        if (i == 2 || i == 3) {
            CHECK(a2.layer[i].override_trans_lvl == 1);
            CHECK(a2.layer[i].draw_effect == 3);
        } else {
            CHECK(a2.layer[i].override_trans_lvl == 0);
            CHECK(a2.layer[i].draw_effect == 5);
        }
    }
    printf("attack_mode_triggers: A2 data-tier only: S5/S6 layers carry "
           "ovr=1/eff=3 (screen blend) — pixel animation skipped rather "
           "than misdrawn (blend tables out of lane scope)\n");

    /* ---- the real AnimData + THE TRIGGER TABLES ---- */
    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    rc = d2r_animdata_from_file(&ad, argv[11]);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[11],
                d2r_animdata_errstr(rc));
        return 1;
    }
    CHECK(d2r_animdata_count(&ad, "MPA1HTH") == 1);
    CHECK(d2r_animdata_count(&ad, "MPA2HTH") == 1);
    CHECK(d2r_animdata_count(&ad, "MPWLHTH") == 1);
    const d2r_animdata_record *r1 = timeline_join(&a1, &ad, "MPA1HTH");
    const d2r_animdata_record *r2 = timeline_join(&a2, &ad, "MPA2HTH");

    trig t1[8], t2[8];
    uint32_t n1 = extract_triggers(r1, t1, 8);
    uint32_t n2 = extract_triggers(r2, t2, 8);
    CHECK(n1 == 1);
    CHECK(t1[0].frame == MPA1_TRIGGER_FRAME);
    CHECK(t1[0].code == MPA1_TRIGGER_CODE);
    CHECK(n2 == 1);
    CHECK(t2[0].frame == MPA2_TRIGGER_FRAME);
    CHECK(t2[0].code == MPA2_TRIGGER_CODE);
    print_trigger_table("MPA1HTH", r1, t1, n1);
    print_trigger_table("MPA2HTH", r2, t2, n2);
    CHECK(D2R_ANIMDATA_FPS(MPA1_RATE) == 18u); /* 192*25/256 = 18.75     */
    CHECK(((uint64_t)256000u * MPA1_FRAMES) % MPA1_RATE == 0);
    CHECK(((uint64_t)256000u * MPA1_FRAMES) / MPA1_RATE == 24000u);
    CHECK(D2R_ANIMDATA_FPS(MPA2_RATE) == 17u); /* 184*25/256 = 17.97     */
    CHECK(((uint64_t)256000u * MPA2_FRAMES) % MPA2_RATE == 32u);

    /* ---- A1 per-direction priority phases (real-table evidence) ---- */
    CHECK(priority_permutation_check(&a1) == 6);
    {
        /* dir-0 phase structure: base [TR,RA,LA], phase [LA,TR,RA] on
         * frames 6-11; the dir-0 onset EQUALS the trigger frame 6 (an
         * observation on real bytes; other dirs differ — printed).     */
        uint8_t row0[3], rowt[3];
        for (uint32_t s = 0; s < 3; s++) {
            row0[s] = (uint8_t)d2r_cof_priority(&a1, 0, 0, s);
            rowt[s] = (uint8_t)d2r_cof_priority(&a1, 0, MPA1_TRIGGER_FRAME, s);
        }
        CHECK(row0[0] == D2R_COF_TR && row0[1] == D2R_COF_RA &&
              row0[2] == D2R_COF_LA);
        CHECK(rowt[0] == D2R_COF_LA && rowt[1] == D2R_COF_TR &&
              rowt[2] == D2R_COF_RA);
        for (uint32_t k = 0; k < MPA1_FRAMES; k++) {
            int in_phase = (k >= 6 && k <= 11);
            int got = d2r_cof_priority(&a1, 0, k, 0) == rowt[0] &&
                      d2r_cof_priority(&a1, 0, k, 1) == rowt[1] &&
                      d2r_cof_priority(&a1, 0, k, 2) == rowt[2];
            CHECK(got == in_phase);
        }
        uint32_t onset = MPA1_FRAMES;
        for (uint32_t k = 0; k < MPA1_FRAMES; k++)
            if (d2r_cof_priority(&a1, 0, k, 0) != row0[0] ||
                d2r_cof_priority(&a1, 0, k, 1) != row0[1] ||
                d2r_cof_priority(&a1, 0, k, 2) != row0[2]) {
                onset = k;
                break;
            }
        CHECK(onset == MPA1_TRIGGER_FRAME);
        printf("attack_mode_triggers A1 dir0: base TR>RA>LA frames 0-5/12-17"
               ", phase LA>TR>RA frames 6-11; phase onset %u == trigger "
               "frame %u (dir-0 observation; other dirs: ", onset,
               MPA1_TRIGGER_FRAME);
        for (uint32_t d = 0; d < MPA1_DIRS; d++) {
            uint8_t dbase[3];
            for (uint32_t s = 0; s < 3; s++)
                dbase[s] = (uint8_t)d2r_cof_priority(&a1, d, 0, s);
            uint32_t on = MPA1_FRAMES, back = MPA1_FRAMES;
            int flipped = 0;
            for (uint32_t k = 0; k < MPA1_FRAMES; k++) {
                int diff = d2r_cof_priority(&a1, d, k, 0) != dbase[0] ||
                           d2r_cof_priority(&a1, d, k, 1) != dbase[1] ||
                           d2r_cof_priority(&a1, d, k, 2) != dbase[2];
                if (diff && !flipped) { on = k; flipped = 1; }
                if (!diff && flipped) { back = k; break; }
            }
            if (flipped)
                printf("d%u %u..%u ", d, on, back - 1);
            else
                printf("d%u none ", d);
        }
        printf(")\n");
    }
    /* A2: constant order within every dir's cycle; 4 distinct overall. */
    {
        uint32_t distinct = 0;
        uint8_t seen[8][5];
        for (uint32_t d = 0; d < MPA2_DIRS; d++) {
            uint8_t row0[5];
            for (uint32_t s = 0; s < 5; s++)
                row0[s] = (uint8_t)d2r_cof_priority(&a2, d, 0, s);
            for (uint32_t k = 0; k < MPA2_FRAMES; k++)
                for (uint32_t s = 0; s < 5; s++)
                    CHECK((uint8_t)d2r_cof_priority(&a2, d, k, s) == row0[s]);
            uint32_t v;
            for (v = 0; v < distinct; v++)
                if (memcmp(seen[v], row0, 5) == 0) break;
            if (v == distinct) {
                memcpy(seen[distinct], row0, 5);
                distinct++;
            }
        }
        CHECK(distinct == 4);
        printf("attack_mode_triggers A2 priority: every dir constant over "
               "its 17-frame cycle; %u distinct per-dir orders; dir0 "
               "TR>LA>RA>S5>S6\n", distinct);
    }

    /* ---- the real A1 attack-mode DC6 components (TR / LA / RA) ---- */
    d2r_dc6 dc6[3];
    memset(dc6, 0, sizeof dc6);
    uint8_t *dc6_bytes[3] = { NULL, NULL, NULL };
    size_t dc6_lens[3] = { 0, 0, 0 };
    const char *dc6_label[3] = { "TR", "LA", "RA" };
    for (uint32_t i = 0; i < 3; i++) {
        rc = d2r_dc6_from_file(&dc6[i], argv[12 + i], &dc6_bytes[i],
                               &dc6_lens[i]);
        if (rc != D2R_DC6_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[12 + i],
                    d2r_dc6_errstr(rc));
            return 1;
        }
        CHECK(dc6[i].directions == MPA1_DIRS); /* == COF dirs (8-dir token)*/
        CHECK(dc6[i].frames_per_direction == MPA1_FRAMES);
        CHECK(dc6[i].frames_per_direction == a1.frames_per_dir);
        printf("attack_mode_triggers: dc6 %s %s: %zu B, %u dirs x %u frames "
               "(dirs match the COF 1:1)\n", dc6_label[i], argv[12 + i],
               dc6_lens[i], dc6[i].directions,
               dc6[i].frames_per_direction);
    }
    /* per-frame decode table with REAL size/offset variance            */
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t distinct = 0;
        for (uint32_t k = 0; k < MPA1_FRAMES; k++) {
            const d2r_dc6_frame *f =
                &dc6[i].frames[0 * dc6[i].frames_per_direction + k];
            uint32_t dup = 0;
            for (uint32_t j = 0; j < k; j++) {
                const d2r_dc6_frame *g =
                    &dc6[i].frames[0 * dc6[i].frames_per_direction + j];
                if (f->width == g->width && f->height == g->height &&
                    f->offset_x == g->offset_x &&
                    f->offset_y == g->offset_y)
                    dup++;
            }
            if (!dup) distinct++;
            printf("attack_mode_triggers decode %s frame %2u: %ux%u at "
                   "(%d,%d)\n", dc6_label[i], k, f->width, f->height,
                   f->offset_x, f->offset_y);
        }
        CHECK(distinct == MPA1_FRAMES); /* every frame distinct            */
    }
    /* dir-0/frame-0 decode pins (per-frame attack canvases pinned below)*/
    {
        static const uint32_t pin_f0[3] = PIN_MP_F0;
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
        static lframe hdrs[ATK_N * 3];
        for (uint32_t k = 0; k < ATK_N; k++)
            for (uint32_t i = 0; i < 3; i++) {
                const d2r_dc6_frame *f =
                    &dc6[i].frames[0 * dc6[i].frames_per_direction + k];
                hdrs[k * 3 + i] = (lframe){ f->width, f->height,
                                            f->offset_x, f->offset_y,
                                            NULL };
            }
        union_box(hdrs, 3, ATK_N, &bfull);
    }
    CHECK(bfull.x0 == -140 && bfull.y0 == -178);
    CHECK(bfull.w == 254 && bfull.h == 239);
    printf("attack_mode_triggers: attack: token MP mode A1 HTH, dir 0 (of "
           "%u; the only direction implemented), N=%u frames (= "
           "frames_per_dir, one full COF cycle), union canvas %ux%u at "
           "(%d,%d)\n", MPA1_DIRS, ATK_N, bfull.w, bfull.h, bfull.x0,
           bfull.y0);
    printf("attack_mode_triggers: placement (lane policy): attack IN PLACE "
           "at (%d,%d) for every frame — no walk path\n", ATK_X0, ATK_Y0);
    CHECK(ATK_X0 + bfull.x0 >= 0 && ATK_Y0 + bfull.y0 >= 0);
    CHECK((uint32_t)(ATK_X0 + bfull.x0) + bfull.w <= MAP_W_PX);
    CHECK((uint32_t)(ATK_Y0 + bfull.y0) + bfull.h <= MAP_H_PX);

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

    static const uint32_t pin_r_canvas[ATK_N] = PIN_R_CANVAS;
    static const uint32_t pin_r_comp[ATK_N] = PIN_R_COMP;
    static const uint32_t pin_r_ppm[ATK_N] = PIN_R_PPM;

    /* the two dir-0 phase rows, as LAYER indexes for the counterfactual */
    uint8_t base_order[3], phase_order[3];
    for (uint32_t s = 0; s < 3; s++) {
        base_order[s] = (uint8_t)comp_to_layer[d2r_cof_priority(&a1, 0, 0, s)];
        phase_order[s] =
            (uint8_t)comp_to_layer[d2r_cof_priority(&a1, 0,
                                                    MPA1_TRIGGER_FRAME, s)];
    }

    uint32_t probes_total = 0;
    uint32_t order_sensitive_frames = 0;
    int bad = 0;
    for (uint32_t k = 0; k < ATK_N; k++) {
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
            int c = d2r_cof_priority(&a1, 0, k, s);
            CHECK(c >= 0 && comp_to_layer[c] >= 0);
            order[s] = (uint8_t)comp_to_layer[c];
        }
        compose_unit_canvas(&canvas, &bfull, fr, 3, order);

        /* independent oracle over the same frame slice                 */
        uint8_t *oracle = (uint8_t *)malloc(canvas.bytes);
        CHECK(oracle);
        oracle_unit_canvas(oracle, canvas.bytes, &bfull, fr, 3, order);
        CHECK(memcmp(canvas.buf, oracle, canvas.bytes) == 0);

        /* counterfactual: the other phase row — measures whether the
         * per-frame priority table is order-sensitive for THIS frame.
         * Poses without TR/LA/RA overlap are pixel-identical under both
         * rows (printed honestly); the cycle-level assert below proves
         * the table is non-vacuous, and the trigger frame is cited.    */
        {
            const uint8_t *other =
                (k >= 6 && k <= 11) ? base_order : phase_order;
            uint8_t *counter = (uint8_t *)malloc(canvas.bytes);
            CHECK(counter);
            oracle_unit_canvas(counter, canvas.bytes, &bfull, fr, 3, other);
            uint32_t diffs = 0;
            int32_t dx0 = -1, dy0 = -1;
            uint8_t dv_real = 0, dv_counter = 0;
            for (uint32_t y = 0; y < bfull.h; y++)
                for (uint32_t x = 0; x < bfull.w; x++) {
                    uint8_t a = canvas.buf[(size_t)y * bfull.w + x];
                    uint8_t b2 = counter[(size_t)y * bfull.w + x];
                    if (a != b2) {
                        if (!diffs) {
                            dx0 = (int32_t)x;
                            dy0 = (int32_t)y;
                            dv_real = a;
                            dv_counter = b2;
                        }
                        diffs++;
                    }
                }
            if (diffs) {
                CHECK(dv_real == topmost_at(&bfull, fr, 3, order,
                                            (uint32_t)dx0, (uint32_t)dy0));
                CHECK(dv_counter == topmost_at(&bfull, fr, 3, other,
                                               (uint32_t)dx0,
                                               (uint32_t)dy0));
            }
            printf("attack_mode_triggers frame %2u vs other phase row: %u "
                   "px differ", k, diffs);
            if (diffs)
                printf(" (e.g. canvas(%d,%d) real -> %02x, other -> %02x)",
                       dx0, dy0, dv_real, dv_counter);
            printf("\n");
            if (k == MPA1_TRIGGER_FRAME) {
                CHECK(diffs >= 1); /* the cited winner flip exists       */
                printf("attack_mode_triggers trigger frame %u: real order "
                       "%s>%s>%s vs base %s>%s>%s — %u px provably flip\n",
                       k, lname(order[0]), lname(order[1]), lname(order[2]),
                       lname(base_order[0]), lname(base_order[1]),
                       lname(base_order[2]), diffs);
            }
            order_sensitive_frames += diffs ? 1u : 0u;
            free(counter);
        }
        free(oracle);

        /* composite + sequential town+canvas recompose, full memcmp    */
        int32_t ax = ATK_X0, ay = ATK_Y0; /* IN PLACE, every frame       */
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
        snprintf(path, sizeof path, "%s/attack_a1_%02u.ppm", outdir,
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
        printf("attack_mode_triggers: frame %2u: anchor (%4d,%4d) canvas "
               "fnv1a=%08x composite fnv1a=%08x ppm fnv1a=%08x probes=%u\n",
               (unsigned)k, ax, ay, canvas_fnv, comp_fnv, pfnv, probes);

        for (uint32_t i = 0; i < 3; i++) free(lpx[i]);
    }
    CHECK(probes_total == ATK_N * 9);
    CHECK(order_sensitive_frames >= 1); /* table non-vacuous somewhere   */
    printf("attack_mode_triggers: %u frames, %u probe pixels (>= 8/frame), "
           "each frame vs sequential town+canvas recompose (full memcmp "
           "+ probes); %u of %u frames are order-sensitive under the two "
           "COF phase rows (per-frame table consumption proven in real "
           "pixels)\n", (unsigned)ATK_N, probes_total,
           order_sensitive_frames, (unsigned)ATK_N);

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
    d2r_cof_free(&a1);
    d2r_cof_free(&a2);
    free(a1_bytes);
    free(a2_bytes);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("attack_mode_triggers smoke: %s\n", bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    /* authored tier writes its PPMs to a per-run dir (fleet rule 6).   */
    if (mkdir("build/glm2-attack-mode-triggers", 0755) != 0 &&
        errno != EEXIST) {
        fprintf(stderr, "mkdir build/glm2-attack-mode-triggers: %s\n",
                strerror(errno));
        return 2;
    }
    char dir[256];
    snprintf(dir, sizeof dir, "build/glm2-attack-mode-triggers/authored-%ld",
             (long)getpid());
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", dir, strerror(errno));
        return 2;
    }
    test_authored(dir);
    printf("attack_mode_triggers: PASS (%d checks)\n", g_checks);
    return 0;
}
