/* d2gfx_driver_test.c — headless test of the native D2Gfx driver.
 *
 * Calls the driver exactly as D2Gfx does: the table pointer is selected
 * from the per-mode array at 0x72C0D0 into 0x7C0D48, then every slot is
 * entered through d2r_dispatch at [[0x7C0D48] + 4*slot] with __fastcall
 * registers and real guest stack arguments + return address. Each call
 * checks that the callee popped exactly its stack arguments (ESP balance)
 * and returned through the pushed return address.
 *
 * The lifted D2CMP blitters and D2Gfx tile helpers the driver forwards to
 * are replaced by authored fakes registered at the same guest addresses;
 * they record their marshaled arguments and draw marker pixels so the
 * framebuffer contents prove the arguments (bits, pitch, height, LUTs).
 * Synthetic data only.
 *
 *   d2gfx_driver_test            run the tests
 *   d2gfx_driver_test --abi      print "slot name stack_dwords returns" */
#include "cpu.c"        /* first: carries _POSIX_C_SOURCE */
#include "pe_image.c"
/* cpu.c and dispatch.c both have a file-static g_unresolved; the default
 * runtime test rule links only d2gfx_driver.c + address_space.c, so the
 * modules are included here and one static is renamed. */
#define g_unresolved g_dispatch_unresolved_count
#include "dispatch.c"
#undef g_unresolved
#include "palette.c"
#include "raster.c"

#include "d2r/d2gfx_driver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail, g_checks;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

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

/* ---- guest layout of the fixture ------------------------------------------ */

#define DATA_PAGE    0x0072C000u   /* settings, helpers, mode array */
#define SETTINGS     0x0072C098u
#define HELPERS      0x0072C0B0u
#define GFX_PAGE     0x007C0000u   /* 0x7C0D48 lives here */
#define HEAP         0x10000000u   /* fixture objects */
#define PAL_VA       (HEAP + 0x0000u)
#define SHIFT_VA     (HEAP + 0x0400u)
#define CEL_VA       (HEAP + 0x0800u)
#define FRAME_VA     (HEAP + 0x0900u)
#define RECT_VA      (HEAP + 0x0A00u)
#define OUT_VA       (HEAP + 0x0B00u)
#define TILE_VA      (HEAP + 0x0C00u)
#define BLOCKS_VA    (HEAP + 0x0D00u)
#define LIGHT_VA     (HEAP + 0x0E00u)
#define LUT1_VA      (HEAP + 0x1000u)   /* 256: d = T[d]          */
#define LUTL_VA      (HEAP + 0x1100u)   /* 256: light remap       */
#define LUT2_VA      (HEAP + 0x10000u)  /* 64K: d = T[d*256 + c]  */
#define RGB_VA       (HEAP + 0x40000u)  /* read-back target        */
#define HEAP_SIZE    0x00400000u
#define RET_ADDR     0x00401234u        /* "caller" return address  */

/* ---- fakes for the lifted guest functions -------------------------------- */

static void fake_ret(d2r_cpu *c, uint32_t eax, uint32_t nstack) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + 4u * nstack);
}
static uint32_t sarg(d2r_cpu *c, uint32_t i) {
    return d2r_load32(c->mem, (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4) + 4u + 4u * i, 0);
}
static uint32_t reg(d2r_cpu *c, uint32_t r) { return (uint32_t)d2r_reg_get(c, r, 4); }

typedef struct rec { uint32_t fn, ecx, edx, a[13], n; } rec;
static rec g_rec[64];
static uint32_t g_nrec;
static void record(d2r_cpu *c, uint32_t fn, uint32_t n) {
    if (g_nrec >= 64) return;
    rec *r = &g_rec[g_nrec++];
    r->fn = fn; r->ecx = reg(c, D2R_REG_ECX); r->edx = reg(c, D2R_REG_EDX); r->n = n;
    for (uint32_t i = 0; i < n; i++) r->a[i] = sarg(c, i);
}
static const rec *find_rec(uint32_t fn, uint32_t nth) {
    for (uint32_t i = 0; i < g_nrec; i++)
        if (g_rec[i].fn == fn && nth-- == 0) return &g_rec[i];
    return NULL;
}
static uint32_t count_rec(uint32_t fn) {
    uint32_t k = 0;
    for (uint32_t i = 0; i < g_nrec; i++) k += g_rec[i].fn == fn;
    return k;
}

/* Fake cel frame at FRAME_VA: {w, h, xoff, yoff, colour}; cel+0x3C -> frame,
 * cel+0x40 = valid flag. */
static void f_cel_check(d2r_cpu *c) {
    record(c, D2R_D2GFX_D2CMP_CEL_CHECK, 3);
    fake_ret(c, rd(sarg(c, 0) + 0x40u), 3);
}
#define GETTER(name, addr, off) \
    static void name(d2r_cpu *c) { record(c, addr, 1); fake_ret(c, rd(sarg(c, 0) + off), 1); }
GETTER(f_cel_w, D2R_D2GFX_D2CMP_CEL_WIDTH, 0)
GETTER(f_cel_h, D2R_D2GFX_D2CMP_CEL_HEIGHT, 4)
GETTER(f_cel_x, D2R_D2GFX_D2CMP_CEL_XOFF, 8)
GETTER(f_cel_y, D2R_D2GFX_D2CMP_CEL_YOFF, 12)

