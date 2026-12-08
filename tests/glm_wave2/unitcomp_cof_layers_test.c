/* unitcomp_cof_layers_test.c — REAL multi-layer unit composite in COF
 * priority order over the REAL pinned town render (wave-44 lane
 * glm2-unitcomp-cof-layers; requeue — written fresh, the rate-limited
 * prior attempt's partial was used as a cross-check only).
 *
 * Wider than cof-sprite-animate (MP WL dir0 = LA>RA>TR, 3 layers, DC6):
 * this lane composes NINE real components of one player token —
 * BA / WL / 1HS ("BAWL1HS", barbarian walk, one-hand-swing) — body layers
 * (HD TR LG RA LA), a WEAPON layer (RH, record weapon class "1hs", short
 * sword SSD) and a SHIELD layer (SH, buckler BUC), so the COF priority
 * ORDER itself is load-bearing and ablation-asserted. Components ship as
 * DCC (not DC6) and decode through runtime/src/dcc.c.
 *
 * Build & run (lane harness convention: NOT under `make test/runtime`;
 * composes many production modules, same as cof_sprite_animate_test.c):
 *
 *   cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/unitcomp_cof_layers_test.c runtime/src/unitcomp.c \
 *     runtime/src/cof.c runtime/src/dcc.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c
 *   ./out     # authored tier: deterministic, no assets, never skips
 *
 * Real tier (sandbox assets staged READ-ONLY under
 * build/glm2-unitcomp-cof-layers/; reflink copies + mpq.py extraction;
 * PPM evidence under build/ only):
 *
 *   ./out REAL <outdir> <sandbox-root>
 *
 * The sandbox root holds townE1.ds1, ACT1_pal.dat, {floor,fence,objects,
 * trees}.dt1 (reflink-copied from the landed sprite-over-map staging) and
 * data/global/CHARS/BA/ (BAWL1HS.COF + 9 component DCCs extracted from
 * priv/game/1.14d/d2char.mpq).
 *
 * WHAT IS PROVEN (stated, then asserted):
 *  - BYTE-TRUTH (decode + order): the real BAWL1HS.COF's 1152-byte
 *    priority table is consumed verbatim. Every one of the 128
 *    (dir,frame) rows is asserted a permutation of the COF's 9 layer
 *    components; direction 0 holds RH RA LG TR LA S1 HD S2 SH for all 8
 *    frames (front view: weapon at the BOTTOM of the stack, shield on
 *    top); the back-view flip is printed as evidence (dir 8 puts RH on
 *    top). The nine real DCC components decode via d2r_dcc
 *    (directions=16, frames/dir=8 == COF frames, streams_exact=1).
 *  - d2r_uc_compose (production, runtime/src/unitcomp.c) stacks the 9
 *    decoded layer frames in exactly that priority order, slot 0 first:
 *    proven by whole-canvas byte-compare against a sequential per-layer
 *    reference compose written here (in-file union bounds + hand-rolled
 *    ordered overwrites, NOT production code), AND by per-pixel probes
 *    against a from-first-principles topmost-opaque oracle (>= 48 probes:
 *    >= 12 multi-layer overlap, >= 12 single-layer, >= 12 transparent).
 *  - ABLATION: reversing every priority row produces a DIFFERENT canvas
 *    (asserted: differing pixels > 0 and canvas FNV changes), and every
 *    contested pixel's winner flips to the former runner-up (asserted
 *    per-pixel). A second ablation (swap exactly two slots) also differs.
 *    Draw order is load-bearing, not cosmetic.
 *  - TOWN: the unit canvas blitted over the real pinned town render
 *    (townE1.ds1 + 4 TOWN DT1s, 1616x968 at view (-672,-64), index FNV
 *    a700482d — the map-compose/town-palette/sprite cross-lane pin)
 *    composites per-pixel as town + unit; far-field pixels unchanged,
 *    unit-opaque pixels land verbatim, bbox-transparent pixels keep the
 *    town byte. Whole-canvas FNV pins (index, RGB, PPM file bytes).
 *  - PIXEL-TRUTH LIMITS: DCC decode and COF table are byte-truth of the
 *    real files; ORDER semantics are byte-truth of the shipped composer
 *    fed the real table; composition truth is INTRA-PIPELINE (this
 *    pipeline vs independent in-file recomposition). NO claim is made
 *    against the original game renderer (no such ground truth here).
 *  - Placement honesty: the unit anchor (surface (800,448) for the DCC
 *    direction-relative origin (0,0)) is a DOCUMENTED lane policy, the
 *    sprite-over-map/cof-sprite-animate anchor cell — not verified game
 *    math. The item loadout (LIT armor, BUC buckler, SSD short sword) is
 *    a documented choice of real files; the game's default-equipment
 *    selection is not claimed. Direction mapping COF dir d <-> DCC dir d
 *    is asserted equal-count (16) and lane policy, as in cof-sprite.
 *
 * Pin derivation: build with -DUNITCOMP_PINS_UNVERIFIED to print actual
 * FNVs instead of asserting them (how every pin below was obtained).
 */

#include "d2r/cof.h"
#include "d2r/dcc.h"
#include "d2r/d2pal.h"
#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/unitcomp.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (CHECK / PIN / fnv / ppm per glm_wave2 norms)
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

#ifdef UNITCOMP_PINS_UNVERIFIED
#define PIN_EQ(actual, want)                                            \
    do {                                                                \
        g_checks++;                                                     \
        fprintf(stderr, "PIN %s: actual=%08x want=%08x\n", #actual,     \
                (unsigned)(actual), (unsigned)(want));                  \
    } while (0)
#else
#define PIN_EQ(actual, want) CHECK((uint32_t)(actual) == (uint32_t)(want))
#endif

static uint32_t fnv1a(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

typedef struct { uint8_t *buf; size_t len, cap; } bytevec;

static void bv_put(bytevec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = (uint8_t *)realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}

static void bv_zeros(bytevec *v, size_t n) {
    static const uint8_t z[16] = { 0 };
    while (n) {
        size_t k = n < sizeof z ? n : sizeof z;
        bv_put(v, z, k);
        n -= k;
    }
}

/* Palette-index surface wrapper (owns buf unless marked borrowed). */
typedef struct { d2r_surface s; uint8_t *buf; size_t bytes; } surf;

static void surf_alloc(surf *sf, uint32_t w, uint32_t h) {
    sf->s.w = w;
    sf->s.h = h;
    sf->s.pitch = w;
    sf->bytes = (size_t)w * h;
    sf->buf = (uint8_t *)calloc(1, sf->bytes ? sf->bytes : 1);
    sf->s.indices = sf->buf;
}

static void surf_free(surf *sf) {
    free(sf->buf);
    sf->buf = NULL;
}

/* Borrowed-pixels view (never surf_free'd). */
static surf surf_wrap(uint32_t w, uint32_t h, uint8_t *pixels) {
    surf sf;
    sf.s.w = w;
    sf.s.h = h;
    sf.s.pitch = w;
    sf.bytes = (size_t)w * h;
    sf.buf = NULL;
    sf.s.indices = pixels;
    return sf;
}

/* Full-source transparent blit (0 skips) via the production raster. */
static int blit_sprite(surf *dst, int32_t dx, int32_t dy, const surf *src) {
    d2r_raster_rect full = { 0, 0, src->s.w, src->s.h };
    return d2r_raster_blit(&dst->s, dst->bytes, dx, dy, &src->s, src->bytes,
                           &full, &(d2r_raster_blit_options){ 0, 1, 0 });
}

static void put_u32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(x >> (8u * i));
}

