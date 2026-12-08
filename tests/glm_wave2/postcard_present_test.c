/* postcard_present_test.c — the TOWN_POSTCARD composed index surface
 * through the VIDEO_8BIT_UPLOAD present path (wave-44 bench #17,
 * glm2-postcard-present — the capstone: full stack to screen).
 *
 * Wave-44 lane-test convention: NOT under the `make runtime` wildcard
 * (it composes 16 production modules + the guest plumbing). Build & run
 * directly (postcard 20-module set MINUS the user32 DrawTextA modules
 * PLUS d2gfx_driver.c; text goes through font_raster directly, the
 * DrawTextA==font_raster interlock is the text lanes' landed proof):
 *
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o out \
 *     tests/glm_wave2/postcard_present_test.c runtime/src/map_compose.c \
 *     runtime/src/ds1.c runtime/src/dt1.c runtime/src/tile_blit.c \
 *     runtime/src/raster.c runtime/src/palette.c runtime/src/d2pal.c \
 *     runtime/src/tbl.c runtime/src/font_tbl.c runtime/src/dc6.c \
 *     runtime/src/font_raster.c runtime/src/address_space.c \
 *     runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *     runtime/src/d2gfx_driver.c
 *   ./out REAL <outdir> <townE1.ds1> <ACT1/pal.dat> <ACT1/Pal.PL2> \
 *        <floor.dt1> <fence.dt1> <objects.dt1> <trees.dt1> \
 *        <MPLALITNUHTH.DC6> <MPRALITNUHTH.DC6> <MPTRLITNUHTH.DC6> \
 *        <menupanel.DC6> <ctrlpnl7.DC6> <ENG/string.tbl> <font-root>
 *
 *   <font-root> holds font16.tbl / font16.DC6 directly.
 *   SKIPs (exit 0) when the READ-ONLY staging is absent; PPMs under
 *   build/ only — never any Blizzard bytes in git.
 *
 * WHAT IS PROVEN (the mission gate, end to end):
 *  - The 5-layer postcard pipeline is re-run HERE (own file, own stage
 *    buffers): map -> shade(PL2 L12) -> sprite -> text -> panels on the
 *    1616x968 surface; every landed pin is asserted as an interlock:
 *    stages s2 512ae3c8 / s3 4e298781 / s4 bb7d78d1 / s5 1833b91b,
 *    rgb f9b5bd55, PPM 9ef40a1a (byte-identical to the landed lane's
 *    frame at the PPM level), plus the upstream town/sprite/text/panel
 *    pins. L31-identity variant: pipeline(L31) == no-shade (the landed
 *    proof, re-run here), pinned a090e16e / bcf8c4cd.
 *  - Zero-copy wiring (VIDEO_8BIT_UPLOAD.md): the driver's 8-bit guest
 *    framebuffer (D2R_D2GFX_FB_VA, 1344x700 res code 3) is composed,
 *    shaded, overdrawn by sprite/text/panels IN PLACE through a
 *    d2r_surface alias of d2r_mem_host_ptr(fb_va). The fb window is a
 *    sub-region of the full postcard, so the END-TO-END equalities are:
 *      8-bit fb bytes == the same window cropped from the full postcard
 *      index surface (row memcmp + FNV over the window == fb FNV), and
 *      captured32 == d2r_palette_apply(fb snapshot), byte-exact, per
 *      variant — the full 5-layer stack through slots 6/7/8.
 *  - PPM end-to-end: the full postcard PPM file FNV == the landed pin
 *    9ef40a1a; the captured-frame PPM (written from the CAPTURED 32-bit
 *    frame, re-opened from disk) is pixel-identical to the same window
 *    cropped from the pinned postcard PPM file.
 *  - Mode B raw-index contract (DEFINED in VIDEO_8BIT_UPLOAD.md,
 *    src32=NULL): re-verified on the postcard fb at the vtable +
 *    d2r_dirty_flush level (full frame, a clamped rect, an outside
 *    no-op). d2gfx present_frame still sends the Mode A shadow — the
 *    one-line slot-8 branch remains that lane's PROPOSAL 1.
 *  - Probes: per variant, 7 classes (map / sprite / sprite-hole / text
 *    / text-hole / panel / text-under-panel), each >= 16 px, every px
 *    read back through the driver path: captured32 (backend store) ==
 *    slot-10 RGB readback == re-opened PPM bytes == pal.c[full-frame
 *    postcard index], plus per-class layer-source assertions.
 *  - Determinism: in-process pass 2 (whole pipeline + fb + present)
 *    byte-identical; separate-process reruns and gcc==clang compared
 *    at the PPM level out-of-tree.
 *
 * Honesty: this verifies the PORTABLE native driver path (mock/capture
 * backends) end to end — compose -> 8-bit fb -> present -> captured32 —
 * NOT the original game's DDraw/GDI backend; no on-screen claim of any
 * kind. Pixel truth is intra-pipeline + cross-lane pin interlocks (the
 * landed lanes' own pins), NOT vs the original renderer. Panel
 * placement, text pens and the occlusion pen are the postcard lane's
 * documented LANE POLICY constants, reused unchanged.
 */

#include "d2r/map_compose.h"
#include "d2r/raster.h"
#include "d2r/d2pal.h"
#include "d2r/tbl.h"
#include "d2r/font_tbl.h"
#include "d2r/dc6.h"
#include "d2r/font_raster.h"
#include "d2r/address_space.h"
#include "d2r/d2gfx_driver.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"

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

/* Pin check: asserts in the verified build; prints the actual value in
 * the -DPPP_PINS_UNVERIFIED derivation run instead. */
#ifdef PPP_PINS_UNVERIFIED
#define PIN_EQ(actual, want)                                            \
    do {                                                                \
        g_checks++;                                                     \
        fprintf(stderr, "PIN %s: actual=%08x want=%08x\n", #actual,     \
                (unsigned)(actual), (unsigned)(want));                  \
    } while (0)
#else
#define PIN_EQ(actual, want) CHECK((uint32_t)(actual) == (uint32_t)(want))
#endif

static void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n ? n : 1, sz ? sz : 1);
    if (!p) {
        fprintf(stderr, "oom (%zu x %zu)\n", n, sz);
        exit(1);
    }
    return p;
}

static uint8_t *slurp(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)xcalloc((size_t)sz, 1);
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)sz;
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

/* FNV-1a 64-bit chained over decoded frame pixels (FONT_REAL_PAIR). */
static uint64_t fnv1a64(const uint8_t *p, size_t n, uint64_t h) {
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ull;
    }
    return h;
}

