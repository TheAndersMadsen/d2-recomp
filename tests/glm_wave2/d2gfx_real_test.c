/* d2gfx_real_test.c — REAL-ASSET tier for the native D2Gfx render driver
 * (wave 44 glm2-d2gfx-real lane; extends runtime/src/d2gfx_driver_test.c,
 * which stays the synthetic-ABI tier).
 *
 * Drives the landed 54-slot driver exactly as the game does (slots entered
 * through d2r_dispatch with __fastcall registers, callee-pops stack, ESP
 * balance checked per call) while the pixels come from REAL swept assets:
 *
 *   Tier A (always runs, authored data only):
 *     an authored DC6 file (RLE written byte by byte, format per
 *     docs/research/formats.md) + an authored palette go through the full
 *     composition path: CreateSurface(3) -> SetPalette(28) -> BeginScene(6)
 *     -> frame decode (dc6.c) + raster.c blits into the driver's guest
 *     framebuffer -> EndScene(7) -> present(8) through a capturing backend.
 *
 *   Tier B (SKIP with message when build/glm2-asset-sweep/files is absent;
 *     override the root with D2GFX_REAL_STAGING):
 *     REAL palettes (d2data ACT1 + Menu0 pal.dat, ACT1 Pal.PL2 via d2pal.c)
 *     and REAL census-decoded DC6s (d2data item icons) through the same
 *     path, plus the REAL PL2 transform LUTs through SetPaletteTables(29)
 *     and the draw-mode fill slots (46/47).
 *
 * Claims asserted (invariants + determinism; pixel-truth vs the original
 * renderer is the render-lane comparison, NOT this tier):
 *   1. palette-application exactness: the composed present output equals,
 *      pixel for pixel, a direct d2r_palette_apply of the same framebuffer
 *      with the palette d2pal produced — the driver's slot-28 load, its
 *      shadow32 conversion and backend submission never perturb a pixel;
 *      GetBackBuffer(10) packed-RGB readback matches the same palette;
 *   2. transparency integrity: DC6 index 0 is never painted — every
 *      transparent source pixel leaves the background index intact;
 *   3. determinism: recomposing the same frame reproduces the same bytes;
 *   4. FNV-1a pins of composed outputs and of the loaded palettes (stable
 *      across reruns and compilers; inputs pinned by byte FNV here, by
 *      sha256 in docs/fleet/D2GFX_REAL.md);
 *   5. REAL cross-format identity: ACT1 pal.dat and the ACT1 Pal.PL2 base
 *      palette decode to the same 256 entries;
 *   6. the palette.c dirty-rect batch composed over the same blits presents
 *      exactly the same pixels as the full-frame apply (and welds rects).
 *
 * Real inputs (sha256 in docs/fleet/D2GFX_REAL.md; NO game bytes here):
 *   data/global/palette/ACT1/pal.dat   data/global/palette/Menu0/pal.dat
 *   data/global/palette/ACT1/Pal.PL2
 *   data/global/items/{flp2ax,flpcap,fkpskp}.DC6  (17 frames each)
 *
 * Build & run (repository root; unique output dir per run):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -pthread -Iruntime/include \
 *       -o build/glm2-d2gfx-real/d2gfx_real_test \
 *       tests/glm_wave2/d2gfx_real_test.c \
 *       runtime/src/d2gfx_driver.c runtime/src/palette.c runtime/src/raster.c \
 *       runtime/src/dc6.c runtime/src/d2pal.c runtime/src/dispatch.c \
 *       runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
 *   build/glm2-d2gfx-real/d2gfx_real_test
 * Both cc=gcc and cc=clang must build clean and print the same pins.
 */
#include "d2r/d2gfx_driver.h"
#include "d2r/d2pal.h"
#include "d2r/dc6.h"
#include "d2r/dispatch.h"
#include "d2r/raster.h"
#include "d2r/teb.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- check harness --------------------------------------------------------- */

static int g_fail, g_checks;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint32_t fnv1a(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

static void pin32(const char *what, uint32_t got, uint32_t want) {
    if (got != want)
        fprintf(stderr, "pin %s: got %08" PRIx32 " want %08" PRIx32 "\n",
                what, got, want);
    CHECK(got == want);
}

/* ---- dispatch.c's thread hook needs a TEB provider (winshim in prod) ------- */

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

/* ---- guest fixture layout --------------------------------------------------- */

#define DATA_PAGE    0x0072C000u
#define SETTINGS     0x0072C098u
#define HELPERS      0x0072C0B0u
#define GFX_PAGE     0x007C0000u
#define HEAP         0x10000000u
#define PAL_VA       (HEAP + 0x0000u)   /* PALETTEENTRY[256] for slot 28   */
#define SHIFT_VA     (HEAP + 0x0400u)   /* 0x48 dwords for slot 29         */
#define LUT1_VA      (HEAP + 0x0800u)   /* 256-byte 1D LUT                 */
#define LUT2_VA      (HEAP + 0x10000u)  /* 64K 2D LUT                      */
#define RGB_VA       (HEAP + 0x40000u)  /* GetBackBuffer readback          */
#define HEAP_SIZE    0x00400000u
#define RET_ADDR     0x00401234u

#define H0 0x004F6470u   /* D2Gfx helper cb0 (FillYBufferTable) */

static d2r_memory *M;
static d2r_cpu C;

static uint32_t rd(uint32_t a) { return d2r_load32(M, a, 0); }
static void wr(uint32_t a, uint32_t v) { d2r_store32(M, a, v, 0); }

/* The driver forwards cb0 (bits, pitch, height, 0) on surface lifecycle;
 * recording the calls is enough — pixels are composed host-side here. */
static uint32_t g_cb0_calls;
static void f_h0(d2r_cpu *c) {
    g_cb0_calls++;
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + 4u * 2);
}