/* Paints the cel box (bottom-left anchored at x+xoff, y+yoff) into the
 * bits/pitch/height the driver passed, colour through the light LUT. */
static void paint_box(uint32_t cel, int32_t x, int32_t y, uint32_t bits,
                      int32_t height, int32_t pitch, uint32_t light) {
    uint32_t fr = rd(cel + 0x3Cu);
    int32_t w = (int32_t)rd(fr), h = (int32_t)rd(fr + 4);
    int32_t x0 = x + (int32_t)rd(fr + 8), yb = y + (int32_t)rd(fr + 12);
    uint8_t col = (uint8_t)rd(fr + 16);
    if (light) col = d2r_load8(M, light + col, 0);
    for (int32_t yy = yb - h + 1; yy <= yb; yy++)
        for (int32_t xx = x0; xx < x0 + w; xx++)
            if (xx >= 0 && xx < pitch && yy >= 0 && yy < height)
                d2r_store8(M, bits + (uint32_t)(yy * pitch + xx), col, 0);
}
static void f_blit(d2r_cpu *c) {
    record(c, D2R_D2GFX_D2CMP_BLIT, 11);
    paint_box(sarg(c, 0), (int32_t)sarg(c, 1), (int32_t)sarg(c, 2), sarg(c, 5),
              (int32_t)sarg(c, 6), (int32_t)sarg(c, 7), sarg(c, 8));
    fake_ret(c, 1, 11);
}
static void f_blit_crop(d2r_cpu *c) { record(c, D2R_D2GFX_D2CMP_BLIT_CROP, 13); fake_ret(c, 1, 13); }
static void f_blit_shadow(d2r_cpu *c) { record(c, D2R_D2GFX_D2CMP_BLIT_SHADOW, 10); fake_ret(c, 1, 10); }
static void f_panel(d2r_cpu *c) {
    record(c, D2R_D2GFX_PANEL_BLIT, 2);
    d2r_store8(M, sarg(c, 0), 0xEE, 0);
    fake_ret(c, 0, 2);
}
static void f_tile_check(d2r_cpu *c) { record(c, D2R_D2GFX_D2CMP_TILE_CHECK, 3); fake_ret(c, 1, 3); }

/* D2Gfx helpers (__fastcall). */
#define H0 0x004F6470u
#define H1 0x004F54B0u
#define H2 0x004F5660u
#define H3 0x004F61D0u
#define H4 0x004F5730u
#define H5 0x004F58E0u
#define H6 0x004F5B10u
static void f_h0(d2r_cpu *c) { record(c, H0, 2); fake_ret(c, 0, 2); }
static void f_h1(d2r_cpu *c) { record(c, H1, 1); fake_ret(c, 0, 1); }
static void f_h3(d2r_cpu *c) { record(c, H3, 2); fake_ret(c, 0, 2); }
static void f_h4(d2r_cpu *c) {
    record(c, H4, 2);
    rec *r = &g_rec[g_nrec - 1];        /* snapshot the light quad */
    for (uint32_t i = 0; i < 4; i++) r->a[2 + i] = rd(sarg(c, 1) + 4u * i);
    fake_ret(c, 0, 2);
}
static void f_h5(d2r_cpu *c) { record(c, H5, 2); fake_ret(c, 0, 2); }
static void f_h6(d2r_cpu *c) { record(c, H6, 3); fake_ret(c, 0, 3); }

static const d2r_target g_game[] = {   /* sorted */
    {H1, f_h1}, {H4, f_h4}, {H5, f_h5}, {H6, f_h6}, {H3, f_h3}, {H0, f_h0},
    {D2R_D2GFX_D2CMP_TILE_CHECK, f_tile_check},
    {D2R_D2GFX_D2CMP_CEL_CHECK, f_cel_check},
    {D2R_D2GFX_D2CMP_BLIT, f_blit},
    {D2R_D2GFX_D2CMP_BLIT_CROP, f_blit_crop},
    {D2R_D2GFX_D2CMP_BLIT_SHADOW, f_blit_shadow},
    {D2R_D2GFX_D2CMP_CEL_WIDTH, f_cel_w},
    {D2R_D2GFX_D2CMP_CEL_HEIGHT, f_cel_h},
    {D2R_D2GFX_D2CMP_CEL_XOFF, f_cel_x},
    {D2R_D2GFX_D2CMP_CEL_YOFF, f_cel_y},
    {D2R_D2GFX_PANEL_BLIT, f_panel},
};

/* ---- calling a slot the way D2Gfx does ------------------------------------- */

