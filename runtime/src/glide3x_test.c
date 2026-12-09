/* glide3x_test.c — unit & ABI tests for native glide3x.dll (45 exports,
 * LoadLibraryA/GetProcAddress integration, stdcall stack discipline, grGet,
 * grLfbLock/Unlock, chromakey index-0 handling, blend modes, and SW fallback). */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/glide3x.h"
#include "d2r/kernel32_diag_adapters.h"
#include "d2r/kernel32_process_adapters.h"
#include "d2r/kernel32_rsrc_adapters.h"
#include "d2r/misc_adapters.h"
#include "d2r/pe_image.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks;
static int g_failures;
static int g_traps;

#define CHECK(cond)                                                            \
    do {                                                                       \
        g_checks++;                                                            \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static void on_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "TRAP pc=0x%08x: %s\n", pc, what ? what : "(null)");
}

static void on_mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "MEM TRAP pc=0x%08x addr=0x%08x: %s\n",
            info->pc, info->addr, info->what ? info->what : "(null)");
}

/* ---- synthetic minimal PE importing KERNEL32!LoadLibraryA + GetProcAddress ---- */

#define PE_BASE  0x00400000u
#define PE_RDATA 0x2000u
#define IAT_K32  (PE_BASE + PE_RDATA + 0x100u)

static uint8_t g_pe[0x800];
static void p16(uint32_t o, uint32_t v) { g_pe[o] = (uint8_t)v; g_pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFFu); p16(o + 2, v >> 16); }

static uint32_t build_test_pe(void) {
    memset(g_pe, 0, sizeof g_pe);
    g_pe[0] = 'M'; g_pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(g_pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014Cu); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102u);
    p16(opt, 0x010Bu); p32(opt + 16, 0x1000u); p32(opt + 28, PE_BASE);
    p32(opt + 32, 0x1000u); p32(opt + 36, 0x200u); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000u); p32(opt + 60, 0x400u); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, PE_RDATA); p32(opt + 96 + 12, 0x28u);
    static const struct { const char *n; uint32_t va, raw, chars; } s[2] = {
        {".text", 0x1000u, 0x400u, 0x60000020u},
        {".rdata", PE_RDATA, 0x600u, 0x40000040u}
    };
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(g_pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000u); p32(o + 12, s[i].va); p32(o + 16, 0x200u);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    g_pe[0x400] = 0xC3u;
    uint32_t r = 0x600u;
    p32(r + 0, PE_RDATA + 0x0C0u);
    p32(r + 12, PE_RDATA + 0x150u);
    p32(r + 16, PE_RDATA + 0x100u);
    p32(r + 0x0C0u, PE_RDATA + 0x180u);
    p32(r + 0x0C4u, PE_RDATA + 0x1A0u);
    p32(r + 0x100u, PE_RDATA + 0x180u);
    p32(r + 0x104u, PE_RDATA + 0x1A0u);
    memcpy(g_pe + r + 0x150u, "KERNEL32.dll", 13);
    memcpy(g_pe + r + 0x182u, "LoadLibraryA", 13);
    memcpy(g_pe + r + 0x1A2u, "GetProcAddress", 15);
    return 0x800u;
}

static uint32_t f2u(float f) {
    uint32_t u = 0u;
    memcpy(&u, &f, 4);
    return u;
}

static uint32_t call_stdcall(d2r_cpu *c, uint32_t target,
                             const uint32_t *args, uint32_t argc) {
    uint32_t esp0 = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t esp = esp0;
    for (uint32_t i = argc; i > 0u; --i) {
        esp -= 4u;
        d2r_store32(c->mem, esp, args[i - 1u], 0);
    }
    const uint32_t sentinel = D2R_GUEST_RET_SENTINEL;
    esp -= 4u;
    d2r_store32(c->mem, esp, sentinel, 0);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0xCAFEBABEu);
    d2r_dispatch(c, target, 0x00401000u);
    uint32_t eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    uint32_t esp_after = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t eip_after = (uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4);
    if (esp_after != esp0 || eip_after != sentinel) {
        fprintf(stderr, "stdcall mismatch target=0x%08x esp0=0x%08x esp_after=0x%08x eip=0x%08x\n",
                target, esp0, esp_after, eip_after);
        g_failures++;
    }
    return eax;
}

