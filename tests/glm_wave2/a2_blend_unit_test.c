/* a2_blend_unit_test.c — animate MPA2HTH (greater mummy attack2) FAITHFULLY
 * (wave-44 bench #22, lane glm2-a2-blend-unit). The attack-mode lane
 * (attack_mode_triggers_test.c) honestly SKIPPED A2 pixels: its S5/S6
 * layers carry override_trans_lvl=1 / draw_effect=3 (SCREEN blend), which
 * misdraw if drawn opaque. This lane closes that gap: it consumes the
 * RUNTIME blend blits (d2r_blend_blit_total / d2r_blend_blit_skip0,
 * runtime/src/pl2_shade.c — READ-ONLY) with the REAL ACT1 PL2 SCREEN
 * table (0x33500, row = source index, column = background, per
 * d2pal.h/GFX_FORMATS.md) to composite the full A2 sequence: the 3
 * opaque layers (TR/LA/RA) plus S5/S6 as SCREEN-blend layers at their
 * COF priority slots, over the real composed town.
 *
 * Dependencies (all LANDED, consumed read-only): cof/animdata/dc6/
 * map_compose/ds1/dt1/tile_blit/raster/palette/d2pal (attack-mode lane
 * compile set) + pl2_shade (shade-blit-promotion lane). Town pin
 * a700482d and the A2 data-tier facts (17 frames, speed 184, trigger
 * frame 7 -> 0x02, dir0 order TR>LA>RA>S5>S6, S5/S6 ovr=1/eff=3) carry
 * over from attack_mode_triggers_test.c as cross-lane assertions.
 *
 * Build & run (standalone lane test, NOT under make test/runtime —
 * composes production modules; stdlib only, deterministic):
 *
 *   cc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/a2_blend_unit_test.c runtime/src/pl2_shade.c \
 *     runtime/src/cof.c runtime/src/animdata.c runtime/src/dc6.c \
 *     runtime/src/map_compose.c runtime/src/ds1.c runtime/src/dt1.c \
 *     runtime/src/tile_blit.c runtime/src/raster.c runtime/src/palette.c \
 *     runtime/src/d2pal.c
 *   ./out                       # plumbing tier: blend blits vs closed form
 *
 * Real tier (real assets staged READ-ONLY under build/glm2-a2-blend-unit/
 * via reflink copies + tools/mpq.py extraction; PPMs under build/ only):
 *
 *   ./out REAL <outdir> <townE1.ds1> <ACT1_pal.dat> <ACT1_Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPA2HTH.COF> <AnimData.d2> <MPTRLITA2HTH.DC6> \
 *        <MPLALITA2HTH.DC6> <MPRALITA2HTH.DC6> <MPS5LITA2HTH.DC6> \
 *        <MPS6LITA2HTH.DC6>
 *
 * WHAT IS PROVEN (stated, then asserted):
 *  - Full A2 COF cycle: 17 frames (frames_per_dir), 8 dirs, speed 184,
 *    AnimData trigger table asserted (exactly frame 7 -> code 0x02;
 *    keyframes == events; rate == speed; fps 17; cycle 23652.17 ms,
 *    non-integral: 4352000 % 184 == 32). All 136 priority rows are
 *    permutations; every dir constant over its cycle; 4 distinct dir
 *    orders; dir0 draws TR>LA>RA>S5>S6 (bottom->top).
 *  - Faithful blending: S5/S6 layers composite through the runtime
 *    d2r_blend_blit_total with the real PL2 screen table at their
 *    priority slots; TR/LA/RA composite opaque (transparent index 0)
 *    via raster_blit. Per frame, the whole 1616x968 composite equals a
 *    SEQUENTIAL recompose done with direct table lookups (memcmp) —
 *    the runtime blit == raw table semantics on real A2 pixels.
 *  - total == skip0 on this table, proven per frame whole-surface: the
 *    real screen table's row 0 (source index 0) is the identity
 *    (asserted from the table bytes), so blending total-style over
 *    sprite-transparent pixels is a no-op and the two runtime policies
 *    coincide on real data.
 *  - Ablation (the blend is LOAD-BEARING): the oracle runs TWICE per
 *    frame — a blended walk and an opaque-S5/S6 walk. The production
 *    opaque ablation equals the opaque walk whole-surface (memcmp),
 *    and the opaque-drawn image differs from the blended composite at
 *    the walks' final-value diffs (counted + printed per frame,
 *    nonzero across the cycle). Drawing A2 opaquely IS a misdraw —
 *    quantified.
 *  - >= 8 probe pixels per frame (3 far + classified sprite probes:
 *    blend probes assert composite == direct screen-table chain ==
 *    oracle and differ from the opaque ablation; opaque probes assert
 *    the plain top-writer value), plus the RGB LUT relation sampled
 *    per frame.
 *  - FNV-1a pins: town cross-lane pin, per-layer frame-0 decodes,
 *    per-frame composite/ablation/PPM whole-surface pins. Rerun x2
 *    byte-identical; gcc == clang; ASan+UBSan clean.
 *  - HONEST LABELS: the blend is the PL2 TABLE's semantics (indexed
 *    lookup, row=source/col=background — the documented d2pal.h
 *    layout; the original engine's operand order stays a binary-side
 *    question). effect 3 -> the screen table follows the documented
 *    .pl2 transform-group order (cof.h enum), not a binary-verified
 *    consumer. No RGB screen-formula equivalence is claimed (frame-0
 *    ideal-vs-table RGB is PRINTED as characterization only). The .dat
 *    palette feeds RGB/PPMs; blends live purely in index space.
 *    Placement IN PLACE at the sprite-over-map anchor (800,448) and
 *    direction 0 (COF-dir == DC6-dir identity) are lane policy.
 *    Pixel truth is INTRA-PIPELINE (production path vs independent
 *    sequential recompose), not a claim against the original renderer.
 *
 * Pin derivation: build with -DA2_PINS_UNVERIFIED to print the actual
 * FNVs instead of asserting them (how every pin below was got).
 */