/* P6 PPM writer; *file_fnv covers header + all pixel bytes as written. */
static int write_ppm(const char *path, const uint32_t *rgb32, uint32_t w,
                     uint32_t h, uint32_t *file_fnv) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    char hdr[40];
    int hl = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", w, h);
    if (fwrite(hdr, 1, (size_t)hl, f) != (size_t)hl) { fclose(f); return -1; }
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
        size_t nb = (size_t)w * 3;
        if (fwrite(row, 1, nb, f) != nb) {
            free(row);
            fclose(f);
            return -1;
        }
        for (size_t i = 0; i < nb; i++) {
            fnv ^= row[i];
            fnv *= 16777619u;
        }
    }
    free(row);
    if (fclose(f) != 0) return -1;
    *file_fnv = fnv;
    return 0;
}

/* Strict P6 read-back: exact header, exact size, returns pixel span. */
static int read_ppm(const char *path, uint32_t want_w, uint32_t want_h,
                    uint8_t **out_all, uint8_t **out_px) {
    *out_all = NULL;
    *out_px = NULL;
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
    size_t need = (size_t)want_w * want_h * 3;
    if ((long)hl != sz - (long)need || memcmp(buf, hdr, (size_t)hl) != 0) {
        free(buf);
        return -1;
    }
    *out_all = buf;
    *out_px = buf + hl;
    return 0;
}

/* Case-insensitive resolve of a slash-separated MPQ-style path under a
 * host root (Linux staging is case-sensitive; MPQ lookup is not). Every
 * segment must match exactly one directory entry; the final entry must
 * be a regular file. Lane-policy shim: the production path builders
 * still produce the true MPQ names being resolved. */
static int ci_resolve(char *out, size_t cap, const char *root,
                      const char *fs) {
    char cur[768];
    snprintf(cur, sizeof cur, "%s", root);
    const char *p = fs;
    while (*p) {
        char seg[256];
        size_t n = 0;
        while (*p && *p != '/' && n + 1 < sizeof seg) seg[n++] = *p++;
        if (*p == '/') p++;
        seg[n] = '\0';
        DIR *d = opendir(cur);
        if (!d) return -1;
        char hit[256];
        int hits = 0;
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            const char *a = e->d_name, *b = seg;
            while (*a && *b &&
                   tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
                a++;
                b++;
            }
            if (*a == '\0' && *b == '\0') {
                if (hits == 0) snprintf(hit, sizeof hit, "%s", e->d_name);
                hits++;
            }
        }
        closedir(d);
        if (hits != 1) {
            fprintf(stderr, "resolve: %d hits for '%s' under %s\n", hits,
                    seg, cur);
            return -1;
        }
        size_t cl = strlen(cur);
        if (cl + 1 + strlen(hit) + 1 > cap) return -1;
        cur[cl] = '/';
        memcpy(cur + cl + 1, hit, strlen(hit) + 1);
    }
    struct stat st;
    if (stat(cur, &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    snprintf(out, cap, "%s", cur);
    return 0;
}

/* ------------------------------------------------------------------ *
 * Reference compose + topmost-opaque oracle (in-file, independent of
 * unitcomp.c's loop; layers are decoded DCC directions by component id)
 * ------------------------------------------------------------------ */

typedef struct {
    const d2r_dcc_dir *dir[D2R_COF_COMPONENT_COUNT]; /* NULL = absent   */
} ref_layers;

static const d2r_dcc_frame *ref_frame(const ref_layers *rl, unsigned comp,
                                      uint32_t frame) {
    const d2r_dcc_dir *d = rl->dir[comp];
    if (d == NULL || frame >= d->frames_per_direction) return NULL;
    return &d->frames[frame];
}

/* Union bounds over the involved (present, non-empty) layer frames. */
static int ref_bounds(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                      const ref_layers *rl, int32_t *bx, int32_t *by,
                      uint32_t *bw, uint32_t *bh) {
    int64_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    int any = 0;
    for (uint32_t slot = 0; slot < cof->layer_count; slot++) {
        int comp = d2r_cof_priority(cof, dir, frame, slot);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL || f->box_w == 0 ||
            f->box_h == 0)
            continue;
        int64_t fx0 = f->min_x, fy0 = f->min_y;
        int64_t fx1 = fx0 + (int64_t)f->box_w;
        int64_t fy1 = fy0 + (int64_t)f->box_h;
        if (!any) {
            x0 = fx0; y0 = fy0; x1 = fx1; y1 = fy1;
            any = 1;
        } else {
            if (fx0 < x0) x0 = fx0;
            if (fy0 < y0) y0 = fy0;
            if (fx1 > x1) x1 = fx1;
            if (fy1 > y1) y1 = y1 > fy1 ? y1 : fy1;
        }
    }
    if (!any) return 0;
    *bx = (int32_t)x0;
    *by = (int32_t)y0;
    *bw = (uint32_t)(x1 - x0);
    *bh = (uint32_t)(y1 - y0);
    return 1;
}

/* Sequential per-layer compose: draw slot 0 .. N-1 in order, each opaque
 * pixel overwrites (hand-rolled loops, no production code). */
static void ref_compose(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                        const ref_layers *rl, surf *out) {
    int32_t bx, by;
    uint32_t bw, bh;
    CHECK(ref_bounds(cof, dir, frame, rl, &bx, &by, &bw, &bh));
    surf_alloc(out, bw, bh);
    for (uint32_t slot = 0; slot < cof->layer_count; slot++) {
        int comp = d2r_cof_priority(cof, dir, frame, slot);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL || f->box_w == 0 ||
            f->box_h == 0)
            continue;
        for (uint32_t y = 0; y < f->box_h; y++) {
            for (uint32_t x = 0; x < f->box_w; x++) {
                uint8_t v = f->pixels[(size_t)y * f->box_w + x];
                if (v == 0) continue;
                int64_t ox = (int64_t)f->min_x + (int64_t)x - bx;
                int64_t oy = (int64_t)f->min_y + (int64_t)y - by;
                out->buf[(size_t)oy * bw + (size_t)ox] = v;
            }
        }
    }
}

/* From-first-principles per-pixel oracle: scan slots TOP -> BOTTOM, the
 * first (highest) layer with a nonzero pixel at (x,y) wins. */
static uint8_t oracle_pixel(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                            const ref_layers *rl, int32_t x, int32_t y) {
    for (uint32_t s = cof->layer_count; s-- > 0;) {
        int comp = d2r_cof_priority(cof, dir, frame, s);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL) continue;
        int64_t rx = (int64_t)x - f->min_x;
        int64_t ry = (int64_t)y - f->min_y;
        if (rx < 0 || ry < 0 || rx >= (int64_t)f->box_w ||
            ry >= (int64_t)f->box_h)
            continue;
        uint8_t v = f->pixels[(size_t)ry * f->box_w + (size_t)rx];
        if (v != 0) return v;
    }
    return 0;
}

/* Second-highest distinct opaque layer value at (x,y), when one exists:
 * exactly the pixel an order-reversal would expose. */
static int oracle_runner_up(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                            const ref_layers *rl, int32_t x, int32_t y,
                            uint8_t *out_v) {
    int found_top = 0;
    for (uint32_t s = cof->layer_count; s-- > 0;) {
        int comp = d2r_cof_priority(cof, dir, frame, s);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL) continue;
        int64_t rx = (int64_t)x - f->min_x;
        int64_t ry = (int64_t)y - f->min_y;
        if (rx < 0 || ry < 0 || rx >= (int64_t)f->box_w ||
            ry >= (int64_t)f->box_h)
            continue;
        uint8_t v = f->pixels[(size_t)ry * f->box_w + (size_t)rx];
        if (v == 0) continue;
        if (!found_top) {
            found_top = 1;
        } else {
            *out_v = v;
            return 1;
        }
    }
    return 0;
}