static const d2r_target g_game[] = {{H0, f_h0}};

/* ---- calling a slot the way D2Gfx does -------------------------------------- */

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
    if (d2r_reg_get(&C, D2R_REG_EIP, 4) != RET_ADDR ||
        d2r_reg_get(&C, D2R_REG_ESP, 4) != esp + 4u + 4u * abi->stack_dwords) {
        g_fail++;
        fprintf(stderr, "FAIL slot %u (%s): EIP/ESP balance broken\n", idx,
                abi->name);
    }
    g_checks++;
    d2r_reg_put(&C, D2R_REG_ESP, 4, esp0);
    return (uint32_t)d2r_reg_get(&C, D2R_REG_EAX, 4);
}
#define S(...) (const uint32_t[]){__VA_ARGS__}, (uint32_t)(sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
#define NOSTACK NULL, 0

/* ---- driver framebuffer access ---------------------------------------------- */

static uint32_t g_w, g_h;
static uint8_t *fb(void) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    g_w = in.width;
    g_h = in.height;
    return d2r_mem_host_ptr(M, in.fb_va, in.width * in.height);
}

/* ---- capturing backend ------------------------------------------------------- */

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
    k->pix = calloc((size_t)w * h, 4);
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
    (void)h;
    k->uploads++;
    for (uint32_t y = 0; y < r->h; y++)
        memcpy(k->pix + (size_t)(r->y + y) * k->w + r->x,
               src + (size_t)(r->y + y) * pitch + r->x, r->w * 4);
}
static void cap_present(void *ctx, int h) { (void)h; ((cap *)ctx)->presents++; }

static cap g_cap;
static d2r_video_backend g_vb = {"capture", &g_cap, cap_create, cap_destroy,
                                 cap_palette, cap_upload, cap_present};

/* present (slot 8) and FNV the composed RGBA output */
static uint32_t present_hash(void) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    uint32_t presents = in.presents;
    int uploads = g_cap.uploads;
    CHECK(slot(8, 0, 0, NOSTACK) == 1);
    d2r_d2gfx_get_info(&in);
    CHECK(in.presents == presents + 1);
    CHECK(g_cap.uploads == uploads + 1);
    CHECK(g_cap.w == g_w && g_cap.h == g_h);
    return fnv1a(g_cap.pix, (size_t)g_w * g_h * 4);
}

/* the composed output must equal a direct palette.c application of the
 * same framebuffer with the palette the driver itself holds */
static void expect_capture_equals_direct(const char *what) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(memcmp(&g_cap.pal, &in.palette, sizeof in.palette) == 0);
    uint32_t *ref = malloc((size_t)g_w * g_h * 4);
    CHECK(ref != NULL);
    if (!ref) return;
    d2r_palette_apply(&in.palette, fb(), ref, (size_t)g_w * g_h);
    size_t bad = (size_t)-1;
    for (size_t i = 0; i < (size_t)g_w * g_h; i++)
        if (ref[i] != g_cap.pix[i]) { bad = i; break; }
    if (bad != (size_t)-1) {
        fprintf(stderr, "FAIL %s: pixel %zu differs (driver %08" PRIx32
                " vs direct %08" PRIx32 ")\n", what, bad, g_cap.pix[bad],
                ref[bad]);
        g_fail++;
    }
    g_checks++;
    free(ref);
}

/* GetBackBuffer(10): packed R,G,B per pixel == the driver palette */
static void expect_readback_equals_palette(void) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    slot(10, RGB_VA, 0, NOSTACK);
    const uint8_t *idx = fb();
    uint32_t bad = (uint32_t)-1;
    for (uint32_t i = 0; i < g_w * g_h; i++) {
        uint32_t c = in.palette.c[idx[i]];
        uint32_t rgb = d2r_load8(M, RGB_VA + 3 * i, 0) |
                       (d2r_load8(M, RGB_VA + 3 * i + 1, 0) << 8) |
                       (d2r_load8(M, RGB_VA + 3 * i + 2, 0) << 16);
        if (rgb != (c & 0xFFFFFFu)) { bad = i; break; }
    }
    if (bad != (uint32_t)-1) {
        fprintf(stderr, "FAIL readback: pixel %" PRIu32 "\n", bad);
        g_fail++;
    }
    g_checks++;
}

/* ---- composition helpers ------------------------------------------------------ */

/* fill the whole guest framebuffer with one background index */
static void compose_bg(uint8_t bg) {
    uint8_t *p = fb();
    d2r_surface s;
    d2r_surface_init(&s, g_w, g_h, g_w, p);
    d2r_raster_rect full = {0, 0, g_w, g_h};
    CHECK(d2r_raster_fill(&s, (size_t)g_w * g_h, &full, bg) == D2R_RASTER_OK);
}