static int file_exists(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

/* PPM write (P6) + independent read-back (video_8bit_upload
 * convention): the file FNV covers header + raw pixel bytes. */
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

static long diff_count(const uint8_t *a, const uint8_t *b, size_t n) {
    long d = 0;
    for (size_t i = 0; i < n; i++) d += a[i] != b[i];
    return d;
}

static uint8_t *rgb32_to_rgb3(const uint32_t *rgb, size_t n) {
    uint8_t *out = (uint8_t *)xcalloc(n, 3);
    for (size_t i = 0; i < n; i++) {
        out[i * 3 + 0] = d2r_rgba_r(rgb[i]);
        out[i * 3 + 1] = d2r_rgba_g(rgb[i]);
        out[i * 3 + 2] = d2r_rgba_b(rgb[i]);
    }
    return out;
}

/* ------------------------------------------------------------------ *
 * Postcard constants (TOWN_POSTCARD.md, reused unchanged)
 * ------------------------------------------------------------------ */

#define TW 1616u
#define TH 968u
#define TOWN_VIEW_X (-672)
#define TOWN_VIEW_Y (-64)

/* Driver surface (video lane): res code 3 = 1344x700 guest fb. */
#define FB_W 1344u
#define FB_H 700u

/* Sprite-over-map unit placement (in-window: bbox ends at x=866,y=504).*/
#define UNIT_W 151u
#define UNIT_H 227u
#define UNIT_DX 715
#define UNIT_DY 277

/* LANE POLICY placements (town-postcard constants, unchanged). */
#define MENU_X 748 /* menupanel 120x96, fully inside the fb window      */
#define MENU_Y 436
#define CTRL_X 40  /* ctrlpnl7 117x104 — fully BELOW the fb window; the
                    * production clip must draw nothing (raster
                    * contract: outside draws succeed with no writes)  */
#define CTRL_Y 824
#define OCC_X 760  /* length-4 string under the menupanel's top edge    */
#define OCC_Y 430

#define REAL_LEVEL 12 /* the postcard lane's chosen light level        */

/* Cross-lane pins (landed; asserted, not claimed here). */
#define PIN_TOWN_INDEX 0xa700482du /* map-compose town (stage 0)        */
#define PIN_TOWN_RGB   0xdb0743e9u /* plain apply == L31 identity       */
#define PIN_SHADE_L12  0x0f2b379au /* pl2 lane L12 shaded town          */
#define PIN_MP_LA      0x620c57d4u /* sprite-over-map decode pins       */
#define PIN_MP_RA      0x751e805du
#define PIN_MP_TR      0xe5d297ffu
#define PIN_UNIT       0x0ffbc399u /* 151x227 unit canvas, 4672 opaque  */
#define PIN_MENU_DEC   0x82c5ff85u /* menupanel f0 decode (ui lane)     */
#define PIN_CTRL_DEC   0xb369fdbcu /* ctrlpnl7 f0 decode (ui lane)      */
#define PIN_TBL_COUNT  5391u
#define PIN_FONT16_FRAMES "6bf39c0a0a9010ff" /* FONT_REAL_PAIR FNV-1a-64 */

/* THE postcard pins (town-postcard lane; the frame this lane pushes
 * through the driver must reproduce them byte-exactly). */
#define PIN_PC_S2      0x512ae3c8u /* shaded town + unit                */
#define PIN_PC_S3      0x4e298781u /* + 4 real strings                  */
#define PIN_PC_S4      0xbb7d78d1u /* + occlusion string                */
#define PIN_PC_S5      0x1833b91bu /* + panels: THE postcard index      */
#define PIN_PC_RGB     0xf9b5bd55u /* postcard RGB (ACT1 pal.dat)       */
#define PIN_PC_PPM     0x9ef40a1au /* postcard PPM file                 */
#define PIN_PC_L31_S5  0xa090e16eu /* identity-LUT postcard (==no-shade)*/
#define PIN_PC_L31_RGB 0xbcf8c4cdu

/* This lane's pins (discovered run-001 gcc, enforced since; gcc ==
 * clang, rerun-stable). The fb/captured values are derived from the
 * postcard frame above — they are the SAME window seen by the driver. */
#ifndef PPP_FB_L12_FNV
#define PPP_FB_L12_FNV   0xac167a19u /* 1344x700 fb index window       */
#endif
#ifndef PPP_CAP_L12_FNV
#define PPP_CAP_L12_FNV  0xf67eef59u /* captured32 of the postcard fb  */
#endif
#ifndef PPP_RGB10_L12_FNV
#define PPP_RGB10_L12_FNV 0xdfd09e39u /* slot-10 RGB of the postcard fb*/
#endif
#ifndef PPP_PPM_FB_L12_FNV
#define PPP_PPM_FB_L12_FNV 0x219e6902u /* fb_L12_captured.ppm file     */
#endif
#ifndef PPP_PPM_FULL31_FNV
#define PPP_PPM_FULL31_FNV 0x2d949462u /* postcard_L31.ppm file        */
#endif
#ifndef PPP_FB_L31_FNV
#define PPP_FB_L31_FNV   0x3ef17e45u /* L31 fb index window            */
#endif
#ifndef PPP_CAP_L31_FNV
#define PPP_CAP_L31_FNV  0xf20ecdf5u /* captured32 of the L31 fb       */
#endif
#ifndef PPP_PPM_FB_L31_FNV
#define PPP_PPM_FB_L31_FNV 0xb63b8b96u /* fb_L31_captured.ppm file     */
#endif

/* The four sibling text pens (text-over-map placements). */
static const int32_t k_pens[4][2] = {
    { 96, 128 }, { 704, 464 }, { 1184, 768 }, { 160, 832 }
};
/* font_real_render deterministic selection (records, lengths 1..4). */
static const uint32_t k_sel_record[4] = { 3404, 3345, 777, 713 };

#define SCRATCH_CAP 8192u

/* ------------------------------------------------------------------ *
 * The postcard pipeline (town-postcard contract, re-run in THIS file;
 * both lanes' harnesses are consumed READ-ONLY — this is the wiring)
 * ------------------------------------------------------------------ */

typedef struct {
    d2r_font_tbl font;
    d2r_dc6 sheet;
    uint8_t *tbuf, *dbuf;
} real_font;

/* Whole-surface light LUT pass (lane-local, per PL2_SHADE_BLIT; the
 * promotion into runtime/ is that lane's PROPOSAL 1, still open). */
static long shade_blit_normal(uint8_t *dst, const uint8_t *src, size_t n,
                              const uint8_t *lut) {
    for (size_t i = 0; i < n; i++) dst[i] = lut[src[i]];
    return (long)n;
}

/* Decode one real MP layer frame (8 dirs x 13 frames; dir0/frame0). */
static void real_decode(const char *path, uint32_t exp_w, uint32_t exp_h,
                        int32_t exp_ox, int32_t exp_oy, uint32_t pin,
                        d2r_dc6 *dc_out, uint8_t **canvas) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_dc6_from_file(dc_out, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", path,
               d2r_dc6_errstr(rc));
        printf("postcard_present REAL: SKIP (no real evidence this run)\n");
        exit(0);
    }
    CHECK(dc_out->directions == 8 && dc_out->frames_per_direction == 13);
    CHECK(dc_out->frames[0].width == exp_w &&
          dc_out->frames[0].height == exp_h);
    CHECK(dc_out->frames[0].offset_x == exp_ox &&
          dc_out->frames[0].offset_y == exp_oy);
    size_t cb = (size_t)exp_w * exp_h;
    *canvas = (uint8_t *)xcalloc(cb, 1);
    CHECK(d2r_dc6_decode_frame(dc_out, 0, *canvas, cb) == (long)cb);
    PIN_EQ(fnv1a(*canvas, cb), pin);
    free(bytes);
}

/* Decode a 1-direction-era UI panel DC6 (structural facts + decode pin).*/
static void decode_panel(const char *path, uint32_t exp_w, uint32_t exp_h,
                         uint32_t exp_dirs_times_fpd, uint32_t exp_zeros,
                         uint32_t pin, d2r_dc6 *dc, uint8_t **canvas) {
    uint8_t *bytes = NULL;
    size_t len = 0;
    int rc = d2r_dc6_from_file(dc, path, &bytes, &len);
    if (rc != D2R_DC6_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", path,
               d2r_dc6_errstr(rc));
        printf("postcard_present REAL: SKIP (no real evidence this run)\n");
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
    PIN_EQ(fnv1a(*canvas, cb), pin);
    free(bytes);
}

/* One placement through the production font_raster path (fully
 * outside-surface placements draw nothing — raster clip contract). */
static void place_font_raster(d2r_surface *s, size_t sbytes,
                              const d2r_font_tbl *font,
                              const d2r_dc6 *sheet, const uint16_t *codes,
                              uint32_t n, int32_t x, int32_t y,
                              uint8_t *scratch) {
    d2r_font_raster_opts ro;
    d2r_font_raster_opts_init(&ro, scratch, SCRATCH_CAP);
    d2r_font_raster_metrics mm;
    CHECK(d2r_font_raster_text(s, sbytes, font, sheet, codes, n, x, y, &ro,
                               &mm) == D2R_FONT_RASTER_OK);
    CHECK(mm.cells == (long)n && mm.misses == 0);
}