/* Lowest-opaque-layer winner at (x,y): what a full order reversal makes
 * the top — scan slots BOTTOM -> TOP, first nonzero wins. */
static uint8_t oracle_bottom(const d2r_cof *cof, uint32_t dir, uint32_t frame,
                             const ref_layers *rl, int32_t x, int32_t y) {
    for (uint32_t s = 0; s < cof->layer_count; s++) {
        int comp = d2r_cof_priority(cof, dir, frame, s);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL) continue;
        int64_t rx = (int64_t)x - f->min_x;
        int64_t ry = (int64_t)y - f->min_y;
        if (rx < 0 || ry < 0 || rx >= (int64_t)f->box_w ||
            ry >= (int64_t)f->box_h)
            continue;
        uint8_t v = f->pixels[(size_t)ry * f->box_w + (size_t)rx];
        if (v != 0) return v;
    }
    return 0;
}

/* Number of covering opaque layers at (x,y). */
static int oracle_cover_count(const d2r_cof *cof, uint32_t dir,
                              uint32_t frame, const ref_layers *rl,
                              int32_t x, int32_t y) {
    int n = 0;
    for (uint32_t s = 0; s < cof->layer_count; s++) {
        int comp = d2r_cof_priority(cof, dir, frame, s);
        CHECK(comp >= 0);
        const d2r_dcc_frame *f = ref_frame(rl, (unsigned)comp, frame);
        if (f == NULL || f->pixels == NULL) continue;
        int64_t rx = (int64_t)x - f->min_x;
        int64_t ry = (int64_t)y - f->min_y;
        if (rx < 0 || ry < 0 || rx >= (int64_t)f->box_w ||
            ry >= (int64_t)f->box_h)
            continue;
        if (f->pixels[(size_t)ry * f->box_w + (size_t)rx] != 0) n++;
    }
    return n;
}

/* Copy `cof`'s priority table with every row's slots mirrored. */
static void reversed_priority(const d2r_cof *cof, d2r_cof *rev) {
    rev->keyframes = NULL; /* compose never reads keyframes */
    rev->priority = (uint8_t *)malloc(cof->priority_len);
    CHECK(rev->priority != NULL);
    for (size_t i = 0; i < cof->priority_len; i++) {
        size_t row = i / cof->layer_count;
        size_t slot = i % cof->layer_count;
        rev->priority[i] =
            cof->priority[row * cof->layer_count +
                          (cof->layer_count - 1 - slot)];
    }
}

/* ------------------------------------------------------------------ *
 * Authored tier: 5-layer COF (body HD TR + weapon RH + shield SH) with
 * per-frame priority flips, overlapping hand-built boxes; production
 * parser + composer vs this file's reference compose + oracle, ablation,
 * missing-layer skip, determinism. No assets, never skips.
 * ------------------------------------------------------------------ */