/* decode one DC6 frame and blit it (index 0 transparent) onto the fb;
 * returns the placed rect through `out` */
static int blit_dc6_frame(const d2r_dc6 *d, uint32_t frame_index,
                          int32_t x, int32_t y, d2r_rect *out) {
    const d2r_dc6_frame *f = &d->frames[frame_index];
    uint8_t *canvas = malloc((size_t)f->width * f->height);
    CHECK(canvas != NULL);
    if (!canvas) return 0;
    long n = d2r_dc6_decode_frame(d, frame_index, canvas,
                                  (size_t)f->width * f->height);
    CHECK(n == (long)(f->width * f->height));
    d2r_surface src, dst;
    d2r_surface_init(&src, f->width, f->height, f->width, canvas);
    d2r_surface_init(&dst, g_w, g_h, g_w, fb());
    d2r_raster_rect srect = {0, 0, f->width, f->height};
    d2r_raster_blit_options opt = {NULL, 1, 0};
    int rc = d2r_raster_blit(&dst, (size_t)g_w * g_h, x, y, &src,
                             (size_t)f->width * f->height, &srect, &opt);
    CHECK(rc == D2R_RASTER_OK);
    if (out) {
        out->x = (uint32_t)x;
        out->y = (uint32_t)y;
        out->w = f->width;
        out->h = f->height;
    }
    free(canvas);
    return rc == D2R_RASTER_OK;
}

/* every opaque source pixel must be on the fb, every transparent one must
 * have left the background intact */
static void expect_sprite_integrity(const d2r_dc6 *d, uint32_t frame_index,
                                    int32_t x, int32_t y, uint8_t bg) {
    const d2r_dc6_frame *f = &d->frames[frame_index];
    uint8_t *canvas = malloc((size_t)f->width * f->height);
    CHECK(canvas != NULL);
    if (!canvas) return;
    CHECK(d2r_dc6_decode_frame(d, frame_index, canvas,
                               (size_t)f->width * f->height) ==
          (long)(f->width * f->height));
    const uint8_t *fbi = fb();
    uint32_t bad = (uint32_t)-1, trans = 0;
    for (uint32_t ry = 0; ry < f->height; ry++) {
        for (uint32_t rx = 0; rx < f->width; rx++) {
            uint8_t s = canvas[ry * f->width + rx];
            uint8_t got = fbi[(uint32_t)(y + (int32_t)ry) * g_w +
                              (uint32_t)(x + (int32_t)rx)];
            if (s == 0) {
                trans++;
                if (got != bg) { bad = ry * f->width + rx; break; }
            } else if (got != s) { bad = ry * f->width + rx; break; }
        }
        if (bad != (uint32_t)-1) break;
    }
    if (bad != (uint32_t)-1) {
        fprintf(stderr, "FAIL integrity frame %" PRIu32 ": canvas idx %" PRIu32 "\n",
                frame_index, bad);
        g_fail++;
    }
    g_checks++;
    CHECK(trans > 0); /* the fixture must actually exercise transparency */
    free(canvas);
}

/* ---- authored palette / authored DC6 ------------------------------------------ */

/* PALETTEENTRY[256] guest bytes from a d2r_palette (R,G,B,flags) */
static void load_palette_via_slot28(const d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = pal->c[i];
        wr(PAL_VA + 4 * i, d2r_rgba_r(c) | (d2r_rgba_g(c) << 8) |
                            (d2r_rgba_b(c) << 16));
    }
    slot(28, PAL_VA, 0, NOSTACK);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(memcmp(in.palette.c, pal->c, sizeof pal->c) == 0);
}

static void authored_palette(d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++)
        pal->c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)(255 - i),
                                  (uint8_t)(i ^ 0x5A), 0xFF);
}

/* minimal DC6 writer (version 6, flags 1, encoding 1, 1 direction,
 * bottom-up scanlines) — byte layout per docs/research/formats.md */
typedef struct {
    uint8_t *buf;
    size_t len, cap;
} wvec;

static void wput(wvec *v, const void *p, size_t n) {
    if (v->len + n > v->cap) {
        v->cap = (v->len + n) * 2 + 64;
        v->buf = realloc(v->buf, v->cap);
    }
    memcpy(v->buf + v->len, p, n);
    v->len += n;
}
static void wu32(wvec *v, uint32_t x) {
    uint8_t b[4];
    for (unsigned i = 0; i < 4; i++) b[i] = (uint8_t)(x >> (8u * i));
    wput(v, b, 4);
}
static void wrle_line(wvec *v, const uint8_t *row, uint32_t w) {
    uint32_t x = 0;
    while (x < w) {
        if (row[x] == 0) {
            uint32_t run = 0;
            while (x + run < w && row[x + run] == 0 && run < 0x7F) run++;
            uint8_t b = (uint8_t)(0x80 | run);
            wput(v, &b, 1);
            x += run;
        } else {
            uint32_t run = 0;
            while (x + run < w && row[x + run] != 0 && run < 0x7F) run++;
            uint8_t b = (uint8_t)run;
            wput(v, &b, 1);
            wput(v, row + x, run);
            x += run;
        }
    }
    uint8_t eol = 0x80;
    wput(v, &eol, 1);
}