static uint32_t slot(uint32_t idx, uint32_t ecx, uint32_t edx,
                     const uint32_t *stack, uint32_t n) {
    uint32_t table = rd(D2R_D2GFX_ACTIVE_PTR);
    uint32_t target = rd(table + 4u * idx);
    uint32_t esp0 = reg(&C, D2R_REG_ESP), esp = esp0;
    for (uint32_t i = n; i-- > 0;) { esp -= 4; wr(esp, stack[i]); }
    esp -= 4;
    wr(esp, RET_ADDR);
    d2r_reg_put(&C, D2R_REG_ESP, 4, esp);
    d2r_reg_put(&C, D2R_REG_ECX, 4, ecx);
    d2r_reg_put(&C, D2R_REG_EDX, 4, edx);
    d2r_reg_put(&C, D2R_REG_EIP, 4, target);
    d2r_dispatch(&C, target, 0x004F3000u);
    const d2r_d2gfx_slot_abi *abi = d2r_d2gfx_slot_info(idx);
    if (reg(&C, D2R_REG_EIP) != RET_ADDR || reg(&C, D2R_REG_ESP) != esp + 4u + 4u * abi->stack_dwords) {
        g_fail++;
        fprintf(stderr, "FAIL slot %u (%s): EIP %08x ESP %+d (expected pop %u)\n", idx,
                abi->name, reg(&C, D2R_REG_EIP), (int)(reg(&C, D2R_REG_ESP) - esp - 4),
                abi->stack_dwords * 4u);
    }
    g_checks++;
    /* the caller's frame: drop what the callee did not pop (none if correct) */
    d2r_reg_put(&C, D2R_REG_ESP, 4, esp0);
    return reg(&C, D2R_REG_EAX);
}
#define S(...) (const uint32_t[]){__VA_ARGS__}, (uint32_t)(sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
#define NOSTACK NULL, 0

static uint8_t px(int32_t x, int32_t y) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    return d2r_load8(M, in.fb_va + (uint32_t)y * in.width + (uint32_t)x, 0);
}
static uint32_t count_color(uint8_t col, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    uint32_t k = 0;
    for (int32_t y = y0; y < y1; y++)
        for (int32_t x = x0; x < x1; x++) k += px(x, y) == col;
    return k;
}
static void fill_fb(uint8_t v) {
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    memset(d2r_mem_host_ptr(M, in.fb_va, in.width * in.height), v, in.width * in.height);
}

/* ---- capturing backend --------------------------------------------------------- */

typedef struct cap {
    int created, destroyed, palettes, presents, uploads;
    int fail_create, failure;
    uint32_t w, h;
    uint32_t *pix;
    d2r_palette pal;
} cap;
static int cap_create(void *ctx, uint32_t w, uint32_t h) {
    cap *k = ctx;
    k->created++;
    if (k->fail_create) return k->failure;
    k->w = w; k->h = h;
    free(k->pix);
    k->pix = calloc((size_t)w * h, 4);
    return 7;
}
static void cap_destroy(void *ctx, int h) { (void)h; ((cap *)ctx)->destroyed++; }
static void cap_palette(void *ctx, const d2r_palette *p) { cap *k = ctx; k->palettes++; k->pal = *p; }
static void cap_upload(void *ctx, int h, const uint32_t *src, uint32_t pitch, const d2r_rect *r) {
    cap *k = ctx;
    CHECK(h > 0);
    if (h <= 0) return;
    k->uploads++;
    for (uint32_t y = 0; y < r->h; y++)
        memcpy(k->pix + (size_t)(r->y + y) * k->w + r->x, src + (size_t)(r->y + y) * pitch + r->x, r->w * 4);
}
static void cap_present(void *ctx, int h) { (void)h; ((cap *)ctx)->presents++; }

/* ---- tests ---------------------------------------------------------------------- */

static void setup(void) {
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
    const uint32_t helpers[7] = {H0, H1, H2, H3, H4, H5, H6};
    for (uint32_t i = 0; i < 7; i++) wr(HELPERS + 4 * i, helpers[i]);
    d2r_dispatch_init(M, g_game, 0);   /* real table installed below */
    d2r_cpu_set_trap(count_trap, NULL);
    CHECK(d2r_thread_setup_main(&C, M) == 0);
}

static void test_install(void) {
    /* g_game must be sorted for the merge: sort a copy */
    static d2r_target sorted[sizeof g_game / sizeof g_game[0]];
    uint32_t n = sizeof g_game / sizeof g_game[0];
    memcpy(sorted, g_game, sizeof g_game);
    for (uint32_t i = 1; i < n; i++)
        for (uint32_t j = i; j > 0 && sorted[j - 1].addr > sorted[j].addr; j--) {
            d2r_target t = sorted[j]; sorted[j] = sorted[j - 1]; sorted[j - 1] = t;
        }
    d2r_set_targets(sorted, n);
    int patched = d2r_d2gfx_install(M, sorted, n, D2R_D2GFX_MODES_DEFAULT);
    CHECK(patched == 2);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 1) == D2R_D2GFX_TABLE_VA);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 5) == D2R_D2GFX_TABLE_VA);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 3) == 0x72D8E8u);   /* untouched */
    for (uint32_t s = 0; s < D2R_D2GFX_SLOT_COUNT; s++) {
        CHECK(rd(D2R_D2GFX_TABLE_VA + 4 * s) == d2r_d2gfx_native_va(s));
        const d2r_target *t = d2r_find_target(d2r_d2gfx_native_va(s));
        CHECK(t && t->fn == d2r_d2gfx_slot_fn(s));
    }
    CHECK(d2r_find_target(D2R_D2GFX_D2CMP_BLIT) != NULL);   /* game kept */
    char buf[128];
    d2r_dispatch_describe(d2r_d2gfx_native_va(8), buf, sizeof buf);
    printf("  describe(slot 8) = %s\n", buf);

    /* D2Gfx init (0x4F2870), mode 1: select, SetOption, Detect, Init */
    wr(D2R_D2GFX_ACTIVE_PTR, rd(D2R_D2GFX_MODE_TABLE + 4 * 1));
    CHECK(slot(12, 8, 1, NOSTACK) == 0);
    CHECK(slot(0, 0x00400000u, 0, NOSTACK) == 1);
    wr(SETTINGS + 4, 1);   /* as if mode 5: capable left set by D2Gfx */
    CHECK(slot(1, SETTINGS, HELPERS, NOSTACK) == 1);
    CHECK(rd(SETTINGS + 4) == 0);   /* driver cleared bPerspectiveCapable */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.installed && in.caps == SETTINGS && in.callbacks == HELPERS);
    CHECK(in.patched_modes == D2R_D2GFX_MODES_DEFAULT);
}

