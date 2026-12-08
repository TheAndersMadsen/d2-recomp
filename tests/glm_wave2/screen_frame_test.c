/* screen_frame_test.c — real 800x600 screen-frame crop + RE-derived
 * bottom-bar layout over the LANDED postcard pipeline (wave 44 bench
 * #18, glm2-screen-frame).
 *
 * Wave-44 lane-test convention (tests/glm_wave2/, NOT the `make
 * runtime` wildcard). Build & run directly (11-module link set):
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/screen_frame_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/tbl.c runtime/src/font_tbl.c runtime/src/dc6.c \
 *     runtime/src/font_raster.c
 *   ./out [authored-outdir]
 *
 * REAL tier (opt-in; SKIPs when the READ-ONLY staging is absent; PPMs
 * under build/ only — never any Blizzard bytes in git):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPLA...DC6> <MPRA...DC6> <MPTR...DC6> \
 *        <menupanel.DC6> <ctrlpnl7.DC6> <ENG/string.tbl> <font-root> \
 *        <800CtrlPnl7.DC6> <hlthmana.DC6> <overlap.DC6>
 *
 *   <font-root> holds font16.tbl / font16.DC6 directly.
 *
 * PART 1 — VIEW CROP (the 800x600 game viewport):
 *
 *   The postcard pipeline (docs/fleet/TOWN_POSTCARD.md; painter order
 *   map -> shade -> sprite -> text -> panels) builds the verified
 *   1616x968 frame at view (-672,-64). The game screen is an 800x600
 *   WINDOW of that plane; per the map_compose view-window convention a
 *   window at full-frame (x0,y0) recomposes with view (-672+x0,
 *   -64+y0). This lane pins TWO window variants (LANE POLICY — the
 *   in-game camera position is not recoverable from the preset bytes):
 *
 *     A "centered"    (408,184)  — centered in the preset window
 *     B "bottom band" (0,368)    — flush bottom-left, panel-adjacent
 *
 *   and proves, for EVERY stage k in {map, shade, sprite, text,
 *   occlusion, panels}:
 *
 *       crop(full_stage_k, win) == windowed_compose(stage_k)
 *
 *   per-pixel (memcmp), i.e. the whole 5-layer stack satisfies the
 *   sub-region == full-then-crop contract on REAL bytes — including
 *   text/panel/sprite clipping at the window edges. Crop FNVs + RGB +
 *   PPM files are pinned; probes are read back from the PPM.
 *
 * PART 2 — UI LAYOUT RE (1.14d Game.exe, data-verification scope):
 *
 *   Recovered with HIGH confidence (docs/fleet/SCREEN_FRAME.md has the
 *   full table; function addresses cited there):
 *
 *   - FUN_0044ba20: screen mode 2 sets DAT_0071146c=800,
 *     DAT_00711470=600 (the W/H globals every panel function reads).
 *   - FUN_004983d0 (mode==2 branch): bottom bar = image
 *     "Panel\800CtrlPnl7" drawn as 6 cells at
 *     x in {0, W/2-235, W/2-107, W/2+21, W/2+149, W-117},
 *     y in {H-ESI, H, H, H, H, H-ESI}  (bottom-left anchors).
 *   - FUN_00496f80 / FUN_00497110: health/mana orb fill (image
 *     "Panel\Hlthmana" frames 0/1, 80x80) bottom-anchored at
 *     (0x1d, H-0xd) / (W-0x6f, H-0xd); "Panel\overlap" glass frames
 *     0/1 (82x88) at (0x1c, H-5) / (W-0x6e, H-9). Fill height cap
 *     0x50 == the art height.
 *   - The real 800CtrlPnl7.DC6 frame sizes (117x104, 128x55, 128x55,
 *     128x55, 86x55, 117x104) tile the anchors EXACTLY:
 *     117+48+128+128+86+48+117 == 800, endcaps bottom-flush at
 *     H-104 — mutual confirmation of the piece table and of the
 *     bottom-left anchor (80x80 orb art at y=587 fits the screen
 *     only drawn upward).
 *   - Game draw order (FUN_00499450): bar pieces, then orb fills,
 *     then glass — reproduced here on the crop.
 *
 *   This test places the REAL 800CtrlPnl7/hlthmana/overlap art at
 *   those RE-derived coordinates on the 800x600 crop and verifies the
 *   composite per-pixel (bar covers only its rects; the 48px gaps at
 *   x [117,165) and [635,683) keep the world pixels; PPM probes).
 *
 * Honesty: pixel truth is intra-pipeline (crop == windowed recompose
 * of the sibling-pinned stages, PPM round-trips, probe read-backs)
 * plus cross-lane pin interlocks. The window placement and the ESI=0
 * endcap shift are LANE POLICY/reasoned defaults, documented in
 * SCREEN_FRAME.md — NOT binary-side camera claims. Rerun-stable x2,
 * gcc == clang.
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"
#include "d2r/tbl.h"
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/font_raster.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (CHECK + FNV + PPM, sibling convention)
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

static void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (p == NULL) {
        fprintf(stderr, "out of memory (%zu x %zu)\n", n, sz);
        exit(1);
    }
    return p;
}

static uint8_t *slurp(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (f == NULL) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (uint8_t *)xcalloc((size_t)sz + 1u, 1);
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    if (out_len) *out_len = (size_t)sz;
    return buf;
}

/* FNV-1a 32-bit (surface/file evidence hash, sibling convention). */
static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