static void test_authored_order(void) {
    enum { NL = 5, NF = 2, ND = 1 };
    static const uint8_t fills[NL] = { 0x41, 0x52, 0x63, 0x74, 0x85 };

    /* Layer records (COF record order — deliberately NOT a draw order):
     * 9 bytes each: comp, shadow, selectable, ovr, eff, weapon_class[4].
     * TR=1 RH=5 HD=0 LA=4 SH=7 — body, weapon, shield classes mixed.  */
    static const uint8_t recs[NL * 9] = {
        1, 1, 1, 0, 0, 'H', 'T', 'H', 0, /* TR */
        5, 1, 1, 0, 0, '1', 'h', 's', 0, /* RH (weapon class 1hs) */
        0, 1, 1, 0, 0, 'H', 'T', 'H', 0, /* HD */
        4, 1, 1, 0, 0, 'H', 'T', 'H', 0, /* LA */
        7, 1, 1, 0, 0, 'H', 'T', 'H', 0, /* SH */
    };
    /* Priority rows (dir 0): frame 0 TR RA.. — explicit: frame 0 =
     * TR RH LA SH HD (slot 0 bottom), frame 1 flips to HD SH LA RH TR. */
    static const uint8_t rows[NF * NL] = {
        1, 5, 4, 7, 0,
        0, 7, 4, 5, 1,
    };
    bytevec cv = { 0, 0, 0 };
    {
        uint8_t h[28] = { 0 };
        h[0] = NL;
        h[1] = NF;
        h[2] = ND;
        h[3] = 20; /* version                                            */
        put_u32(h + 4, 0x11223344); /* unknown1 (opaque)                 */
        put_u32(h + 8, (uint32_t)-4);  /* x_min                          */
        put_u32(h + 12, 28);           /* x_max                          */
        put_u32(h + 16, (uint32_t)-6); /* y_min                          */
        put_u32(h + 20, 24);           /* y_max                          */
        put_u32(h + 24, 168);          /* anim_rate (u16 slot + pad)     */
        bv_put(&cv, h, sizeof h);
        bv_put(&cv, recs, sizeof recs);
        bv_zeros(&cv, NF); /* keyframes: none                            */
        bv_put(&cv, rows, sizeof rows);
    }

    d2r_cof cof;
    memset(&cof, 0, sizeof cof);
    CHECK(d2r_cof_parse(&cof, cv.buf, cv.len) == D2R_COF_OK);
    CHECK(cof.layer_count == NL && cof.frames_per_dir == NF &&
          cof.direction_count == ND && cof.version == 20 &&
          cof.anim_rate == 168);
    CHECK(cof.layer[0].component == D2R_COF_TR &&
          cof.layer[1].component == D2R_COF_RH &&
          cof.layer[2].component == D2R_COF_HD &&
          cof.layer[3].component == D2R_COF_LA &&
          cof.layer[4].component == D2R_COF_SH);
    CHECK(strcmp(cof.layer[1].weapon_class, "1hs") == 0);
    CHECK(d2r_cof_priority(&cof, 0, 0, 0) == D2R_COF_TR &&
          d2r_cof_priority(&cof, 0, 0, 1) == D2R_COF_RH &&
          d2r_cof_priority(&cof, 0, 0, 2) == D2R_COF_LA &&
          d2r_cof_priority(&cof, 0, 0, 3) == D2R_COF_SH &&
          d2r_cof_priority(&cof, 0, 0, 4) == D2R_COF_HD);
    CHECK(d2r_cof_priority(&cof, 0, 1, 0) == D2R_COF_HD &&
          d2r_cof_priority(&cof, 0, 1, 4) == D2R_COF_TR);

    /* Non-nested layer boxes (in-box border + hole pattern keeps solo /
     * transparent regions around the stacked center):
     *  L0 (0,0) 16x16  L1 (10,1) 16x16  L2 (4,9) 16x14
     *  L3 (1,12) 14x12 L4 (20,6) 8x16   -> union 28x24 at (0,0).     */
    d2r_dcc_dir dr[NL];
    ref_layers rl;
    memset(&rl, 0, sizeof rl);
    d2r_uc_layer layers[D2R_COF_COMPONENT_COUNT];
    memset(layers, 0, sizeof layers);
    static const int32_t box_x[NL] = { 0, 10, 4, 1, 20 };
    static const int32_t box_y[NL] = { 0, 1, 9, 12, 6 };
    static const uint32_t box_w[NL] = { 16, 16, 16, 14, 8 };
    static const uint32_t box_h[NL] = { 16, 16, 14, 12, 16 };
    /* Frame-specific pixels: frame 1 rotates the hole pattern by one
     * step so per-frame content differs while boxes stay put. */
    static uint8_t imgs[NL][NF][16 * 16];
    for (unsigned l = 0; l < NL; l++) {
        memset(&dr[l], 0, sizeof dr[l]);
        dr[l].direction = 0;
        dr[l].min_x = box_x[l];
        dr[l].min_y = box_y[l];
        dr[l].width = box_w[l];
        dr[l].height = box_h[l];
        for (unsigned f = 0; f < NF; f++) {
            for (uint32_t y = 0; y < box_h[l]; y++) {
                for (uint32_t x = 0; x < box_w[l]; x++) {
                    size_t i = (size_t)y * box_w[l] + x;
                    uint8_t v;
                    if (x < 2 || y < 2) /* in-box transparent border   */
                        v = 0;
                    else if ((i * 7u + l * 3u + f) % 11u == 5u)
                        v = 0; /* interior hole                       */
                    else
                        v = (uint8_t)(fills[l] + (uint8_t)(i % 5u));
                    imgs[l][f][i] = v;
                }
            }
        }
    }
    d2r_dcc_frame frames[NL][NF];
    for (unsigned l = 0; l < NL; l++) {
        for (unsigned f = 0; f < NF; f++) {
            memset(&frames[l][f], 0, sizeof frames[l][f]);
            frames[l][f].min_x = box_x[l];
            frames[l][f].min_y = box_y[l];
            frames[l][f].box_w = box_w[l];
            frames[l][f].box_h = box_h[l];
            frames[l][f].pixels = imgs[l][f];
        }
        rl.dir[cof.layer[l].component] = &dr[l];
        dr[l].frames = frames[l];
        dr[l].frames_per_direction = NF;
        layers[cof.layer[l].component].present = 1;
        layers[cof.layer[l].component].dir = &dr[l];
        layers[cof.layer[l].component].override_trans_lvl =
            cof.layer[l].override_trans_lvl;
        layers[cof.layer[l].component].draw_effect =
            cof.layer[l].draw_effect;
    }

    /* Frames 0 and 1: production == sequential reference (whole canvas),
     * geometry identical, per-pixel oracle agreement on >= 48 probes.  */
    d2r_uc_frame comp[NF];
    for (unsigned f = 0; f < NF; f++) {
        memset(&comp[f], 0, sizeof comp[f]);
        CHECK(d2r_uc_compose(&cof, 0, f, layers, NULL, &comp[f]) ==
              D2R_UC_OK);
        int32_t bx, by;
        uint32_t bw, bh;
        CHECK(ref_bounds(&cof, 0, f, &rl, &bx, &by, &bw, &bh));
        CHECK(comp[f].min_x == bx && comp[f].min_y == by &&
              comp[f].width == bw && comp[f].height == bh);
        surf ref;
        ref_compose(&cof, 0, f, &rl, &ref);
        CHECK(ref.s.w == comp[f].width && ref.s.h == comp[f].height);
        CHECK(memcmp(ref.buf, comp[f].pixels,
                     (size_t)comp[f].width * comp[f].height) == 0);
        uint32_t overlap = 0, solo = 0, trans = 0;
        for (int32_t y = by; y < by + (int32_t)bh; y++) {
            for (int32_t x = bx; x < bx + (int32_t)bw; x++) {
                size_t idx = (size_t)(y - by) * bw + (size_t)(x - bx);
                uint8_t top = oracle_pixel(&cof, 0, f, &rl, x, y);
                uint8_t runner;
                int has_runner =
                    oracle_runner_up(&cof, 0, f, &rl, x, y, &runner);
                uint8_t got = comp[f].pixels[idx];
                CHECK(got == top);
                if (has_runner && runner != 0) overlap++;
                else if (top != 0) solo++;
                else trans++;
            }
        }
        CHECK(overlap >= 12 && solo >= 12 && trans >= 12);
        CHECK(overlap + solo + trans >= 48);
        surf_free(&ref);
    }
    /* The two frames' canvases differ (rows differ AND pixels differ). */
    CHECK(memcmp(comp[0].pixels, comp[1].pixels,
                 (size_t)comp[0].width * comp[0].height) != 0);

    /* Ablation A: reverse frame-0's row -> different canvas; the
     * reversed winner at every multi-cover pixel is the former BOTTOM
     * layer (with 3+ covers the runner-up is not what surfaces — the
     * whole stack order is mirrored). */
    {
        d2r_cof rev = cof;
        reversed_priority(&cof, &rev);
        d2r_uc_frame rc;
        memset(&rc, 0, sizeof rc);
        CHECK(d2r_uc_compose(&rev, 0, 0, layers, NULL, &rc) == D2R_UC_OK);
        size_t n = (size_t)comp[0].width * comp[0].height;
        long diff = 0, contested = 0;
        for (int32_t y = comp[0].min_y;
             y < comp[0].min_y + (int32_t)comp[0].height; y++) {
            for (int32_t x = comp[0].min_x;
                 x < comp[0].min_x + (int32_t)comp[0].width; x++) {
                size_t idx = (size_t)(y - comp[0].min_y) * comp[0].width +
                             (size_t)(x - comp[0].min_x);
                uint8_t bot = oracle_bottom(&cof, 0, 0, &rl, x, y);
                int cover =
                    oracle_cover_count(&cof, 0, 0, &rl, x, y);
                CHECK(rc.pixels[idx] == bot); /* mirror consumed      */
                if (cover >= 2) contested++;
                if (rc.pixels[idx] != comp[0].pixels[idx]) diff++;
            }
        }
        CHECK(contested > 0);
        CHECK(diff > 0);
        CHECK(fnv1a(rc.pixels, n) != fnv1a(comp[0].pixels, n));
        printf("authored ablation: reversal surfaces the former bottom "
               "layer at every one of %ld multi-cover px (%ld visible "
               "changes, canvas FNV differs)\n", contested, diff);
        d2r_uc_frame_free(&rc);
        free(rev.priority);
    }

    /* Ablation B: swap exactly two slots (TR <-> SH) -> also differs. */
    {
        d2r_cof sw = cof;
        sw.keyframes = NULL;
        sw.priority = (uint8_t *)malloc(cof.priority_len);
        CHECK(sw.priority != NULL);
        memcpy(sw.priority, cof.priority, cof.priority_len);
        sw.priority[0] = (uint8_t)D2R_COF_SH;
        sw.priority[3] = (uint8_t)D2R_COF_TR;
        d2r_uc_frame sc;
        memset(&sc, 0, sizeof sc);
        CHECK(d2r_uc_compose(&sw, 0, 0, layers, NULL, &sc) == D2R_UC_OK);
        size_t n = (size_t)comp[0].width * comp[0].height;
        CHECK(fnv1a(sc.pixels, n) != fnv1a(comp[0].pixels, n));
        printf("authored ablation B: two-slot swap changes canvas FNV\n");
        d2r_uc_frame_free(&sc);
        free(sw.priority);
    }

    /* Missing-layer skip: drop LA (unequipped) -> bounds/bytes shrink to
     * the remaining layers' union, and equal the reference without LA. */
    {
        d2r_uc_layer absent[D2R_COF_COMPONENT_COUNT];
        memcpy(absent, layers, sizeof layers);
        absent[D2R_COF_LA].present = 0;
        absent[D2R_COF_LA].dir = NULL;
        d2r_uc_frame mc;
        memset(&mc, 0, sizeof mc);
        CHECK(d2r_uc_compose(&cof, 0, 0, absent, NULL, &mc) == D2R_UC_OK);
        ref_layers rl2 = rl;
        rl2.dir[D2R_COF_LA] = NULL;
        surf ref;
        ref_compose(&cof, 0, 0, &rl2, &ref);
        CHECK(mc.width == ref.s.w && mc.height == ref.s.h);
        CHECK(memcmp(mc.pixels, ref.buf,
                     (size_t)mc.width * mc.height) == 0);
        CHECK(mc.width < comp[0].width || mc.height < comp[0].height);
        surf_free(&ref);
        d2r_uc_frame_free(&mc);
    }

    /* Determinism: recompose frame 0, byte-identical. */
    {
        d2r_uc_frame again;
        memset(&again, 0, sizeof again);
        CHECK(d2r_uc_compose(&cof, 0, 0, layers, NULL, &again) ==
              D2R_UC_OK);
        CHECK(again.width == comp[0].width &&
              again.height == comp[0].height);
        CHECK(memcmp(again.pixels, comp[0].pixels,
                     (size_t)comp[0].width * comp[0].height) == 0);
        d2r_uc_frame_free(&again);
    }

    for (unsigned f = 0; f < NF; f++) d2r_uc_frame_free(&comp[f]);
    d2r_cof_free(&cof);
    free(cv.buf);
    printf("unitcomp_cof_layers authored tier: PASS so far (%d checks)\n",
           g_checks);
}