static void test_surface(void) {
    g_nrec = 0;
    CHECK(slot(3, 0x1234u, 0, NOSTACK) == 1);             /* 640x480 */
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.hwnd == 0x1234u && in.width == 640 && in.height == 480);
    CHECK(in.fb_va == D2R_D2GFX_FB_VA);
    const rec *r = find_rec(H0, 0);                        /* FillYBufferTable */
    CHECK(r && r->ecx == D2R_D2GFX_FB_VA && r->edx == 640 && r->a[0] == 480 && r->a[1] == 0);
    wr(OUT_VA, 0); wr(OUT_VA + 4, 0);
    slot(20, OUT_VA, OUT_VA + 4, NOSTACK);
    CHECK(rd(OUT_VA) == 640 && rd(OUT_VA + 4) == 480);
}

static void test_palette_and_present(cap *k) {
    for (uint32_t i = 0; i < 256; i++)       /* PALETTEENTRY {R,G,B,flags} */
        wr(PAL_VA + 4 * i, (i & 0xFF) | ((255 - i) << 8) | ((i ^ 0x5A) << 16) | 0x04000000u);
    slot(28, PAL_VA, 0, NOSTACK);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.palette.c[7] == d2r_rgba_pack(7, 248, 7 ^ 0x5A, 0xFF));

    fill_fb(0x55);
    CHECK(slot(6, 1, 0x11, S(0x22, 0x33)) == 1);          /* StartDraw(clear) */
    CHECK(px(0, 0) == 0 && px(639, 432) == 0);             /* cleared rows */
    CHECK(px(0, 433) == 0x55 && px(639, 479) == 0x55);     /* panel kept */
    d2r_store8(M, D2R_D2GFX_FB_VA + 5 * 640 + 9, 7, 0);
    CHECK(slot(7, 0, 0, NOSTACK) == 1);
    CHECK(slot(8, 0, 0, NOSTACK) == 1);                    /* Blit = present */
    CHECK(k->created == 1 && k->w == 640 && k->h == 480);
    CHECK(k->palettes == 1 && k->uploads == 1 && k->presents == 1);
    CHECK(k->pix[5 * 640 + 9] == d2r_rgba_pack(7, 248, 7 ^ 0x5A, 0xFF));
    CHECK(k->pix[479 * 640] == d2r_rgba_pack(0x55, 0xAA, 0x55 ^ 0x5A, 0xFF));
    CHECK(k->pix[0] == d2r_rgba_pack(0, 255, 0x5A, 0xFF));

    /* GetBackBuffer: packed R,G,B */
    slot(10, RGB_VA, 0, NOSTACK);
    CHECK(d2r_load8(M, RGB_VA + 3 * (5 * 640 + 9) + 0, 0) == 7);
    CHECK(d2r_load8(M, RGB_VA + 3 * (5 * 640 + 9) + 1, 0) == 248);
    CHECK(d2r_load8(M, RGB_VA + 3 * (5 * 640 + 9) + 2, 0) == (7 ^ 0x5A));

    /* PauseSurface(minimized) blocks StartDraw */
    slot(5, 0x1234u, 0, S(1));
    CHECK(slot(6, 1, 0, S(0, 0)) == 0);
    slot(5, 0x1234u, 0, S(0));
    CHECK(slot(6, 0, 0, S(0, 0)) == 1);
    slot(7, 0, 0, NOSTACK);
}