#include "d2r/animdata.h"
#include "d2r/cof.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/map_compose.h"
#include "d2r/pl2_shade.h"
#include "d2r/raster.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ------------------------------------------------------------------ *
 * Tiny test utilities (per attack_mode_triggers_test.c conventions)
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

#ifdef A2_PINS_UNVERIFIED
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

typedef struct { d2r_surface s; uint8_t *buf; size_t bytes; } surf;

/* One decoded layer frame: w x h indices at offsets (ox, oy). */
typedef struct {
    uint32_t w, h;
    int32_t ox, oy;
    uint8_t *px; /* w*h bytes, 0 = transparent */
} lframe;

/* Bottom-left union box (x0 = min(ox), y0 = min(-oy-h), etc.). */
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

/* Transparent-index-0 blit of one decoded frame onto a surface. */
static int blit_frame(surf *dst, int32_t dx, int32_t dy, const lframe *l) {
    d2r_raster_rect full = { 0, 0, l->w, l->h };
    d2r_surface ps;
    ps.w = l->w;
    ps.h = l->h;
    ps.pitch = l->w;
    ps.indices = l->px;
    return d2r_raster_blit(&dst->s, dst->bytes, dx, dy, &ps,
                           (size_t)l->w * l->h, &full,
                           &(d2r_raster_blit_options){ 0, 1, 0 });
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
                    uint8_t **out_all, size_t *out_all_len,
                    uint8_t **out_px, size_t *out_px_len) {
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
 * PLUMBING TIER (stdlib-only, no game bytes): the runtime blend blits
 * against a closed-form authored table, the skip-0 policy, in-place
 * aliasing, the error contract, and the FNV self-check.
 * ------------------------------------------------------------------ */

static void test_plumbing(void) {
    /* FNV-1a 32-bit known vectors. */
    CHECK(fnv1a((const uint8_t *)"", 0) == 2166136261u);
    CHECK(fnv1a((const uint8_t *)"a", 1) == 0xe40c292cu);

    /* Authored closed-form table: t[src*256+dst] = (src+dst)/2. */
    static uint8_t t[65536];
    for (unsigned s = 0; s < 256; s++)
        for (unsigned d = 0; d < 256; d++)
            t[s * 256u + d] = (uint8_t)((s + d) >> 1);

    static uint8_t src[256], dst[256], want[256];
    for (unsigned i = 0; i < 256; i++) {
        src[i] = (uint8_t)(i * 7u + 3u);
        dst[i] = (uint8_t)(i * 13u + 11u);
        want[i] = t[(size_t)src[i] * 256u + dst[i]];
    }
    uint8_t out[256];

    /* TOTAL policy: every source byte maps. */
    memcpy(out, dst, sizeof out);
    CHECK(d2r_blend_blit_total(out, src, 256, t) == 256);
    CHECK(memcmp(out, want, sizeof out) == 0);

    /* SKIP0 policy: source-0 pixels keep the destination byte. */
    static uint8_t src0[256], want0[256];
    unsigned nz = 0;
    for (unsigned i = 0; i < 256; i++) {
        src0[i] = (i % 3u == 0) ? 0 : src[i];
        want0[i] = src0[i] ? t[(size_t)src0[i] * 256u + dst[i]] : dst[i];
        if (src0[i]) nz++;
    }
    memcpy(out, dst, sizeof out);
    CHECK(d2r_blend_blit_skip0(out, src0, 256, t) == (long)nz);
    CHECK(memcmp(out, want0, sizeof out) == 0);

    /* n == 0: success, no writes. */
    memcpy(out, dst, sizeof out);
    CHECK(d2r_blend_blit_total(out, src, 0, t) == 0);
    CHECK(d2r_blend_blit_skip0(out, src, 0, t) == 0);
    CHECK(memcmp(out, dst, sizeof out) == 0);

    /* NULL argument contract. */
    CHECK(d2r_blend_blit_total(NULL, src, 4, t) == -D2R_PL2_SHADE_ERR_ARG);
    CHECK(d2r_blend_blit_total(out, NULL, 4, t) == -D2R_PL2_SHADE_ERR_ARG);
    CHECK(d2r_blend_blit_total(out, src, 4, NULL) == -D2R_PL2_SHADE_ERR_ARG);
    CHECK(d2r_blend_blit_skip0(NULL, src0, 4, t) == -D2R_PL2_SHADE_ERR_ARG);
    CHECK(d2r_blend_blit_skip0(out, NULL, 4, t) == -D2R_PL2_SHADE_ERR_ARG);
    CHECK(d2r_blend_blit_skip0(out, src0, 4, NULL) == -D2R_PL2_SHADE_ERR_ARG);

    /* In-place dst == src: each pixel reads before it writes. */
    static uint8_t inpl[256], inpl_want[256];
    unsigned nz_src = 0;
    for (unsigned i = 0; i < 256; i++) {
        inpl_want[i] = src[i] ? t[(size_t)src[i] * 256u + src[i]] : src[i];
        if (src[i]) nz_src++;
    }
    memcpy(inpl, src, sizeof inpl);
    CHECK(d2r_blend_blit_skip0(inpl, inpl, 256, t) == (long)nz_src);
    CHECK(memcmp(inpl, inpl_want, sizeof inpl) == 0);

    /* The effect-table contract the real tier relies on (cof.h). */
    CHECK(D2R_COF_EFFECT_SCREEN == 3);

    printf("a2_blend_unit: plumbing PASS (%d checks)\n", g_checks);
}

/* ------------------------------------------------------------------ *
 * REAL tier facts (cross-lane pins from attack_mode_triggers_test.c)
 * ------------------------------------------------------------------ */

#define MAP_W_PX 1616u
#define MAP_H_PX 968u
#define MAP_VIEW_X (-672)
#define MAP_VIEW_Y (-64)
#define PIN_MAP_INDEX_FNV 0xa700482du /* map-compose/town-palette pin    */

#define MPA2_FRAMES 17u
#define MPA2_DIRS    8u
#define MPA2_RATE  184u
#define MPA2_TRIGGER_FRAME 7u
#define MPA2_TRIGGER_CODE  0x02u
#define A2_LAYERS  5u
#define A2_N MPA2_FRAMES /* one full COF cycle                       */

/* Attack IN PLACE at the sprite-over-map anchor (lane policy). */
#define ATK_X0 800
#define ATK_Y0 448

/* File order as passed on the command line: TR LA RA S5 S6. */
static const uint8_t file_comp[A2_LAYERS] = {
    D2R_COF_TR, D2R_COF_LA, D2R_COF_RA, D2R_COF_S5, D2R_COF_S6
};
static const char *file_label[A2_LAYERS] = { "TR", "LA", "RA", "S5", "S6" };

#ifndef PIN_F0
#define PIN_F0                                                                  \
    {                                                                           \
        0xd4d0a3efu, 0x07bef940u, 0x91ce3f84u, 0x18ae9186u, 0xde29febcu         \
    }
#endif
#ifndef PIN_R_COMP
#define PIN_R_COMP                                                              \
    {                                                                           \
        0x4584529au, 0x04f66b63u, 0x9c0fd5e9u, 0x666dc814u, 0x018bf389u,        \
            0x04f00ae3u, 0xefe97183u, 0x5dc1c816u, 0xa72b5625u, 0x7678da3fu,    \
            0x5254854du, 0xd88d317fu, 0x99226a27u, 0x784d805bu, 0x09efca56u,    \
            0x710c5953u, 0x7376cb9fu                                            \
    }
#endif
#ifndef PIN_R_ABL
#define PIN_R_ABL                                                               \
    {                                                                           \
        0xb9a9f29fu, 0x84f16cbcu, 0xe28ca244u, 0x3d9f0d4eu, 0xf5e7cc24u,        \
            0x2cedb50eu, 0x79e8722bu, 0xbf9a67c0u, 0x446bddc3u, 0x92b6f32du,    \
            0xbbaa50d5u, 0x4401a131u, 0x0f772c5bu, 0x96d37c8bu, 0x732e39a8u,    \
            0x8e6af12du, 0x620d6f13u                                            \
    }
#endif
#ifndef PIN_R_PPM
#define PIN_R_PPM                                                               \
    {                                                                           \
        0x338e7ff6u, 0x7f098356u, 0x7a6501f5u, 0x80ee3b20u, 0x7794252bu,        \
            0xf344959bu, 0xbe89c0c3u, 0xc271fe6fu, 0x9e1668dfu, 0xc6807083u,    \
            0x361c199bu, 0x5383f732u, 0x194b15a2u, 0x41fcb13au, 0xf6f20c0eu,    \
            0xf90f05beu, 0x58f3e01au                                            \
    }
#endif

/* Trigger-table extraction (144-byte convention; the cof-anim corpus
 * invariant "events beyond frames_per_dir are zero" re-asserted). */
typedef struct { uint32_t frame; uint8_t code; } trig;

static uint32_t extract_triggers(const d2r_animdata_record *rec, trig *out,
                                 uint32_t max) {
    uint32_t n = 0;
    for (uint32_t f = 0; f < D2R_ANIMDATA_EVENT_COUNT; f++) {
        if (!rec->events[f]) continue;
        CHECK(f < rec->frames_per_dir);
        if (n < max) {
            out[n].frame = f;
            out[n].code = rec->events[f];
        }
        n++;
    }
    return n;
}

/* Per-pixel expectation at one surface pixel: walk the draw order
 * bottom -> top with direct table lookups (the independent oracle
 * semantics, restricted to one pixel). Records the final value, the
 * top writer's kind (0 = town only, 1 = opaque, 2 = screen blend),
 * its source pixel and the background it blended over. */
typedef struct {
    int kind;
    uint8_t value, src, pre;
    int file; /* top writer's file index, -1 = none */
} pexp;

static pexp expected_at(const uint8_t *town, int32_t ax, int32_t ay,
                        const lframe *fr, const uint8_t *is_blend,
                        const uint8_t *order, const uint8_t *screen,
                        uint32_t x, uint32_t y) {
    pexp e;
    e.kind = 0;
    e.value = town[(size_t)y * MAP_W_PX + x];
    e.src = 0;
    e.pre = 0;
    e.file = -1;
    for (uint32_t s = 0; s < A2_LAYERS; s++) {
        const lframe *l = &fr[order[s]];
        int32_t lx = (int32_t)x - (ax + l->ox);
        int32_t ly = (int32_t)y - (ay - l->oy - (int32_t)l->h);
        if (lx < 0 || ly < 0 ||
            (uint32_t)lx >= l->w || (uint32_t)ly >= l->h)
            continue;
        uint8_t v = l->px[(size_t)ly * l->w + (uint32_t)lx];
        if (!v) continue;
        e.file = (int)order[s];
        if (is_blend[order[s]]) {
            e.pre = e.value;
            e.value = screen[(size_t)v * 256u + e.value];
            e.kind = 2;
        } else {
            e.value = v;
            e.kind = 1;
        }
        e.src = v;
    }
    return e;
}

static int smoke_real(int argc, char **argv) {
    if (argc < 17) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <Pal.PL2> "
                "<floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> "
                "<MPA2HTH.COF> <AnimData.d2> <TR.dc6> <LA.dc6> <RA.dc6> "
                "<S5.dc6> <S6.dc6>\n",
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
    printf("a2_blend_unit: ds1 %s: %zu B, v%d %ux%u walls=%u floors=%u\n",
           argv[3], ds1_len, map.version, map.width, map.height,
           map.wall_count, map.floor_count);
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
        rc = d2r_dt1_from_file(&parsed[s], argv[6 + s], &set_bytes[s],
                               &set_lens[s]);
        if (rc != D2R_DT1_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[6 + s],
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
    uint8_t *seqa = (uint8_t *)calloc(1, npix);
    uint8_t *abl = (uint8_t *)calloc(1, npix);
    uint8_t *skipv = (uint8_t *)calloc(1, npix);
    uint32_t *rgb = (uint32_t *)malloc(npix * sizeof *rgb);
    CHECK(town && composite && seq && seqa && abl && skipv && rgb);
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
    printf("a2_blend_unit: compose %ux%u at view (%d,%d): %ld px, "
           "drawn=%u miss=%u hidden=%u\n", MAP_W_PX, MAP_H_PX, o.view_x,
           o.view_y, n, st.tiles_drawn, st.misses, st.hidden_skipped);
    CHECK(n == 1342110);
    CHECK(st.tiles_drawn == 132 && st.misses == 9187 &&
          st.hidden_skipped == 29);
    CHECK(fnv1a(town, npix) == PIN_MAP_INDEX_FNV);
    printf("a2_blend_unit: town index fnv1a=%08x (pin a700482d, "
           "cross-lane)\n", fnv1a(town, npix));

    /* ---- the REAL PL2 screen blend table ---- */
    d2r_pl2 pl2;
    memset(&pl2, 0, sizeof pl2);
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[5], d2r_pal_errstr(rc));
        return 1;
    }
    printf("a2_blend_unit: PL2 %s: %zu B (modern), screen table @0x33500\n",
           argv[5], pl2_len);
    CHECK(pl2_len == D2R_PL2_SIZE);
    CHECK(pl2.screen != NULL);
    CHECK(pl2.blend25 != NULL && pl2.blend50 != NULL &&
          pl2.blend75 != NULL && pl2.multiplicative != NULL);
    /* Row 0 (source index 0) IS the identity on the real table: blending
     * total-style over sprite-transparent pixels is a no-op, so the two
     * runtime policies (total / skip0) coincide — asserted from the raw
     * table bytes here and proven per frame on real pixels below.       */
    for (unsigned i = 0; i < 256; i++)
        CHECK(pl2.screen[i] == (uint8_t)i);
    /* The diagonal is NOT the identity (unlike the shade LUT 31): a
     * self-blend would change pixels — honest boundary note.          */
    int diag_differs = 0;
    for (unsigned i = 1; i < 256; i++)
        if (pl2.screen[i * 256u + i] != (uint8_t)i) diag_differs = 1;
    CHECK(diag_differs);
    {
        unsigned noop_entries = 0;
        for (unsigned s = 0; s < 256; s++)
            for (unsigned d = 0; d < 256; d++)
                if (pl2.screen[s * 256u + d] == (uint8_t)s) noop_entries++;
        printf("a2_blend_unit: screen table: row0 identity, diagonal "
               "non-identity; %u/65536 entries leave the source index "
               "unchanged (the blend is far from a no-op)\n",
               noop_entries);
    }

    /* ---- the real A2 COF (now PIXEL tier; facts re-asserted) ---- */
    d2r_cof a2;
    memset(&a2, 0, sizeof a2);
    uint8_t *a2_bytes = NULL;
    size_t a2_len = 0;
    rc = d2r_cof_from_file(&a2, argv[10], &a2_bytes, &a2_len);
    if (rc != D2R_COF_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[10], d2r_cof_errstr(rc));
        return 1;
    }
    printf("a2_blend_unit: COF %s: %zu B, layers=%u frames_per_dir=%u "
           "dirs=%u ver=%u rate=%u box=(%d,%d,%d,%d)\n", argv[10], a2_len,
           a2.layer_count, a2.frames_per_dir, a2.direction_count,
           a2.version, a2.anim_rate, a2.x_min, a2.x_max, a2.y_min,
           a2.y_max);
    CHECK(a2_len == 770);
    CHECK(a2.layer_count == A2_LAYERS);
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
    for (uint32_t i = 0; i < A2_LAYERS; i++) {
        printf("a2_blend_unit: COF layer %u = %s shadow=%u selectable=%u "
               "ovr=%u eff=%u wclass=%s\n", i,
               d2r_cof_component_name(a2.layer[i].component),
               a2.layer[i].shadow, a2.layer[i].selectable,
               a2.layer[i].override_trans_lvl, a2.layer[i].draw_effect,
               a2.layer[i].weapon_class);
        if (i == 2 || i == 3) { /* S5/S6: the SCREEN-blend spell layers */
            CHECK(a2.layer[i].override_trans_lvl == 1);
            CHECK(a2.layer[i].draw_effect == D2R_COF_EFFECT_SCREEN);
        } else {            /* TR/LA/RA: opaque (eff 5 never consulted) */
            CHECK(a2.layer[i].override_trans_lvl == 0);
            CHECK(a2.layer[i].draw_effect == 5);
        }
    }

    /* ---- the real AnimData + THE TRIGGER TABLE ---- */
    d2r_animdata ad;
    memset(&ad, 0, sizeof ad);
    rc = d2r_animdata_from_file(&ad, argv[11]);
    if (rc != D2R_ANIMDATA_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[11],
                d2r_animdata_errstr(rc));
        return 1;
    }
    CHECK(d2r_animdata_count(&ad, "MPA2HTH") == 1);
    long ri = d2r_animdata_find(&ad, "MPA2HTH", 0);
    CHECK(ri >= 0);
    const d2r_animdata_record *rec = &ad.records[ri];
    CHECK(a2.anim_rate == rec->speed); /* rate == speed                  */
    CHECK(a2.frames_per_dir == rec->frames_per_dir);
    CHECK(rec->frames_per_dir <= D2R_ANIMDATA_EVENT_COUNT);
    CHECK(d2r_animdata_hash("MPA2HTH") == (uint8_t)rec->block);
    for (uint32_t f = 0; f < a2.frames_per_dir; f++)
        CHECK(a2.keyframes[f] == rec->events[f]); /* keyframes == events */
    trig t2[8];
    uint32_t n2 = extract_triggers(rec, t2, 8);
    CHECK(n2 == 1);
    CHECK(t2[0].frame == MPA2_TRIGGER_FRAME);
    CHECK(t2[0].code == MPA2_TRIGGER_CODE);
    uint32_t fps = D2R_ANIMDATA_FPS(rec->speed);
    uint64_t cycle_ms_x100 =
        ((uint64_t)25600000u * rec->frames_per_dir) / rec->speed;
    printf("a2_blend_unit trigger table MPA2HTH: frames=%u speed=%u "
           "fps=%u (speed*25/256) frame=%.2f ms (256000/speed) "
           "cycle=%llu.%02llu ms; events[144] nonzero: %u->0x%02x\n",
           rec->frames_per_dir, rec->speed, fps,
           256000.0 / (double)rec->speed,
           (unsigned long long)(cycle_ms_x100 / 100u),
           (unsigned long long)(cycle_ms_x100 % 100u), t2[0].frame,
           t2[0].code);
    CHECK(fps == 17u); /* 184*25/256 = 17.97 -> 17                     */
    CHECK(((uint64_t)256000u * MPA2_FRAMES) % MPA2_RATE == 32u);
    CHECK(((uint64_t)256000u * MPA2_FRAMES) / MPA2_RATE == 23652u);

    /* ---- priority table: permutations, constancy, dir0 order ---- */
    {
        uint8_t want[16] = { 0 };
        for (uint32_t i = 0; i < a2.layer_count; i++)
            want[a2.layer[i].component]++;
        uint32_t bad = 0;
        for (uint32_t d = 0; d < a2.direction_count; d++)
            for (uint32_t f = 0; f < a2.frames_per_dir; f++) {
                uint8_t used[16] = { 0 };
                for (uint32_t s = 0; s < a2.layer_count; s++) {
                    int c = d2r_cof_priority(&a2, d, f, s);
                    CHECK(c >= 0);
                    used[(unsigned)c]++;
                }
                if (memcmp(used, want, sizeof used) != 0) bad++;
            }
        CHECK(bad == 0);
        /* every dir constant over its cycle; count distinct orders     */
        uint32_t distinct = 0;
        uint8_t seen[8][A2_LAYERS];
        for (uint32_t d = 0; d < MPA2_DIRS; d++) {
            uint8_t row0[A2_LAYERS];
            for (uint32_t s = 0; s < A2_LAYERS; s++)
                row0[s] = (uint8_t)d2r_cof_priority(&a2, d, 0, s);
            for (uint32_t k = 0; k < MPA2_FRAMES; k++)
                for (uint32_t s = 0; s < A2_LAYERS; s++)
                    CHECK((uint8_t)d2r_cof_priority(&a2, d, k, s) ==
                          row0[s]);
            uint32_t v;
            for (v = 0; v < distinct; v++)
                if (memcmp(seen[v], row0, A2_LAYERS) == 0) break;
            if (v == distinct) {
                memcpy(seen[distinct], row0, A2_LAYERS);
                distinct++;
            }
        }
        CHECK(distinct == 4);
        CHECK((uint8_t)d2r_cof_priority(&a2, 0, 0, 0) == D2R_COF_TR);
        CHECK((uint8_t)d2r_cof_priority(&a2, 0, 0, 1) == D2R_COF_LA);
        CHECK((uint8_t)d2r_cof_priority(&a2, 0, 0, 2) == D2R_COF_RA);
        CHECK((uint8_t)d2r_cof_priority(&a2, 0, 0, 3) == D2R_COF_S5);
        CHECK((uint8_t)d2r_cof_priority(&a2, 0, 0, 4) == D2R_COF_S6);
        printf("a2_blend_unit priority: 136 rows (8 dirs x 17 frames) all "
               "permutations; every dir constant over its cycle; %u "
               "distinct per-dir orders; dir0 bottom->top: "
               "TR>LA>RA>S5>S6\n", distinct);
    }

    /* ---- the five REAL A2 DC6 components ---- */
    d2r_dc6 dc6[A2_LAYERS];
    memset(dc6, 0, sizeof dc6);
    uint8_t *dc6_bytes[A2_LAYERS] = { NULL, NULL, NULL, NULL, NULL };
    size_t dc6_lens[A2_LAYERS] = { 0, 0, 0, 0, 0 };
    for (uint32_t i = 0; i < A2_LAYERS; i++) {
        rc = d2r_dc6_from_file(&dc6[i], argv[12 + i], &dc6_bytes[i],
                               &dc6_lens[i]);
        if (rc != D2R_DC6_OK) {
            fprintf(stderr, "smoke: %s: %s\n", argv[12 + i],
                    d2r_dc6_errstr(rc));
            return 1;
        }
        CHECK(dc6[i].directions == MPA2_DIRS); /* == COF dirs            */
        CHECK(dc6[i].frames_per_direction == MPA2_FRAMES);
        CHECK(dc6[i].frames_per_direction == a2.frames_per_dir);
        printf("a2_blend_unit: dc6 %s %s: %zu B, %u dirs x %u frames\n",
               file_label[i], argv[12 + i], dc6_lens[i], dc6[i].directions,
               dc6[i].frames_per_direction);
    }

    /* comp id -> file index; blend policy DERIVED from the COF records */
    int comp_to_file[16];
    uint8_t is_blend[A2_LAYERS];
    for (unsigned c = 0; c < 16; c++) comp_to_file[c] = -1;
    for (uint32_t i = 0; i < A2_LAYERS; i++) {
        comp_to_file[file_comp[i]] = (int)i;
        int blend = 0;
        for (uint32_t r = 0; r < a2.layer_count; r++) {
            if (a2.layer[r].component != file_comp[i]) continue;
            blend = a2.layer[r].override_trans_lvl != 0 &&
                    a2.layer[r].draw_effect == D2R_COF_EFFECT_SCREEN;
        }
        is_blend[i] = (uint8_t)blend;
        CHECK(is_blend[i] == (i >= 3)); /* S5/S6 blend; TR/LA/RA opaque  */
    }

    /* frame-0 decode pins (per layer) */
    {
        static const uint32_t pin_f0[A2_LAYERS] = PIN_F0;
        for (uint32_t i = 0; i < A2_LAYERS; i++) {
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
        static lframe hdrs[A2_N * A2_LAYERS];
        for (uint32_t k = 0; k < A2_N; k++)
            for (uint32_t i = 0; i < A2_LAYERS; i++) {
                const d2r_dc6_frame *f = &dc6[i].frames[k];
                hdrs[k * A2_LAYERS + i] = (lframe){ f->width, f->height,
                                                    f->offset_x,
                                                    f->offset_y, NULL };
            }
        union_box(hdrs, A2_LAYERS, A2_N, &bfull);
    }
    printf("a2_blend_unit: attack: token MP mode A2 HTH, dir 0 (of %u; "
           "the only direction implemented), N=%u frames (= "
           "frames_per_dir, one full COF cycle), union canvas %ux%u at "
           "(%d,%d)\n", MPA2_DIRS, A2_N, bfull.w, bfull.h, bfull.x0,
           bfull.y0);
    printf("a2_blend_unit: placement (lane policy): attack IN PLACE at "
           "(%d,%d) for every frame — no walk path\n", ATK_X0, ATK_Y0);
    CHECK(bfull.x0 == -145 && bfull.y0 == -171);
    CHECK(bfull.w == 263 && bfull.h == 292);
    CHECK(ATK_X0 + bfull.x0 >= 0 && ATK_Y0 + bfull.y0 >= 0);
    CHECK((uint32_t)(ATK_X0 + bfull.x0) + bfull.w <= MAP_W_PX);
    CHECK((uint32_t)(ATK_Y0 + bfull.y0) + bfull.h <= MAP_H_PX);

    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        fprintf(stderr, "smoke: %s: %s\n", argv[4], d2r_pal_errstr(rc));
        return 1;
    }

    const uint8_t *screen = pl2.screen;
    uint32_t probes_total = 0;
    uint32_t frames_with_diff = 0;
    uint64_t cycle_blend_px = 0, cycle_blend_changed = 0, cycle_noop = 0;

    static const uint32_t pin_r_comp[A2_N] = PIN_R_COMP;
    static const uint32_t pin_r_abl[A2_N] = PIN_R_ABL;
    static const uint32_t pin_r_ppm[A2_N] = PIN_R_PPM;

    for (uint32_t k = 0; k < A2_N; k++) {
        /* decode the five dir-0 frame-k layers */
        lframe fr[A2_LAYERS];
        uint32_t nz_layer[A2_LAYERS];
        for (uint32_t i = 0; i < A2_LAYERS; i++) {
            const d2r_dc6_frame *f = &dc6[i].frames[k];
            uint32_t w = f->width, h = f->height;
            fr[i].w = w;
            fr[i].h = h;
            fr[i].ox = f->offset_x;
            fr[i].oy = f->offset_y;
            fr[i].px = (uint8_t *)calloc(1, (size_t)w * h);
            CHECK(d2r_dc6_decode_frame(&dc6[i], k, fr[i].px,
                                       (size_t)w * h) ==
                  (long)((size_t)w * h));
            nz_layer[i] = 0;
            for (size_t p = 0; p < (size_t)w * h; p++)
                if (fr[i].px[p]) nz_layer[i]++;
            CHECK(nz_layer[i] > 0); /* every A2 layer frame has pixels    */
        }

        /* consumed draw order at (dir 0, k) from the COF table */
        uint8_t order[A2_LAYERS];
        for (uint32_t s = 0; s < A2_LAYERS; s++) {
            int c = d2r_cof_priority(&a2, 0, k, s);
            CHECK(c >= 0 && comp_to_file[c] >= 0);
            order[s] = (uint8_t)comp_to_file[c];
        }

        /* PRODUCTION composite: town + opaque raster_blits + S5/S6
         * through the runtime d2r_blend_blit_total with the REAL screen
         * table, at their COF priority slots. The blend module has no
         * strided form yet (region blits are documented successor
         * work), so the S-layer draw is per output row.               */
        surf comp_surf;
        comp_surf.s.w = MAP_W_PX;
        comp_surf.s.h = MAP_H_PX;
        comp_surf.s.pitch = MAP_W_PX;
        comp_surf.s.indices = composite;
        comp_surf.buf = composite;
        comp_surf.bytes = npix;
        memcpy(composite, town, npix);
        for (uint32_t s = 0; s < A2_LAYERS; s++) {
            const lframe *l = &fr[order[s]];
            int32_t dx = ATK_X0 + l->ox;
            int32_t dy = ATK_Y0 - l->oy - (int32_t)l->h;
            if (!is_blend[order[s]]) {
                CHECK(blit_frame(&comp_surf, dx, dy, l) == D2R_RASTER_OK);
            } else {
                long written = 0;
                for (uint32_t y = 0; y < l->h; y++) {
                    uint8_t *drow = composite +
                        (size_t)(dy + (int32_t)y) * MAP_W_PX + (size_t)dx;
                    written += d2r_blend_blit_total(
                        drow, l->px + (size_t)y * l->w, l->w, screen);
                }
                CHECK(written == (long)((size_t)l->w * l->h));
            }
        }

        /* SKIP0 variant: the same full draw with the skip-0 blend
         * policy instead of total — identical bytes on THIS table
         * (row-0 identity), asserted whole-surface per frame.         */
        {
            surf skip_surf;
            skip_surf.s.w = MAP_W_PX;
            skip_surf.s.h = MAP_H_PX;
            skip_surf.s.pitch = MAP_W_PX;
            skip_surf.s.indices = skipv;
            skip_surf.buf = skipv;
            skip_surf.bytes = npix;
            memcpy(skipv, town, npix);
            for (uint32_t s = 0; s < A2_LAYERS; s++) {
                const lframe *l = &fr[order[s]];
                int32_t dx = ATK_X0 + l->ox;
                int32_t dy = ATK_Y0 - l->oy - (int32_t)l->h;
                if (!is_blend[order[s]]) {
                    CHECK(blit_frame(&skip_surf, dx, dy, l) ==
                          D2R_RASTER_OK);
                    continue;
                }
                long written = 0;
                for (uint32_t y = 0; y < l->h; y++) {
                    uint8_t *drow = skipv +
                        (size_t)(dy + (int32_t)y) * MAP_W_PX + (size_t)dx;
                    written += d2r_blend_blit_skip0(
                        drow, l->px + (size_t)y * l->w, l->w, screen);
                }
                CHECK(written == (long)nz_layer[order[s]]);
            }
            CHECK(memcmp(composite, skipv, npix) == 0);
        }

        /* ORACLE: sequential recompose with direct table lookups —
         * run TWICE in one pass: the blended walk (seq) and the
         * opaque-ablation walk (seqa, S5/S6 drawn as plain opaque).
         * Counts S-write pixels, no-ops (result == source) and real
         * changes (intermediate included; final diffs counted below). */
        memcpy(seq, town, npix);
        memcpy(seqa, town, npix);
        uint64_t blend_px = 0, blend_noop = 0, blend_changed = 0;
        for (uint32_t s = 0; s < A2_LAYERS; s++) {
            const lframe *l = &fr[order[s]];
            int32_t bx = ATK_X0 + l->ox;
            int32_t by = ATK_Y0 - l->oy - (int32_t)l->h;
            for (uint32_t y = 0; y < l->h; y++) {
                uint8_t *drow =
                    seq + (size_t)(by + (int32_t)y) * MAP_W_PX +
                    (size_t)bx;
                uint8_t *arow =
                    seqa + (size_t)(by + (int32_t)y) * MAP_W_PX +
                    (size_t)bx;
                const uint8_t *srow = l->px + (size_t)y * l->w;
                for (uint32_t x = 0; x < l->w; x++) {
                    uint8_t v = srow[x];
                    if (!v) continue;
                    if (!is_blend[order[s]]) {
                        drow[x] = v;
                        arow[x] = v;
                    } else {
                        uint8_t nb =
                            screen[(size_t)v * 256u + drow[x]];
                        blend_px++;
                        if (nb == v) blend_noop++;
                        else blend_changed++;
                        drow[x] = nb;
                        arow[x] = v; /* ablation: opaque draw        */
                    }
                }
            }
        }
        CHECK(memcmp(composite, seq, npix) == 0); /* whole surface      */

        /* ABLATION: the production opaque-S draw must equal the oracle
         * ablation walk whole-surface, and differ from the blended
         * composite at exactly the final-value diffs of the two walks —
         * drawing A2 opaquely IS a misdraw, quantified per frame.     */
        {
            surf abl_surf;
            abl_surf.s.w = MAP_W_PX;
            abl_surf.s.h = MAP_H_PX;
            abl_surf.s.pitch = MAP_W_PX;
            abl_surf.s.indices = abl;
            abl_surf.buf = abl;
            abl_surf.bytes = npix;
            memcpy(abl, town, npix);
            for (uint32_t s = 0; s < A2_LAYERS; s++) {
                const lframe *l = &fr[order[s]];
                int32_t dx = ATK_X0 + l->ox;
                int32_t dy = ATK_Y0 - l->oy - (int32_t)l->h;
                CHECK(blit_frame(&abl_surf, dx, dy, l) == D2R_RASTER_OK);
            }
            CHECK(memcmp(abl, seqa, npix) == 0);
            uint32_t diffs = 0;
            for (size_t i = 0; i < npix; i++)
                if (seq[i] != seqa[i]) diffs++;
            CHECK(diffs <= blend_px);
            if (diffs) frames_with_diff++;
            cycle_blend_px += blend_px;
            cycle_noop += blend_noop;
            cycle_blend_changed += blend_changed;

            /* RGB LUT relation over the composite (sampled stride)   */
            d2r_palette_apply(&pal, composite, rgb, npix);
            for (size_t i = 0; i < npix; i += 97)
                CHECK(rgb[i] == pal.c[composite[i]]);

            /* per-frame classified probes: 3 far + 5 sprite-area,
             * preferring up to 2 CHANGED blend probes               */
            uint32_t probes = 0;
            static const uint32_t far_px[3][2] = {
                { 5, 5 }, { 1600, 960 }, { 100, 800 },
            };
            for (unsigned i = 0; i < 3; i++) {
                size_t idx =
                    (size_t)far_px[i][1] * MAP_W_PX + far_px[i][0];
                CHECK(composite[idx] == town[idx]);
                CHECK(seq[idx] == town[idx]);
                CHECK(skipv[idx] == town[idx]);
                CHECK(abl[idx] == town[idx]);
                CHECK(rgb[idx] == pal.c[town[idx]]); /* filled below  */
                probes++;
            }
            uint32_t want_blend =
                blend_changed >= 2 ? 2u : (blend_changed ? 1u : 0u);
            uint32_t want_opaque = 5u - want_blend;
            uint32_t got_blend = 0, got_opaque = 0;
            int cited = 0;
            for (uint32_t y = 0;
                 y < bfull.h &&
                 (got_blend < want_blend || got_opaque < want_opaque);
                 y += 2)
                for (uint32_t x = 0;
                     x < bfull.w &&
                     (got_blend < want_blend ||
                      got_opaque < want_opaque);
                     x += 2) {
                    uint32_t sx = (uint32_t)(ATK_X0 + bfull.x0) + x;
                    uint32_t sy = (uint32_t)(ATK_Y0 + bfull.y0) + y;
                    pexp e = expected_at(town, ATK_X0, ATK_Y0, fr,
                                         is_blend, order, screen, sx, sy);
                    size_t idx = (size_t)sy * MAP_W_PX + sx;
                    if (e.kind == 2 && e.value != e.src &&
                        got_blend < want_blend) {
                        CHECK(composite[idx] == e.value);
                        CHECK(skipv[idx] == e.value);
                        CHECK(seq[idx] == e.value);
                        CHECK(abl[idx] == e.src);
                        CHECK(abl[idx] != composite[idx]);
                        got_blend++;
                        probes++;
                        if (k == 0 && !cited) {
                            uint32_t cs = pal.c[e.src];
                            uint32_t cb = pal.c[e.pre];
                            uint32_t cv = pal.c[e.value];
                            unsigned id[3];
                            for (unsigned ch = 0; ch < 3; ch++) {
                                unsigned a = (cs >> (8u * ch)) & 0xFFu;
                                unsigned b = (cb >> (8u * ch)) & 0xFFu;
                                id[ch] = 255u -
                                         (255u - a) * (255u - b) / 255u;
                            }
                            printf("a2_blend_unit frame 0 blend cite: "
                                   "screen[%02x*256+%02x] -> %02x; table "
                                   "RGB (%u,%u,%u) vs ideal RGB-screen "
                                   "(%u,%u,%u) — characterization only, "
                                   "no RGB equivalence claimed\n",
                                   e.src, e.pre, e.value,
                                   d2r_rgba_r(cv), d2r_rgba_g(cv),
                                   d2r_rgba_b(cv), id[2], id[1], id[0]);
                            cited = 1;
                        }
                    } else if (e.kind == 1 &&
                               got_opaque < want_opaque) {
                        CHECK(composite[idx] == e.value);
                        CHECK(seq[idx] == e.value);
                        CHECK(skipv[idx] == e.value);
                        got_opaque++;
                        probes++;
                    }
                }
            CHECK(got_blend == want_blend);
            CHECK(got_opaque == want_opaque);
            CHECK(probes == 8);
            probes_total += probes;

            uint32_t comp_fnv = fnv1a(composite, npix);
            uint32_t abl_fnv = fnv1a(abl, npix);
            PIN_EQ(comp_fnv, pin_r_comp[k]);
            PIN_EQ(abl_fnv, pin_r_abl[k]);

            char path[512];
            uint32_t pfnv = 0;
            snprintf(path, sizeof path, "%s/a2_%02u.ppm", outdir,
                     (unsigned)k);
            if (write_ppm(path, rgb, MAP_W_PX, MAP_H_PX, &pfnv) != 0) {
                fprintf(stderr, "smoke: %s: write failed\n", path);
                return 1;
            }
            PIN_EQ(pfnv, pin_r_ppm[k]);
            {
                uint8_t *fb_all = NULL, *fb = NULL;
                size_t fb_all_len = 0, fb_len = 0;
                CHECK(read_ppm(path, MAP_W_PX, MAP_H_PX, &fb_all,
                               &fb_all_len, &fb, &fb_len) == 0);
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
            printf("a2_blend_unit: frame %2u: nz TR/LA/RA/S5/S6 "
                   "%6u/%6u/%6u/%6u/%6u blend px %6u (noop %4u, changed "
                   "%6u) ablation-diff %6u comp fnv1a=%08x abl fnv1a=%08x "
                   "ppm fnv1a=%08x probes=8\n",
                   (unsigned)k, nz_layer[0], nz_layer[1], nz_layer[2],
                   nz_layer[3], nz_layer[4], (unsigned)blend_px,
                   (unsigned)blend_noop, (unsigned)blend_changed, diffs,
                   comp_fnv, abl_fnv, pfnv);
        }

        for (uint32_t i = 0; i < A2_LAYERS; i++) free(fr[i].px);
    }

    CHECK(probes_total == A2_N * 8);
    CHECK(cycle_blend_changed >= 1); /* the blend is load-bearing      */
    CHECK(frames_with_diff >= 1);
    printf("a2_blend_unit: %u frames, %u probe pixels (>= 8/frame), each "
           "frame whole-surface == sequential direct-lookup recompose; "
           "total==skip0 proven per frame; ablation: opaque-drawn S5/S6 "
           "differs on %u/%u frames; %llu changed S-writes of %llu "
           "(%llu no-op writes) — final-image diffs per frame above\n",
           (unsigned)A2_N, probes_total, frames_with_diff, (unsigned)A2_N,
           (unsigned long long)cycle_blend_changed,
           (unsigned long long)cycle_blend_px,
           (unsigned long long)cycle_noop);
    printf("a2_blend_unit honesty: blend = real PL2 screen TABLE lookup "
           "(row=src, col=bg; engine operand order unverified); effect "
           "3 -> screen per the documented transform-group order; "
           "placement/dir0 = lane policy; pixel truth intra-pipeline\n");

    free(rgb); /* comp_surf/abl_surf/skip_surf alias the buffers above */
    free(seq);
    free(seqa);
    free(abl);
    free(skipv);
    free(composite);
    free(town);
    for (uint32_t i = 0; i < A2_LAYERS; i++) {
        d2r_dc6_free(&dc6[i]);
        free(dc6_bytes[i]);
    }
    d2r_animdata_free(&ad);
    d2r_cof_free(&a2);
    free(a2_bytes);
    free(pl2_bytes);
    for (uint32_t s = 0; s < nsets; s++) {
        d2r_dt1_free(&parsed[s]);
        free(set_bytes[s]);
    }
    d2r_ds1_free(&map);
    free(ds1_bytes);
    printf("a2_blend_unit REAL: OK\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    test_plumbing();
    printf("a2_blend_unit: PASS (%d checks; real tier: ./out REAL <args>, "
           "see docs/fleet/A2_BLEND_UNIT.md)\n", g_checks);
    return 0;
}