/* FNV-1a 64-bit chained fold (FONT_REAL_PAIR convention). */
static uint64_t fnv1a64_fold(uint64_t h, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

/* Pin discovery/enforcement (pl2_shade_blit convention). */
static void check_pin(uint32_t fnv, uint32_t pin, const char *name) {
    if (pin == 0u) {
        printf("  pin-discovery %s = %08x\n", name, fnv);
        return;
    }
    CHECK(fnv == pin);
}

static int write_ppm(const char *path, const uint8_t *rgb3, uint32_t w,
                     uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    if (hl < 0 || fprintf(f, "%s", hdr) != hl) {
        fclose(f);
        return -1;
    }
    uint32_t fnv = 2166136261u;
    for (int i = 0; i < hl; i++) {
        fnv ^= (uint8_t)hdr[i];
        fnv *= 16777619u;
    }
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = rgb3 + (size_t)y * w * 3u;
        if (fwrite(row, 1, (size_t)w * 3u, f) != (size_t)w * 3u) {
            fclose(f);
            return -1;
        }
        for (size_t i = 0; i < (size_t)w * 3u; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

static uint8_t *rgb32_to_rgb3(const uint32_t *rgb32, size_t npix) {
    uint8_t *p = (uint8_t *)malloc(npix * 3u);
    CHECK(p != NULL);
    for (size_t i = 0; i < npix; i++) {
        p[i * 3u + 0] = d2r_rgba_r(rgb32[i]);
        p[i * 3u + 1] = d2r_rgba_g(rgb32[i]);
        p[i * 3u + 2] = d2r_rgba_b(rgb32[i]);
    }
    return p;
}

/* Read a P6 PPM back to interleaved RGB (NULL on any mismatch). */
static uint8_t *read_ppm_rgb3(const char *path, uint32_t *w, uint32_t *h) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char line[64];
    if (!fgets(line, sizeof line, f) || strcmp(line, "P6\n") != 0) {
        fclose(f);
        return NULL;
    }
    if (!fgets(line, sizeof line, f)) { fclose(f); return NULL; }
    unsigned pw = 0, ph = 0;
    if (sscanf(line, "%u %u", &pw, &ph) != 2) { fclose(f); return NULL; }
    *w = pw;
    *h = ph;
    if (!fgets(line, sizeof line, f) || strcmp(line, "255\n") != 0) {
        fclose(f);
        return NULL;
    }
    size_t npix = (size_t)*w * *h;
    uint8_t *payload = (uint8_t *)malloc(npix * 3u);
    if (!payload || fread(payload, 1, npix * 3u, f) != npix * 3u) {
        free(payload);
        fclose(f);
        return NULL;
    }
    fclose(f);
    return payload;
}

/* Pointwise PL2 light LUT (postcard convention). */
static long shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                              const uint8_t *lut) {
    for (size_t i = 0; i < n; i++) dst[i] = lut[src[i]];
    return (long)n;
}

/* Materialize the crop of a full-frame buffer into dst (row memcpy). */
static void crop_window(const uint8_t *full, uint32_t full_w, uint32_t x0,
                        uint32_t y0, uint8_t *dst, uint32_t w, uint32_t h) {
    for (uint32_t r = 0; r < h; r++)
        memcpy(dst + (size_t)r * w, full + (size_t)(y0 + r) * full_w + x0,
               w);
}

/* ------------------------------------------------------------------ *
 * The crop windows + RE-derived layout constants
 * ------------------------------------------------------------------ */

#define FULL_W 1616u
#define FULL_H 968u
#define TOWN_VIEW_X (-672)
#define TOWN_VIEW_Y (-64)

typedef struct { uint32_t x0, y0; const char *name; } window_spec;

/* LANE POLICY windows (documented in SCREEN_FRAME.md). */
static const window_spec k_windows[2] = {
    { 408u, 184u, "centered" },
    { 0u,   368u, "bottom-band" },
};
#define NWINDOWS 2
#define CROP_W 800u
#define CROP_H 600u

/* RE: FUN_004983d0 mode==2 bottom-bar pieces (800CtrlPnl7 cells).
 * x from the disassembly constants; y_bottom = the drawn anchor
 * (H - ESI for the endcaps with ESI pinned 0, H for the strip);
 * sizes measured from the real 800CtrlPnl7.DC6 frame table. */
static const struct {
    int frame, w, h, x, y_bottom;
} k_bar_pieces[6] = {
    { 0, 117, 104,   0, 600 }, /* x=0,         y=H-ESI (endcap L)  */
    { 1, 128,  55, 165, 600 }, /* x=W/2-0xeb,  y=H                 */
    { 2, 128,  55, 293, 600 }, /* x=W/2-0x6b,  y=H                 */
    { 3, 128,  55, 421, 600 }, /* x=W/2+0x15,  y=H                 */
    { 4,  86,  55, 549, 600 }, /* x=W/2+0x95,  y=H                 */
    { 5, 117, 104, 683, 600 }, /* x=W-0x75,    y=H-ESI (endcap R)  */
};

/* RE: FUN_00496f80 (health) / FUN_00497110 (mana). Bottom-left
 * anchors: fill (0x1d, H-0xd) / (W-0x6f, H-0xd) with the 0x50-tall
 * Hlthmana frames 0/1; overlap glass (0x1c, H-5) / (W-0x6e, H-9). */
#define ORB_SIZE 80
#define GLASS_W 82
#define GLASS_H 88
#define FILL_H_CAP 0x50 /* FUN_00496f80: fill rows scale hp*0x50/max    */
static const struct { int x, y_bottom; } k_orb_fill[2] = {
    { 29, 587 },  /* 0x1d,   H-0xd (health, Hlthmana f0) */
    { 689, 587 }, /* W-0x6f, H-0xd (mana,   Hlthmana f1) */
};
static const struct { int x, y_bottom, frame; } k_orb_glass[2] = {
    { 28, 595, 0 },  /* 0x1c,   H-5 (overlap f0) */
    { 690, 591, 1 }, /* W-0x6e, H-9 (overlap f1) */
};

/* The two 48px gaps the pieces leave open (world stays visible). */
static const struct { int x0, x1; } k_bar_gaps[2] = { { 117, 165 },
                                                      { 635, 683 } };

typedef struct {
    d2r_surface pieces[6];
    d2r_surface fill[2];
    d2r_surface glass[2];
} bar_art;

/* One RE bar draw (game order: pieces, fills, glass — FUN_00499450's
 * call order FUN_004983d0 -> FUN_00496f80 -> FUN_00497110). All
 * blits are skip-0; anchors are bottom-left, converted to the
 * raster_blit top-left here. */
static void draw_screen_bar(d2r_surface *dst, const bar_art *art) {
    for (size_t i = 0; i < 6; i++) {
        const int w = k_bar_pieces[i].w, h = k_bar_pieces[i].h;
        CHECK(d2r_raster_blit(dst, (size_t)CROP_W * CROP_H,
                              k_bar_pieces[i].x,
                              k_bar_pieces[i].y_bottom - h, &art->pieces[i],
                              (size_t)w * h,
                              &(d2r_raster_rect){ 0, 0, w, h },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
    }
    for (size_t i = 0; i < 2; i++) {
        CHECK(d2r_raster_blit(dst, (size_t)CROP_W * CROP_H,
                              k_orb_fill[i].x,
                              k_orb_fill[i].y_bottom - ORB_SIZE,
                              &art->fill[i], ORB_SIZE * ORB_SIZE,
                              &(d2r_raster_rect){ 0, 0, ORB_SIZE, ORB_SIZE },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
    }
    for (size_t i = 0; i < 2; i++) {
        CHECK(d2r_raster_blit(dst, (size_t)CROP_W * CROP_H,
                              k_orb_glass[i].x,
                              k_orb_glass[i].y_bottom - GLASS_H,
                              &art->glass[i], GLASS_W * GLASS_H,
                              &(d2r_raster_rect){ 0, 0, GLASS_W, GLASS_H },
                              &(d2r_raster_blit_options){ 0, 1, 0 }) ==
              D2R_RASTER_OK);
    }
}

/* Is (x,y) inside any RE bar/orb rect? (diff-containment check) */
static int in_bar_rects(int x, int y) {
    for (size_t i = 0; i < 6; i++)
        if (x >= k_bar_pieces[i].x &&
            x < k_bar_pieces[i].x + k_bar_pieces[i].w &&
            y >= k_bar_pieces[i].y_bottom - k_bar_pieces[i].h &&
            y < k_bar_pieces[i].y_bottom)
            return 1;
    for (size_t i = 0; i < 2; i++)
        if (x >= k_orb_glass[i].x && x < k_orb_glass[i].x + GLASS_W &&
            y >= k_orb_glass[i].y_bottom - GLASS_H &&
            y < k_orb_glass[i].y_bottom)
            return 1;
    return 0;
}

/* ------------------------------------------------------------------ *
 * Authored tier — crop math, shifted blits, RE rects, PPM round-trip
 * ------------------------------------------------------------------ */

static uint32_t lcg_state = 0x5ceedu;
static uint8_t lcg(void) {
    lcg_state = lcg_state * 1103515245u + 12345u;
    return (uint8_t)(lcg_state >> 16);
}

static void test_authored(const char *outdir) {
    printf("screen_frame authored tier\n");

    /* -- crop helper vs hand-indexed bytes -------------------------- */
    {
        uint8_t full[20];
        for (size_t i = 0; i < 20; i++) full[i] = (uint8_t)i;
        uint8_t crop[6];
        crop_window(full, 5u, 1u, 1u, crop, 3u, 2u); /* 3x2 out of 5x4 */
        const uint8_t want[6] = { 6, 7, 8, 11, 12, 13 };
        CHECK(memcmp(crop, want, 6) == 0);
    }

    /* -- shifted raster_blit == blit-full-then-crop ----------------- */
    {
        const uint32_t FW = 40u, FH = 30u;
        uint8_t *base = (uint8_t *)xcalloc(FW * FH, 1);
        uint8_t *full = (uint8_t *)xcalloc(FW * FH, 1);
        uint8_t *win = (uint8_t *)xcalloc(17u * 13u, 1);
        uint8_t *crop = (uint8_t *)xcalloc(17u * 13u, 1);
        uint8_t *spr = (uint8_t *)xcalloc(9u * 7u, 1);
        for (size_t i = 0; i < FW * FH; i++) base[i] = (uint8_t)(lcg() | 1u);
        for (size_t i = 0; i < 9u * 7u; i++) spr[i] = (uint8_t)(lcg() & ~1u);
        d2r_surface fs = { FW, FH, FW, full };
        d2r_surface ws = { 17u, 13u, 17u, win };
        d2r_surface ss = { 9u, 7u, 9u, spr };
        const d2r_raster_blit_options o = { 0, 1, 0 };
        /* cases: fully-in, left-clip, top/right-clip, corner, offscreen */
        const struct { int32_t fx, fy; } cases[] = {
            { 10, 5 }, { 0, 8 }, { 33, 2 }, { 36, 25 }, { 100, 100 },
        };
        for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
            const uint32_t x0 = 11u, y0 = 9u; /* window origin         */
            /* production full-plane path: background + sprite       */
            memcpy(full, base, FW * FH);
            CHECK(d2r_raster_blit(&fs, FW * FH, cases[c].fx, cases[c].fy,
                                  &ss, 9u * 7u,
                                  &(d2r_raster_rect){ 0, 0, 9, 7 },
                                  &o) == D2R_RASTER_OK);
            crop_window(full, FW, x0, y0, crop, 17u, 13u);
            /* windowed path: background crop + shifted sprite       */
            crop_window(base, FW, x0, y0, win, 17u, 13u);
            CHECK(d2r_raster_blit(&ws, 17u * 13u,
                                  cases[c].fx - (int32_t)x0,
                                  cases[c].fy - (int32_t)y0, &ss, 9u * 7u,
                                  &(d2r_raster_rect){ 0, 0, 9, 7 },
                                  &o) == D2R_RASTER_OK);
            CHECK(memcmp(crop, win, 17u * 13u) == 0);
        }
        free(base);
        free(full);
        free(win);
        free(crop);
        free(spr);
        printf("  authored: shifted-blit == full-then-crop over 5 clip "
               "cases OK\n");
    }

    /* -- RE rect table: exact values + tiling ----------------------- */
    {
        const int wpx[6] = { 0, 165, 293, 421, 549, 683 };
        for (size_t i = 0; i < 6; i++) {
            CHECK(k_bar_pieces[i].x == wpx[i]);
            CHECK(k_bar_pieces[i].y_bottom - k_bar_pieces[i].h ==
                  (i == 0 || i == 5 ? 496 : 545));
        }
        CHECK(k_bar_pieces[5].x + k_bar_pieces[5].w == 800); /* flush  */
        CHECK(117 + 48 + 128 + 128 + 128 + 86 + 48 + 117 == 800);
        CHECK(k_bar_gaps[0].x0 == 117 && k_bar_gaps[0].x1 == 165);
        CHECK(k_bar_gaps[1].x0 == 635 && k_bar_gaps[1].x1 == 683);
        /* orb rects: fill inside its endcap, inside the glass; the
         * fill height cap equals the art height                    */
        CHECK(FILL_H_CAP == ORB_SIZE);
        for (size_t i = 0; i < 2; i++) {
            CHECK(k_orb_fill[i].y_bottom - ORB_SIZE == 507);
            CHECK(k_orb_fill[i].x >= (i == 0 ? 0 : 683));
            CHECK(k_orb_fill[i].x + ORB_SIZE <= (i == 0 ? 117 : 800));
            CHECK(k_orb_glass[i].y_bottom - GLASS_H >= 496);
            CHECK(k_orb_glass[i].y_bottom <= 600);
            CHECK(in_bar_rects(k_orb_fill[i].x, 507));
            CHECK(in_bar_rects(k_orb_glass[i].x + GLASS_W - 1,
                               k_orb_glass[i].y_bottom - 1));
        }
        CHECK(in_bar_rects(100, 550) && in_bar_rects(200, 550));
        CHECK(in_bar_rects(700, 550) && in_bar_rects(0, 496));
        /* the gap columns carry no bar rect at any bar row          */
        for (size_t g = 0; g < 2; g++)
            for (int y = 496; y < 600; y++) {
                CHECK(!in_bar_rects(k_bar_gaps[g].x0 + 7, y));
                CHECK(!in_bar_rects(k_bar_gaps[g].x1 - 7, y));
            }
        printf("  authored: RE rect table + tiling + orb containment "
               "OK\n");
    }

    /* -- synthetic bar draw: regions, gaps, hand recomposition ------ */
    {
        uint8_t *dstbuf = (uint8_t *)xcalloc(CROP_W * CROP_H, 1);
        uint8_t *ref = (uint8_t *)xcalloc(CROP_W * CROP_H, 1);
        memset(dstbuf, 0x2A, CROP_W * CROP_H);
        memset(ref, 0x2A, CROP_W * CROP_H);
        d2r_surface dsts = { CROP_W, CROP_H, CROP_W, dstbuf };
        bar_art art;
        memset(&art, 0, sizeof art);
        uint8_t *base = (uint8_t *)xcalloc(6u * 128u * 104u, 1);
        uint8_t *fillc = (uint8_t *)xcalloc(2u * ORB_SIZE * ORB_SIZE, 1);
        uint8_t *glassc = (uint8_t *)xcalloc(2u * GLASS_W * GLASS_H, 1);
        uint8_t *cur = base;
        for (size_t i = 0; i < 6; i++) {
            const int w = k_bar_pieces[i].w, h = k_bar_pieces[i].h;
            art.pieces[i].w = w;
            art.pieces[i].h = h;
            art.pieces[i].pitch = w;
            art.pieces[i].indices = cur;
            cur += (size_t)w * h;
            for (size_t p = 0; p < (size_t)w * h; p++)
                art.pieces[i].indices[p] =
                    (uint8_t)((p % 97u) == 13u ? 0 : 0xA0 + i);
            /* hand recomposition (own loops, no production blitter)  */
            for (int r = 0; r < h; r++)
                for (int c = 0; c < w; c++) {
                    uint8_t px = art.pieces[i].indices[(size_t)r * w + c];
                    if (!px) continue;
                    ref[(size_t)(k_bar_pieces[i].y_bottom - h + r) *
                            CROP_W +
                        (k_bar_pieces[i].x + c)] = px;
                }
        }
        for (size_t i = 0; i < 2; i++) {
            art.fill[i].w = ORB_SIZE;
            art.fill[i].h = ORB_SIZE;
            art.fill[i].pitch = ORB_SIZE;
            art.fill[i].indices = fillc + i * ORB_SIZE * ORB_SIZE;
            for (size_t p = 0; p < ORB_SIZE * ORB_SIZE; p++)
                art.fill[i].indices[p] =
                    (uint8_t)((p % 31u) == 7u ? 0 : 0xC0 + i);
            art.glass[i].w = GLASS_W;
            art.glass[i].h = GLASS_H;
            art.glass[i].pitch = GLASS_W;
            art.glass[i].indices = glassc + i * GLASS_W * GLASS_H;
            for (size_t p = 0; p < GLASS_W * GLASS_H; p++)
                art.glass[i].indices[p] =
                    (uint8_t)((p % 29u) == 3u ? 0 : 0xD0 + i);
        }
        for (size_t i = 0; i < 2; i++) {
            for (int r = 0; r < ORB_SIZE; r++)
                for (int c = 0; c < ORB_SIZE; c++) {
                    uint8_t px =
                        art.fill[i].indices[(size_t)r * ORB_SIZE + c];
                    if (!px) continue;
                    ref[(size_t)(k_orb_fill[i].y_bottom - ORB_SIZE + r) *
                            CROP_W +
                        (k_orb_fill[i].x + c)] = px;
                }
            for (int r = 0; r < GLASS_H; r++)
                for (int c = 0; c < GLASS_W; c++) {
                    uint8_t px =
                        art.glass[i].indices[(size_t)r * GLASS_W + c];
                    if (!px) continue;
                    ref[(size_t)(k_orb_glass[i].y_bottom - GLASS_H + r) *
                            CROP_W +
                        (k_orb_glass[i].x + c)] = px;
                }
        }
        draw_screen_bar(&dsts, &art);
        CHECK(memcmp(dstbuf, ref, CROP_W * CROP_H) == 0);
        /* the gaps carry only the background                        */
        for (size_t g = 0; g < 2; g++)
            for (int y = 496; y < 600; y++)
                for (int x = k_bar_gaps[g].x0; x < k_bar_gaps[g].x1; x++)
                    CHECK(dstbuf[(size_t)y * CROP_W + x] == 0x2A);
        free(base);
        free(fillc);
        free(glassc);
        free(dstbuf);
        free(ref);
        printf("  authored: synthetic RE-bar draw == hand recomposition, "
               "gaps clean OK\n");
    }

    /* -- PPM round-trip + probe read-back --------------------------- */
    {
        uint8_t rgb3[64 * 3];
        for (size_t i = 0; i < 64; i++) {
            rgb3[i * 3u + 0] = (uint8_t)(i * 7u);
            rgb3[i * 3u + 1] = (uint8_t)(i * 3u);
            rgb3[i * 3u + 2] = (uint8_t)(i * 11u);
        }
        char path[512];
        uint32_t pf = 0;
        CHECK(snprintf(path, sizeof path, "%s/authored_probe.ppm",
                       outdir) < (int)sizeof path);
        CHECK(write_ppm(path, rgb3, 64, 1, &pf) == 0);
        uint32_t w = 0, h = 0;
        uint8_t *back = read_ppm_rgb3(path, &w, &h);
        CHECK(back != NULL && w == 64 && h == 1);
        CHECK(memcmp(back, rgb3, 64u * 3u) == 0);
        for (size_t i = 0; i < 64; i += 8) /* probe read-back          */
            CHECK(back[i * 3u] == rgb3[i * 3u] &&
                  back[i * 3u + 1u] == rgb3[i * 3u + 1u] &&
                  back[i * 3u + 2u] == rgb3[i * 3u + 2u]);
        free(back);
        /* the streaming file FNV equals a whole-file FNV            */
        size_t whole_len = 0;
        uint8_t *whole = slurp(path, &whole_len);
        CHECK(whole != NULL);
        CHECK(pf == fnv1a(whole, whole_len));
        free(whole);
        printf("  authored: PPM round-trip + probes OK\n");
    }

    printf("screen_frame authored tier: %d checks OK\n", g_checks);
}

/* ------------------------------------------------------------------ *
 * REAL tier — the postcard pipeline, crop windows, RE bar
 * ================================================================== */

/* Cross-lane enforced pins (sibling lanes; facts, not claims). */
#define PIN_TOWN_INDEX 0xa700482du /* map-compose/town-palette/pl2      */
#define PIN_SHADE_L12  0x0f2b379au /* PL2_SHADE_BLIT L12 shaded town    */
#define PIN_MP_LA      0x620c57d4u /* sprite-over-map decode pins       */
#define PIN_MP_RA      0x751e805du
#define PIN_MP_TR      0xe5d297ffu
#define PIN_UNIT       0x0ffbc399u /* 151x227 unit canvas               */
#define PIN_MENU_DEC   0x82c5ff85u /* menupanel f0 decode (ui lane)     */
#define PIN_CTRL_DEC   0xb369fdbcu /* d2data ctrlpnl7 f0 (ui lane)      */
#define PIN_TBL_COUNT  5391u
#define PIN_FONT16_FRAMES "6bf39c0a0a9010ff" /* FONT_REAL_PAIR FNV-1a-64 */

#define PIN_PC_S2      0x512ae3c8u /* shaded town + unit (postcard)     */
#define PIN_PC_S3      0x4e298781u /* + 4 real strings                  */
#define PIN_PC_S4      0xbb7d78d1u /* + occlusion string                */
#define PIN_PC_S5      0x1833b91bu /* + panels: THE postcard frame      */
#define PIN_PC_RGB     0xf9b5bd55u /* postcard RGB (ACT1 pal.dat)       */

/* This lane's pins (discovered run-001 gcc; enforced every later run;
 * gcc == clang, rerun-stable). */
#define PIN_CROP_A       0xcefac3e9u /* centered-window crop of THE frame */
#define PIN_CROP_A_RGB   0x16d446fdu
#define PIN_CROP_A_PPM   0x895bb0b1u
#define PIN_CROP_B       0x16bc098au /* bottom-band-window crop of THE    */
#define PIN_CROP_B_RGB   0x59ae5c91u
#define PIN_CROP_B_PPM   0xf445624du
#define PIN_BAR_DECODE   0xbda72686u /* 800CtrlPnl7 6-piece decode chain  */
#define PIN_HM_DECODE    0x9f5c8c69u /* hlthmana 2x80x80 fill chain       */
#define PIN_OV_DECODE    0x8ee2d86eu /* overlap 2x82x88 glass chain       */
#define PIN_BAR_LAYER    0x32b96ea4u /* RE bar+orbs over flat 0x2A        */
#define PIN_SCREEN_A     0xf40a6226u /* crop A + RE bar (index)           */
#define PIN_SCREEN_A_RGB 0x3d808049u
#define PIN_SCREEN_A_PPM 0x79ed744du
#define PIN_SCREEN_B     0x03b6dae7u /* crop B + RE bar (index)           */
#define PIN_SCREEN_B_RGB 0x147cfba1u
#define PIN_SCREEN_B_PPM 0x39bdd9d5u

#define REAL_LEVEL 12 /* postcard chosen light level                  */
#define UNIT_W 151u
#define UNIT_H 227u
#define UNIT_DX 715 /* postcard LANE POLICY placements               */
#define UNIT_DY 277
#define MENU_X 748
#define MENU_Y 436
#define CTRL_X 40
#define CTRL_Y 824
#define OCC_X 760
#define OCC_Y 430

static const int32_t k_pens[4][2] = {
    { 96, 128 }, { 704, 464 }, { 1184, 768 }, { 160, 832 }
};
static const uint32_t k_sel_record[4] = { 3404, 3345, 777, 713 };

#define SCRATCH_CAP 8192u

typedef struct {
    d2r_font_tbl font;
    d2r_dc6 sheet;
    uint8_t *tbuf, *dbuf;
} real_font;

static void real_skip(const char *path, const char *why) {
    printf("smoke: %s: %s — staging absent, SKIP\n", path, why);
    printf("screen_frame REAL smoke: SKIP (no real evidence this run)\n");
}

static void real_decode_mp(const char *path, uint32_t exp_w, uint32_t exp_h,
                           d2r_dc6 *dc_out, uint8_t **canvas,
                           size_t *cbytes) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_dc6_from_file(dc_out, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        real_skip(path, d2r_dc6_errstr(rc));
        exit(0);
    }
    CHECK(dc_out->directions == 8 && dc_out->frames_per_direction == 13);
    CHECK(dc_out->frames[0].width == exp_w &&
          dc_out->frames[0].height == exp_h);
    *cbytes = (size_t)exp_w * exp_h;
    *canvas = (uint8_t *)xcalloc(*cbytes, 1);
    CHECK(d2r_dc6_decode_frame(dc_out, 0, *canvas, *cbytes) ==
          (long)*cbytes);
    free(bytes);
}

static void decode_panel(const char *path, uint32_t exp_w, uint32_t exp_h,
                         uint32_t exp_dirs_times_fpd, uint32_t exp_zeros,
                         uint32_t pin, d2r_dc6 *dc, uint8_t **canvas) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_dc6_from_file(dc, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        real_skip(path, d2r_dc6_errstr(rc));
        exit(0);
    }
    CHECK(dc->directions * dc->frames_per_direction == exp_dirs_times_fpd);
    CHECK(dc->frames[0].width == exp_w && dc->frames[0].height == exp_h);
    size_t cb = (size_t)exp_w * exp_h;
    *canvas = (uint8_t *)xcalloc(cb, 1);
    CHECK(d2r_dc6_decode_frame(dc, 0, *canvas, cb) == (long)cb);
    uint32_t zeros = 0;
    for (size_t i = 0; i < cb; i++)
        if (!(*canvas)[i]) zeros++;
    CHECK(zeros == exp_zeros);
    check_pin(fnv1a(*canvas, cb), pin, path);
    free(bytes);
}

static uint32_t place_font_raster(d2r_surface *s, const real_font *rf,
                                  const uint16_t *codes, uint32_t n,
                                  int32_t x, int32_t y, uint8_t *scratch) {
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    d2r_font_raster_metrics mm;
    CHECK(d2r_font_raster_text(s, (size_t)s->w * s->h, &rf->font,
                               &rf->sheet, codes, n, x, y, &ro,
                               &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.cells == (long)n && mm.misses == 0);
    return fnv1a(s->indices, (size_t)s->w * s->h);
}

/* One full pipeline build (production path; the postcard's real_run,
 * parameterized by target surface so the windowed variants reuse it).
 * st[] stages: 0 map, 1 shade, 2 sprite, 3 text, 4 occlusion, 5
 * panels. Every placement is shifted by (-ox,-oy); the map view by
 * (+ox,+oy). stage FNVs returned in out_fnv[6]. */
static void pipeline_run(const d2r_ds1 *map, const d2r_dt1 *const *sets,
                         uint32_t nsets, const d2r_pl2 *pl2,
                         const d2r_surface *unit, const real_font *rf,
                         const uint16_t (*codes)[4], const uint32_t *vlens,
                         const uint16_t *occ_codes, uint32_t occ_n,
                         const d2r_surface *menu, const d2r_surface *ctrl,
                         uint8_t *stages, uint32_t w, uint32_t h,
                         int32_t ox, int32_t oy, uint8_t *scratch,
                         uint32_t *out_fnv) {
    const size_t npix = (size_t)w * h;
    uint8_t *base = stages; /* 6 contiguous stage planes follow      */
    d2r_surface sd = { w, h, w, base }; /* per-stage view            */

    /* stage 0: the map (view shifted into the window)                */
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X + ox;
    o.view_y = TOWN_VIEW_Y + oy;
    d2r_map_compose_stats stats;
    long npx = d2r_map_compose_multi(map, sets, nsets, &sd, npix, &o,
                                     &stats);
    CHECK(npx >= 0);
    out_fnv[0] = fnv1a(base, npix);

    /* stage 1: world light                                           */
    uint8_t *s1 = base + npix;
    const uint8_t *lut = d2r_pl2_lut(pl2, D2R_PL2_LIGHT_LEVEL, REAL_LEVEL);
    CHECK(lut != NULL);
    CHECK(shade_blit_normal(s1, base, npix, lut) == (long)npix);
    out_fnv[1] = fnv1a(s1, npix);

    /* stage 2: the unit                                              */
    uint8_t *s2 = base + 2u * npix;
    memcpy(s2, s1, npix);
    sd.indices = s2;
    CHECK(d2r_raster_blit(&sd, npix, UNIT_DX - ox, UNIT_DY - oy, unit,
                          (size_t)UNIT_W * UNIT_H,
                          &(d2r_raster_rect){ 0, 0, UNIT_W, UNIT_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    out_fnv[2] = fnv1a(s2, npix);

    /* stages 3/4: the four real strings, then the occlusion string   */
    uint8_t *s3 = base + 3u * npix;
    memcpy(s3, s2, npix);
    sd.indices = s3;
    for (uint32_t L = 0; L < 4u; L++)
        place_font_raster(&sd, rf, codes[L], vlens[L], k_pens[L][0] - ox,
                          k_pens[L][1] - oy, scratch);
    out_fnv[3] = fnv1a(s3, npix);
    uint8_t *s4 = base + 4u * npix;
    memcpy(s4, s3, npix);
    sd.indices = s4;
    place_font_raster(&sd, rf, occ_codes, occ_n, OCC_X - ox, OCC_Y - oy,
                      scratch);
    out_fnv[4] = fnv1a(s4, npix);

    /* stage 5: the panels (UI topmost)                               */
    uint8_t *s5 = base + 5u * npix;
    memcpy(s5, s4, npix);
    sd.indices = s5;
    CHECK(d2r_raster_blit(&sd, npix, MENU_X - ox, MENU_Y - oy, menu,
                          (size_t)menu->w * menu->h,
                          &(d2r_raster_rect){ 0, 0, menu->w, menu->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    CHECK(d2r_raster_blit(&sd, npix, CTRL_X - ox, CTRL_Y - oy, ctrl,
                          (size_t)ctrl->w * ctrl->h,
                          &(d2r_raster_rect){ 0, 0, ctrl->w, ctrl->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    out_fnv[5] = fnv1a(s5, npix);
}

static int smoke_real(int argc, char **argv) {
    if (argc < 20) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> <floor.dt1> "
                "<fence.dt1> <objects.dt1> <trees.dt1> <LA.dc6> <RA.dc6> "
                "<TR.dc6> <menupanel.DC6> <ctrlpnl7.DC6> <string.tbl> "
                "<font-root> <800CtrlPnl7.DC6> <hlthmana.DC6> "
                "<overlap.DC6>\n", argv[0]);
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
        real_skip(argv[3], d2r_ds1_errstr(rc));
        return 0;
    }
    printf("smoke ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n", argv[3],
           ds1_len, map.version, map.width, map.height, map.wall_count,
           map.floor_count);
    CHECK(ds1_len == 57691 && map.version == 18 && map.width == 57 &&
          map.height == 41);
    d2r_dt1 parsed[4];
    const d2r_dt1 *sets[4];
    uint8_t *set_bytes[4];
    size_t set_lens[4];
    for (int s = 0; s < 4; s++) {
        rc = d2r_dt1_from_file(&parsed[s], argv[6 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            real_skip(argv[6 + s], d2r_dt1_errstr(rc));
            return 0;
        }
        sets[s] = &parsed[s];
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        real_skip(argv[4], d2r_pal_errstr(rc));
        return 0;
    }
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        real_skip(argv[5], d2r_pal_errstr(rc));
        return 0;
    }
    CHECK(pl2_len == D2R_PL2_SIZE);

    /* pipeline buffers: full x2 runs + windowed x2 variants x2 runs;
     * each run is ONE contiguous 6-stage plane block                 */
    const size_t npix = (size_t)FULL_W * FULL_H;
    const size_t cpix = (size_t)CROP_W * CROP_H;
    uint8_t *st[2], *wc[2][2];
    for (int r = 0; r < 2; r++) {
        st[r] = xcalloc(6u * npix, 1);
        for (int v = 0; v < NWINDOWS; v++)
            wc[r][v] = xcalloc(6u * cpix, 1);
    }
    uint32_t *crgb[2], *srgb[2];
    uint8_t *screen[2][2];
    for (int v = 0; v < NWINDOWS; v++) {
        crgb[v] = (uint32_t *)xcalloc(cpix, sizeof *crgb[v]);
        srgb[v] = (uint32_t *)xcalloc(cpix, sizeof *srgb[v]);
        for (int r = 0; r < 2; r++)
            screen[r][v] = (uint8_t *)xcalloc(cpix, 1);
    }
    uint8_t *scratch = (uint8_t *)xcalloc(SCRATCH_CAP, 1);

    /* the unit: decode + stack TR,LA,RA (sprite-over-map contract)   */
    d2r_dc6 la_dc, ra_dc, tr_dc;
    uint8_t *la_c, *ra_c, *tr_c;
    size_t la_cb, ra_cb, tr_cb;
    real_decode_mp(argv[10], 54, 120, &la_dc, &la_c, &la_cb);
    real_decode_mp(argv[11], 75, 99, &ra_dc, &ra_c, &ra_cb);
    real_decode_mp(argv[12], 49, 168, &tr_dc, &tr_c, &tr_cb);
    CHECK(fnv1a(la_c, la_cb) == PIN_MP_LA);
    CHECK(fnv1a(ra_c, ra_cb) == PIN_MP_RA);
    CHECK(fnv1a(tr_c, tr_cb) == PIN_MP_TR);
    printf("smoke sprite decodes: LA %08x RA %08x TR %08x (pins OK)\n",
           fnv1a(la_c, la_cb), fnv1a(ra_c, ra_cb), fnv1a(tr_c, tr_cb));

    uint8_t *unit_buf = (uint8_t *)xcalloc(UNIT_W * UNIT_H, 1);
    d2r_surface unit;
    unit.w = UNIT_W;
    unit.h = UNIT_H;
    unit.pitch = UNIT_W;
    unit.indices = unit_buf;
    {
        /* unit-canvas stacking (sprite-over-map contract): union
         * origin at (-85,-171) relative to the anchor; layer (ox,oy)
         * -> canvas left = ox+85, top = -oy-h+171; order TR, LA, RA */
        const struct { const uint8_t *px; uint32_t w, h; int32_t dx, dy; }
            layers[3] = {
                { tr_c, 49, 168, -17 + 85, -3 - 168 + 171 },
                { la_c, 54, 120, 12 + 85, -18 - 120 + 171 },
                { ra_c, 75, 99, -85 + 85, 56 - 99 + 171 },
            };
        for (size_t i = 0; i < 3; i++) {
            d2r_surface lay;
            lay.w = layers[i].w;
            lay.h = layers[i].h;
            lay.pitch = layers[i].w;
            lay.indices = (uint8_t *)(uintptr_t)layers[i].px;
            CHECK(d2r_raster_blit(&unit, (size_t)UNIT_W * UNIT_H,
                                  layers[i].dx, layers[i].dy, &lay,
                                  (size_t)layers[i].w * layers[i].h,
                                  &(d2r_raster_rect){ 0, 0, layers[i].w,
                                                      layers[i].h },
                                  &(d2r_raster_blit_options){ 0, 1, 0 }) ==
                  D2R_RASTER_OK);
        }
        long opaque = 0;
        for (size_t i = 0; i < UNIT_W * UNIT_H; i++)
            if (unit_buf[i]) opaque++;
        CHECK(fnv1a(unit_buf, UNIT_W * UNIT_H) == PIN_UNIT);
        CHECK(opaque == 4672);
        printf("smoke unit canvas: %ux%u, %ld opaque px, fnv1a=%08x (pin "
               "OK)\n", UNIT_W, UNIT_H, opaque, fnv1a(unit_buf,
                                                      UNIT_W * UNIT_H));
    }

    /* the postcard's in-plane policy panels (sibling-pinned)         */
    d2r_dc6 menu_dc, ctrl_dc;
    uint8_t *menu_c = NULL, *ctrl_c = NULL;
    decode_panel(argv[13], 120, 96, 1, 0, PIN_MENU_DEC, &menu_dc, &menu_c);
    decode_panel(argv[14], 117, 104, 6, 5031, PIN_CTRL_DEC, &ctrl_dc,
                 &ctrl_c);
    d2r_surface menu_s, ctrl_s;
    menu_s.w = 120;
    menu_s.h = 96;
    menu_s.pitch = 120;
    menu_s.indices = menu_c;
    ctrl_s.w = 117;
    ctrl_s.h = 104;
    ctrl_s.pitch = 117;
    ctrl_s.indices = ctrl_c;

    /* the text stack: real string.tbl + font16 (font-real-render
     * selection, pinned to the sibling lanes)                        */
    size_t tbl_len = 0;
    uint8_t *tbl_bytes = slurp(argv[15], &tbl_len);
    if (tbl_bytes == NULL) {
        real_skip(argv[15], "read failed");
        return 0;
    }
    d2r_tbl tbl;
    CHECK(d2r_tbl_open(&tbl, tbl_bytes, tbl_len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&tbl) == PIN_TBL_COUNT);
    char vals[4][64];
    uint32_t vlens[4];
    int have[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < d2r_tbl_count(&tbl); i++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
            D2R_TBL_OK)
            continue;
        (void)key;
        if (vlen < 1u || vlen > 4u || vlen > 63u) continue;
        if (have[vlen - 1u]) continue;
        uint32_t j;
        for (j = 0; j < vlen; j++)
            if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                break;
        if (j < vlen) continue;
        memcpy(vals[vlen - 1u], value, vlen);
        vals[vlen - 1u][vlen] = 0;
        vlens[vlen - 1u] = vlen;
        have[vlen - 1u] = 1;
    }
    for (uint32_t L = 0; L < 4u; L++) {
        uint32_t found = 0;
        for (uint32_t i = 0; i < d2r_tbl_count(&tbl) && !found; i++) {
            uint32_t record = 0, vlen = 0;
            const char *key = NULL, *value = NULL;
            if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) !=
                D2R_TBL_OK)
                continue;
            (void)key;
            if (vlen != L + 1u) continue;
            uint32_t j;
            for (j = 0; j < vlen; j++)
                if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E)
                    break;
            if (j < vlen) continue;
            found = record;
        }
        CHECK(found == k_sel_record[L]);
        CHECK(have[L]);
        printf("real sel L=%u record=%u vlen=%u (pin OK)\n", L + 1u, found,
               vlens[L]);
    }
    real_font rf;
    char path[512];
    size_t tlen = 0, dlen = 0;
    CHECK(snprintf(path, sizeof path, "%s/font16.tbl", argv[16]) <
          (int)sizeof path);
    rf.tbuf = slurp(path, &tlen);
    CHECK(snprintf(path, sizeof path, "%s/font16.DC6", argv[16]) <
          (int)sizeof path);
    rf.dbuf = slurp(path, &dlen);
    CHECK(rf.tbuf != NULL && rf.dbuf != NULL);
    CHECK(d2r_font_tbl_open(&rf.font, rf.tbuf, tlen) == D2R_FONT_TBL_OK);
    CHECK(d2r_dc6_parse(&rf.sheet, rf.dbuf, dlen) == D2R_DC6_OK);
    CHECK(rf.font.glyph_count == 256 && rf.font.height == 10);
    CHECK(rf.sheet.frame_count == 256);
    for (uint32_t i = 0; i < 256u; i++)
        CHECK(rf.sheet.frames[i].width == 14 &&
              rf.sheet.frames[i].height == 16);
    {
        uint64_t fh = 0xcbf29ce484222325ull;
        uint8_t *canvas = (uint8_t *)xcalloc(14u * 16u, 1);
        for (uint32_t i = 0; i < 256u; i++) {
            CHECK(d2r_dc6_decode_frame(&rf.sheet, i, canvas,
                                       14u * 16u) == 14l * 16l);
            fh = fnv1a64_fold(fh, canvas, 14u * 16u);
        }
        free(canvas);
        char pin[17];
        CHECK(snprintf(pin, sizeof pin, "%016llx",
                       (unsigned long long)fh) == 16);
        CHECK(strcmp(pin, PIN_FONT16_FRAMES) == 0);
        printf("real font16: hdrH=10 cell=14x16 frames_fnv=%s (pin OK)\n",
               pin);
    }
    uint16_t codes[4][4];
    uint16_t occ_codes[4];
    for (uint32_t L = 0; L < 4u; L++)
        for (uint32_t j = 0; j < vlens[L]; j++)
            codes[L][j] = (uint16_t)(uint8_t)vals[L][j];
    memcpy(occ_codes, codes[3], sizeof occ_codes);

    /* ---- the RE bar art: 800CtrlPnl7 + hlthmana + overlap ---- */
    d2r_dc6 bar_dc, hm_dc, ov_dc;
    uint8_t *bar_b = NULL, *hm_b = NULL, *ov_b = NULL;
    size_t bar_l = 0, hm_l = 0, ov_l = 0;
    rc = d2r_dc6_from_file(&bar_dc, argv[17], &bar_b, &bar_l);
    if (rc != D2R_DC6_OK) {
        real_skip(argv[17], d2r_dc6_errstr(rc));
        return 0;
    }
    rc = d2r_dc6_from_file(&hm_dc, argv[18], &hm_b, &hm_l);
    if (rc != D2R_DC6_OK) {
        real_skip(argv[18], d2r_dc6_errstr(rc));
        return 0;
    }
    rc = d2r_dc6_from_file(&ov_dc, argv[19], &ov_b, &ov_l);
    if (rc != D2R_DC6_OK) {
        real_skip(argv[19], d2r_dc6_errstr(rc));
        return 0;
    }
    /* structural facts: the RE-measured frame geometry               */
    CHECK(bar_dc.directions == 1 && bar_dc.frames_per_direction == 7);
    CHECK(hm_dc.directions == 1 && hm_dc.frames_per_direction == 4);
    CHECK(ov_dc.directions == 1 && ov_dc.frames_per_direction == 2);
    for (size_t i = 0; i < 6; i++)
        CHECK(bar_dc.frames[k_bar_pieces[i].frame].width ==
                  (uint32_t)k_bar_pieces[i].w &&
              bar_dc.frames[k_bar_pieces[i].frame].height ==
                  (uint32_t)k_bar_pieces[i].h);
    for (size_t i = 0; i < 4; i++)
        CHECK(hm_dc.frames[i].width == ORB_SIZE &&
              hm_dc.frames[i].height == ORB_SIZE);
    for (size_t i = 0; i < 2; i++)
        CHECK(ov_dc.frames[i].width == GLASS_W &&
              ov_dc.frames[i].height == GLASS_H);
    bar_art art;
    memset(&art, 0, sizeof art);
    for (size_t i = 0; i < 6; i++) {
        const int w = k_bar_pieces[i].w, h = k_bar_pieces[i].h;
        art.pieces[i].w = w;
        art.pieces[i].h = h;
        art.pieces[i].pitch = w;
        art.pieces[i].indices = (uint8_t *)xcalloc((size_t)w * h, 1);
        CHECK(d2r_dc6_decode_frame(&bar_dc, k_bar_pieces[i].frame,
                                   art.pieces[i].indices,
                                   (size_t)w * h) == (long)w * h);
    }
    for (size_t i = 0; i < 2; i++) {
        art.fill[i].w = ORB_SIZE;
        art.fill[i].h = ORB_SIZE;
        art.fill[i].pitch = ORB_SIZE;
        art.fill[i].indices = (uint8_t *)xcalloc(ORB_SIZE * ORB_SIZE, 1);
        CHECK(d2r_dc6_decode_frame(&hm_dc, i, art.fill[i].indices,
                                   ORB_SIZE * ORB_SIZE) ==
              ORB_SIZE * ORB_SIZE);
        art.glass[i].w = GLASS_W;
        art.glass[i].h = GLASS_H;
        art.glass[i].pitch = GLASS_W;
        art.glass[i].indices = (uint8_t *)xcalloc(GLASS_W * GLASS_H, 1);
        CHECK(d2r_dc6_decode_frame(&ov_dc, k_orb_glass[i].frame,
                                   art.glass[i].indices,
                                   GLASS_W * GLASS_H) ==
              GLASS_W * GLASS_H);
    }
    {
        /* decode pins (discovered here; orb fills are near-flat so
         * their FNVs are meaningful identity anchors)               */
        uint32_t acc = 2166136261u;
        for (size_t i = 0; i < 6; i++)
            acc = (acc ^ fnv1a(art.pieces[i].indices,
                               (size_t)k_bar_pieces[i].w *
                                   k_bar_pieces[i].h)) *
                  16777619u;
        check_pin(acc, PIN_BAR_DECODE, "800CtrlPnl7 pieces");
        acc = 2166136261u;
        for (size_t i = 0; i < 2; i++)
            acc = (acc ^ fnv1a(art.fill[i].indices,
                               ORB_SIZE * ORB_SIZE)) *
                  16777619u;
        check_pin(acc, PIN_HM_DECODE, "hlthmana fills");
        acc = 2166136261u;
        for (size_t i = 0; i < 2; i++)
            acc = (acc ^ fnv1a(art.glass[i].indices,
                               GLASS_W * GLASS_H)) *
                  16777619u;
        check_pin(acc, PIN_OV_DECODE, "overlap glass");
    }

    /* ---- RUN #1: the full postcard + the two window variants ---- */
    uint32_t ffnv[2][6], wfnv[2][2][6];
    for (int r = 0; r < 2; r++) {
        pipeline_run(&map, sets, 4, &pl2, &unit, &rf, codes, vlens,
                     occ_codes, vlens[3], &menu_s, &ctrl_s, st[r], FULL_W,
                     FULL_H, 0, 0, scratch, ffnv[r]);
        for (int v = 0; v < NWINDOWS; v++)
            pipeline_run(&map, sets, 4, &pl2, &unit, &rf, codes, vlens,
                         occ_codes, vlens[3], &menu_s, &ctrl_s, wc[r][v],
                         CROP_W, CROP_H, (int32_t)k_windows[v].x0,
                         (int32_t)k_windows[v].y0, scratch, wfnv[r][v]);
    }
    /* full-frame interlocks: THE verified postcard frame             */
    check_pin(ffnv[0][0], PIN_TOWN_INDEX, "full town index");
    check_pin(ffnv[0][1], PIN_SHADE_L12, "full shade L12");
    check_pin(ffnv[0][2], PIN_PC_S2, "full stage S2");
    check_pin(ffnv[0][3], PIN_PC_S3, "full stage S3");
    check_pin(ffnv[0][4], PIN_PC_S4, "full stage S4");
    check_pin(ffnv[0][5], PIN_PC_S5, "full stage S5");

    /* ---- PART 1: crop == windowed compose, per stage ------------- */
    uint8_t *cropb = (uint8_t *)xcalloc(cpix, 1);
    for (int v = 0; v < NWINDOWS; v++) {
        for (int k = 0; k < 6; k++) {
            crop_window(st[0] + (size_t)k * npix, FULL_W, k_windows[v].x0,
                        k_windows[v].y0, cropb, CROP_W, CROP_H);
            CHECK(memcmp(cropb, wc[0][v] + (size_t)k * cpix, cpix) == 0);
        }
        printf("  window %s (%u,%u): crop == windowed compose over all "
               "6 stages OK\n", k_windows[v].name, k_windows[v].x0,
               k_windows[v].y0);
    }
    /* non-vacuity: the two windows differ; a 1px shift differs       */
    CHECK(wfnv[0][0][5] != wfnv[0][1][5]);
    crop_window(st[0] + 5u * npix, FULL_W, k_windows[0].x0 + 1u,
                k_windows[0].y0, cropb, CROP_W, CROP_H);
    CHECK(fnv1a(cropb, cpix) != wfnv[0][0][5]);

    /* ---- the pinned crops (index + RGB + PPM) --------------------- */
    uint32_t crop_pin[2], cropppm_pin[2], screen_pin[2], screenppm_pin[2];
    for (int v = 0; v < NWINDOWS; v++) {
        const uint8_t *w5 = wc[0][v] + 5u * cpix;
        crop_pin[v] = wfnv[0][v][5];
        d2r_palette_apply(&pal, w5, crgb[v], cpix);
        uint8_t *c3 = rgb32_to_rgb3(crgb[v], cpix);
        uint32_t crgb_fnv = fnv1a((const uint8_t *)crgb[v], cpix * 4u);
        CHECK(snprintf(path, sizeof path, "%s/crop_%s.ppm", outdir,
                       k_windows[v].name) < (int)sizeof path);
        uint32_t pf = 0;
        CHECK(write_ppm(path, c3, CROP_W, CROP_H, &pf) == 0);
        free(c3);
        if (v == 0) {
            check_pin(crop_pin[v], PIN_CROP_A, "crop A index");
            check_pin(crgb_fnv, PIN_CROP_A_RGB, "crop A rgb");
            check_pin(pf, PIN_CROP_A_PPM, "crop A ppm");
        } else {
            check_pin(crop_pin[v], PIN_CROP_B, "crop B index");
            check_pin(crgb_fnv, PIN_CROP_B_RGB, "crop B rgb");
            check_pin(pf, PIN_CROP_B_PPM, "crop B ppm");
        }
        cropppm_pin[v] = pf;

        /* ---- PART 2: the RE bar over the crop = the game screen -- */
        memcpy(screen[0][v], w5, cpix);
        d2r_surface sc;
        sc.w = CROP_W;
        sc.h = CROP_H;
        sc.pitch = CROP_W;
        sc.indices = screen[0][v];
        draw_screen_bar(&sc, &art);
        screen_pin[v] = fnv1a(screen[0][v], cpix);
        d2r_palette_apply(&pal, screen[0][v], srgb[v], cpix);
        uint8_t *s3 = rgb32_to_rgb3(srgb[v], cpix);
        uint32_t srgb_fnv = fnv1a((const uint8_t *)srgb[v], cpix * 4u);
        CHECK(snprintf(path, sizeof path, "%s/screen_%s.ppm", outdir,
                       k_windows[v].name) < (int)sizeof path);
        uint32_t spf = 0;
        CHECK(write_ppm(path, s3, CROP_W, CROP_H, &spf) == 0);
        free(s3);
        if (v == 0) {
            check_pin(screen_pin[v], PIN_SCREEN_A, "screen A index");
            check_pin(srgb_fnv, PIN_SCREEN_A_RGB, "screen A rgb");
            check_pin(spf, PIN_SCREEN_A_PPM, "screen A ppm");
        } else {
            check_pin(screen_pin[v], PIN_SCREEN_B, "screen B index");
            check_pin(srgb_fnv, PIN_SCREEN_B_RGB, "screen B rgb");
            check_pin(spf, PIN_SCREEN_B_PPM, "screen B ppm");
        }
        screenppm_pin[v] = spf;

        /* diff containment: the bar changes ONLY its rects          */
        long ndiff = 0;
        for (size_t i = 0; i < cpix; i++)
            if (screen[0][v][i] != w5[i]) {
                ndiff++;
                CHECK(in_bar_rects((int)(i % CROP_W),
                                   (int)(i / CROP_W)));
            }
        CHECK(ndiff > 0);
        /* the gaps stay world-exact                                 */
        for (size_t g = 0; g < 2; g++)
            for (int y = 496; y < 600; y++)
                for (int x = k_bar_gaps[g].x0; x < k_bar_gaps[g].x1; x++)
                    CHECK(screen[0][v][(size_t)y * CROP_W + x] ==
                          w5[(size_t)y * CROP_W + x]);
        /* hand recomposition: the production draw == ordered pixel
         * loops over the same crop (postcard gate convention). The
         * orb fills/glass legitimately overwrite endcap pixels, so
         * per-piece equality alone would be wrong — this proves the
         * whole z-ordered composite instead.                        */
        uint8_t *hand = (uint8_t *)xcalloc(cpix, 1);
        memcpy(hand, w5, cpix);
        long top_hits = 0;
        for (size_t i = 0; i < 6; i++) {
            const int w = k_bar_pieces[i].w, h = k_bar_pieces[i].h;
            const int px0 = k_bar_pieces[i].x;
            const int py0 = k_bar_pieces[i].y_bottom - h;
            for (int r = 0; r < h; r++)
                for (int c = 0; c < w; c++) {
                    uint8_t p = art.pieces[i].indices[(size_t)r * w + c];
                    if (!p) continue;
                    hand[(size_t)(py0 + r) * CROP_W + (px0 + c)] = p;
                    top_hits++;
                }
        }
        for (size_t i = 0; i < 2; i++) {
            for (int r = 0; r < ORB_SIZE; r++)
                for (int c = 0; c < ORB_SIZE; c++) {
                    uint8_t p =
                        art.fill[i].indices[(size_t)r * ORB_SIZE + c];
                    if (!p) continue;
                    hand[(size_t)(k_orb_fill[i].y_bottom - ORB_SIZE + r) *
                             CROP_W +
                         (k_orb_fill[i].x + c)] = p;
                    top_hits++;
                }
            for (int r = 0; r < GLASS_H; r++)
                for (int c = 0; c < GLASS_W; c++) {
                    uint8_t p =
                        art.glass[i].indices[(size_t)r * GLASS_W + c];
                    if (!p) continue;
                    hand[(size_t)(k_orb_glass[i].y_bottom - GLASS_H + r) *
                             CROP_W +
                         (k_orb_glass[i].x + c)] = p;
                    top_hits++;
                }
        }
        CHECK(memcmp(screen[0][v], hand, cpix) == 0);
        CHECK(top_hits > 20000); /* coverage evidence, exact printed */
        free(hand);
        printf("  window %s: RE bar covers %ld px (%ld opaque art px "
               "writes == hand recomposition), diffs contained in "
               "bar/orb rects, gaps world-exact OK\n", k_windows[v].name,
               ndiff, top_hits);
    }

    /* ---- the bar layer alone (RE layout identity pin) ------------- */
    {
        uint8_t *lay = (uint8_t *)xcalloc(cpix, 1);
        memset(lay, 0x2A, cpix);
        d2r_surface ls;
        ls.w = CROP_W;
        ls.h = CROP_H;
        ls.pitch = CROP_W;
        ls.indices = lay;
        draw_screen_bar(&ls, &art);
        check_pin(fnv1a(lay, cpix), PIN_BAR_LAYER, "bar layer on 0x2A");
        free(lay);
    }

    /* ---- PPM disk truth + probe read-backs ------------------------ */
    {
        const struct { const char *name; const uint32_t *rgb; uint32_t pin;
        } ppms[4] = {
            { "crop_centered", crgb[0], cropppm_pin[0] },
            { "crop_bottom-band", crgb[1], cropppm_pin[1] },
            { "screen_centered", srgb[0], screenppm_pin[0] },
            { "screen_bottom-band", srgb[1], screenppm_pin[1] },
        };
        for (size_t f = 0; f < 4; f++) {
            uint8_t *c3 = rgb32_to_rgb3(ppms[f].rgb, cpix);
            CHECK(snprintf(path, sizeof path, "%s/%s.ppm", outdir,
                           ppms[f].name) < (int)sizeof path);
            uint32_t pf = 0;
            CHECK(write_ppm(path, c3, CROP_W, CROP_H, &pf) == 0);
            CHECK(pf == ppms[f].pin);
            free(c3);
            uint32_t w = 0, h = 0;
            uint8_t *back = read_ppm_rgb3(path, &w, &h);
            CHECK(back != NULL && w == CROP_W && h == CROP_H);
            /* >= 16 probes read back == memory (stride 9713 keeps
             * probes spread over world/bar/orb/panel/text regions)  */
            long probes = 0;
            for (size_t i = 0; i < cpix; i += 9713u) {
                const uint32_t c = ppms[f].rgb[i];
                CHECK(back[i * 3u + 0u] == d2r_rgba_r(c) &&
                      back[i * 3u + 1u] == d2r_rgba_g(c) &&
                      back[i * 3u + 2u] == d2r_rgba_b(c));
                probes++;
            }
            CHECK(probes >= 16);
            free(back);
        }
        printf("  PPM disk truth: 4 files written, probes read back OK "
               "(>=16 per file)\n");
    }

    /* ---- rerun: byte-identical (in-process run #2) ---------------- */
    for (int v = 0; v < NWINDOWS; v++) {
        CHECK(memcmp(st[0] + 5u * npix, st[1] + 5u * npix, npix) == 0);
        CHECK(memcmp(wc[0][v] + 5u * cpix, wc[1][v] + 5u * cpix, cpix) ==
              0);
        memcpy(screen[1][v], wc[1][v] + 5u * cpix, cpix);
        d2r_surface sc;
        sc.w = CROP_W;
        sc.h = CROP_H;
        sc.pitch = CROP_W;
        sc.indices = screen[1][v];
        draw_screen_bar(&sc, &art);
        CHECK(memcmp(screen[0][v], screen[1][v], cpix) == 0);
    }
    printf("rerun: full frame, both windowed pipelines and both screens "
           "byte-identical in-process OK\n");

    printf("screen_frame REAL smoke: %d checks OK\n", g_checks);

    /* ---- cleanup --------------------------------------------------- */
    for (int r = 0; r < 2; r++) {
        free(st[r]);
        for (int v = 0; v < NWINDOWS; v++) free(wc[r][v]);
    }
    for (int v = 0; v < NWINDOWS; v++) {
        free(crgb[v]);
        free(srgb[v]);
        for (int r = 0; r < 2; r++) free(screen[r][v]);
    }
    free(cropb);
    free(scratch);
    free(unit_buf);
    free(la_c);
    free(ra_c);
    free(tr_c);
    free(menu_c);
    free(ctrl_c);
    for (size_t i = 0; i < 6; i++) free(art.pieces[i].indices);
    for (size_t i = 0; i < 2; i++) {
        free(art.fill[i].indices);
        free(art.glass[i].indices);
    }
    free(ds1_bytes);
    for (int s = 0; s < 4; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    free(pl2_bytes);
    free(tbl_bytes);
    free(rf.tbuf);
    free(rf.dbuf);
    free(bar_b);
    free(hm_b);
    free(ov_b);
    d2r_dc6_free(&la_dc);
    d2r_dc6_free(&ra_dc);
    d2r_dc6_free(&tr_dc);
    d2r_dc6_free(&menu_dc);
    d2r_dc6_free(&ctrl_dc);
    d2r_dc6_free(&bar_dc);
    d2r_dc6_free(&hm_dc);
    d2r_dc6_free(&ov_dc);
    d2r_ds1_free(&map);
    d2r_dc6_free(&rf.sheet);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_authored(argc >= 2 ? argv[1] : "authored_out");
    return 0;
}