/* The full 5-stage postcard pipeline (production path, town-postcard
 * order). st[0..5] receive the stages; rgb receives palette_apply(st5).
 * skip_shade replaces stage 1 with a copy (the no-shade reference the
 * L31 identity trick must equal). */
static void postcard_run(const d2r_ds1 *map, const d2r_dt1 *const *sets,
                         uint32_t nsets, const d2r_pl2 *pl2, int level,
                         int skip_shade, const d2r_surface *unit,
                         const real_font *rf, const uint16_t (*codes)[4],
                         const uint32_t *vlens, const d2r_surface *menu,
                         const d2r_surface *ctrl, uint8_t **st,
                         uint32_t *rgb, const d2r_palette *pal,
                         uint8_t *scratch) {
    const size_t npix = (size_t)TW * TH;
    d2r_surface s;
    s.w = TW;
    s.h = TH;
    s.pitch = TW;

    /* stage 0: the map                                               */
    s.indices = st[0];
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    d2r_map_compose_stats stats;
    long npx = d2r_map_compose_multi(map, sets, nsets, &s, npix, &o, &stats);
    CHECK(npx == 1342110);
    CHECK(stats.tiles_drawn == 132 && stats.misses == 9187 &&
          stats.hidden_skipped == 29);

    /* stage 1: world light (whole surface, before actors)            */
    if (skip_shade) {
        memcpy(st[1], st[0], npix);
    } else {
        const uint8_t *lut = d2r_pl2_lut(pl2, D2R_PL2_LIGHT_LEVEL, level);
        CHECK(lut != NULL);
        CHECK(shade_blit_normal(st[1], st[0], npix, lut) == (long)npix);
    }

    /* stage 2: the unit (skip-0)                                     */
    memcpy(st[2], st[1], npix);
    s.indices = st[2];
    CHECK(d2r_raster_blit(&s, npix, UNIT_DX, UNIT_DY, unit,
                          (size_t)UNIT_W * UNIT_H,
                          &(d2r_raster_rect){ 0, 0, UNIT_W, UNIT_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    /* stage 3: the four real strings (world-space labels)            */
    memcpy(st[3], st[2], npix);
    s.indices = st[3];
    for (uint32_t L = 0; L < 4u; L++)
        place_font_raster(&s, npix, &rf->font, &rf->sheet, codes[L],
                          vlens[L], k_pens[L][0], k_pens[L][1], scratch);

    /* stage 4: the occlusion string (under the panel, by policy)     */
    memcpy(st[4], st[3], npix);
    s.indices = st[4];
    place_font_raster(&s, npix, &rf->font, &rf->sheet, codes[3], vlens[3],
                      OCC_X, OCC_Y, scratch);

    /* stage 5: the panels (UI topmost, skip-0)                       */
    memcpy(st[5], st[4], npix);
    s.indices = st[5];
    CHECK(d2r_raster_blit(&s, npix, MENU_X, MENU_Y, menu,
                          (size_t)menu->w * menu->h,
                          &(d2r_raster_rect){ 0, 0, menu->w, menu->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    CHECK(d2r_raster_blit(&s, npix, CTRL_X, CTRL_Y, ctrl,
                          (size_t)ctrl->w * ctrl->h,
                          &(d2r_raster_rect){ 0, 0, ctrl->w, ctrl->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    d2r_palette_apply(pal, st[5], rgb, npix);
}

/* ------------------------------------------------------------------ *
 * Guest harness (video_8bit_upload convention): call driver slots
 * exactly as D2Gfx does, through d2r_dispatch at [[0x7C0D48]+4*slot].
 * ------------------------------------------------------------------ */

/* dispatch.c's thread hook needs a TEB provider (winshim in production;
 * local stub here, per the video lane's direct-build link set). */
static d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *o = fake_teb;
    fake_teb = teb;
    return o;
}

static int g_traps;
static char g_last_trap[256];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    g_traps++;
    snprintf(g_last_trap, sizeof g_last_trap, "%s", what ? what : "");
}

static d2r_memory *M;
static d2r_cpu C;

static uint32_t rd(uint32_t a) { return d2r_load32(M, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(M, a, v, 0); }

#define DATA_PAGE 0x0072C000u /* settings, helpers, mode array        */
#define SETTINGS  0x0072C098u
#define GFX_PAGE  0x007C0000u /* 0x7C0D48 lives here                  */
#define HEAP      0x10000000u /* fixture objects                      */
#define PAL_VA    (HEAP + 0x0000u)
#define RGB_VA    (HEAP + 0x40000u) /* slot-10 readback target       */
#define HEAP_SIZE 0x00400000u
#define RET_ADDR  0x00401234u /* "caller" return address              */

static void dummy_fn(d2r_cpu *c) { (void)c; }
static const d2r_target g_game[1] = { { RET_ADDR, dummy_fn } };

static uint32_t slot(uint32_t idx, uint32_t ecx, uint32_t edx,
                     const uint32_t *stack, uint32_t n) {
    uint32_t table = rd(D2R_D2GFX_ACTIVE_PTR);
    uint32_t target = rd(table + 4u * idx);
    uint32_t esp0 = (uint32_t)d2r_reg_get(&C, D2R_REG_ESP, 4), esp = esp0;
    for (uint32_t i = n; i-- > 0;) {
        esp -= 4;
        wr(esp, stack[i]);
    }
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
#define S(...)                                                              \
    (const uint32_t[]){ __VA_ARGS__ },                                      \
        (uint32_t)(sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)
#define NOSTACK NULL, 0

static void setup_guest(void) {
    M = d2r_mem_reserve();
    CHECK(M != NULL);
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    CHECK(d2r_mem_map(M, DATA_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, GFX_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, HEAP, HEAP_SIZE, rw) == 0);
    /* the shipped per-mode array: {0, GDI, 0, DDraw, Glide, 0, D3D, 0} */
    const uint32_t modes[8] = { 0, 0x747E00u, 0, 0x72D8E8u, 0x72D390u, 0,
                                0x747880u, 0 };
    for (uint32_t m = 0; m < 8; m++) wr(D2R_D2GFX_MODE_TABLE + 4 * m, modes[m]);
    const uint32_t settings[6] = { 0, 1, 0, 155, 1, 1 };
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

/* ---- Mode A capture backend: snapshots the uploaded 32-bit shadow,
 * ---- asserts the src32!=NULL contract on every upload. ---- */

typedef struct cap {
    int created, destroyed, palettes, presents, uploads;
    uint32_t w, h;
    uint32_t *pix;
    d2r_palette pal;
} cap;

static int cap_create(void *ctx, uint32_t w, uint32_t h) {
    cap *k = ctx;
    k->created++;
    k->w = w;
    k->h = h;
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
    CHECK(src != NULL); /* Mode A: the driver sends the shadow */
    CHECK(r->x + r->w <= k->w && r->y + r->h <= k->h);
    k->uploads++;
    for (uint32_t y = 0; y < r->h; y++)
        memcpy(k->pix + (size_t)(r->y + y) * k->w + r->x,
               src + (size_t)(r->y + y) * pitch + r->x, (size_t)r->w * 4);
}
static void cap_present(void *ctx, int h) { (void)h; ((cap *)ctx)->presents++; }

static cap g_cap;
static d2r_video_backend g_cap_vb = { "capture32", &g_cap,
                                      cap_create,  cap_destroy,
                                      cap_palette, cap_upload,
                                      cap_present };

/* ---- Mode B raw-index backend (VIDEO_8BIT_UPLOAD.md definition): the
 * ---- backend resolves raw index bytes from the index surface bound
 * ---- out-of-band, copies the rect row-wise, clamps rects to its
 * ---- surface, treats fully-outside rects as no-ops. ---- */

typedef struct mb8 {
    const uint8_t *indices; /* bound raw-index surface               */
    uint32_t pitch;
    uint32_t w, h;
    uint8_t *frame; /* backend's 8-bit store                         */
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
    CHECK(src32 == NULL); /* Mode B: raw-index upload contract   */
    CHECK(k->indices != NULL); /* bound surface required         */
    d2r_rect c = *r;
    if (c.x >= k->w || c.y >= k->h) return; /* fully outside: no-op */
    if (c.x + c.w > k->w) {
        c.w = k->w - c.x;
        k->clamps++;
    }
    if (c.y + c.h > k->h) {
        c.h = k->h - c.y;
        k->clamps++;
    }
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

/* Slot 10 (GetBackBuffer packed R,G,B) vs an independent apply+unpack
 * of an fb snapshot; fills rgb3_out, returns the readback FNV. */
static uint32_t check_slot10_rgb(const d2r_palette *pal, const uint8_t *fb,
                                 uint32_t w, uint32_t h, uint8_t *rgb3_out) {
    size_t n = (size_t)w * h;
    CHECK(slot(10, RGB_VA, 0, NOSTACK) == 1); /* fills RGB_VA, 3 B/px */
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
    if (rgb3_out) memcpy(rgb3_out, got, n * 3);
    uint32_t fnv = fnv1a(got, n * 3);
    free(exp);
    return fnv;
}

/* ------------------------------------------------------------------ *
 * Zero-copy fb build: the 5-layer postcard stages applied IN PLACE on
 * the driver framebuffer through a d2r_surface alias (the video lane's
 * wiring, extended to the full layer stack). The fb is a sub-region of
 * the full postcard, so fully-outside layers (ctrlpnl7, two text pens)
 * must draw nothing — the caller proves fb == crop(st5).
 * ------------------------------------------------------------------ */

static void fb_build(const d2r_ds1 *map, const d2r_dt1 *const *sets,
                     uint32_t nsets, const d2r_pl2 *pl2, int level,
                     int skip_shade, const d2r_surface *unit,
                     const real_font *rf, const uint16_t (*codes)[4],
                     const uint32_t *vlens, const d2r_surface *menu,
                     const d2r_surface *ctrl, uint8_t *fbp, uint32_t fw,
                     uint32_t fh, uint8_t *scratch) {
    const size_t fbpx = (size_t)fw * fh;
    d2r_surface fb;
    d2r_surface_init(&fb, fw, fh, fw, fbp); /* the ALIAS: zero copy   */

    /* stage 0: the map, composed straight into the guest fb          */
    d2r_map_compose_opts o;
    d2r_map_compose_opts_init(&o);
    o.view_x = TOWN_VIEW_X;
    o.view_y = TOWN_VIEW_Y;
    d2r_map_compose_stats stfb;
    long nfb = d2r_map_compose_multi(map, sets, nsets, &fb, fbpx, &o, &stfb);
    CHECK(nfb > 0);
    CHECK(stfb.tiles_drawn == 132 && stfb.misses == 9187 &&
          stfb.hidden_skipped == 29);

    /* stage 1: world light, in place                                 */
    if (!skip_shade) {
        const uint8_t *lut = d2r_pl2_lut(pl2, D2R_PL2_LIGHT_LEVEL, level);
        CHECK(lut != NULL);
        CHECK(shade_blit_normal(fbp, fbp, fbpx, lut) == (long)fbpx);
    }

    /* stage 2: the unit                                              */
    CHECK(d2r_raster_blit(&fb, fbpx, UNIT_DX, UNIT_DY, unit,
                          (size_t)UNIT_W * UNIT_H,
                          &(d2r_raster_rect){ 0, 0, UNIT_W, UNIT_H },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);

    /* stages 3/4: the four strings, then the occlusion string (the
     * pens below the window rely on the production clip: a fully
     * outside draw succeeds writing nothing — font_raster contract). */
    for (uint32_t L = 0; L < 4u; L++)
        place_font_raster(&fb, fbpx, &rf->font, &rf->sheet, codes[L],
                          vlens[L], k_pens[L][0], k_pens[L][1], scratch);
    place_font_raster(&fb, fbpx, &rf->font, &rf->sheet, codes[3], vlens[3],
                      OCC_X, OCC_Y, scratch);

    /* stage 5: the panels — ctrlpnl7 lies fully below the window; the
     * raster contract (outside draws succeed with no writes) must hold
     * for the crop equality below to be reachable. */
    CHECK(d2r_raster_blit(&fb, fbpx, MENU_X, MENU_Y, menu,
                          (size_t)menu->w * menu->h,
                          &(d2r_raster_rect){ 0, 0, menu->w, menu->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
    CHECK(d2r_raster_blit(&fb, fbpx, CTRL_X, CTRL_Y, ctrl,
                          (size_t)ctrl->w * ctrl->h,
                          &(d2r_raster_rect){ 0, 0, ctrl->w, ctrl->h },
                          &(d2r_raster_blit_options){ 0, 1, 0 }) ==
          D2R_RASTER_OK);
}

/* Present the current fb through the REAL frame path; snapshot fb +
 * captured32 + slot-10 RGB. Returns nothing; all asserts inside. */
static void fb_present(uint8_t *fbp, uint32_t fw, uint32_t fh,
                       uint8_t *fb_snap, uint32_t *cap_snap,
                       uint8_t *rgb10_out) {
    const size_t fbpx = (size_t)fw * fh;
    int u0 = g_cap.uploads, p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    memcpy(fb_snap, fbp, fbpx);
    memcpy(cap_snap, g_cap.pix, fbpx * 4);
    /* captured32 == palette_apply(fb snapshot), byte-exact           */
    uint32_t *exp32 = (uint32_t *)malloc(fbpx * 4);
    CHECK(exp32 != NULL);
    d2r_surface fbview;
    d2r_surface_init(&fbview, fw, fh, fw, fb_snap);
    d2r_rect full = { 0, 0, fw, fh };
    d2r_palette_apply_rect(&g_cap.pal, &fbview, exp32, fw, &full);
    CHECK(memcmp(cap_snap, exp32, fbpx * 4) == 0);
    free(exp32);
    (void)check_slot10_rgb(&g_cap.pal, fb_snap, fw, fh, rgb10_out);
}

/* ------------------------------------------------------------------ *
 * Probes: read pixels back THROUGH the driver path. Every probe px is
 * checked on four surfaces: captured32 (backend store), slot-10 RGB,
 * the re-opened PPM file, and the fb — all must equal the full-frame
 * postcard index through the palette. Classes follow the postcard's
 * probe taxonomy, restricted to the fb window.
 * ------------------------------------------------------------------ */

enum {
    PR_MAP = 0,  /* shaded map, nothing on top                       */
    PR_SPRITE,   /* unit ink                                         */
    PR_SPR_HOLE, /* sprite-rect hole revealing the shaded map        */
    PR_TEXT,     /* glyph ink                                        */
    PR_TEXT_HOLE,/* glyph-cell area revealing the shaded map         */
    PR_PANEL,    /* menupanel ink (fully opaque)                     */
    PR_COVERED,  /* text ink UNDER the panel (panel byte shows)      */
    PR_CLASSES
};
static const char *k_class_names[PR_CLASSES] = { "map(shaded)", "sprite",
                                                 "sprite-hole", "text",
                                                 "text-hole",   "panel",
                                                 "txt-under-panel" };

/* Glyph walk over the FULL frame (independent of d2r_font_raster_text):
 * ink[o] = topmost opaque glyph value; touched[o] = any glyph cell. */
static void text_walk(uint8_t *ink, uint8_t *touched,
                      const uint16_t (*codes)[4], const uint32_t *vlens,
                      const real_font *rf, uint8_t *scratch) {
    const size_t npix = (size_t)TW * TH;
    memset(ink, 0, npix);
    memset(touched, 0, npix);
    for (uint32_t t = 0; t < 5u; t++) { /* 4 pens + the occlusion pen */
        int32_t x0 = t < 4u ? k_pens[t][0] : OCC_X;
        int32_t y0 = t < 4u ? k_pens[t][1] : OCC_Y;
        uint32_t n = t < 4u ? vlens[t] : vlens[3];
        const uint16_t *cs = t < 4u ? codes[t] : codes[3];
        long pen = x0;
        for (uint32_t k = 0; k < n; k++) {
            d2r_font_glyph g;
            CHECK(d2r_font_tbl_lookup(&rf->font, cs[k], &g) ==
                  D2R_FONT_TBL_OK);
            CHECK(g.present == 1 && g.frame < rf->sheet.frame_count);
            uint32_t fw = rf->sheet.frames[g.frame].width;
            uint32_t fh = rf->sheet.frames[g.frame].height;
            CHECK(d2r_dc6_decode_frame(&rf->sheet, g.frame, scratch,
                                       SCRATCH_CAP) == (long)(fw * fh));
            for (uint32_t yy = 0; yy < fh; yy++)
                for (uint32_t xx = 0; xx < fw; xx++) {
                    uint8_t v = scratch[yy * fw + xx];
                    int64_t X = (int64_t)pen + (int64_t)xx;
                    int64_t Y = (int64_t)y0 + (int64_t)yy;
                    if (X < 0 || Y < 0 || X >= (int64_t)TW ||
                        Y >= (int64_t)TH)
                        continue;
                    size_t o = (size_t)Y * TW + (size_t)X;
                    touched[o] = 1;
                    if (v != 0) ink[o] = v; /* later opaque ink wins    */
                }
            pen += g.width;
        }
    }
}

/* Collect + verify one class over the fb window. unitpx is the 151x227
 * unit canvas, menupx the 120x96 menupanel canvas. Every probe px is
 * checked on four surfaces (fb / captured32 / slot-10 RGB / re-opened
 * PPM) against the full-frame postcard index through the palette, plus
 * an exact layer-source assertion per class. Returns px verified. */
static uint32_t check_probe_class(int cls, const uint8_t *st5_full,
                                  const uint8_t *st1_full,
                                  const uint8_t *ink, const uint8_t *touched,
                                  const uint8_t *unitpx, const uint8_t *menupx,
                                  const d2r_palette *pal,
                                  const uint8_t *fb, const uint32_t *cap32,
                                  const uint8_t *rgb10, const uint8_t *ppm_px,
                                  uint32_t fw, uint32_t fh) {
    uint32_t verified = 0;
    for (uint32_t y = 0; y < fh; y++) {
        for (uint32_t x = 0; x < fw; x++) {
            size_t gi = (size_t)y * TW + x; /* full postcard offset   */
            int in_unit = x >= (uint32_t)UNIT_DX &&
                          x < (uint32_t)(UNIT_DX + (int)UNIT_W) &&
                          y >= (uint32_t)UNIT_DY &&
                          y < (uint32_t)(UNIT_DY + (int)UNIT_H);
            int in_menu = x >= (uint32_t)MENU_X && x < (uint32_t)(MENU_X + 120) &&
                          y >= (uint32_t)MENU_Y && y < (uint32_t)(MENU_Y + 96);
            int unit_ink = 0, menu_px = 0;
            if (in_unit)
                unit_ink = unitpx[(size_t)(y - UNIT_DY) * UNIT_W +
                                  (x - UNIT_DX)] != 0;
            if (in_menu)
                menu_px = menupx[(size_t)(y - MENU_Y) * 120 + (x - MENU_X)];
            int cls_here;
            switch (cls) {
            case PR_MAP:
                cls_here = !in_unit && !in_menu && !touched[gi];
                break;
            case PR_SPRITE:
                cls_here = in_unit && unit_ink && !ink[gi] && !in_menu;
                break;
            case PR_SPR_HOLE:
                cls_here = in_unit && !unit_ink && !ink[gi] && !in_menu;
                break;
            case PR_TEXT:
                cls_here = ink[gi] != 0 && !in_menu;
                break;
            case PR_TEXT_HOLE:
                cls_here = touched[gi] && !ink[gi] && !in_unit && !in_menu;
                break;
            case PR_PANEL:
                cls_here = in_menu;
                break;
            case PR_COVERED:
                cls_here = ink[gi] != 0 && in_menu;
                break;
            default:
                cls_here = 0;
                break;
            }
            if (!cls_here) continue;

            uint8_t idx = st5_full[gi];
            uint32_t exp32 = pal->c[idx];
            size_t fi = (size_t)y * fw + x;
            /* 1. the driver fb carries the postcard index             */
            CHECK(fb[fi] == idx);
            /* 2. captured32 (backend store) == palette LUT            */
            CHECK(cap32[fi] == exp32);
            /* 3. slot-10 RGB readback == unpacked LUT                 */
            CHECK(rgb10[fi * 3 + 0] == d2r_rgba_r(exp32));
            CHECK(rgb10[fi * 3 + 1] == d2r_rgba_g(exp32));
            CHECK(rgb10[fi * 3 + 2] == d2r_rgba_b(exp32));
            /* 4. the re-opened PPM pixel == the same RGB              */
            CHECK(ppm_px[fi * 3 + 0] == d2r_rgba_r(exp32));
            CHECK(ppm_px[fi * 3 + 1] == d2r_rgba_g(exp32));
            CHECK(ppm_px[fi * 3 + 2] == d2r_rgba_b(exp32));
            /* class-specific layer-source assertions                  */
            if (cls == PR_MAP || cls == PR_SPR_HOLE || cls == PR_TEXT_HOLE)
                CHECK(idx == st1_full[gi]); /* the (shaded) map shows   */
            if (cls == PR_SPRITE)
                CHECK(idx == unitpx[(size_t)(y - UNIT_DY) * UNIT_W +
                                    (x - UNIT_DX)]);
            if (cls == PR_PANEL || cls == PR_COVERED)
                CHECK(idx == menu_px); /* the panel byte is on top    */
            if (cls == PR_TEXT)
                CHECK(idx == ink[gi]); /* topmost opaque glyph value  */
            verified++;
        }
    }
    return verified;
}

/* ------------------------------------------------------------------ *
 * REAL tier
 * ------------------------------------------------------------------ */

static int smoke_real(int argc, char **argv) {
    if (argc < 17) {
        fprintf(stderr,
                "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> <floor.dt1> "
                "<fence.dt1> <objects.dt1> <trees.dt1> <LA.dc6> <RA.dc6> "
                "<TR.dc6> <menupanel.DC6> <ctrlpnl7.DC6> <string.tbl> "
                "<font-root>\n",
                argv[0]);
        return 2;
    }
    for (int i = 3; i <= 15; i++) {
        if (!file_exists(argv[i])) {
            printf("postcard_present REAL: SKIP (%s absent; re-stage the "
                   "sandbox per docs/fleet/POSTCARD_PRESENT.md)\n", argv[i]);
            return 0;
        }
    }
    char path[512];
    CHECK(snprintf(path, sizeof path, "%s/font16.tbl", argv[16]) <
          (int)sizeof path);
    if (!file_exists(path)) {
        printf("postcard_present REAL: SKIP (%s absent)\n", path);
        return 0;
    }
    CHECK(snprintf(path, sizeof path, "%s/font16.DC6", argv[16]) <
          (int)sizeof path);
    if (!file_exists(path)) {
        printf("postcard_present REAL: SKIP (%s absent)\n", path);
        return 0;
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
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[3],
               d2r_ds1_errstr(rc));
        printf("postcard_present REAL: SKIP (no real evidence this run)\n");
        return 0;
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
            printf("smoke: %s: %s — staging absent, SKIP\n", argv[6 + s],
                   d2r_dt1_errstr(rc));
            printf("postcard_present REAL: SKIP (no real evidence this "
                   "run)\n");
            d2r_ds1_free(&map);
            free(ds1_bytes);
            return 0;
        }
        sets[s] = &parsed[s];
        total_tiles += parsed[s].tile_count;
        printf("  dt1 %s: %zu B, %u tiles\n", argv[6 + s], set_lens[s],
               parsed[s].tile_count);
    }
    CHECK(total_tiles == 383); /* 144+31+91+117, per MAP_COMPOSE.md    */

    const size_t npix = (size_t)TW * TH;

    /* palettes: ACT1 pal.dat (display LUT) + Pal.PL2 (light tables)  */
    d2r_palette pal;
    rc = d2r_pal_from_dat_file(&pal, argv[4]);
    if (rc != D2R_PAL_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[4],
               d2r_pal_errstr(rc));
        printf("postcard_present REAL: SKIP (no real evidence this run)\n");
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    d2r_pl2 pl2;
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    rc = d2r_pl2_from_file(&pl2, argv[5], &pl2_bytes, &pl2_len);
    if (rc != D2R_PAL_OK) {
        printf("smoke: %s: %s — staging absent, SKIP\n", argv[5],
               d2r_pal_errstr(rc));
        printf("postcard_present REAL: SKIP (no real evidence this run)\n");
        d2r_ds1_free(&map);
        free(ds1_bytes);
        return 0;
    }
    CHECK(pl2_len == D2R_PL2_SIZE);

    /* pipeline buffers (L12 + rerun + L31 + no-shade variants)       */
    uint8_t *st[6], *st2[6], *st31[6], *stns[6];
    for (int i = 0; i < 6; i++) {
        st[i] = (uint8_t *)xcalloc(npix, 1);
        st2[i] = (uint8_t *)xcalloc(npix, 1);
        st31[i] = (uint8_t *)xcalloc(npix, 1);
        stns[i] = (uint8_t *)xcalloc(npix, 1);
    }
    uint32_t *rgb = (uint32_t *)xcalloc(npix, sizeof *rgb);
    uint32_t *rgb2 = (uint32_t *)xcalloc(npix, sizeof *rgb2);
    uint32_t *rgb31 = (uint32_t *)xcalloc(npix, sizeof *rgb31);
    uint32_t *rgbns = (uint32_t *)xcalloc(npix, sizeof *rgbns);
    uint8_t *scratch = (uint8_t *)xcalloc(SCRATCH_CAP, 1);

    /* the unit: decode + stack TR,LA,RA (sprite-over-map contract)   */
    printf("smoke sprite: MP token layers (dir 0, frame 0)\n");
    d2r_dc6 la_dc, ra_dc, tr_dc;
    uint8_t *la_c, *ra_c, *tr_c;
    real_decode(argv[10], 54, 120, 12, -18, PIN_MP_LA, &la_dc, &la_c);
    real_decode(argv[11], 75, 99, -85, -56, PIN_MP_RA, &ra_dc, &ra_c);
    real_decode(argv[12], 49, 168, -17, 3, PIN_MP_TR, &tr_dc, &tr_c);

    d2r_surface unit;
    unit.w = UNIT_W;
    unit.h = UNIT_H;
    unit.pitch = UNIT_W;
    unit.indices = (uint8_t *)xcalloc(UNIT_W * UNIT_H, 1);
    long opaque = 0;
    {
        /* unit-canvas stacking (sprite-over-map contract): union
         * origin at (-85,-171) relative to the anchor; draw order
         * TR, LA, RA (documented).                                   */
        const struct {
            const uint8_t *px;
            uint32_t w, h;
            int32_t dx, dy;
        } layers[3] = {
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
            CHECK(d2r_raster_blit(
                      &unit, (size_t)UNIT_W * UNIT_H, layers[i].dx,
                      layers[i].dy, &lay, (size_t)layers[i].w * layers[i].h,
                      &(d2r_raster_rect){ 0, 0, layers[i].w, layers[i].h },
                      &(d2r_raster_blit_options){ 0, 1, 0 }) ==
                  D2R_RASTER_OK);
        }
        for (size_t i = 0; i < UNIT_W * UNIT_H; i++)
            if (unit.indices[i]) opaque++;
    }
    CHECK(fnv1a(unit.indices, UNIT_W * UNIT_H) == PIN_UNIT);
    CHECK(opaque == 4672);
    printf("smoke unit canvas: %ux%u, %ld opaque px, fnv1a=%08x (pin OK)\n",
           UNIT_W, UNIT_H, opaque, fnv1a(unit.indices, UNIT_W * UNIT_H));

    /* the panels: decode + structural facts (ui-panel-compose pins)  */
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

    /* the text stack: real string.tbl + font16 (the landed selection)*/
    size_t tbl_len = 0;
    uint8_t *tbl_bytes = slurp(argv[15], &tbl_len);
    CHECK(tbl_bytes != NULL);
    d2r_tbl tbl;
    CHECK(d2r_tbl_open(&tbl, tbl_bytes, tbl_len) == D2R_TBL_OK);
    CHECK(d2r_tbl_count(&tbl) == PIN_TBL_COUNT);
    char vals[4][64];
    uint16_t codes[4][4];
    uint32_t vlens[4];
    int have[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < d2r_tbl_count(&tbl); i++) {
        uint32_t record = 0, vlen = 0;
        const char *key = NULL, *value = NULL;
        if (d2r_tbl_at(&tbl, i, &record, &key, &value, &vlen) != D2R_TBL_OK)
            continue;
        (void)key;
        if (vlen < 1u || vlen > 4u) continue;
        if (have[vlen - 1u]) continue;
        uint32_t j;
        for (j = 0; j < vlen; j++)
            if ((uint8_t)value[j] < 0x20 || (uint8_t)value[j] > 0x7E) break;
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
        for (uint32_t j = 0; j < vlens[L]; j++)
            codes[L][j] = (uint16_t)(uint8_t)vals[L][j];
        printf("real sel L=%u record=%u vlen=%u (pin OK)\n", L + 1u, found,
               vlens[L]);
    }

    real_font rf;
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
            CHECK(d2r_dc6_decode_frame(&rf.sheet, i, canvas, 14u * 16u) ==
                  14l * 16l);
            fh = fnv1a64(canvas, 14u * 16u, fh);
        }
        free(canvas);
        char pin[17];
        CHECK(snprintf(pin, sizeof pin, "%016llx",
                       (unsigned long long)fh) == 16);
        CHECK(strcmp(pin, PIN_FONT16_FRAMES) == 0);
        printf("real font16: hdrH=10 cell=14x16 frames_fnv=%s (pin OK)\n",
               pin);
    }

    /* ---- RUN #1: the postcard at L12 (fills st[] + rgb) ---- */
    postcard_run(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
                 vlens, &menu_s, &ctrl_s, st, rgb, &pal, scratch);

    /* cross-lane upstream pins                                       */
    CHECK(fnv1a(st[0], npix) == PIN_TOWN_INDEX);
    {
        d2r_palette_apply(&pal, st[0], rgb2, npix);
        uint32_t tf = fnv1a((uint8_t *)rgb2, npix * sizeof *rgb2);
        CHECK(tf == PIN_TOWN_RGB);
        printf("smoke town rgb fnv1a=%08x (pin db0743e9, cross-lane)\n", tf);
    }
    {
        const uint8_t *lut12 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL,
                                           REAL_LEVEL);
        CHECK(lut12 != NULL);
        CHECK(memcmp(lut12, pl2_bytes + 0x400u + REAL_LEVEL * 256u, 256) ==
              0); /* API LUT == raw file bytes at 0x400 + 12*256        */
        uint8_t ident = 1;
        for (uint32_t i = 0; i < 256; i++)
            if (lut12[i] != (uint8_t)i) ident = 0;
        CHECK(ident == 0); /* L12 must NOT be the identity              */
        uint32_t s1fnv = fnv1a(st[1], npix);
        CHECK(s1fnv == PIN_SHADE_L12);
        printf("smoke shade L12 index fnv1a=%08x (pin 0f2b379a, "
               "cross-lane)\n", s1fnv);
    }
    {
        const uint8_t *lut31 = d2r_pl2_lut(&pl2, D2R_PL2_LIGHT_LEVEL, 31);
        CHECK(lut31 != NULL);
        for (uint32_t i = 0; i < 256; i++)
            CHECK(lut31[i] == (uint8_t)i); /* the identity-LUT fact    */
    }

    /* THE postcard pins: my pipeline == the landed frame, bytes      */
    uint32_t s2fnv = fnv1a(st[2], npix);
    uint32_t s3fnv = fnv1a(st[3], npix);
    uint32_t s4fnv = fnv1a(st[4], npix);
    uint32_t s5fnv = fnv1a(st[5], npix);
    uint32_t rgbfnv = fnv1a((uint8_t *)rgb, npix * sizeof *rgb);
    CHECK(s2fnv == PIN_PC_S2);
    CHECK(s3fnv == PIN_PC_S3);
    CHECK(s4fnv == PIN_PC_S4);
    CHECK(s5fnv == PIN_PC_S5);
    CHECK(rgbfnv == PIN_PC_RGB);
    printf("smoke stages: s2=%08x s3=%08x s4=%08x s5=%08x rgb=%08x (all "
           "landed pins)\n", s2fnv, s3fnv, s4fnv, s5fnv, rgbfnv);

    /* ---- the full-frame PPM (the landed 9ef40a1a pin on MY bytes) -*/
    uint8_t *rgb3 = rgb32_to_rgb3(rgb, npix);
    CHECK(snprintf(path, sizeof path, "%s/postcard_L12.ppm", outdir) <
          (int)sizeof path);
    uint32_t ppm_fnv = 0;
    CHECK(write_ppm(path, rgb, TW, TH, &ppm_fnv) == 0);
    CHECK(ppm_fnv == PIN_PC_PPM);
    uint8_t *ppm_all = NULL, *ppm_px = NULL;
    size_t ppm_all_len = 0, ppm_px_len = 0;
    CHECK(read_ppm(path, TW, TH, &ppm_all, &ppm_all_len, &ppm_px,
                   &ppm_px_len) == 0);
    CHECK(ppm_px_len == npix * 3);
    CHECK(memcmp(ppm_px, rgb3, npix * 3) == 0);
    printf("smoke ppm %s: file fnv1a=%08x (== landed postcard PPM pin, "
           "read-back exact)\n", path, ppm_fnv);

    /* ---- identity variant: L31 == no-shade (landed proof, re-run) -*/
    postcard_run(&map, sets, nsets, &pl2, 31, 0, &unit, &rf, codes, vlens,
                 &menu_s, &ctrl_s, st31, rgb31, &pal, scratch);
    CHECK(memcmp(st31[1], st[0], npix) == 0); /* L31 shade == plain    */
    postcard_run(&map, sets, nsets, &pl2, 0, 1, &unit, &rf, codes, vlens,
                 &menu_s, &ctrl_s, stns, rgbns, &pal, scratch);
    CHECK(memcmp(stns[5], st31[5], npix) == 0); /* skip == identity    */
    CHECK(memcmp(rgbns, rgb31, npix * sizeof *rgb) == 0);
    CHECK(diff_count(st31[5], st[5], npix) > 0); /* L12 is load-bearing */
    {
        uint32_t l31 = fnv1a(st31[5], npix);
        uint32_t l31rgb = fnv1a((uint8_t *)rgb31, npix * sizeof *rgb31);
        CHECK(l31 == PIN_PC_L31_S5);
        CHECK(l31rgb == PIN_PC_L31_RGB);
        CHECK(snprintf(path, sizeof path, "%s/postcard_L31.ppm", outdir) <
              (int)sizeof path);
        uint32_t pf = 0;
        CHECK(write_ppm(path, rgb31, TW, TH, &pf) == 0);
        PIN_EQ(pf, PPP_PPM_FULL31_FNV);
        printf("smoke L31 trick: shade(L31)==plain town (a700482d), "
               "pipeline(L31) == no-shade byte-for-byte, index=%08x "
               "rgb=%08x\n", l31, l31rgb);
    }

    /* ---- the driver: 1344x700 guest fb, ACT1 palette ---- */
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

    uint8_t *fb12 = (uint8_t *)malloc(fbpx);
    uint8_t *fb31 = (uint8_t *)malloc(fbpx);
    uint32_t *cap12 = (uint32_t *)malloc(fbpx * 4);
    uint32_t *cap31 = (uint32_t *)malloc(fbpx * 4);
    uint8_t *rgb10_12 = (uint8_t *)malloc(fbpx * 3);
    uint8_t *rgb10_31 = (uint8_t *)malloc(fbpx * 3);
    CHECK(fb12 && fb31 && cap12 && cap31 && rgb10_12 && rgb10_31);

    /* text masks for the probe classes (full-frame coordinates)      */
    uint8_t *ink = (uint8_t *)xcalloc(npix, 1);
    uint8_t *touched = (uint8_t *)xcalloc(npix, 1);
    text_walk(ink, touched, codes, vlens, &rf, scratch);

    /* ============ variant 1: THE postcard (L12) to screen ========== */
    memset(fbp, 0, fbpx);
    fb_build(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
             vlens, &menu_s, &ctrl_s, fbp, fw, fh, scratch);
    /* END-TO-END: the 8-bit fb IS the postcard window (index space)  */
    for (uint32_t y = 0; y < fh; y++)
        CHECK(memcmp(fbp + (size_t)y * fw, st[5] + (size_t)y * TW, fw) ==
              0);
    uint32_t fbf12 = fnv1a(fbp, fbpx);
    PIN_EQ(fbf12, PPP_FB_L12_FNV);
    printf("smoke fb L12: 1344x700 zero-copy window == postcard crop, "
           "fnv1a=%08x (fb == postcard index FNV over the window)\n",
           fbf12);

    fb_present(fbp, fw, fh, fb12, cap12, rgb10_12);
    uint32_t capf12 = fnv1a((uint8_t *)cap12, fbpx * 4);
    PIN_EQ(capf12, PPP_CAP_L12_FNV);
    printf("smoke present L12: captured32 fnv1a=%08x == "
           "palette_apply(postcard fb), 1x full rect (Mode A asserted)\n",
           capf12);
    uint32_t rgb12f = fnv1a(rgb10_12, fbpx * 3);
    PIN_EQ(rgb12f, PPP_RGB10_L12_FNV);
    printf("smoke slot-10 RGB L12: fnv1a=%08x == LUT(fb) whole-buffer\n",
           rgb12f);

    /* the captured frame, on disk, vs the pinned postcard PPM        */
    CHECK(snprintf(path, sizeof path, "%s/fb_L12_captured.ppm", outdir) <
          (int)sizeof path);
    uint32_t pfnv12 = 0;
    CHECK(write_ppm(path, cap12, fw, fh, &pfnv12) == 0);
    PIN_EQ(pfnv12, PPP_PPM_FB_L12_FNV);
    {
        uint8_t *fall = NULL, *fpx = NULL;
        size_t fall_len = 0, fpx_len = 0;
        CHECK(read_ppm(path, fw, fh, &fall, &fall_len, &fpx, &fpx_len) ==
              0);
        CHECK(fpx_len == fbpx * 3);
        /* disk-level end-to-end: the captured PPM is the pinned
         * postcard PPM's window, pixel for pixel                    */
        for (uint32_t y = 0; y < fh; y++)
            CHECK(memcmp(fpx + (size_t)y * fw * 3,
                         ppm_px + (size_t)y * TW * 3, (size_t)fw * 3) == 0);
        printf("smoke ppm %s: file fnv1a=%08x, == postcard PPM window "
               "(disk vs disk)\n", path, pfnv12);
        /* probe read-back uses THIS re-opened file                   */
        uint32_t total = 0;
        for (int c = 0; c < PR_CLASSES; c++) {
            uint32_t got = check_probe_class(c, st[5], st[1], ink, touched,
                                             unit.indices, menu_c, &pal,
                                             fb12, cap12, rgb10_12, fpx,
                                             fw, fh);
            CHECK(got >= 16); /* the mission bar, per class            */
            total += got;
            printf("smoke probes L12 %-15s: %u px, all read back through "
                   "the driver path (>= 16)\n", k_class_names[c], got);
        }
        printf("smoke probes L12: %u px total across %d classes\n", total,
               PR_CLASSES);
        free(fall);
    }

    /* Mode B raw-index contract on the postcard fb (defined in
     * VIDEO_8BIT_UPLOAD.md; present_frame itself stays Mode A)       */
    {
        mb8 m;
        memset(&m, 0, sizeof m);
        mb8_bind(&m, fb12, fw, fw, fh);
        d2r_video_backend vb = mb8_backend(&m);
        CHECK(vb.create_surface(vb.ctx, fw, fh) == 9);
        d2r_dirty_batch b;
        d2r_rect full = { 0, 0, fw, fh };
        d2r_dirty_init(&b, 0);
        d2r_dirty_add(&b, &full);
        CHECK(d2r_dirty_flush(&b, &vb, 1, NULL, fw) == 1);
        CHECK(m.clamps == 0 && m.uploads == 1);
        CHECK(fnv1a(m.frame, fbpx) == fnv1a(fb12, fbpx));
        printf("smoke mode-b raw8 L12: full frame fnv1a=%08x == fb "
               "(src32=NULL contract)\n", fnv1a(m.frame, fbpx));
        /* a rect hanging off the right/bottom edge: clamped upload   */
        memset(m.frame, 0, fbpx);
        d2r_rect sticking = { fw - 100, fh - 50, 200, 100 };
        d2r_dirty_init(&b, 0);
        d2r_dirty_add(&b, &sticking);
        CHECK(d2r_dirty_flush(&b, &vb, 1, NULL, fw) == 1);
        CHECK(m.clamps == 2 && m.uploads == 2 &&
              m.px == (uint64_t)fw * fh + 100u * 50u);
        for (uint32_t y = fh - 50; y < fh; y++)
            CHECK(memcmp(m.frame + (size_t)y * fw + (fw - 100),
                         fb12 + (size_t)y * fw + (fw - 100), 100) == 0);
        printf("smoke mode-b raw8 L12: clamped rect 100x50 == fb corner "
               "(row-wise, rect clamped to surface)\n");
        /* a fully-outside rect: no-op                                */
        d2r_rect outside = { fw + 10, 0, 5, 5 };
        d2r_dirty_init(&b, 0);
        d2r_dirty_add(&b, &outside);
        CHECK(d2r_dirty_flush(&b, &vb, 1, NULL, fw) == 1);
        CHECK(m.uploads == 2); /* unchanged: outside rect was a no-op  */
        printf("smoke mode-b raw8 L12: fully-outside rect is a no-op\n");
        free(m.frame);
    }

    /* ============ variant 2: the L31-identity postcard ============ */
    memset(fbp, 0, fbpx);
    fb_build(&map, sets, nsets, &pl2, 31, 0, &unit, &rf, codes, vlens,
             &menu_s, &ctrl_s, fbp, fw, fh, scratch);
    for (uint32_t y = 0; y < fh; y++)
        CHECK(memcmp(fbp + (size_t)y * fw, st31[5] + (size_t)y * TW, fw) ==
              0);
    uint32_t fbf31 = fnv1a(fbp, fbpx);
    PIN_EQ(fbf31, PPP_FB_L31_FNV);
    printf("smoke fb L31: zero-copy window == L31 postcard crop "
           "(== no-shade), fnv1a=%08x\n", fbf31);

    fb_present(fbp, fw, fh, fb31, cap31, rgb10_31);
    uint32_t capf31 = fnv1a((uint8_t *)cap31, fbpx * 4);
    PIN_EQ(capf31, PPP_CAP_L31_FNV);
    CHECK(capf31 != capf12); /* the shade is load-bearing on the wire */
    printf("smoke present L31: captured32 fnv1a=%08x == "
           "palette_apply(L31 fb) != L12 (%08x)\n", capf31, capf12);

    CHECK(snprintf(path, sizeof path, "%s/fb_L31_captured.ppm", outdir) <
          (int)sizeof path);
    uint32_t pfnv31 = 0;
    CHECK(write_ppm(path, cap31, fw, fh, &pfnv31) == 0);
    PIN_EQ(pfnv31, PPP_PPM_FB_L31_FNV);
    {
        uint8_t *fall = NULL, *fpx = NULL;
        size_t fall_len = 0, fpx_len = 0;
        CHECK(read_ppm(path, fw, fh, &fall, &fall_len, &fpx, &fpx_len) ==
              0);
        CHECK(fpx_len == fbpx * 3);
        uint32_t total = 0;
        for (int c = 0; c < PR_CLASSES; c++) {
            uint32_t got = check_probe_class(c, stns[5], stns[1], ink,
                                             touched, unit.indices, menu_c,
                                             &pal, fb31, cap31, rgb10_31,
                                             fpx, fw, fh);
            CHECK(got >= 16);
            total += got;
            printf("smoke probes L31 %-15s: %u px, all read back through "
                   "the driver path (>= 16)\n", k_class_names[c], got);
        }
        printf("smoke probes L31: %u px total across %d classes\n", total,
               PR_CLASSES);
        free(fall);
    }

    /* ---- rerun x2: whole pipeline + fb + present, byte-identical -- */
    postcard_run(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
                 vlens, &menu_s, &ctrl_s, st2, rgb2, &pal, scratch);
    for (int i = 0; i < 6; i++)
        CHECK(memcmp(st2[i], st[i], npix) == 0);
    CHECK(memcmp(rgb2, rgb, npix * sizeof *rgb) == 0);
    memset(fbp, 0, fbpx);
    fb_build(&map, sets, nsets, &pl2, REAL_LEVEL, 0, &unit, &rf, codes,
             vlens, &menu_s, &ctrl_s, fbp, fw, fh, scratch);
    CHECK(memcmp(fbp, fb12, fbpx) == 0);
    int u0 = g_cap.uploads, p0 = g_cap.presents;
    driver_frame();
    CHECK(g_cap.uploads == u0 + 1 && g_cap.presents == p0 + 1);
    CHECK(memcmp(g_cap.pix, cap12, fbpx * 4) == 0);
    printf("smoke rerun: all 6 stages + rgb + fb + captured32 "
           "byte-identical (x2 in-process)\n");

    /* ---- cleanup ---- */
    free(rgb10_31);
    free(rgb10_12);
    free(cap31);
    free(cap12);
    free(fb31);
    free(fb12);
    free(touched);
    free(ink);
    free(rgb3);
    free(ppm_all);
    free(rgbns);
    free(rgb31);
    free(rgb2);
    free(rgb);
    for (int i = 0; i < 6; i++) {
        free(st[i]);
        free(st2[i]);
        free(st31[i]);
        free(stns[i]);
    }
    free(ctrl_c);
    free(menu_c);
    free(tr_c);
    free(ra_c);
    free(la_c);
    free(unit.indices);
    d2r_dc6_free(&ctrl_dc);
    d2r_dc6_free(&menu_dc);
    d2r_dc6_free(&tr_dc);
    d2r_dc6_free(&ra_dc);
    d2r_dc6_free(&la_dc);
    free(rf.dbuf);
    free(rf.tbuf);
    d2r_dc6_free(&rf.sheet);
    free(tbl_bytes);
    free(pl2_bytes);
    free(scratch);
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
    printf("postcard_present REAL: OK (%d checks)\n", g_checks);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "REAL") == 0)
        return smoke_real(argc, argv);
    fprintf(stderr,
            "usage: %s REAL <outdir> <DS1> <pal.dat> <PL2> <floor.dt1> "
            "<fence.dt1> <objects.dt1> <trees.dt1> <LA.dc6> <RA.dc6> "
            "<TR.dc6> <menupanel.DC6> <ctrlpnl7.DC6> <string.tbl> "
            "<font-root>\n", argv[0]);
    return 2;
}