static void test_primitives(void) {
    fill_fb(0);
    /* UtilFilledRect: fills [x0,x1) x [y0,y1) */
    wr(RECT_VA, 10); wr(RECT_VA + 4, 20); wr(RECT_VA + 8, 30); wr(RECT_VA + 12, 25);
    slot(44, RECT_VA, 0x107, NOSTACK);
    CHECK(count_color(7, 0, 0, 640, 480) == 20 * 5);
    CHECK(px(10, 20) == 7 && px(29, 24) == 7 && px(30, 24) == 0 && px(29, 25) == 0);
    /* clamped in place to [0,w-1] x [0,h-1]: last column/row untouched */
    fill_fb(0);
    wr(RECT_VA, (uint32_t)-5); wr(RECT_VA + 4, (uint32_t)-5); wr(RECT_VA + 8, 1000); wr(RECT_VA + 12, 1000);
    slot(44, RECT_VA, 9, NOSTACK);
    CHECK(rd(RECT_VA) == 0 && rd(RECT_VA + 4) == 0 && rd(RECT_VA + 8) == 639 && rd(RECT_VA + 12) == 479);
    CHECK(px(0, 0) == 9 && px(638, 478) == 9 && px(639, 0) == 0 && px(0, 479) == 0);

    /* DrawLine: start pixel + max(|dx|,|dy|) steps; the minor axis steps
     * only when err > major, so (2,3)-(12,8) ends at (12,7) (GDI parity) */
    fill_fb(0);
    slot(48, 2, 3, S(12, 8, 4, 0xFF));
    CHECK(px(2, 3) == 4 && px(5, 4) == 4 && px(12, 7) == 4 && px(12, 8) == 0);
    CHECK(count_color(4, 0, 0, 640, 480) == 11);
    slot(48, 50, 50, S(50, 40, 5, 0));                       /* vertical up */
    CHECK(count_color(5, 50, 40, 51, 51) == 11);
    slot(48, 630, 5, S(700, 5, 6, 0));                       /* clipped */
    CHECK(count_color(6, 0, 0, 640, 480) == 10);

    /* UtilRect outline */
    fill_fb(0);
    wr(RECT_VA, 100); wr(RECT_VA + 4, 100); wr(RECT_VA + 8, 110); wr(RECT_VA + 12, 105);
    slot(43, RECT_VA, 3, NOSTACK);
    CHECK(px(100, 100) == 3 && px(110, 100) == 3 && px(110, 105) == 3 && px(100, 105) == 3);
    CHECK(px(105, 100) == 3 && px(105, 105) == 3 && px(100, 102) == 3 && px(105, 102) == 0);
    /* UtilDiamond: midpoints of the rect's edges are on the outline */
    fill_fb(0);
    wr(RECT_VA, 200); wr(RECT_VA + 4, 200); wr(RECT_VA + 8, 240); wr(RECT_VA + 12, 220);
    slot(42, RECT_VA, 8, NOSTACK);
    CHECK(px(220, 200) == 8 && px(240, 210) == 8 && px(220, 220) == 8 && px(200, 210) == 8);
    CHECK(px(200, 200) == 0 && px(220, 210) == 0);

    /* UtilPoint: square of side 2*size-1 */
    fill_fb(0);
    wr(RECT_VA, 300); wr(RECT_VA + 4, 300);
    slot(45, RECT_VA, 3, S(6));
    CHECK(count_color(6, 0, 0, 640, 480) == 5 * 5 && px(298, 298) == 6 && px(302, 302) == 6);

    /* ClearScreen(bPartial) */
    fill_fb(1);
    slot(49, 1, 0, NOSTACK);
    CHECK(px(0, 432) == 0 && px(0, 433) == 1);
    slot(49, 0, 0, NOSTACK);
    CHECK(count_color(0, 0, 0, 640, 480) == 640 * 480);
}

static void test_modes(void) {
    /* SetPaletteTables: shift[1] = 2D blend LUT (mode 1), shift[65] = 1D (mode 3),
     * shift[3..] light tables */
    for (uint32_t i = 0; i < D2R_D2GFX_SHIFT_DWORDS; i++) wr(SHIFT_VA + 4 * i, 0);
    wr(SHIFT_VA + 4 * 1, LUT2_VA);
    wr(SHIFT_VA + 4 * 65, LUT1_VA);
    wr(SHIFT_VA + 4 * (3 + (0x80 >> 3)), LUTL_VA);
    for (uint32_t i = 0; i < 256; i++) {
        d2r_store8(M, LUT1_VA + i, (uint8_t)(255 - i), 0);
        d2r_store8(M, LUTL_VA + i, (uint8_t)(i + 1), 0);
    }
    for (uint32_t d = 0; d < 256; d++)
        for (uint32_t c2 = 0; c2 < 256; c2++)
            d2r_store8(M, LUT2_VA + d * 256 + c2, (uint8_t)((d + c2) / 2), 0);
    slot(29, SHIFT_VA, 0, NOSTACK);

    fill_fb(10);
    slot(46, 0, 0, S(4, 2, 30, 1));       /* DrawBox mode 1: T[d*256+c] */
    CHECK(px(0, 0) == 20 && px(3, 1) == 20 && px(4, 0) == 10 && px(0, 2) == 10);
    slot(46, 10, 10, S(12, 11, 0, 3));    /* mode 3: T[d] */
    CHECK(px(10, 10) == 245 && px(11, 10) == 245 && px(12, 10) == 10);
    slot(46, 20, 20, S(22, 22, 77, 5));   /* mode 5: solid */
    CHECK(px(20, 20) == 77 && px(21, 21) == 77 && px(22, 21) == 10);
    /* DrawBoxAlpha: 0xFF -> solid, 0x50 -> mode 1, 0 -> nothing */
    slot(47, 30, 30, S(31, 31, 99, 0xFF));
    CHECK(px(30, 30) == 99);
    slot(47, 40, 40, S(41, 41, 30, 0x50));
    CHECK(px(40, 40) == 20);
    slot(47, 50, 50, S(51, 51, 99, 0));
    CHECK(px(50, 50) == 10);
}

static void set_cel(int32_t w, int32_t h, int32_t xo, int32_t yo, uint8_t col, int valid) {
    wr(CEL_VA + 0x3C, FRAME_VA);
    wr(CEL_VA + 0x40, (uint32_t)valid);
    wr(FRAME_VA, (uint32_t)w); wr(FRAME_VA + 4, (uint32_t)h);
    wr(FRAME_VA + 8, (uint32_t)xo); wr(FRAME_VA + 12, (uint32_t)yo);
    wr(FRAME_VA + 16, col);
}