static uint32_t call_glide(d2r_cpu *c, const char *name,
                           const uint32_t *args, uint32_t argc) {
    uint32_t va = d2r_glide3x_proc_address(name, 0u, 0);
    CHECK(va != 0u);
    return call_stdcall(c, va, args, argc);
}

/* ---- SW capture backend -------------------------------------------------- */

typedef struct test_fb {
    uint32_t  w, h;
    uint32_t *pixels;
    int       surface_id;
    int       present_count;
    int       cb_count;
    uint32_t  cb_w, cb_h;
} test_fb;

static int test_create_surface(void *ctx, uint32_t w, uint32_t h) {
    test_fb *fb = ctx;
    uint32_t *p = realloc(fb->pixels, (size_t)w * h * sizeof *p);
    if (!p) return 0;
    memset(p, 0, (size_t)w * h * sizeof *p);
    fb->pixels = p;
    fb->w = w;
    fb->h = h;
    fb->surface_id++;
    return fb->surface_id;
}

static void test_destroy_surface(void *ctx, int handle) {
    (void)ctx;
    (void)handle;
}

static void test_upload_indices(void *ctx, int handle, const uint32_t *src32,
                                uint32_t src_pitch_px, const d2r_rect *r) {
    test_fb *fb = ctx;
    if (handle != fb->surface_id || !fb->pixels || !src32 || !r) return;
    for (uint32_t y = 0; y < r->h && r->y + y < fb->h; ++y) {
        memcpy(fb->pixels + (size_t)(r->y + y) * fb->w + r->x,
               src32 + (size_t)(r->y + y) * src_pitch_px + r->x,
               (size_t)r->w * sizeof(uint32_t));
    }
}

static void test_present(void *ctx, int handle) {
    test_fb *fb = ctx;
    if (handle == fb->surface_id) fb->present_count++;
}

static void test_frame_cb(void *user, uint32_t w, uint32_t h) {
    test_fb *fb = user;
    fb->cb_count++;
    fb->cb_w = w;
    fb->cb_h = h;
}

static void write_vert(d2r_memory *mem, uint32_t va, float x, float y,
                       uint32_t pargb, float q, float s, float t) {
    d2r_store32(mem, va + 0u, f2u(x), 0);
    d2r_store32(mem, va + 4u, f2u(y), 0);
    d2r_store32(mem, va + 8u, pargb, 0);
    d2r_store32(mem, va + 12u, f2u(q), 0);
    d2r_store32(mem, va + 16u, f2u(s), 0);
    d2r_store32(mem, va + 20u, f2u(t), 0);
    d2r_store32(mem, va + 24u, 0u, 0);
}