/* frames are (w,h,img) row-major top-down, 0 = transparent */
static void build_authored_dc6(wvec *out, const uint8_t *img0, uint32_t w0,
                               uint32_t h0, const uint8_t *img1, uint32_t w1,
                               uint32_t h1) {
    wvec head = {0, 0, 0}, body = {0, 0, 0};
    const uint32_t ws[2] = {w0, w1}, hs[2] = {h0, h1};
    const uint8_t *imgs[2] = {img0, img1};
    wu32(&head, 6);      /* version  */
    wu32(&head, 1);      /* flags    */
    wu32(&head, 1);      /* encoding */
    wu32(&head, 0);      /* termination */
    wu32(&head, 1);      /* directions  */
    wu32(&head, 2);      /* frames per direction */
    size_t ptr_at = head.len;
    wu32(&head, 0);
    wu32(&head, 0);
    size_t offs[2];
    for (int i = 0; i < 2; i++) {
        offs[i] = body.len;
        wu32(&body, 0);            /* flipped (bottom-up) */
        wu32(&body, ws[i]);
        wu32(&body, hs[i]);
        wu32(&body, i == 0 ? (uint32_t)-4 : 2);   /* offset_x */
        wu32(&body, i == 0 ? 12 : (uint32_t)-3);  /* offset_y */
        wu32(&body, 0);            /* unknown */
        wu32(&body, 0);            /* next block */
        size_t count_at = body.len;
        wu32(&body, 0);
        size_t rle_at = body.len;
        for (int32_t y = (int32_t)hs[i] - 1; y >= 0; y--)
            wrle_line(&body, imgs[i] + (size_t)y * ws[i], ws[i]);
        uint32_t rle_len = (uint32_t)(body.len - rle_at);
        uint8_t term[3] = {0, 0, 0};
        wput(&body, term, 3);
        for (unsigned b = 0; b < 4; b++)
            body.buf[count_at + b] = (uint8_t)(rle_len >> (8u * b));
    }
    wput(out, head.buf, head.len);
    for (int i = 0; i < 2; i++)
        for (unsigned b = 0; b < 4; b++)
            out->buf[ptr_at + 4u * (size_t)i + b] =
                (uint8_t)((uint32_t)(head.len + offs[i]) >> (8u * b));
    wput(out, body.buf, body.len);
    free(head.buf);
    free(body.buf);
}

static const uint8_t SPRITE0[63] = {  /* 9x7 ring + centre, transparent border */
    0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 31, 32, 33, 34, 35, 36, 37, 0,
    0, 41, 0, 0, 0, 0, 0, 42, 0,
    0, 43, 0, 99, 98, 97, 0, 44, 0,
    0, 45, 0, 0, 0, 0, 0, 46, 0,
    0, 51, 52, 53, 54, 55, 56, 57, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0,
};
static const uint8_t SPRITE1[30] = {  /* 6x5 with interior transparency */
    1, 2, 3, 4, 5, 6,
    7, 0, 8, 9, 10, 11,
    12, 13, 14, 0, 15, 16,
    17, 18, 19, 20, 21, 22,
    23, 24, 25, 26, 27, 28,
};

/* ---- real-asset staging --------------------------------------------------------- */

#define STAGING_DEFAULT "build/glm2-asset-sweep/files/d2data/data/global"
static const char *staging(void) {
    const char *env = getenv("D2GFX_REAL_STAGING");
    return (env && env[0]) ? env : STAGING_DEFAULT;
}