static void test_cels(void) {
    fill_fb(0);
    set_cel(8, 6, -4, 0, 0x40, 1);
    /* CelDraw(cel, x=100, y=50, gamma 0x80 -> light table, mode 5, palette) */
    g_nrec = 0;
    CHECK(slot(33, CEL_VA, 100, S(50, 0x80, 5, 0x1234)) == 1);
    const rec *b = find_rec(D2R_D2GFX_D2CMP_BLIT, 0);
    CHECK(b && b->a[0] == CEL_VA && b->a[1] == 100 && b->a[2] == 50);
    CHECK(b && b->a[3] == 0 && b->a[4] == 640 && b->a[5] == D2R_D2GFX_FB_VA);
    CHECK(b && b->a[6] == 480 && b->a[7] == 640 && b->a[8] == LUTL_VA);
    CHECK(b && b->a[9] == 0 && b->a[10] == 0x1234);
    /* getter order: check, width, height, xoff, yoff */
    CHECK(g_nrec >= 6 && g_rec[0].fn == D2R_D2GFX_D2CMP_CEL_CHECK &&
          g_rec[1].fn == D2R_D2GFX_D2CMP_CEL_WIDTH && g_rec[2].fn == D2R_D2GFX_D2CMP_CEL_HEIGHT &&
          g_rec[3].fn == D2R_D2GFX_D2CMP_CEL_XOFF && g_rec[4].fn == D2R_D2GFX_D2CMP_CEL_YOFF);
    CHECK(g_rec[1].a[0] == FRAME_VA);
    /* pixels: box x 96..103, rows 45..50, colour 0x40 through light LUT -> 0x41 */
    CHECK(count_color(0x41, 0, 0, 640, 480) == 8 * 6 && px(96, 45) == 0x41 && px(103, 50) == 0x41);

    /* mode 1 hands the blend LUT; gamma 0xFF = no light table */
    g_nrec = 0;
    CHECK(slot(33, CEL_VA, 100, S(50, 0xFF, 1, 0)) == 1);
    b = find_rec(D2R_D2GFX_D2CMP_BLIT, 0);
    CHECK(b && b->a[8] == 0 && b->a[9] == LUT2_VA);

    /* off screen: no blit, returns 0, xoff rejection skips the yoff getter */
    g_nrec = 0;
    CHECK(slot(33, CEL_VA, 700, S(50, 0xFF, 5, 0)) == 0);
    CHECK(count_rec(D2R_D2GFX_D2CMP_BLIT) == 0 && count_rec(D2R_D2GFX_D2CMP_CEL_YOFF) == 0);
    CHECK(slot(33, CEL_VA, 100, S(-1, 0xFF, 5, 0)) == 0);
    CHECK(slot(33, CEL_VA, 100, S(480 + 6, 0xFF, 5, 0)) == 0);
    CHECK(slot(33, CEL_VA, 100, S(480 + 5, 0xFF, 5, 0)) == 1);
    set_cel(8, 6, -4, 0, 0x40, 0);                       /* D2CMP rejects */
    CHECK(slot(33, CEL_VA, 100, S(50, 0xFF, 5, 0)) == 0);
    set_cel(8, 6, -4, 0, 0x40, 1);

    /* CelFlatSpriteDraw drops stack[3]; CelDrawColor maps the shift index */
    g_nrec = 0;
    wr(SHIFT_VA + 4 * (52 + 2), 0xCAFE0000u);
    slot(29, SHIFT_VA, 0, NOSTACK);
    CHECK(slot(32, CEL_VA, 10, S(60, 0xFF, 5, 0xDEAD, 0x777)) == 1);
    CHECK(slot(34, CEL_VA, 10, S(60, 0xFF, 5, 2)) == 1);
    CHECK(find_rec(D2R_D2GFX_D2CMP_BLIT, 0)->a[10] == 0x777);
    CHECK(find_rec(D2R_D2GFX_D2CMP_BLIT, 1)->a[10] == 0xCAFE0000u);

    /* CelDrawEx(skip, draw, mode) */
    g_nrec = 0;
    slot(35, CEL_VA, 20, S(70, 2, 3, 1));
    b = find_rec(D2R_D2GFX_D2CMP_BLIT_CROP, 0);
    CHECK(b && b->a[1] == 20 && b->a[2] == 70 && b->a[3] == 0 && b->a[4] == 640 &&
          b->a[5] == D2R_D2GFX_FB_VA && b->a[8] == 0 && b->a[9] == LUT2_VA &&
          b->a[10] == 2 && b->a[11] == 3 && b->a[12] == 0);

    /* CelDrawShadow: blended shadow table when bBlendedShadows */
    g_nrec = 0;
    wr(SHIFT_VA, 0xBEEF0000u);
    slot(29, SHIFT_VA, 0, NOSTACK);
    slot(36, CEL_VA, 30, S(80));
    b = find_rec(D2R_D2GFX_D2CMP_BLIT_SHADOW, 0);
    CHECK(b && b->a[1] == 30 && b->a[2] == 80 && b->a[8] == 0xBEEF0000u && b->a[9] == 0);

    /* CelDrawClipped: clip {x0,x1,y0,y1} -> span + (skip, rows) */
    g_nrec = 0;
    set_cel(10, 10, 0, 0, 1, 1);
    wr(RECT_VA, 0); wr(RECT_VA + 4, 640); wr(RECT_VA + 8, 0); wr(RECT_VA + 12, 100);
    slot(38, CEL_VA, 50, S(103, RECT_VA, 5));       /* bottom 103 > 100 */
    b = find_rec(D2R_D2GFX_D2CMP_BLIT_CROP, 0);
    CHECK(b && b->a[3] == 0 && b->a[4] == 640 && b->a[10] == 2 && b->a[11] == 8);
    g_nrec = 0;
    slot(38, CEL_VA, 50, S(5, RECT_VA, 5));         /* top above y0 = 0 */
    b = find_rec(D2R_D2GFX_D2CMP_BLIT_CROP, 0);
    CHECK(b && b->a[10] == 0 && b->a[11] == 6);
    g_nrec = 0;
    slot(38, CEL_VA, 700, S(50, RECT_VA, 5));       /* outside */
    CHECK(count_rec(D2R_D2GFX_D2CMP_BLIT_CROP) == 0);

    /* DebugFillBackBuffer forwards fb + y*w + x */
    slot(52, 10, 20, NOSTACK);
    CHECK(px(10, 20) == 0xEE);
    /* CelDrawHilight: GDI parity no-op, pops 2 */
    slot(37, CEL_VA, 1, S(2, 3));
}