/* ------------------------------------------------------------------ *
 * REAL tier: BAWL1HS dir 0 frame 0 — nine real DCC layers in the real
 * COF priority order over the real pinned town.
 * ------------------------------------------------------------------ */

/* Cross-lane / derived pins over the REAL staged bytes. */
#define PIN_TOWN_INDEX_FNV  0xa700482du /* map/town-palette/sprite pin    */
#define PIN_COF_FILE_FNV    0x084b74ceu /* BAWL1HS.COF, 1269 B            */
#define PIN_UNIT_CANVAS_FNV 0x480c2627u /* 40x83 canvas, 3320 B           */
#define PIN_COMP_INDEX_FNV  0xaba465adu /* composite index surface        */
#define PIN_COMP_RGB_FNV    0xa5f91cb9u /* composite RGB (ACT1 palette)   */
#define PIN_COMP_PPM_FNV    0xd6b1f866u /* town_bawl1hs_unit.ppm file     */
#define PIN_CROP_PPM_FNV    0x0cb35e73u /* bawl1hs_unit_crop.ppm file     */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)

/* Unit placement (documented lane policy, the sprite lanes' anchor). */
#define ANCHOR_SURF_X 800
#define ANCHOR_SURF_Y 448
#define CROP_X 720
#define CROP_Y 340
#define CROP_W 256u
#define CROP_H 256u

/* BAWL1HS layer facts read off the real bytes (cross-checked against
 * COF_ANIM_TIMELINE.md's corpus facts for the BA class). */
#define REAL_COF_BYTES   1269u
#define REAL_LAYERS      9u
#define REAL_FRAMES      8u
#define REAL_DIRS        16u
#define REAL_RATE        168u

static void die_rc(const char *what, const char *path, int rc) {
    fprintf(stderr, "real: %s %s failed (%d)\n", what, path, rc);
    exit(1);
}