int main(void) {
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);

    uint32_t gl_count = 0;
    const d2r_target *gl_targets = d2r_glide3x_targets(&gl_count);
    CHECK(gl_targets != NULL && gl_count == D2R_GLIDE_FN_COUNT);

    uint32_t pe_len = build_test_pe();
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, g_pe, pe_len, 0, &img) == 0 && img != NULL);

    d2r_dispatch_init(mem, gl_targets, gl_count);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_register_kernel32_diag() == 0);
    CHECK(d2r_register_kernel32_process() == 0);
    CHECK(d2r_register_kernel32_rsrc() == 0);
    CHECK(d2r_register_misc() == 0);
    d2r_cpu_set_trap(on_cpu_trap, NULL);
    d2r_mem_set_trap(mem, on_mem_trap, NULL);

    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);

    const uint32_t SCRATCH = 0x10000000u;
    CHECK(d2r_mem_map(mem, SCRATCH, 0x40000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    uint8_t *host = (uint8_t *)d2r_mem_host_ptr(mem, SCRATCH, 0x40000u);
    CHECK(host != NULL);

    const uint32_t DLL_NAME_VA = SCRATCH + 0x100u;
    strcpy((char *)(host + 0x100u), "glide3x.dll");

    uint32_t loadlib_thunk = d2r_load32(mem, IAT_K32 + 0u, 0);
    uint32_t getproc_thunk = d2r_load32(mem, IAT_K32 + 4u, 0);

    /* Unregistered: LoadLibraryA("glide3x.dll") must fail cleanly. */
    uint32_t h_unreg = call_stdcall(&c, loadlib_thunk, &DLL_NAME_VA, 1u);
    CHECK(h_unreg == 0u);

    /* Register glide3x.dll -> LoadLibraryA succeeds and resolves all 45 exports. */
    CHECK(d2r_misc_register_native_module("glide3x.dll", d2r_glide3x_proc_address) == 0);
    uint32_t h_gl = call_stdcall(&c, loadlib_thunk, &DLL_NAME_VA, 1u);
    CHECK(h_gl != 0u);

    static const struct { const char *dec; const char *plain; } exports[D2R_GLIDE_FN_COUNT] = {
        {"_guGammaCorrectionRGB@12",        "guGammaCorrectionRGB"},
        {"_grDrawPoint@4",                  "grDrawPoint"},
        {"_grDrawLine@8",                   "grDrawLine"},
        {"_grDrawTriangle@12",              "grDrawTriangle"},
        {"_grVertexLayout@12",              "grVertexLayout"},
        {"_grDrawVertexArray@12",           "grDrawVertexArray"},
        {"_grDrawVertexArrayContiguous@16", "grDrawVertexArrayContiguous"},
        {"_grBufferClear@12",               "grBufferClear"},
        {"_grBufferSwap@4",                 "grBufferSwap"},
        {"_grFinish@0",                     "grFinish"},
        {"_grSstWinOpen@28",                "grSstWinOpen"},
        {"_grSstWinClose@4",                "grSstWinClose"},
        {"_grSstSelect@4",                  "grSstSelect"},
        {"_grAlphaBlendFunction@16",        "grAlphaBlendFunction"},
        {"_grAlphaCombine@20",              "grAlphaCombine"},
        {"_grChromakeyMode@4",              "grChromakeyMode"},
        {"_grChromakeyValue@4",             "grChromakeyValue"},
        {"_grClipWindow@16",                "grClipWindow"},
        {"_grColorCombine@20",              "grColorCombine"},
        {"_grColorMask@8",                  "grColorMask"},
        {"_grConstantColorValue@4",         "grConstantColorValue"},
        {"_grDepthBufferFunction@4",        "grDepthBufferFunction"},
        {"_grDepthBufferMode@4",            "grDepthBufferMode"},
        {"_grDepthMask@4",                  "grDepthMask"},
        {"_grDitherMode@4",                 "grDitherMode"},
        {"_grLoadGammaTable@16",            "grLoadGammaTable"},
        {"_grGet@12",                       "grGet"},
        {"_grGetString@4",                  "grGetString"},
        {"_grGetProcAddress@4",             "grGetProcAddress"},
        {"_grEnable@4",                     "grEnable"},
        {"_grDisable@4",                    "grDisable"},
        {"_grCoordinateSpace@4",            "grCoordinateSpace"},
        {"_grTexTextureMemRequired@8",      "grTexTextureMemRequired"},
        {"_grTexMinAddress@4",              "grTexMinAddress"},
        {"_grTexMaxAddress@4",              "grTexMaxAddress"},
        {"_grTexSource@16",                 "grTexSource"},
        {"_grTexCombine@28",                "grTexCombine"},
        {"_grTexFilterMode@12",             "grTexFilterMode"},
        {"_grTexDownloadMipMap@16",         "grTexDownloadMipMap"},
        {"_grTexDownloadTable@8",           "grTexDownloadTable"},
        {"_grTexMipMapMode@12",            "grTexMipMapMode"},
        {"_grLfbLock@24",                   "grLfbLock"},
        {"_grLfbUnlock@8",                  "grLfbUnlock"},
        {"_grGlideInit@0",                  "grGlideInit"},
        {"_grGlideShutdown@0",              "grGlideShutdown"},
    };
    const uint32_t PROC_VA = SCRATCH + 0x200u;
    for (uint32_t i = 0; i < D2R_GLIDE_FN_COUNT; ++i) {
        strcpy((char *)(host + 0x200u), exports[i].dec);
        uint32_t gpa1[2] = {h_gl, PROC_VA};
        uint32_t va1 = call_stdcall(&c, getproc_thunk, gpa1, 2u);
        strcpy((char *)(host + 0x200u), exports[i].plain);
        uint32_t va2 = call_stdcall(&c, getproc_thunk, gpa1, 2u);
        CHECK(va1 == D2R_GLIDE_REGION + i * D2R_GLIDE_STRIDE);
        CHECK(va1 == va2);
    }
    strcpy((char *)(host + 0x200u), "nonexistent");
    uint32_t gpa_bad[2] = {h_gl, PROC_VA};
    CHECK(call_stdcall(&c, getproc_thunk, gpa_bad, 2u) == 0u);

    /* Init SW fallback backend + frame callback */
    test_fb fb;
    memset(&fb, 0, sizeof fb);
    d2r_video_backend vb = {
        "test_sw", &fb, test_create_surface, test_destroy_surface,
        NULL, test_upload_indices, test_present
    };
    d2r_glide3x_init(mem, NULL, &vb);
    d2r_glide3x_set_frame_callback(test_frame_cb, &fb);

    (void)call_glide(&c, "grGlideInit", NULL, 0u);

    /* grGetString & grGetProcAddress */
    uint32_t p_ver = 0x03u, p_vend = 0x04u, p_hw = 0x01u;
    uint32_t v_va = call_glide(&c, "grGetString", &p_ver, 1u);
    uint32_t d_va = call_glide(&c, "grGetString", &p_vend, 1u);
    uint32_t h_va = call_glide(&c, "grGetString", &p_hw, 1u);
    CHECK(v_va && strcmp((char *)d2r_mem_host_ptr(mem, v_va, 8u), "3.0") == 0);
    CHECK(d_va && strcmp((char *)d2r_mem_host_ptr(mem, d_va, 20u), "3Dfx Interactive") == 0);
    CHECK(h_va && strcmp((char *)d2r_mem_host_ptr(mem, h_va, 20u), "Voodoo3 (Metal)") == 0);

    strcpy((char *)(host + 0x200u), "grDrawTriangle");
    CHECK(call_glide(&c, "grGetProcAddress", &PROC_VA, 1u) ==
          d2r_glide3x_proc_address("grDrawTriangle", 0u, 0));

    /* All 10 grGet pnames */
    const uint32_t GET_OUT_VA = SCRATCH + 0x300u;
    static const struct { uint32_t pname, expect; } gets[10] = {
        {0x05u, 256u}, {0x0au, 256u}, {0x0bu, 3u}, {0x0eu, 1u}, {0x0fu, 1u},
        {0x11u, 2u},   {0x13u, 1u},   {0x24u, 8u}, {0x25u, 0x01000000u}, {0x2au, 8u}
    };
    for (size_t i = 0; i < 10; ++i) {
        d2r_store32(mem, GET_OUT_VA, 0u, 0);
        uint32_t ga[3] = {gets[i].pname, 4u, GET_OUT_VA};
        CHECK(call_glide(&c, "grGet", ga, 3u) == 4u);
        CHECK(d2r_load32(mem, GET_OUT_VA, 0) == gets[i].expect);
    }
    uint32_t ga_unk[3] = {0x99u, 4u, GET_OUT_VA};
    CHECK(call_glide(&c, "grGet", ga_unk, 3u) == 0u);

    /* Texture memory & required calculation */
    uint32_t tmu_zero = 0u;
    uint32_t tmin = call_glide(&c, "grTexMinAddress", &tmu_zero, 1u);
    uint32_t tmax = call_glide(&c, "grTexMaxAddress", &tmu_zero, 1u);
    CHECK(tmax > tmin + 3670016u);
    const uint32_t INFO_VA = SCRATCH + 0x400u;
    d2r_store32(mem, INFO_VA + 0u, 8u, 0);
    d2r_store32(mem, INFO_VA + 4u, 8u, 0);
    d2r_store32(mem, INFO_VA + 8u, 1u, 0); /* aspect 1 -> 256x128 */
    d2r_store32(mem, INFO_VA + 12u, D2R_GLIDE_FMT_P8, 0);
    uint32_t treq[2] = {0u, INFO_VA};
    CHECK(call_glide(&c, "grTexTextureMemRequired", treq, 2u) == 32768u);

    /* Open 320x200 window (res=0), close returns 1, reopen 320x200 */
    uint32_t open_args[7] = {0u, 0u /*320x200*/, 0u, 2u /*RGBA*/, 0u, 2u, 1u};
    CHECK(call_glide(&c, "grSstWinOpen", open_args, 7u) == 1u);
    CHECK(call_glide(&c, "grSstWinClose", &tmu_zero, 1u) == 1u);
    CHECK(call_glide(&c, "grSstWinOpen", open_args, 7u) == 1u);

    /* Vertex layout matching D2Glide */
    uint32_t vl_xy[3]    = {0x01u, 0u, 1u};
    uint32_t vl_pargb[3] = {0x30u, 8u, 1u};
    uint32_t vl_q0[3]    = {0x50u, 12u, 1u};
    uint32_t vl_st0[3]   = {0x40u, 16u, 1u};
    (void)call_glide(&c, "grVertexLayout", vl_xy, 3u);
    (void)call_glide(&c, "grVertexLayout", vl_pargb, 3u);
    (void)call_glide(&c, "grVertexLayout", vl_q0, 3u);
    (void)call_glide(&c, "grVertexLayout", vl_st0, 3u);

    /* Palette: 0=black, 1=red, 2=green, 3=blue, 255=white */
    const uint32_t PAL_VA = SCRATCH + 0x500u;
    for (uint32_t i = 0; i < 256u; ++i) d2r_store32(mem, PAL_VA + i * 4u, 0xff000000u, 0);
    d2r_store32(mem, PAL_VA + 1u * 4u, 0xffff0000u, 0);
    d2r_store32(mem, PAL_VA + 2u * 4u, 0xff00ff00u, 0);
    d2r_store32(mem, PAL_VA + 3u * 4u, 0xff0000ffu, 0);
    d2r_store32(mem, PAL_VA + 255u * 4u, 0xffffffffu, 0);
    uint32_t dt[2] = {2u, PAL_VA};
    (void)call_glide(&c, "grTexDownloadTable", dt, 2u);

    /* Clear framebuffer to solid dark blue (0x000080ff RGBA) */
    uint32_t clr[3] = {0x000080ffu, 0u, 0u};
    (void)call_glide(&c, "grBufferClear", clr, 3u);

    /* Upload 4x4 P_8 texture: top 2 rows index 0 (transparent),
     * bottom-left index 1 (red), bottom-right index 255 (white — NOT chromakeyed!). */
    const uint32_t TEX_P8_DATA_VA = SCRATCH + 0x1000u;
    uint8_t *p8 = (uint8_t *)d2r_mem_host_ptr(mem, TEX_P8_DATA_VA, 16u);
    memset(p8, 0, 16u);
    p8[8] = 1u; p8[9] = 1u; p8[12] = 1u; p8[13] = 1u;
    p8[10] = 255u; p8[11] = 255u; p8[14] = 255u; p8[15] = 255u;
    d2r_store32(mem, INFO_VA + 0u, 2u, 0); /* small_lod = 4x4 */
    d2r_store32(mem, INFO_VA + 4u, 2u, 0); /* large_lod = 4x4 */
    d2r_store32(mem, INFO_VA + 8u, 0u, 0); /* aspect = 1:1 */
    d2r_store32(mem, INFO_VA + 12u, D2R_GLIDE_FMT_P8, 0);
    d2r_store32(mem, INFO_VA + 16u, TEX_P8_DATA_VA, 0);
    uint32_t dl_p8[4] = {0u, tmin, 3u, INFO_VA};
    (void)call_glide(&c, "grTexDownloadMipMap", dl_p8, 4u);
    (void)call_glide(&c, "grTexSource", dl_p8, 4u);

    uint32_t ckm = 1u, ckv = 0xffu; /* D2Glide chromakey value = 0xff */
    (void)call_glide(&c, "grChromakeyMode", &ckm, 1u);
    (void)call_glide(&c, "grChromakeyValue", &ckv, 1u);
    uint32_t cc_tex[5] = {3u, 1u, 0u, 1u, 0u};
    (void)call_glide(&c, "grColorCombine", cc_tex, 5u);
    uint32_t blend_opq[4] = {4u, 0u, 0u, 0u};
    (void)call_glide(&c, "grAlphaBlendFunction", blend_opq, 4u);

    /* Quad (20,20)-(60,60) drawn via TRIANGLE_FAN */
    const uint32_t VBUF_VA = SCRATCH + 0x2000u;
    write_vert(mem, VBUF_VA + 0u * 28u, 20.0f, 20.0f, 0xffffffffu, 1.0f, 0.0f,   0.0f);
    write_vert(mem, VBUF_VA + 1u * 28u, 60.0f, 20.0f, 0xffffffffu, 1.0f, 256.0f, 0.0f);
    write_vert(mem, VBUF_VA + 2u * 28u, 60.0f, 60.0f, 0xffffffffu, 1.0f, 256.0f, 256.0f);
    write_vert(mem, VBUF_VA + 3u * 28u, 20.0f, 60.0f, 0xffffffffu, 1.0f, 0.0f,   256.0f);
    uint32_t draw_fan[4] = {5u /*TRIANGLE_FAN*/, 4u, VBUF_VA, 28u};
    (void)call_glide(&c, "grDrawVertexArrayContiguous", draw_fan, 4u);

    /* Untextured ADD + MUL + ALPHA + POINT/LINE smoke draws */
    uint32_t cc_flat[5] = {1u /*LOCAL*/, 0u, 1u /*CONSTANT*/, 0u, 0u};
    (void)call_glide(&c, "grColorCombine", cc_flat, 5u);
    uint32_t ac_const[5] = {1u, 0u, 1u, 0u, 0u};
    (void)call_glide(&c, "grAlphaCombine", ac_const, 5u);

    /* Red quad at (100,20)-(120,40), then ADD green -> yellow */
    uint32_t cc_red = 0xff0000ffu, cc_green = 0x00ff00ffu;
    (void)call_glide(&c, "grConstantColorValue", &cc_red, 1u);
    write_vert(mem, VBUF_VA + 0u * 28u, 100.0f, 20.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    write_vert(mem, VBUF_VA + 1u * 28u, 120.0f, 20.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    write_vert(mem, VBUF_VA + 2u * 28u, 120.0f, 40.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    write_vert(mem, VBUF_VA + 3u * 28u, 100.0f, 40.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    uint32_t draw_strip[4] = {4u /*TRIANGLE_STRIP*/, 4u, VBUF_VA, 28u};
    write_vert(mem, VBUF_VA + 2u * 28u, 100.0f, 40.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    write_vert(mem, VBUF_VA + 3u * 28u, 120.0f, 40.0f, 0xffffffffu, 1.0f, 0.0f, 0.0f);
    (void)call_glide(&c, "grDrawVertexArrayContiguous", draw_strip, 4u);

    uint32_t blend_add[4] = {4u /*ONE*/, 4u /*ONE*/, 0u, 0u};
    (void)call_glide(&c, "grAlphaBlendFunction", blend_add, 4u);
    (void)call_glide(&c, "grConstantColorValue", &cc_green, 1u);
    (void)call_glide(&c, "grDrawVertexArrayContiguous", draw_strip, 4u);

    /* RGB565 2x2 solid cyan quad at (150,20)-(170,40) */
    const uint32_t TEX_565_VA = SCRATCH + 0x1200u;
    uint16_t *p565 = (uint16_t *)d2r_mem_host_ptr(mem, TEX_565_VA, 8u);
    for (int i = 0; i < 4; ++i) p565[i] = 0x07FFu; /* cyan */
    d2r_store32(mem, INFO_VA + 0u, 1u, 0);
    d2r_store32(mem, INFO_VA + 4u, 1u, 0);
    d2r_store32(mem, INFO_VA + 8u, 0u, 0);
    d2r_store32(mem, INFO_VA + 12u, D2R_GLIDE_FMT_RGB565, 0);
    d2r_store32(mem, INFO_VA + 16u, TEX_565_VA, 0);
    uint32_t addr565 = tmin + 256u;
    uint32_t dl_565[4] = {0u, addr565, 3u, INFO_VA};
    (void)call_glide(&c, "grTexDownloadMipMap", dl_565, 4u);
    (void)call_glide(&c, "grTexSource", dl_565, 4u);
    (void)call_glide(&c, "grColorCombine", cc_tex, 5u);
    (void)call_glide(&c, "grAlphaCombine", (uint32_t[5]){1u, 0u, 0u, 0u, 0u}, 5u);
    (void)call_glide(&c, "grAlphaBlendFunction", blend_opq, 4u);
    write_vert(mem, VBUF_VA + 0u * 28u, 150.0f, 20.0f, 0xffffffffu, 1.0f, 0.0f,   0.0f);
    write_vert(mem, VBUF_VA + 1u * 28u, 170.0f, 20.0f, 0xffffffffu, 1.0f, 256.0f, 0.0f);
    write_vert(mem, VBUF_VA + 2u * 28u, 170.0f, 40.0f, 0xffffffffu, 1.0f, 256.0f, 256.0f);
    write_vert(mem, VBUF_VA + 3u * 28u, 150.0f, 40.0f, 0xffffffffu, 1.0f, 0.0f,   256.0f);
    (void)call_glide(&c, "grDrawVertexArrayContiguous", draw_fan, 4u);

    uint32_t swap_arg = 1u;
    (void)call_glide(&c, "grBufferSwap", &swap_arg, 1u);

    CHECK(fb.present_count == 1);
    CHECK(fb.cb_count == 1 && fb.cb_w == 320u && fb.cb_h == 200u);
    CHECK(fb.pixels != NULL);

    /* Verify P_8 chromakey + palette lookup + ADD yellow + RGB565 cyan */
    CHECK(fb.pixels[30u * 320u + 30u] == 0xff800000u); /* transparent top half -> clear blue */
    CHECK(fb.pixels[50u * 320u + 30u] == 0xff0000ffu); /* palette idx 1 -> red (ABGR/RGBA in LE: R=ff) */
    CHECK(fb.pixels[50u * 320u + 50u] == 0xffffffffu); /* palette idx 255 -> white (NOT chromakeyed!) */
    CHECK(fb.pixels[30u * 320u + 110u] == 0xff00ffffu); /* red + green -> yellow */
    CHECK(fb.pixels[30u * 320u + 160u] == 0xffffff00u); /* RGB565 cyan */

    /* LFB READ_ONLY + WRITE_ONLY roundtrip */
    const uint32_t LFB_INFO_VA = SCRATCH + 0x3000u;
    uint32_t lfb_r[6] = {0u /*READ_ONLY*/, 0u, 0u, 0u, 0u, LFB_INFO_VA};
    CHECK(call_glide(&c, "grLfbLock", lfb_r, 6u) == 1u);
    uint32_t lfb_va = d2r_load32(mem, LFB_INFO_VA + 4u, 0);
    CHECK(lfb_va == D2R_GLIDE_LFB_VA);
    uint16_t px50_30 = (uint16_t)d2r_load16(mem, lfb_va + (50u * 320u + 30u) * 2u, 0);
    CHECK(px50_30 == 0xf800u); /* pure red RGB565 */
    uint32_t ulk[2] = {0u, 0u};
    CHECK(call_glide(&c, "grLfbUnlock", ulk, 2u) == 1u);

    uint32_t lfb_w[6] = {1u /*WRITE_ONLY*/, 0u, 0u, 0u, 0u, LFB_INFO_VA};
    CHECK(call_glide(&c, "grLfbLock", lfb_w, 6u) == 1u);
    d2r_store16(mem, lfb_va + (10u * 320u + 10u) * 2u, 0x07e0u, 0); /* pure green */
    CHECK(call_glide(&c, "grLfbUnlock", ulk, 2u) == 1u);
    (void)call_glide(&c, "grBufferSwap", &swap_arg, 1u);
    CHECK((fb.pixels[10u * 320u + 10u] & 0x00ffffffu) == 0x0000ff00u);

    /* 32-bit LFB WRITE_ONLY FRONTBUFFER (GR_LFBWRITEMODE_8888 = 5) presents immediately */
    int pres_before = fb.present_count;
    int cb_before = fb.cb_count;
    uint32_t lfb_w32[6] = {1u /*WRITE_ONLY*/, 0u /*FRONTBUFFER*/, 5u /*8888*/, 0u, 0u, LFB_INFO_VA};
    CHECK(call_glide(&c, "grLfbLock", lfb_w32, 6u) == 1u);
    uint32_t stride32 = d2r_load32(mem, LFB_INFO_VA + 8u, 0);
    uint32_t mode32 = d2r_load32(mem, LFB_INFO_VA + 12u, 0);
    CHECK(stride32 == 320u * 4u);
    CHECK(mode32 == 5u);
    /* Write BGRA (B=0x22, G=0x44, R=0x88, X=0) at (12, 14) */
    d2r_store32(mem, lfb_va + 14u * stride32 + 12u * 4u, 0x00884422u, 0);
    CHECK(call_glide(&c, "grLfbUnlock", (uint32_t[2]){1u, 0u}, 2u) == 1u);
    CHECK(fb.present_count == pres_before + 1);
    CHECK(fb.cb_count == cb_before + 1);
    CHECK(fb.pixels[14u * 320u + 12u] == 0xff224488u);

    /* True 256-entry RGB gamma/contrast LUT transforms output without corrupting readback */
    const uint32_t GAMMA_R = SCRATCH + 0x4000u;
    const uint32_t GAMMA_G = SCRATCH + 0x4400u;
    const uint32_t GAMMA_B = SCRATCH + 0x4800u;
    for (uint32_t i = 0; i < 256u; ++i) {
        d2r_store32(mem, GAMMA_R + i * 4u, i / 2u, 0);
        d2r_store32(mem, GAMMA_G + i * 4u, 255u - i, 0);
        d2r_store32(mem, GAMMA_B + i * 4u, i, 0);
    }
    uint32_t gt[4] = {256u, GAMMA_R, GAMMA_G, GAMMA_B};
    (void)call_glide(&c, "grLoadGammaTable", gt, 4u);
    (void)call_glide(&c, "grBufferSwap", &swap_arg, 1u);
    uint32_t out_px = fb.pixels[14u * 320u + 12u];
    CHECK((out_px & 0xffu) == (0x88u / 2u));
    CHECK(((out_px >> 8) & 0xffu) == (255u - 0x44u));
    CHECK(((out_px >> 16) & 0xffu) == 0x22u);

    /* Reset to neutral gamma 1.0f via guGammaCorrectionRGB */
    uint32_t g1 = f2u(1.0f);
    (void)call_glide(&c, "guGammaCorrectionRGB", (uint32_t[3]){g1, g1, g1}, 3u);
    (void)call_glide(&c, "grBufferSwap", &swap_arg, 1u);
    CHECK(fb.pixels[14u * 320u + 12u] == 0xff224488u);

    (void)call_glide(&c, "grGlideShutdown", NULL, 0u);
    d2r_glide3x_shutdown();
    CHECK(g_traps == 0);

    free(fb.pixels);
    d2r_misc_reset();
    d2r_dispatch_shutdown();
    d2r_pe_destroy(img);
    (void)d2r_mem_destroy(mem);

    printf("glide3x_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