static void test_tiles(void) {
    /* tile: +0x50 count, +0x54 blocks of 0x14: {s16 x, s16 y, ..., +0x10 data} */
    wr(TILE_VA + 0x50, 3);
    wr(TILE_VA + 0x54, BLOCKS_VA);
    const int16_t bx[3] = {0, 64, 2000}, by[3] = {0, -16, 0};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t b = BLOCKS_VA + 0x14 * i;
        d2r_store16(M, b, (uint16_t)bx[i], 0);
        d2r_store16(M, b + 2, (uint16_t)by[i], 0);
        wr(b + 0x10, 0xD0000000u + i);
    }
    for (uint32_t i = 0; i < 16; i++) d2r_store8(M, LIGHT_VA + 4 * i, (uint8_t)(0x10 + i), 0);

    g_nrec = 0;   /* TileDrawLit(tile, x, y, light, panels 0) */
    CHECK(slot(39, TILE_VA, 100, S(200, LIGHT_VA, 0)) == 1);
    CHECK(count_rec(H4) == 2);                              /* block 2 off screen */
    const rec *r = find_rec(H4, 1);
    CHECK(r && r->ecx == 0xD0000001u && r->edx == 164 && r->a[0] == 184);
    CHECK(r && r->a[2] == 0x12 && r->a[3] == 0x13 && r->a[4] == 0x13 && r->a[5] == 0x12);

    g_nrec = 0;   /* panels 1 = left half only: x < 640 - 320 */
    CHECK(slot(39, TILE_VA, 300, S(200, LIGHT_VA, 1)) == 1);
    CHECK(count_rec(H4) == 1);

    g_nrec = 0;   /* TileDrawTrans forwards alpha to helper +0x18 */
    slot(40, TILE_VA, 100, S(200, LIGHT_VA, 0, 0x80));
    r = find_rec(H6, 0);
    CHECK(count_rec(H6) == 2 && r && r->a[2] == 0x80);

    g_nrec = 0;   /* ShadowTileDraw: bBlendedShadows -> helper +0x14 with 0xC0 */
    slot(41, TILE_VA, 100, S(200, 0, 0));
    r = find_rec(H5, 0);
    CHECK(count_rec(H5) == 2 && r && r->a[0] == 200 && r->a[1] == 0xC0);
    wr(SETTINGS + 0x14, 0);
    g_nrec = 0;
    slot(41, TILE_VA, 100, S(200, 0, 0));
    CHECK(count_rec(H1) == 2 && count_rec(H5) == 0);
    wr(SETTINGS + 0x14, 1);

    g_nrec = 0;   /* FloorTileDraw: helper +0xC(tile, x-80 -/+ w/4, y, light) */
    slot(31, TILE_VA, 0xAB, S(400, 300, 0, 0, 0, 1, 0));
    r = find_rec(H3, 0);
    CHECK(r && r->ecx == TILE_VA && r->edx == 400 - 80 - 160 && r->a[0] == 300 && r->a[1] == 0xAB);
}

static void test_resolution(cap *k) {
    g_nrec = 0;
    CHECK(slot(9, 0x1234u, 2, NOSTACK) == 1);               /* 800x600 */
    const rec *a = find_rec(H0, 0), *b = find_rec(H0, 1);
    CHECK(a && a->ecx == 0 && a->edx == 0 && a->a[0] == 0);
    CHECK(b && b->ecx == D2R_D2GFX_FB_VA && b->edx == 800 && b->a[0] == 600);
    slot(8, 0, 0, NOSTACK);
    CHECK(k->created == 2 && k->destroyed == 1 && k->w == 800 && k->h == 600);
    CHECK(slot(9, 0, 3, NOSTACK) == 1);
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.width == 1344 && in.height == 700);
    g_nrec = 0;
    CHECK(slot(4, 0, 0, NOSTACK) == 1);                     /* CloseSurface */
    a = find_rec(H0, 0);
    CHECK(a && a->ecx == 0 && a->edx == 0);
    d2r_d2gfx_get_info(&in);
    CHECK(in.fb_va == 0);
    CHECK(slot(2, 0, 0, NOSTACK) == 1);                     /* Close */
}