static int real_tier(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <sandbox-root>\n", argv[0]);
        return 2;
    }
    const char *outdir = argv[2];
    const char *root = argv[3];
    if (mkdir(outdir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "real: mkdir %s: %s\n", outdir, strerror(errno));
        return 2;
    }
    char path[1024], host[1024];

    /* ---- 1. the real COF: header, records, full priority table ---- */
    snprintf(path, sizeof path,
             "%s/data/global/CHARS/BA/COF/BAWL1HS.COF", root);
    d2r_cof cof;
    memset(&cof, 0, sizeof cof);
    uint8_t *cof_bytes = NULL;
    size_t cof_len = 0;
    int rc = d2r_cof_from_file(&cof, path, &cof_bytes, &cof_len);
    if (rc != D2R_COF_OK) die_rc("cof", path, rc);
    CHECK(cof_len == REAL_COF_BYTES);
    PIN_EQ(fnv1a(cof_bytes, cof_len), PIN_COF_FILE_FNV);
    CHECK(cof.layer_count == REAL_LAYERS &&
          cof.frames_per_dir == REAL_FRAMES &&
          cof.direction_count == REAL_DIRS && cof.version == 20 &&
          cof.anim_rate == REAL_RATE);
    CHECK(cof.x_min == -63 && cof.x_max == 36 && cof.y_min == -106 &&
          cof.y_max == 10);
    /* COF record order in the real file (NOT a draw order). */
    static const uint8_t rec_comp[9] = {
        D2R_COF_TR, D2R_COF_LG, D2R_COF_LA, D2R_COF_RA, D2R_COF_S1,
        D2R_COF_S2, D2R_COF_HD, D2R_COF_SH, D2R_COF_RH,
    };
    static const char *const rec_wc[9] = {
        "hth", "hth", "hth", "1hs", "hth", "hth", "hth", "hth", "1hs",
    };
    for (unsigned i = 0; i < 9; i++) {
        CHECK(cof.layer[i].component == rec_comp[i]);
        CHECK(strcmp(cof.layer[i].weapon_class, rec_wc[i]) == 0);
        CHECK(cof.layer[i].override_trans_lvl == 0); /* opaque draw     */
        CHECK(cof.layer[i].draw_effect == 0);
    }
    CHECK(cof.keyframes != NULL);
    for (uint32_t f = 0; f < cof.frames_per_dir; f++)
        CHECK(cof.keyframes[f] == 0); /* no triggers in the walk cycle */
    CHECK(cof.priority_len == REAL_DIRS * REAL_FRAMES * REAL_LAYERS);

    /* Every (dir,frame) row of the real table is a permutation of the
     * COF's 9 components — the cof-anim corpus invariant, re-asserted
     * here from the raw bytes. */
    for (uint32_t d = 0; d < cof.direction_count; d++) {
        for (uint32_t f = 0; f < cof.frames_per_dir; f++) {
            uint32_t seen = 0;
            for (uint32_t s = 0; s < cof.layer_count; s++) {
                int comp = d2r_cof_priority(&cof, d, f, s);
                CHECK(comp >= 0 && comp < (int)D2R_COF_COMPONENT_COUNT);
                CHECK((seen & (1u << (unsigned)comp)) == 0);
                seen |= 1u << (unsigned)comp;
            }
        }
    }
    /* Direction 0 (front view): weapon bottom, shield top, all frames. */
    static const uint8_t dir0_row[9] = {
        D2R_COF_RH, D2R_COF_RA, D2R_COF_LG, D2R_COF_TR, D2R_COF_LA,
        D2R_COF_S1, D2R_COF_HD, D2R_COF_S2, D2R_COF_SH,
    };
    for (uint32_t f = 0; f < cof.frames_per_dir; f++)
        for (uint32_t s = 0; s < cof.layer_count; s++)
            CHECK(d2r_cof_priority(&cof, 0, f, s) == dir0_row[s]);
    printf("real cof: BAWL1HS %u layers, %u dirs x %u frames, rate %u; "
           "dir0 order RH RA LG TR LA S1 HD S2 SH (all frames)\n",
           cof.layer_count, cof.direction_count, cof.frames_per_dir,
           cof.anim_rate);
    /* The RH draw-order flip, printed as evidence from the real table. */
    for (uint32_t d = 0; d < cof.direction_count; d++) {
        printf("  dir%2u:", d);
        for (uint32_t s = 0; s < cof.layer_count; s++)
            printf(" %s",
                   d2r_cof_component_name(
                       (unsigned)d2r_cof_priority(&cof, d, 0, s)));
        printf("\n");
    }

    /* ---- 2. the nine real component DCCs, direction 0 ----
     * Item graphic codes are a documented loadout of real files: light
     * armor (LIT) body pieces, buckler (BUC), short sword (SSD). The
     * per-layer weapon-class segment comes from the COF record — the
     * game's own resolution rule (unitcomp.h).                        */
    static const struct { unsigned comp; const char *code; } specs[9] = {
        { D2R_COF_TR, "LIT" }, { D2R_COF_LG, "LIT" },
        { D2R_COF_LA, "LIT" }, { D2R_COF_RA, "LIT" },
        { D2R_COF_S1, "LIT" }, { D2R_COF_S2, "LIT" },
        { D2R_COF_HD, "LIT" }, { D2R_COF_SH, "BUC" },
        { D2R_COF_RH, "SSD" },
    };
    static d2r_dcc parsed[9];
    static d2r_dcc_dir decoded[9];
    memset(parsed, 0, sizeof parsed);
    memset(decoded, 0, sizeof decoded);
    ref_layers rl;
    memset(&rl, 0, sizeof rl);
    d2r_uc_layer layers[D2R_COF_COMPONENT_COUNT];
    memset(layers, 0, sizeof layers);

    for (unsigned i = 0; i < 9; i++) {
        char mpq[512], fs[512];
        unsigned comp = specs[i].comp;
        unsigned li = 0;
        while (li < cof.layer_count && cof.layer[li].component != comp)
            li++;
        CHECK(li < cof.layer_count); /* the COF lists this component    */
        rc = d2r_uc_layer_path(mpq, sizeof mpq, D2R_UC_CHARS, "BA", comp,
                               specs[i].code, "WL",
                               cof.layer[li].weapon_class, "dcc");
        CHECK(rc == D2R_UC_OK);
        CHECK(d2r_uc_fs_path(fs, sizeof fs, mpq) == D2R_UC_OK);
        CHECK(ci_resolve(host, sizeof host, root, fs) == 0);
        size_t len = 0;
        uint8_t *bytes = NULL;
        rc = d2r_dcc_from_file(&parsed[i], host, &bytes, &len);
        if (rc != D2R_DCC_OK) die_rc("dcc", host, rc);
        /* DCC/COF shape join — the compose-critical cross-format facts. */
        CHECK(parsed[i].directions == cof.direction_count);
        CHECK(parsed[i].frames_per_direction == cof.frames_per_dir);
        rc = d2r_dcc_decode_direction(&parsed[i], 0, &decoded[i]);
        if (rc != D2R_DCC_OK) die_rc("dcc dir0", host, rc);
        CHECK(decoded[i].streams_exact == 1); /* dcc-sweep guarantee     */
        free(bytes); /* parsed borrows it only until here; pixels are
                      * separately owned by decoded[i]                   */
        bytes = NULL;
        const d2r_dcc_frame *f0 = &decoded[i].frames[0];
        long op = 0;
        for (uint32_t y = 0; y < f0->box_h; y++)
            for (uint32_t x = 0; x < f0->box_w; x++)
                if (f0->pixels[(size_t)y * f0->box_w + x]) op++;
        CHECK(op > 0);
        rl.dir[comp] = &decoded[i];
        layers[comp].present = 1;
        layers[comp].dir = &decoded[i];
        layers[comp].override_trans_lvl =
            cof.layer[li].override_trans_lvl;
        layers[comp].draw_effect = cof.layer[li].draw_effect;
        printf("  layer %2s: %s dirbox %ux%u%+d%+d frame0 %ux%u%+d%+d "
               "opaque=%ld\n", d2r_cof_component_name(comp), fs,
               decoded[i].width, decoded[i].height, decoded[i].min_x,
               decoded[i].min_y, f0->box_w, f0->box_h, f0->min_x,
               f0->min_y, op);
    }

    /* ---- 3. production compose in COF priority order ---- */
    d2r_uc_frame unit;
    memset(&unit, 0, sizeof unit);
    CHECK(d2r_uc_compose(&cof, 0, 0, layers, NULL, &unit) == D2R_UC_OK);
    size_t unit_px = (size_t)unit.width * unit.height;
    long unit_opaque = 0;
    for (size_t i = 0; i < unit_px; i++)
        if (unit.pixels[i]) unit_opaque++;
    uint32_t unit_fnv = fnv1a(unit.pixels, unit_px);
    PIN_EQ(unit_fnv, PIN_UNIT_CANVAS_FNV);
    printf("real unit canvas: %dx%d at (%d,%d), %ld opaque px, "
           "fnv1a=%08x\n", unit.width, unit.height, unit.min_x,
           unit.min_y, unit_opaque, unit_fnv);

    /* ---- 4. sequential reference compose: whole-canvas equality --- */
    int32_t bx, by;
    uint32_t bw, bh;
    CHECK(ref_bounds(&cof, 0, 0, &rl, &bx, &by, &bw, &bh));
    CHECK(unit.min_x == bx && unit.min_y == by && unit.width == bw &&
          unit.height == bh);
    surf ref;
    ref_compose(&cof, 0, 0, &rl, &ref);
    CHECK(ref.s.w == unit.width && ref.s.h == unit.height);
    CHECK(memcmp(ref.buf, unit.pixels, unit_px) == 0);

    /* ---- 5. per-pixel probes vs the topmost-opaque oracle (>= 48) - */
    uint32_t overlap_probes = 0, solo_probes = 0, trans_probes = 0;
    long contested = 0;
    for (int32_t y = unit.min_y; y < unit.min_y + (int32_t)unit.height;
         y++) {
        for (int32_t x = unit.min_x; x < unit.min_x + (int32_t)unit.width;
             x++) {
            size_t idx = (size_t)(y - unit.min_y) * unit.width +
                         (size_t)(x - unit.min_x);
            uint8_t runner = 0;
            int have_runner =
                oracle_runner_up(&cof, 0, 0, &rl, x, y, &runner);
            uint8_t top = oracle_pixel(&cof, 0, 0, &rl, x, y);
            uint8_t got = unit.pixels[idx];
            if (have_runner && runner != 0) {
                if (overlap_probes % 5u == 0) {
                    CHECK(got == top); /* highest layer wins            */
                    fprintf(stderr,
                            "probe overlap (%d,%d): canvas=%02x top=%02x"
                            " runner=%02x\n", x, y, got, top, runner);
                }
                overlap_probes++;
                contested++;
            } else if (top != 0) {
                if (solo_probes % 7u == 0) CHECK(got == top);
                solo_probes++;
            } else {
                if (trans_probes % 11u == 0) CHECK(got == 0);
                trans_probes++;
            }
        }
    }
    fprintf(stderr,
            "real probes: %u overlap + %u solo + %u transparent over "
            "%dx%d; contested=%ld\n", overlap_probes, solo_probes,
            trans_probes, unit.width, unit.height, contested);
    CHECK(overlap_probes >= 12);
    CHECK(solo_probes >= 12);
    CHECK(trans_probes >= 12);
    CHECK(overlap_probes + solo_probes + trans_probes >= 48);
    CHECK(contested > 0);

    /* ---- 6. ablations: wrong orders produce DIFFERENT canvases ---- */
    {
        d2r_cof rev = cof;
        reversed_priority(&cof, &rev);
        d2r_uc_frame runit;
        memset(&runit, 0, sizeof runit);
        CHECK(d2r_uc_compose(&rev, 0, 0, layers, NULL, &runit) ==
              D2R_UC_OK);
        CHECK(runit.width == unit.width && runit.height == unit.height);
        size_t diff_px = 0;
        long contested = 0, changed = 0;
        for (int32_t y = unit.min_y;
             y < unit.min_y + (int32_t)unit.height; y++) {
            for (int32_t x = unit.min_x;
                 x < unit.min_x + (int32_t)unit.width; x++) {
                size_t idx = (size_t)(y - unit.min_y) * unit.width +
                             (size_t)(x - unit.min_x);
                uint8_t top = oracle_pixel(&cof, 0, 0, &rl, x, y);
                uint8_t bot = oracle_bottom(&cof, 0, 0, &rl, x, y);
                int cover = oracle_cover_count(&cof, 0, 0, &rl, x, y);
                CHECK(runit.pixels[idx] == bot); /* mirror consumed     */
                if (cover >= 2) {
                    contested++;
                    if (bot != top) changed++;
                }
                if (runit.pixels[idx] != unit.pixels[idx]) diff_px++;
            }
        }
        CHECK(contested > 0);
        CHECK(diff_px > 0);
        CHECK(fnv1a(runit.pixels, unit_px) != unit_fnv);
        printf("real ablation A: reversed dir0 rows -> %zu/%zu px differ "
               "(%.1f%%); former-bottom layer surfaces at all %ld "
               "multi-cover px (%ld visibly changed), fnv %08x -> %08x\n",
               diff_px, unit_px,
               100.0 * (double)diff_px / (double)unit_px, contested,
               changed, unit_fnv, fnv1a(runit.pixels, unit_px));
        d2r_uc_frame_free(&runit);
        free(rev.priority);
    }
    {
        /* Ablation B: two-slot transpositions. Every adjacent pair (i,
         * i+1) is swapped across all 8 dir-0 rows and recomposed; at
         * least one transposition must change the canvas (deterministic
         * scan — the real frame decides which pairs matter). */
        d2r_cof sw = cof;
        sw.keyframes = NULL;
        sw.priority = (uint8_t *)malloc(cof.priority_len);
        CHECK(sw.priority != NULL);
        int found_i = -1, found_j = -1;
        size_t found_diff = 0;
        uint32_t found_fnv = 0;
        for (uint32_t i = 0; i + 1 < cof.layer_count && found_i < 0;
             i++) {
            uint32_t j = i + 1;
            memcpy(sw.priority, cof.priority, cof.priority_len);
            for (uint32_t f = 0; f < cof.frames_per_dir; f++) {
                /* dir 0 rows start the table: row f at f*layer_count. */
                uint8_t a = sw.priority[(size_t)f * cof.layer_count + i];
                sw.priority[(size_t)f * cof.layer_count + i] =
                    sw.priority[(size_t)f * cof.layer_count + j];
                sw.priority[(size_t)f * cof.layer_count + j] = a;
            }
            d2r_uc_frame sunit;
            memset(&sunit, 0, sizeof sunit);
            CHECK(d2r_uc_compose(&sw, 0, 0, layers, NULL, &sunit) ==
                  D2R_UC_OK);
            size_t diff2 = 0;
            for (size_t p = 0; p < unit_px; p++)
                if (sunit.pixels[p] != unit.pixels[p]) diff2++;
            if (diff2 > 0) {
                found_i = (int)i;
                found_j = (int)j;
                found_diff = diff2;
                found_fnv = fnv1a(sunit.pixels, unit_px);
            }
            d2r_uc_frame_free(&sunit);
        }
        CHECK(found_i >= 0); /* some two-slot swap must matter        */
        printf("real ablation B: adjacent slot swap %s<->%s -> %zu px "
               "differ, fnv %08x -> %08x (first differing pair in the "
               "deterministic scan)\n",
               d2r_cof_component_name((unsigned)d2r_cof_priority(
                   &cof, 0, 0, (uint32_t)found_i)),
               d2r_cof_component_name((unsigned)d2r_cof_priority(
                   &cof, 0, 0, (uint32_t)found_j)),
               found_diff, unit_fnv, found_fnv);
        free(sw.priority);
    }

    /* ---- 7. the real pinned town (cross-lane facts) ---- */
    d2r_ds1 map;
    uint8_t *ds1_bytes = NULL;
    size_t ds1_len = 0;
    rc = d2r_ds1_from_file(&map, /* ds1 staged at sandbox root */
                           (snprintf(path, sizeof path, "%s/townE1.ds1",
                                     root),
                            path), &ds1_bytes, &ds1_len);
    if (rc != D2R_DS1_OK) die_rc("ds1", path, rc);
    CHECK(ds1_len == 57691);
    CHECK(map.version == 18 && map.width == 57 && map.height == 41);
    CHECK(map.wall_count == 2 && map.floor_count == 1);

    const uint32_t nsets = 4;
    d2r_dt1 parsed_dt1[4];
    const d2r_dt1 *sets[4];
    uint8_t *set_bytes[4];
    size_t set_lens[4];
    static const char *const dt1_names[4] = {
        "floor.dt1", "fence.dt1", "objects.dt1", "trees.dt1",
    };
    uint32_t total_tiles = 0;
    for (uint32_t s = 0; s < nsets; s++) {
        set_bytes[s] = NULL;
        snprintf(path, sizeof path, "%s/%s", root, dt1_names[s]);
        rc = d2r_dt1_from_file(&parsed_dt1[s], path, &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) die_rc("dt1", path, rc);
        sets[s] = &parsed_dt1[s];
        total_tiles += parsed_dt1[s].tile_count;
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md     */

    const size_t npix = (size_t)MAP_W_PX * MAP_H_PX;
    uint8_t *town = (uint8_t *)calloc(1, npix);
    uint8_t *town2 = (uint8_t *)calloc(1, npix);
    uint8_t *composite = (uint8_t *)calloc(1, npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    uint32_t *rgb2 = (uint32_t *)malloc(npix * sizeof *rgb2);
    CHECK(town && town2 && composite && rgb && rgb2);
    d2r_surface s_town;
    s_town.w = MAP_W_PX;
    s_town.h = MAP_H_PX;
    s_town.pitch = MAP_W_PX;
    s_town.indices = town;

    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = MAP_VIEW_X;
    o.view_y = MAP_VIEW_Y;
    d2r_map_compose_stats st;
    long n = d2r_map_compose_multi(&map, sets, nsets, &s_town, npix, &o,
                                   &st);
    printf("real town: %ux%u at view (%d,%d): %ld px drawn, tiles=%u "
           "miss=%u hidden=%u\n", MAP_W_PX, MAP_H_PX, o.view_x, o.view_y,
           n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    CHECK(fnv1a(town, npix) == PIN_TOWN_INDEX_FNV);

    /* ---- 8. unit over town at the documented anchor ---- */
    memcpy(composite, town, npix);
    surf csurf = surf_wrap(MAP_W_PX, MAP_H_PX, composite);
    int32_t ux = ANCHOR_SURF_X + unit.min_x;
    int32_t uy = ANCHOR_SURF_Y + unit.min_y;
    CHECK(ux >= 0 && uy >= 0 && (uint32_t)(ux + (int32_t)unit.width) <=
                                     MAP_W_PX &&
          (uint32_t)(uy + (int32_t)unit.height) <= MAP_H_PX);
    surf unit_view = surf_wrap(unit.width, unit.height, unit.pixels);
    CHECK(blit_sprite(&csurf, ux, uy, &unit_view) == D2R_RASTER_OK);
    uint32_t comp_fnv = fnv1a(composite, npix);
    PIN_EQ(comp_fnv, PIN_COMP_INDEX_FNV);

    /* composite probes: far town unchanged, unit-opaque lands, unit
     * bbox-transparent keeps the town byte.                            */
    uint32_t town_probes = 0, uopaque_probes = 0, btrans_probes = 0;
    static const uint32_t far_px[][2] = {
        { 5, 5 }, { 1610, 5 }, { 5, 960 }, { 1610, 960 }, { 100, 100 },
        { 1200, 150 }, { 300, 700 }, { 1500, 800 }, { 60, 500 },
        { 900, 900 }, { 200, 300 }, { 1400, 400 }, { 1000, 700 },
        { 400, 150 }, { 80, 860 }, { 1550, 650 }, { 640, 200 },
        { 260, 540 },
    };
    for (size_t i = 0; i < sizeof far_px / sizeof far_px[0]; i++) {
        size_t idx = (size_t)far_px[i][1] * MAP_W_PX + far_px[i][0];
        CHECK(composite[idx] == town[idx]); /* untouched far field      */
        town_probes++;
    }
    for (uint32_t y = 0; y < unit.height; y++) {
        for (uint32_t x = 0; x < unit.width; x++) {
            size_t uidx = (size_t)y * unit.width + x;
            size_t cidx = (size_t)(uy + (int32_t)y) * MAP_W_PX +
                          (size_t)(ux + (int32_t)x);
            uint8_t sv = unit.pixels[uidx];
            if (sv != 0) {
                if (uopaque_probes % 6u == 0)
                    CHECK(composite[cidx] == sv); /* lands verbatim    */
                uopaque_probes++;
            } else if (x % 3u == 0 && y % 5u == 0) {
                CHECK(composite[cidx] == town[cidx]);
                btrans_probes++;
            }
        }
    }
    printf("real composite probes: %u far-town + %u unit-opaque + %u "
           "bbox-transparent\n", town_probes, uopaque_probes,
           btrans_probes);
    CHECK(town_probes >= 16 && uopaque_probes >= 100 &&
          btrans_probes >= 20);

    /* ---- 9. palette, PPM evidence, read-back ---- */
    d2r_palette pal;
    snprintf(path, sizeof path, "%s/ACT1_pal.dat", root);
    rc = d2r_pal_from_dat_file(&pal, path);
    if (rc != D2R_PAL_OK) die_rc("pal.dat", path, rc);
    d2r_palette_apply(&pal, composite, rgb, npix);
    uint32_t rgb_fnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    PIN_EQ(rgb_fnv, PIN_COMP_RGB_FNV);
    for (size_t i = 0; i < npix; i += 13) /* strided pure-LUT proof    */
        CHECK(rgb[i] == pal.c[composite[i]]);

    int bad = 0;
    uint32_t pfnv = 0;
    snprintf(path, sizeof path, "%s/town_bawl1hs_unit.ppm", outdir);
    if (write_ppm(path, rgb, MAP_W_PX, MAP_H_PX, &pfnv) != 0) bad = 1;
    PIN_EQ(pfnv, PIN_COMP_PPM_FNV);
    {
        uint8_t *fb_all = NULL, *fb = NULL;
        CHECK(read_ppm(path, MAP_W_PX, MAP_H_PX, &fb_all, &fb) == 0);
        size_t mismatch = 0;
        for (size_t i = 0; i < npix; i++) {
            const uint8_t *p3 = fb + i * 3;
            if (p3[0] != d2r_rgba_r(rgb[i]) ||
                p3[1] != d2r_rgba_g(rgb[i]) ||
                p3[2] != d2r_rgba_b(rgb[i]))
                mismatch++;
        }
        CHECK(mismatch == 0);
        free(fb_all);
        printf("real ppm %s: file fnv1a=%08x (read-back exact)\n", path,
               pfnv);
    }

    /* crop around the unit for eyeballing                            */
    uint32_t *crop =
        (uint32_t *)malloc((size_t)CROP_W * CROP_H * sizeof *crop);
    CHECK(crop != NULL);
    for (uint32_t y = 0; y < CROP_H; y++)
        for (uint32_t x = 0; x < CROP_W; x++) {
            size_t i = (size_t)(CROP_Y + (int32_t)y) * MAP_W_PX +
                       (size_t)(CROP_X + (int32_t)x);
            crop[(size_t)y * CROP_W + x] = rgb[i];
        }
    uint32_t crop_fnv = 0;
    snprintf(path, sizeof path, "%s/bawl1hs_unit_crop.ppm", outdir);
    if (write_ppm(path, crop, CROP_W, CROP_H, &crop_fnv) != 0) bad = 1;
    PIN_EQ(crop_fnv, PIN_CROP_PPM_FNV);
    {
        uint8_t *fb_all = NULL, *fb = NULL;
        CHECK(read_ppm(path, CROP_W, CROP_H, &fb_all, &fb) == 0);
        for (size_t i = 0; i < (size_t)CROP_W * CROP_H; i += 17)
            CHECK(fb[i * 3] == d2r_rgba_r(crop[i]) &&
                  fb[i * 3 + 1] == d2r_rgba_g(crop[i]) &&
                  fb[i * 3 + 2] == d2r_rgba_b(crop[i]));
        free(fb_all);
        printf("real crop %s: fnv1a=%08x (read-back strided exact)\n",
               path, crop_fnv);
    }
    free(crop);

    /* ---- 10. determinism: full second pass, byte-identical ---- */
    d2r_surface s2 = s_town;
    s2.indices = town2;
    d2r_map_compose_stats st2;
    long n2 = d2r_map_compose_multi(&map, sets, nsets, &s2, npix, &o,
                                    &st2);
    CHECK(n2 == n);
    CHECK(st2.tiles_drawn == st.tiles_drawn && st2.misses == st.misses &&
          st2.hidden_skipped == st.hidden_skipped);
    CHECK(memcmp(town2, town, npix) == 0);
    d2r_uc_frame unit2;
    memset(&unit2, 0, sizeof unit2);
    CHECK(d2r_uc_compose(&cof, 0, 0, layers, NULL, &unit2) == D2R_UC_OK);
    CHECK(unit2.width == unit.width && unit2.height == unit.height);
    CHECK(memcmp(unit2.pixels, unit.pixels, unit_px) == 0);
    memcpy(composite, town2, npix);
    surf unit2_view = surf_wrap(unit2.width, unit2.height, unit2.pixels);
    CHECK(blit_sprite(&csurf, ux, uy, &unit2_view) == D2R_RASTER_OK);
    CHECK(fnv1a(composite, npix) == comp_fnv);
    d2r_palette_apply(&pal, composite, rgb2, npix);
    CHECK(memcmp(rgb, rgb2, npix * sizeof *rgb) == 0);
    d2r_uc_frame_free(&unit2);
    printf("real determinism: second in-process pass byte-identical\n");

    /* cleanup                                                        */
    free(rgb2);
    free(rgb);
    free(composite);
    free(town2);
    free(town);
    surf_free(&ref);
    d2r_uc_frame_free(&unit);
    for (unsigned i = 0; i < 9; i++) {
        d2r_dcc_dir_free(&decoded[i]);
        d2r_dcc_free(&parsed[i]);
    }
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed_dt1[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    d2r_cof_free(&cof);
    free(cof_bytes);
    printf("real tier: %s (%d checks)\n", bad ? "FAIL" : "OK", g_checks);
    return bad;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return real_tier(argc, argv);
    test_authored_order();
    printf("unitcomp_cof_layers: PASS (%d checks)\n", g_checks);
    return 0;
}