static int staging_file(const char *rel, char *out, size_t outsz) {
    snprintf(out, outsz, "%s/%s", staging(), rel);
    FILE *f = fopen(out, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

#define PIN_COMPOSED_AUTHORED      0x4045ed65u
#define PIN_PAL_AUTHORED           0x525377c5u
#define PIN_PAL_ACT1               0xe2383d58u
#define PIN_COMPOSED_ACT1          0x6c14c2adu
#define PIN_PAL_MENU0              0x7beb0ea8u
#define PIN_COMPOSED_MENU0         0xa544b241u
#define PIN_DC6_FNV0               0xb4021e24u /* d2r_dc6 idxhash cross-check */
#define PIN_DC6_FNV1               0xf251e78fu
#define PIN_DC6_FNV2               0x51390a17u
#define PIN_COMPOSED_REAL          0xe3a1f2fdu
#define PIN_FILL_BLEND50           0xae5ef545u
#define PIN_ALPHA_BLEND25          0x23f3cdc5u
#define PIN_ALPHA_BLEND50          0xae5ef545u /* == fill: same fb, same present */
#define PIN_DIRTY_COMPOSED         0x8e0928ddu  /* ACT1 palette (real tier)  */
#define PIN_DIRTY_COMPOSED_AUTH    0x885246bdu  /* authored palette (skip)   */

/* ---- tier B state ------------------------------------------------------------------ */

static d2r_palette g_pal_act1, g_pal_menu0;

static void compose_two_authored_sprites(const d2r_dc6 *d) {
    slot(6, 1, 0x11, S(0x22, 0x33));          /* BeginScene + clear */
    compose_bg(0x7B);
    blit_dc6_frame(d, 0, 100, 50, NULL);
    blit_dc6_frame(d, 1, 200, 100, NULL);
    slot(7, 0, 0, NOSTACK);                   /* EndScene */
}

/* parse a freshly built authored DC6 (the wvec must be zeroed) */
static int parse_authored(wvec *file, d2r_dc6 *dc) {
    build_authored_dc6(file, SPRITE0, 9, 7, SPRITE1, 6, 5);
    if (d2r_dc6_parse(dc, file->buf, file->len) != D2R_DC6_OK) return 0;
    return 1;
}
static void free_authored(wvec *file, d2r_dc6 *dc) {
    d2r_dc6_free(dc);
    free(file->buf);
    file->buf = NULL;
    file->len = file->cap = 0;
}

/* ---- tests -------------------------------------------------------------------------- */

static void setup(void) {
    M = d2r_mem_reserve();
    CHECK(M != NULL);
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    CHECK(d2r_mem_map(M, DATA_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, GFX_PAGE, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(M, HEAP, HEAP_SIZE, rw) == 0);
    /* shipped per-mode array: {0, GDI, 0, DDraw, Glide, 0, D3D, 0} */
    const uint32_t modes[8] = {0, 0x747E00u, 0, 0x72D8E8u, 0x72D390u, 0, 0x747880u, 0};
    for (uint32_t m = 0; m < 8; m++) wr(D2R_D2GFX_MODE_TABLE + 4 * m, modes[m]);
    const uint32_t settings[6] = {0, 1, 0, 155, 1, 1};
    for (uint32_t i = 0; i < 6; i++) wr(SETTINGS + 4 * i, settings[i]);
    const uint32_t helpers[7] = {H0, 0, 0, 0, 0, 0, 0};
    for (uint32_t i = 0; i < 7; i++) wr(HELPERS + 4 * i, helpers[i]);
    d2r_dispatch_init(M, g_game, 1);
    d2r_cpu_set_trap(count_trap, NULL);
    CHECK(d2r_thread_setup_main(&C, M) == 0);
    d2r_d2gfx_set_backend(&g_vb);
    int patched = d2r_d2gfx_install(M, g_game, 1, D2R_D2GFX_MODES_DEFAULT);
    CHECK(patched == 2);
    wr(D2R_D2GFX_ACTIVE_PTR, rd(D2R_D2GFX_MODE_TABLE + 4 * 1));
    CHECK(slot(12, 8, 1, NOSTACK) == 0);       /* SetOption */
    CHECK(slot(0, 0x00400000u, 0, NOSTACK) == 1); /* Detect */
    CHECK(slot(1, SETTINGS, HELPERS, NOSTACK) == 1); /* Init */
    CHECK(slot(3, 0x1234u, 0, NOSTACK) == 1);  /* CreateSurface 640x480 */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.width == 640 && in.height == 480 && in.fb_va == D2R_D2GFX_FB_VA);
    CHECK(g_cb0_calls == 1);                   /* FillYBufferTable published */
}

static void test_authored_tier(void) {
    d2r_palette pal;
    authored_palette(&pal);
    pin32("pal-authored", fnv1a(pal.c, sizeof pal.c), PIN_PAL_AUTHORED);
    load_palette_via_slot28(&pal);

    wvec file = {0, 0, 0};
    d2r_dc6 dc;
    CHECK(parse_authored(&file, &dc));
    CHECK(dc.frame_count == 2);
    CHECK(dc.frames[0].width == 9 && dc.frames[0].height == 7);
    CHECK(dc.frames[1].width == 6 && dc.frames[1].height == 5);
    CHECK(dc.frames[0].offset_x == -4 && dc.frames[0].offset_y == 12);
    CHECK(dc.frames[1].offset_x == 2 && dc.frames[1].offset_y == -3);

    /* decode round-trip vs the authored rows (bottom-up storage path) */
    uint8_t canvas[63];
    CHECK(d2r_dc6_decode_frame(&dc, 0, canvas, sizeof canvas) == 63);
    CHECK(memcmp(canvas, SPRITE0, sizeof SPRITE0) == 0);
    CHECK(d2r_dc6_decode_frame(&dc, 1, canvas, sizeof canvas) == 30);
    CHECK(memcmp(canvas, SPRITE1, sizeof SPRITE1) == 0);

    /* compose, present, exactness + transparency + pins. bg index 0x7B:
     * chosen to not collide with any authored sprite index so the
     * "outside" census is exact. */
    compose_two_authored_sprites(&dc);
    expect_sprite_integrity(&dc, 0, 100, 50, 0x7B);
    expect_sprite_integrity(&dc, 1, 200, 100, 0x7B);
    uint32_t outside = 0, opaque = 0;           /* bg preserved everywhere else */
    const uint8_t *fbi = fb();
    for (uint32_t i = 0; i < g_w * g_h; i++) outside += fbi[i] == 0x7B;
    for (size_t i = 0; i < sizeof SPRITE0; i++) opaque += SPRITE0[i] != 0;
    for (size_t i = 0; i < sizeof SPRITE1; i++) opaque += SPRITE1[i] != 0;
    CHECK(outside == g_w * g_h - opaque);
    uint32_t h1 = present_hash();
    pin32("composed-authored", h1, PIN_COMPOSED_AUTHORED);
    expect_capture_equals_direct("authored");
    expect_readback_equals_palette();

    /* determinism: identical recomposition is byte-identical */
    compose_two_authored_sprites(&dc);
    CHECK(present_hash() == h1);

    free_authored(&file, &dc);
}

/* shared body of the real tier: compose the three REAL item sprites over a
 * background with the REAL ACT1 palette and pin the composed output */
static void compose_real_sprites(d2r_dc6 *axe, d2r_dc6 *capc, d2r_dc6 *skull) {
    slot(6, 1, 0x11, S(0x22, 0x33));
    compose_bg(0x7B);
    blit_dc6_frame(axe, 0, 40, 40, NULL);
    blit_dc6_frame(capc, 0, 80, 42, NULL);
    blit_dc6_frame(skull, 0, 120, 44, NULL);
    slot(7, 0, 0, NOSTACK);
}

static void test_real_palettes(int *skipped) {
    char path[512];
    if (!staging_file("palette/ACT1/pal.dat", path, sizeof path)) {
        printf("SKIP(d2gfx-real): no sweep staging at %s — real tiers skipped\n",
               staging());
        *skipped = 1;
        return;
    }

    /* ACT1 pal.dat through d2pal -> slot 28 -> composition */
    CHECK(d2r_pal_from_dat_file(&g_pal_act1, path) == D2R_PAL_OK);
    pin32("pal-act1", fnv1a(g_pal_act1.c, sizeof g_pal_act1.c), PIN_PAL_ACT1);
    load_palette_via_slot28(&g_pal_act1);

    wvec authored = {0, 0, 0};
    d2r_dc6 adc;
    CHECK(parse_authored(&authored, &adc));
    compose_two_authored_sprites(&adc);
    pin32("composed-act1", present_hash(), PIN_COMPOSED_ACT1);
    expect_capture_equals_direct("act1");
    free_authored(&authored, &adc);

    /* Menu0 pal.dat: a DIFFERENT real palette must compose differently */
    CHECK(staging_file("palette/Menu0/pal.dat", path, sizeof path));
    CHECK(d2r_pal_from_dat_file(&g_pal_menu0, path) == D2R_PAL_OK);
    pin32("pal-menu0", fnv1a(g_pal_menu0.c, sizeof g_pal_menu0.c), PIN_PAL_MENU0);
    CHECK(memcmp(g_pal_act1.c, g_pal_menu0.c, sizeof g_pal_act1.c) != 0);
    load_palette_via_slot28(&g_pal_menu0);
    CHECK(parse_authored(&authored, &adc));
    compose_two_authored_sprites(&adc);
    uint32_t hmenu = present_hash();
    pin32("composed-menu0", hmenu, PIN_COMPOSED_MENU0);
    CHECK(hmenu != PIN_COMPOSED_ACT1 || memcmp(g_pal_act1.c, g_pal_menu0.c,
                                               sizeof g_pal_act1.c) == 0);
    expect_capture_equals_direct("menu0");
    free_authored(&authored, &adc);

    /* ACT1 Pal.PL2: parses at the exact format size and its base palette is
     * the SAME 256 entries as the ACT1 pal.dat (real cross-format identity) */
    CHECK(staging_file("palette/ACT1/Pal.PL2", path, sizeof path));
    uint8_t *pl2_bytes = NULL;
    size_t pl2_len = 0;
    CHECK(d2r_pal_read_file(path, &pl2_bytes, &pl2_len) == D2R_PAL_OK);
    CHECK(pl2_len == D2R_PL2_SIZE);
    d2r_pl2 pl2;
    CHECK(d2r_pl2_parse(&pl2, pl2_bytes, pl2_len) == D2R_PAL_OK);
    d2r_palette pl2_base;
    CHECK(d2r_pl2_base_palette(&pl2, &pl2_base) == D2R_PAL_OK);
    CHECK(memcmp(pl2_base.c, g_pal_act1.c, sizeof pl2_base.c) == 0);

    /* REAL PL2 transform LUTs through SetPaletteTables(29) + the fill slots.
     * Mapping note (docs/fleet/D2GFX_REAL.md): WHICH game table lives in
     * WHICH shift slot is the render-lane's claim — here the real LUT bytes
     * go through the driver's documented table indices and must come out
     * pixel-exact vs a direct LUT application. */
    const uint8_t *blend25 = pl2.blend25;
    const uint8_t *blend50 = pl2.blend50;
    CHECK(blend25 && blend50);

    /* shift[1] = 2D LUT (mode 1): T[dst*256 + src] */
    for (uint32_t d = 0; d < 256; d++)
        for (uint32_t s = 0; s < 256; s++)
            d2r_store8(M, LUT2_VA + d * 256u + s, blend50[d * 256u + s], 0);
    for (uint32_t i = 0; i < D2R_D2GFX_SHIFT_DWORDS; i++) wr(SHIFT_VA + 4 * i, 0);
    wr(SHIFT_VA + 4 * 1, LUT2_VA);
    slot(29, SHIFT_VA, 0, NOSTACK);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.shift_loaded);

    slot(6, 1, 0x11, S(0x22, 0x33));
    compose_bg(0x37);
    slot(46, 10, 20, S(210, 130, 0x81, 1));    /* DrawBox mode 1 */
    slot(7, 0, 0, NOSTACK);
    /* driver-vs-direct over the filled rect */
    const uint8_t *fbi = fb();
    uint32_t bad = (uint32_t)-1;
    for (int32_t y = 20; y < 130 && bad == (uint32_t)-1; y++)
        for (int32_t x = 10; x < 210; x++) {
            uint8_t want = blend50[(size_t)0x37 * 256u + 0x81u];
            if (fbi[(uint32_t)y * g_w + (uint32_t)x] != want) { bad = 1; break; }
        }
    CHECK(bad == (uint32_t)-1);
    pin32("fill-blend50", present_hash(), PIN_FILL_BLEND50);
    expect_capture_equals_direct("pl2-fill");

    /* DrawBoxAlpha: alpha 0x80 -> mode 2 (shift[0] 2D LUT = PL2 blend25),
     * alpha 0x50 -> mode 1 (shift[1] = PL2 blend50) */
    for (uint32_t d = 0; d < 256; d++)
        for (uint32_t s = 0; s < 256; s++)
            d2r_store8(M, LUT2_VA + d * 256u + s, blend25[d * 256u + s], 0);
    wr(SHIFT_VA + 4 * 0, LUT2_VA);
    wr(SHIFT_VA + 4 * 1, LUT2_VA);             /* placeholder, re-set below */
    slot(29, SHIFT_VA, 0, NOSTACK);
    slot(6, 1, 0x11, S(0x22, 0x33));
    compose_bg(0x37);
    slot(47, 10, 20, S(210, 130, 0x81, 0x80)); /* mode 2: blend25 LUT */
    slot(7, 0, 0, NOSTACK);
    bad = (uint32_t)-1;
    for (int32_t y = 20; y < 130 && bad == (uint32_t)-1; y++)
        for (int32_t x = 10; x < 210; x++) {
            uint8_t want = blend25[(size_t)0x37 * 256u + 0x81u];
            if (fbi[(uint32_t)y * g_w + (uint32_t)x] != want) { bad = 1; break; }
        }
    CHECK(bad == (uint32_t)-1);
    pin32("alpha-blend25", present_hash(), PIN_ALPHA_BLEND25);

    for (uint32_t d = 0; d < 256; d++)
        for (uint32_t s = 0; s < 256; s++)
            d2r_store8(M, LUT2_VA + d * 256u + s, blend50[d * 256u + s], 0);
    wr(SHIFT_VA + 4 * 1, LUT2_VA);
    slot(29, SHIFT_VA, 0, NOSTACK);
    slot(6, 1, 0x11, S(0x22, 0x33));
    compose_bg(0x37);
    slot(47, 10, 20, S(210, 130, 0x81, 0x50)); /* mode 1: blend50 LUT */
    slot(7, 0, 0, NOSTACK);
    bad = (uint32_t)-1;
    for (int32_t y = 20; y < 130 && bad == (uint32_t)-1; y++)
        for (int32_t x = 10; x < 210; x++) {
            uint8_t want = blend50[(size_t)0x37 * 256u + 0x81u];
            if (fbi[(uint32_t)y * g_w + (uint32_t)x] != want) { bad = 1; break; }
        }
    CHECK(bad == (uint32_t)-1);
    pin32("alpha-blend50", present_hash(), PIN_ALPHA_BLEND50);
    expect_capture_equals_direct("pl2-alpha");

    free(pl2_bytes);
}

static void test_real_dc6(int skipped) {
    if (skipped) return;
    static const struct {
        const char *rel;
        uint32_t w, h;
        uint32_t hash;
    } files[3] = {
        {"items/flp2ax.dc6", 14, 16, PIN_DC6_FNV0},
        {"items/flpcap.DC6", 10, 7, PIN_DC6_FNV1},
        {"items/fkpskp.DC6", 5, 6, PIN_DC6_FNV2},
    };
    d2r_dc6 dc[3];
    uint8_t *bytes[3] = {0, 0, 0};
    char path[512];
    for (int i = 0; i < 3; i++) {
        CHECK(staging_file(files[i].rel, path, sizeof path));
        size_t len = 0;
        CHECK(d2r_pal_read_file(path, &bytes[i], &len) == D2R_PAL_OK);
        CHECK(d2r_dc6_parse(&dc[i], bytes[i], len) == D2R_DC6_OK);
        CHECK(dc[i].frame_count == 17);
        CHECK(dc[i].frames[0].width == files[i].w);
        CHECK(dc[i].frames[0].height == files[i].h);
        /* every frame of the real file decodes (sweep agreement, re-proven) */
        uint8_t *canvas = malloc((size_t)files[i].w * files[i].h);
        CHECK(canvas != NULL);
        for (uint32_t f = 0; f < dc[i].frame_count; f++) {
            const d2r_dc6_frame *fr = &dc[i].frames[f];
            uint8_t *big = malloc((size_t)fr->width * fr->height);
            CHECK(big != NULL);
            CHECK(d2r_dc6_decode_frame(&dc[i], f, big,
                                       (size_t)fr->width * fr->height) ==
                  (long)(fr->width * fr->height));
            free(big);
        }
        /* frame 0 decode pin (matches dc6_test's published idxhash) */
        CHECK(d2r_dc6_decode_frame(&dc[i], 0, canvas,
                                   (size_t)files[i].w * files[i].h) ==
              (long)(files[i].w * files[i].h));
        pin32(files[i].rel, fnv1a(canvas, (size_t)files[i].w * files[i].h),
              files[i].hash);
        free(canvas);
        /* bytes[i] stays alive: dc[i] borrows it until the compositions */
    }

    /* real composition: REAL palette (slot 28) + REAL frames -> present */
    load_palette_via_slot28(&g_pal_act1);
    compose_real_sprites(&dc[0], &dc[1], &dc[2]);
    expect_sprite_integrity(&dc[0], 0, 40, 40, 0x7B);
    expect_sprite_integrity(&dc[1], 0, 80, 42, 0x7B);
    expect_sprite_integrity(&dc[2], 0, 120, 44, 0x7B);
    uint32_t h = present_hash();
    pin32("composed-real", h, PIN_COMPOSED_REAL);
    expect_capture_equals_direct("real-dc6");
    expect_readback_equals_palette();

    /* determinism */
    compose_real_sprites(&dc[0], &dc[1], &dc[2]);
    CHECK(present_hash() == h);

    for (int i = 0; i < 3; i++) d2r_dc6_free(&dc[i]);
    for (int i = 0; i < 3; i++) free(bytes[i]);
}

/* dirty-rect presentation: the palette.c batch composed over the same blits
 * must present exactly the full-frame pixels, and welds nearby rects */
static void test_dirty_presentation(int skipped) {
    d2r_palette pal;
    if (skipped) authored_palette(&pal);
    else pal = g_pal_act1;
    load_palette_via_slot28(&pal);

    wvec authored = {0, 0, 0};
    d2r_dc6 adc;
    CHECK(parse_authored(&authored, &adc));

    slot(6, 1, 0x11, S(0x22, 0x33));
    compose_bg(0x7B);
    uint8_t *bg_snap = malloc((size_t)g_w * g_h);   /* "previous frame" fb */
    CHECK(bg_snap != NULL);
    memcpy(bg_snap, fb(), (size_t)g_w * g_h);
    d2r_rect r0, r1, r2, r3;
    blit_dc6_frame(&adc, 0, 100, 50, &r0);
    blit_dc6_frame(&adc, 1, 200, 100, &r1);
    blit_dc6_frame(&adc, 0, 300, 52, &r2);     /* 4 px above r3 -> weld */
    blit_dc6_frame(&adc, 0, 300, 66, &r3);
    slot(7, 0, 0, NOSTACK);

    d2r_dirty_batch batch;
    d2r_dirty_init(&batch, 8);
    d2r_dirty_add(&batch, &r0);
    d2r_dirty_add(&batch, &r1);
    d2r_dirty_add(&batch, &r2);
    d2r_dirty_add(&batch, &r3);
    CHECK(batch.count >= 1 && batch.count <= 3);
    CHECK(batch.merges >= 1);                  /* r2+r3 welded */
    CHECK(batch.absorbs == 0);

    /* present ONLY the batch rects: starting from the previous frame's
     * RGBA (the plain-background frame), repainting exactly the coalesced
     * rects must reproduce the full-frame apply of the new frame */
    uint32_t *canvas = malloc((size_t)g_w * g_h * 4);
    uint32_t *ref = malloc((size_t)g_w * g_h * 4);
    CHECK(canvas && ref);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    d2r_surface s;
    d2r_surface_init(&s, g_w, g_h, g_w, fb());
    d2r_palette_apply(&in.palette, bg_snap, canvas, (size_t)g_w * g_h);
    d2r_palette_apply(&in.palette, fb(), ref, (size_t)g_w * g_h);
    for (uint32_t i = 0; i < batch.count; i++)
        d2r_palette_apply_rect(&in.palette, &s, canvas, g_w, &batch.rects[i]);
    CHECK(memcmp(canvas, ref, (size_t)g_w * g_h * 4) == 0);
    free(canvas);
    free(bg_snap);

    /* the flush path drives a backend once per coalesced rect */
    d2r_mock_video mv;
    d2r_video_backend *mock = d2r_video_mock(&mv);
    uint32_t flushed = d2r_dirty_flush(&batch, mock, 7, ref, g_w);
    CHECK(flushed >= 1 && flushed == mv.upload_count);
    CHECK(mv.upload_pixels >= (uint64_t)r0.w * r0.h);
    CHECK(batch.count == 0);                   /* batch drains */

    pin32("dirty-composed", fnv1a(ref, (size_t)g_w * g_h * 4),
          skipped ? PIN_DIRTY_COMPOSED_AUTH : PIN_DIRTY_COMPOSED);
    free(ref);
    free_authored(&authored, &adc);
}

static void teardown(void) {
    CHECK(slot(4, 0, 0, NOSTACK) == 1);        /* CloseSurface */
    CHECK(slot(2, 0, 0, NOSTACK) == 1);        /* Close */
    d2r_d2gfx_set_backend(NULL);
    d2r_d2gfx_uninstall(M);
    free(g_cap.pix);
    g_cap.pix = NULL;
}

int main(void) {
    setup();
    test_authored_tier();
    int skipped = 0;
    test_real_palettes(&skipped);
    test_real_dc6(skipped);
    test_dirty_presentation(skipped);
    teardown();
    CHECK(g_traps == 0);
    if (g_traps) fprintf(stderr, "last trap: %s\n", g_last_trap);
    printf("d2gfx_real_test: %d/%d checks passed%s\n", g_checks - g_fail,
           g_checks, skipped ? " (SKIP: real tiers — no sweep staging)" : "");
    return g_fail ? 1 : 0;
}