/* Every GDI-parity slot: constant result, exact stack pop. */
static void test_parity_slots(void) {
    static const struct { uint32_t s, ret; } par[] = {
        {11, 0}, {12, 0}, {13, 0}, {15, 0}, {16, 0}, {17, 0}, {18, 0}, {19, 0},
        {23, 0}};
    for (size_t i = 0; i < sizeof par / sizeof par[0]; i++)
        CHECK(slot(par[i].s, 1, 2, S(3, 4, 5, 6, 7, 8, 9)) == par[i].ret);
    static const uint32_t voids[] = {14, 21, 22, 24, 25, 26, 27, 30, 50, 51, 53};
    for (size_t i = 0; i < sizeof voids / sizeof voids[0]; i++)
        slot(voids[i], 0x100, 2, S(3, 4, 5, 6, 7, 8, 9));
    d2r_d2gfx_info in;
    d2r_d2gfx_get_info(&in);
    CHECK(in.gamma == 0x100 && in.contrast == 0x100 && in.debug_texts == 1);
    for (uint32_t s = 0; s < D2R_D2GFX_SLOT_COUNT; s++)
        if (!in.slot_calls[s]) printf("  slot %u (%s) not exercised\n", s, d2r_d2gfx_slot_info(s)->name);
}

/* Backend allocation failures must not become guest-visible success. */
static void test_present_failure(void) {
    cap k = {0};
    d2r_video_backend vb = {"failure-capture", &k, cap_create, cap_destroy,
                            cap_palette, cap_upload, cap_present};
    d2r_d2gfx_set_backend(&vb);
    d2r_d2gfx_info before, after;
    d2r_d2gfx_get_info(&before);
    CHECK(slot(8, 0, 0, NOSTACK) == 0); /* closed guest framebuffer */
    CHECK(k.created == 0);
    CHECK(slot(3, 0x1234, 0, NOSTACK) == 1);
    for (int resize = 0; resize < 2; ++resize) {
        if (resize) CHECK(slot(9, 0x1234, 2, NOSTACK) == 1);
        d2r_d2gfx_get_info(&before);
        int creates = k.created, uploads = k.uploads, palettes = k.palettes;
        int presents = k.presents, destroys = k.destroyed;
        k.fail_create = 1;
        for (int failure = 0; failure >= -1; --failure) {
            k.failure = failure;
            CHECK(slot(8, 0, 0, NOSTACK) == 0);
            d2r_d2gfx_get_info(&after);
            CHECK(after.presents == before.presents);
            CHECK(k.uploads == uploads && k.palettes == palettes &&
                  k.presents == presents && k.destroyed == destroys);
        }
        CHECK(k.created == creates + 2); /* failure remains retryable */
        k.fail_create = 0;
        fill_fb(7);
        CHECK(slot(8, 0, 0, NOSTACK) == 1);
        d2r_d2gfx_get_info(&after);
        CHECK(after.presents == before.presents + 1);
        CHECK(k.created == creates + 3 && k.uploads == uploads + 1 &&
              k.presents == presents + 1 && k.palettes == palettes + 1);
        CHECK(k.destroyed == destroys + resize); /* old handle survives failure */
        CHECK(k.pix && k.pix[0] == after.palette.c[7]);
        CHECK(slot(8, 0, 0, NOSTACK) == 1);
        CHECK(k.created == creates + 3); /* reuse the successful handle */
    }
    d2r_d2gfx_set_backend(NULL);
    CHECK(k.destroyed == 2);
    free(k.pix);
    d2r_d2gfx_get_info(&before);
    CHECK(slot(8, 0, 0, NOSTACK) == 1); /* explicit headless mode */
    d2r_d2gfx_get_info(&after);
    CHECK(after.presents == before.presents + 1);
    CHECK(slot(4, 0, 0, NOSTACK) == 1);
}

static void test_uninstall(void) {
    d2r_d2gfx_uninstall(M);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 1) == 0x747E00u);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 5) == 0);
    CHECK(d2r_find_target(d2r_d2gfx_native_va(8)) == NULL);
    CHECK(d2r_find_target(D2R_D2GFX_D2CMP_BLIT) != NULL);
    /* region collision: a lifted function inside the native code range */
    static const d2r_target clash[] = {{D2R_D2GFX_CODE_VA, f_h0}};
    CHECK(d2r_d2gfx_install(M, clash, 1, D2R_D2GFX_MODES_DEFAULT) == -1);
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4 * 1) == 0x747E00u);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--abi")) {
        for (uint32_t s = 0; s < D2R_D2GFX_SLOT_COUNT; s++) {
            const d2r_d2gfx_slot_abi *a = d2r_d2gfx_slot_info(s);
            printf("%u %s %u %u\n", s, a->name, a->stack_dwords, a->returns);
        }
        return 0;
    }
    setup();
    cap k;
    memset(&k, 0, sizeof k);
    d2r_video_backend vb = {"capture", &k, cap_create, cap_destroy, cap_palette, cap_upload, cap_present};
    d2r_d2gfx_set_backend(&vb);
    test_install();
    test_surface();
    test_palette_and_present(&k);
    test_primitives();
    test_modes();
    test_cels();
    test_tiles();
    test_resolution(&k);
    test_parity_slots();
    test_present_failure();
    test_uninstall();
    d2r_d2gfx_set_backend(NULL);
    free(k.pix);
    CHECK(g_traps == 0);
    if (g_traps) fprintf(stderr, "last trap: %s\n", g_last_trap);
    printf("d2gfx_driver_test: %d/%d checks passed\n", g_checks - g_fail, g_checks);
    return g_fail ? 1 : 0;
}
