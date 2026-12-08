/* d2gfx_driver.c — native D2Gfx render driver (see d2r/d2gfx_driver.h and
 * docs/reversing/VIDEO_SEAM.md). Independently written from the recovered
 * slot contracts in metadata/video/driver_table.toml; no game code is
 * reproduced. Behaviour notes cite the GDI backend (table 0x747E00) only
 * where the native slot deliberately matches its observable result. */
#include "d2r/d2gfx_driver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/dispatch.h"
#include "d2r/raster.h"

/* ---- slot ABI ----------------------------------------------------------------- */

/* Names: D2MOO D2GraphicsInterfaceStrc (metadata/video/driver_table.toml). */
static const d2r_d2gfx_slot_abi g_abi[D2R_D2GFX_SLOT_COUNT] = {
    {"Detect", 0, 1},
    {"Init", 0, 1},
    {"Close", 0, 1},
    {"CreateSurface", 0, 1},
    {"CloseSurface", 0, 1},
    {"PauseSurface", 1, 0},
    {"StartDraw", 2, 1},
    {"EndDraw", 0, 1},
    {"Blit", 0, 1},
    {"ChangeRes", 0, 1},
    {"GetBackBuffer", 0, 1},
    {"ActivateWindow", 0, 1},
    {"SetOption", 0, 1},
    {"PlayCutscene", 0, 1},
    {"OpenSmackCutscene", 1, 0},
    {"CheckCutScene", 0, 1},
    {"DecodeSmacker", 1, 1},
    {"PlaySmacker", 0, 1},
    {"CloseSmacker", 0, 1},
    {"GetCacheResults", 0, 1},
    {"GetDimensions", 0, 0},
    {"SetGlobalScale", 0, 0},
    {"SetGamma", 0, 0},
    {"GammaCanBeControlled", 0, 1},
    {"UpdatePerspective", 0, 0},
    {"PerspectiveTransform", 3, 0},
    {"PerspectiveTransformScale", 4, 0},
    {"PerspectiveClearScale", 0, 0},
    {"SetPalette", 0, 0},
    {"SetPaletteTables", 0, 0},
    {"SetAmbientColor", 1, 0},
    {"FloorTileDraw", 7, 0},
    {"CelFlatSpriteDraw", 5, 1},
    {"CelDraw", 4, 1},
    {"CelDrawColor", 4, 1},
    {"CelDrawEx", 4, 0},
    {"CelDrawShadow", 1, 0},
    {"CelDrawHilight", 2, 0},
    {"CelDrawClipped", 3, 0},
    {"TileDrawLit", 3, 1},
    {"TileDrawTrans", 4, 1},
    {"ShadowTileDraw", 3, 1},
    {"UtilDiamond", 0, 0},
    {"UtilRect", 0, 0},
    {"UtilFilledRect", 0, 0},
    {"UtilPoint", 1, 0},
    {"DrawBox", 4, 0},
    {"DrawBoxAlpha", 4, 0},
    {"DrawLine", 4, 0},
    {"ClearScreen", 0, 0},
    {"OutputString", 2, 0},
    {"DebugDraw", 2, 0},
    {"DebugFillBackBuffer", 0, 0},
    {"ClearCaches", 0, 0},
};

const d2r_d2gfx_slot_abi *d2r_d2gfx_slot_info(uint32_t slot) {
    return slot < D2R_D2GFX_SLOT_COUNT ? &g_abi[slot] : NULL;
}

/* ---- driver state ------------------------------------------------------------- */

typedef struct drv_state {
    d2r_memory *mem;
    int         installed;
    uint32_t    patched;
    uint32_t    orig_modes[D2R_D2GFX_MODE_COUNT];
    const d2r_target *base_targets;
    uint32_t    base_count;
    d2r_target *merged;

    d2r_d2gfx_info info;

    d2r_video_backend *vb;
    int         vb_surface;        /* handle on vb, valid when vb_w != 0 */
    uint32_t    vb_w, vb_h;
    uint32_t   *shadow32;
    size_t      shadow_px;
} drv_state;

static drv_state g;

/* ---- guest call plumbing ------------------------------------------------------- */

typedef struct slot_call {
    d2r_cpu    *c;
    d2r_memory *m;
    uint32_t    slot, esp, ecx, edx, pc;
} slot_call;

static slot_call enter(d2r_cpu *c, uint32_t slot) {
    slot_call k;
    k.c = c;
    k.m = c->mem;
    k.slot = slot;
    k.pc = d2r_d2gfx_native_va(slot);
    k.esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    k.ecx = (uint32_t)d2r_reg_get(c, D2R_REG_ECX, 4);
    k.edx = (uint32_t)d2r_reg_get(c, D2R_REG_EDX, 4);
    g.info.slot_calls[slot]++;
    return k;
}

/* i-th stack dword of the slot call (above the return address). */
static uint32_t arg(const slot_call *k, uint32_t i) {
    return d2r_load32(k->m, k->esp + 4u + 4u * i, k->pc);
}

/* `ret imm16`: EAX, pop the return address into EIP and the slot's own
 * stack arguments (callee-pop, per the recovered ABI). */
static void leave(const slot_call *k, uint32_t eax) {
    d2r_cpu *c = k->c;
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(k->m, k->esp, k->pc));
    d2r_reg_put(c, D2R_REG_ESP, 4,
                k->esp + 4u + 4u * g_abi[k->slot].stack_dwords);
}

/* fastcall/stdcall into guest code (lifted D2CMP / D2Gfx callbacks). */
static uint32_t guest_call(d2r_cpu *c, uint32_t fn, uint32_t ecx, uint32_t edx,
                           const uint32_t *stack, uint32_t n) {
    d2r_reg_put(c, D2R_REG_ECX, 4, ecx);
    d2r_reg_put(c, D2R_REG_EDX, 4, edx);
    return d2r_call_guest(c, fn, stack, n);
}

static uint32_t stdcall1(d2r_cpu *c, uint32_t fn, uint32_t a) {
    return guest_call(c, fn, 0, 0, &a, 1);
}

static uint32_t callback(const slot_call *k, uint32_t idx) {
    return d2r_load32(k->m, g.info.callbacks + 4u * idx, k->pc);
}

/* Reserve `bytes` of guest stack below the slot's frame for out/in
 * structures handed to guest code; returns its address. The slot restores
 * ESP through leave(). */
static uint32_t stack_alloc(const slot_call *k, uint32_t bytes) {
    uint32_t esp = (uint32_t)d2r_reg_get(k->c, D2R_REG_ESP, 4);
    esp = (esp - bytes) & ~15u;
    d2r_reg_put(k->c, D2R_REG_ESP, 4, esp);
    return esp;
}

static void fatal(const slot_call *k, const char *what) {
    char msg[160];
    snprintf(msg, sizeof msg, "d2gfx native slot %u (%s): %s", k->slot,
             g_abi[k->slot].name, what);
    d2r_trap(msg, k->pc);
}

/* ---- framebuffer -------------------------------------------------------------- */

static int32_t W(void) { return (int32_t)g.info.width; }
static int32_t H(void) { return (int32_t)g.info.height; }

static uint8_t *fb_host(void) {
    if (!g.info.fb_va) return NULL;
    return d2r_mem_host_ptr(g.mem, g.info.fb_va,
                            g.info.width * g.info.height);
}

static void res_dims(uint32_t code, uint32_t *w, uint32_t *h) {
    if (code == 0) { *w = 640;  *h = 480; }
    else if (code == 3) { *w = 1344; *h = 700; }
    else { *w = 800;  *h = 600; }
}

/* cb0(bits, pitch, height, 0) binds the software renderer's target. */
static void publish_fb(const slot_call *k) {
    if (!g.info.callbacks) return;
    uint32_t st[2] = {g.info.height, 0};
    guest_call(k->c, callback(k, 0), g.info.fb_va, g.info.width, st, 2);
}

static void unpublish_fb(const slot_call *k) {
    g.info.fb_va = 0;
    if (!g.info.callbacks) return;
    uint32_t st[2] = {0, 0};
    guest_call(k->c, callback(k, 0), 0, 0, st, 2);
}

static void make_fb(uint32_t code) {
    g.info.res_code = code;
    res_dims(code, &g.info.width, &g.info.height);
    g.info.fb_va = D2R_D2GFX_FB_VA;
    uint8_t *p = fb_host();
    if (p) memset(p, 0, (size_t)g.info.width * g.info.height);
}

static d2r_surface fb_surface(uint8_t *p) {
    d2r_surface s;
    d2r_surface_init(&s, g.info.width, g.info.height, g.info.width, p);
    return s;
}

/* Solid fill of a half-open, already clipped rectangle through raster.c. */
static void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t color) {
    uint8_t *p = fb_host();
    if (!p || w <= 0 || h <= 0) return;
    d2r_surface s = fb_surface(p);
    d2r_raster_rect r = {x, y, (uint32_t)w, (uint32_t)h};
    d2r_raster_fill(&s, (size_t)g.info.width * g.info.height, &r, color);
}

static void put_pixel(int32_t x, int32_t y, uint8_t color) {
    if (x < 0 || x >= W() || y < 0 || y >= H()) return;
    uint8_t *p = fb_host();
    if (p) p[(size_t)y * g.info.width + (size_t)x] = color;
}

/* Rows [0, h-47) when keep_panel, else the whole surface. */
static void clear_fb(int keep_panel) {
    int32_t rows = keep_panel ? H() - (int32_t)D2R_D2GFX_PANEL_ROWS : H();
    fill(0, 0, W(), rows, 0);
}

/* ---- draw modes / shift tables ---------------------------------------------- */

/* mode -> (shift-table dword, LUT kind); kind 0 solid, 1 d=T[d],
 * 2 d=T[d*256+color]. Modes >= 7 have no table and draw solid. */
static uint32_t mode_table(uint32_t mode, int *kind) {
    static const int8_t idx[7] = {2, 1, 0, 65, 66, -1, 67};
    static const uint8_t kinds[7] = {2, 2, 2, 1, 1, 0, 1};
    if (mode > 6) { *kind = 0; return 0; }
    *kind = kinds[mode];
    if (idx[mode] < 0 || !g.info.shift_loaded) return 0;
    return g.info.shift[idx[mode]];
}

static uint32_t light_table(uint32_t light, uint32_t mode) {
    uint32_t t = 0;
    if (!g.info.shift_loaded) return 0;
    light &= 0xFFu;
    if (light != 0xFFu) t = g.info.shift[3u + (light >> 3)];
    if (mode == 7) t = g.info.shift[70];
    return t;
}

/* ---- present ------------------------------------------------------------------ */

static int present_frame(void) {
    uint8_t *p = fb_host();
    if (!p) return 0;
    size_t px = (size_t)g.info.width * g.info.height;
    if (g.shadow_px != px) {
        uint32_t *n = realloc(g.shadow32, px * sizeof *n);
        if (!n) return 0;
        g.shadow32 = n;
        g.shadow_px = px;
    }
    d2r_surface s = fb_surface(p);
    d2r_rect full = {0, 0, g.info.width, g.info.height};
    d2r_palette_apply_rect(&g.info.palette, &s, g.shadow32, g.info.width,
                           &full);
    d2r_video_backend *vb = g.vb;
    if (!vb) {
        g.info.presents++; /* Explicit headless conversion. */
        return 1;
    }
    if (g.vb_w != g.info.width || g.vb_h != g.info.height) {
        int h = vb->create_surface(vb->ctx, g.info.width, g.info.height);
        if (h <= 0) return 0;
        if (g.vb_w) vb->destroy_surface(vb->ctx, g.vb_surface);
        g.vb_surface = h;
        g.vb_w = g.info.width;
        g.vb_h = g.info.height;
    }
    vb->set_palette(vb->ctx, &g.info.palette);
    vb->upload_indices(vb->ctx, g.vb_surface, g.shadow32, g.info.width, &full);
    vb->present(vb->ctx, g.vb_surface);
    g.info.presents++;
    return 1;
}

void d2r_d2gfx_set_backend(d2r_video_backend *vb) {
    if (g.vb && g.vb_w) g.vb->destroy_surface(g.vb->ctx, g.vb_surface);
    g.vb = vb;
    g.vb_w = g.vb_h = 0;
}

/* ---- lifecycle slots ---------------------------------------------------------- */

static void s_probe(d2r_cpu *c) {
    slot_call k = enter(c, 0);
    leave(&k, 1);
}

static void s_init(d2r_cpu *c) {
    slot_call k = enter(c, 1);
    g.info.caps = k.ecx;
    g.info.callbacks = k.edx;
    /* No perspective in this software driver: clear bPerspectiveCapable
     * (settings +4), as D2Gfx init already does for modes < 4, so the
     * perspective slots 24-27 stay unused even when installed as mode 5. */
    if (k.ecx) d2r_store32(k.m, k.ecx + 4u, 0, k.pc);
    leave(&k, 1);
}

static void s_release(d2r_cpu *c) {
    slot_call k = enter(c, 2);
    g.info.in_scene = 0;
    leave(&k, 1);
}

static void s_create_surface(d2r_cpu *c) {
    slot_call k = enter(c, 3);
    g.info.hwnd = k.ecx;
    make_fb(k.edx);
    publish_fb(&k);
    leave(&k, 1);
}

static void s_destroy_surface(d2r_cpu *c) {
    slot_call k = enter(c, 4);
    unpublish_fb(&k);
    leave(&k, 1);
}

static void s_set_minimized(d2r_cpu *c) {
    slot_call k = enter(c, 5);
    g.info.minimized = arg(&k, 0) != 0;
    leave(&k, 0);
}

/* ECX = clear, DL/stack = clear colour R,G,B: the indexed software path
 * clears to index 0 and keeps the control panel rows (GDI parity). */
static void s_begin_scene(d2r_cpu *c) {
    slot_call k = enter(c, 6);
    if (g.info.minimized) { leave(&k, 0); return; }
    g.info.in_scene = 1;
    g.info.frames++;
    if (k.ecx) clear_fb(1);
    leave(&k, 1);
}

static void s_end_scene(d2r_cpu *c) {
    slot_call k = enter(c, 7);
    g.info.in_scene = 0;
    leave(&k, 1);
}

static void s_present(d2r_cpu *c) {
    slot_call k = enter(c, 8);
    leave(&k, (uint32_t)present_frame());
}

static void s_set_resolution(d2r_cpu *c) {
    slot_call k = enter(c, 9);
    unpublish_fb(&k);
    make_fb(k.edx);
    publish_fb(&k);
    leave(&k, 1);
}

/* ECX = destination of w*h packed R,G,B, top-down. */
static void s_read_pixels_rgb(d2r_cpu *c) {
    slot_call k = enter(c, 10);
    uint8_t *src = fb_host();
    uint32_t n = g.info.width * g.info.height;
    uint8_t *dst = src ? d2r_mem_host_ptr(k.m, k.ecx, n * 3u) : NULL;
    if (src && !dst) fatal(&k, "destination not writable guest memory");
    for (uint32_t i = 0; dst && i < n; i++) {
        uint32_t col = g.info.palette.c[src[i]];
        dst[3 * i + 0] = d2r_rgba_r(col);
        dst[3 * i + 1] = d2r_rgba_g(col);
        dst[3 * i + 2] = d2r_rgba_b(col);
    }
    leave(&k, 1);
}

/* Slots whose GDI behaviour is a constant result: same here. */
#define CONST_SLOT(fn, slot, value) \
    static void fn(d2r_cpu *c) { slot_call k = enter(c, slot); leave(&k, value); }
CONST_SLOT(s_set_fullscreen, 11, 0)
CONST_SLOT(s_option, 12, 0)
CONST_SLOT(s_cutscenes_supported, 13, 0)
CONST_SLOT(s_play_cutscene, 14, 0)
CONST_SLOT(s_query_state, 15, 0)
CONST_SLOT(s_smack_open, 16, 0)     /* no Smacker decoder: open fails */
CONST_SLOT(s_smack_frame, 17, 0)
CONST_SLOT(s_smack_close, 18, 0)
CONST_SLOT(s_driver_data, 19, 0)
CONST_SLOT(s_gamma_supported, 23, 0)
CONST_SLOT(s_persp_center, 24, 0)
CONST_SLOT(s_persp_project, 25, 0)
CONST_SLOT(s_persp_project_scaled, 26, 0)
CONST_SLOT(s_persp_reset, 27, 0)
CONST_SLOT(s_set_light_rgb, 30, 0)
CONST_SLOT(s_draw_shadow_3d, 37, 0)
CONST_SLOT(s_set_3d_tables, 51, 0)
CONST_SLOT(s_flush, 53, 0)

static void s_get_resolution(d2r_cpu *c) {
    slot_call k = enter(c, 20);
    d2r_store32(k.m, k.ecx, g.info.width, k.pc);
    d2r_store32(k.m, k.edx, g.info.height, k.pc);
    leave(&k, 0);
}

static void s_set_contrast(d2r_cpu *c) {
    slot_call k = enter(c, 21);
    g.info.contrast = k.ecx;
    leave(&k, 0);
}

static void s_set_gamma(d2r_cpu *c) {
    slot_call k = enter(c, 22);
    g.info.gamma = k.ecx;
    leave(&k, 0);
}

/* ECX = PALETTEENTRY[256] {R, G, B, flags}. */
static void s_set_palette(d2r_cpu *c) {
    slot_call k = enter(c, 28);
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t e = d2r_load32(k.m, k.ecx + 4u * i, k.pc);
        g.info.palette.c[i] = d2r_rgba_pack((uint8_t)e, (uint8_t)(e >> 8),
                                            (uint8_t)(e >> 16), 0xFF);
    }
    leave(&k, 0);
}

static void s_set_shift_tables(d2r_cpu *c) {
    slot_call k = enter(c, 29);
    for (uint32_t i = 0; i < D2R_D2GFX_SHIFT_DWORDS; i++)
        g.info.shift[i] = d2r_load32(k.m, k.ecx + 4u * i, k.pc);
    g.info.shift_loaded = 1;
    leave(&k, 0);
}

/* ---- cel slots: lifted D2CMP does the decoding, into OUR framebuffer ---------- */

typedef struct cel_box {
    uint32_t frame;
    int32_t  w, h, xoff, yoff;
} cel_box;

static int cel_check(d2r_cpu *c, uint32_t cel) {
    uint32_t a[3] = {cel, 0, 1};
    return d2r_call_guest(c, D2R_D2GFX_D2CMP_CEL_CHECK, a, 3) != 0;
}

/* Getter order: width, height, xoff, then yoff only if x passed. Returns 1
 * when the cel's box at (x,y) touches the screen (y is the box bottom). */
static int cel_visible(const slot_call *k, uint32_t cel, int32_t x, int32_t y,
                       cel_box *b) {
    d2r_cpu *c = k->c;
    b->frame = d2r_load32(k->m, cel + D2R_D2GFX_CEL_FRAME_OFF, k->pc);
    b->w = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_WIDTH, b->frame);
    b->h = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_HEIGHT, b->frame);
    b->xoff = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_XOFF, b->frame);
    int32_t left = b->xoff + x;
    if (left >= W() || b->w + left < 0) return 0;
    b->yoff = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_YOFF, b->frame);
    int32_t bottom = b->yoff + y;
    return bottom >= 0 && bottom - b->h < H();
}

static uint32_t draw_cel(const slot_call *k, uint32_t cel, int32_t x,
                         int32_t y, uint32_t light, uint32_t mode,
                         uint32_t last) {
    cel_box b;
    if (!cel_check(k->c, cel) || !cel_visible(k, cel, x, y, &b)) return 0;
    int kind;
    uint32_t blend = mode_table(mode, &kind);
    uint32_t a[11] = {cel, (uint32_t)x, (uint32_t)y, 0, g.info.width,
                      g.info.fb_va, g.info.height, g.info.width,
                      light_table(light, mode), blend, last};
    d2r_call_guest(k->c, D2R_D2GFX_D2CMP_BLIT, a, 11);
    return 1;
}

/* draw_image_ex: draw_image with stack[3] ignored (software path). */
static void s_draw_image_ex(d2r_cpu *c) {
    slot_call k = enter(c, 32);
    uint32_t r = draw_cel(&k, k.ecx, (int32_t)k.edx, (int32_t)arg(&k, 0),
                          arg(&k, 1), arg(&k, 2), arg(&k, 4));
    leave(&k, r);
}

static void s_draw_image(d2r_cpu *c) {
    slot_call k = enter(c, 33);
    uint32_t r = draw_cel(&k, k.ecx, (int32_t)k.edx, (int32_t)arg(&k, 0),
                          arg(&k, 1), arg(&k, 2), arg(&k, 3));
    leave(&k, r);
}

static void s_draw_image_colormap(d2r_cpu *c) {
    slot_call k = enter(c, 34);
    uint32_t idx = arg(&k, 3);
    uint32_t map = 0;
    if (idx && g.info.shift_loaded) {
        if (idx >= D2R_D2GFX_SHIFT_DWORDS - 52u) fatal(&k, "colormap index out of range");
        else map = g.info.shift[52u + idx];
    }
    uint32_t r = draw_cel(&k, k.ecx, (int32_t)k.edx, (int32_t)arg(&k, 0),
                          arg(&k, 1), arg(&k, 2), map);
    leave(&k, r);
}

static void s_draw_image_crop(d2r_cpu *c) {
    slot_call k = enter(c, 35);
    uint32_t cel = k.ecx;
    int32_t x = (int32_t)k.edx, y = (int32_t)arg(&k, 0);
    cel_box b;
    if (cel_check(c, cel) && cel_visible(&k, cel, x, y, &b)) {
        int kind;
        uint32_t blend = mode_table(arg(&k, 3), &kind);
        uint32_t a[13] = {cel, (uint32_t)x, (uint32_t)y, 0, g.info.width,
                          g.info.fb_va, g.info.height, g.info.width, 0, blend,
                          arg(&k, 1), arg(&k, 2), 0};
        d2r_call_guest(c, D2R_D2GFX_D2CMP_BLIT_CROP, a, 13);
    }
    leave(&k, 0);
}

/* Shadow: the box is sheared left by the cel height and half as tall. */
static void s_draw_shadow(d2r_cpu *c) {
    slot_call k = enter(c, 36);
    uint32_t cel = k.ecx;
    int32_t x = (int32_t)k.edx, y = (int32_t)arg(&k, 0);
    if (cel_check(c, cel)) {
        uint32_t frame = d2r_load32(k.m, cel + D2R_D2GFX_CEL_FRAME_OFF, k.pc);
        int32_t w = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_WIDTH, frame);
        int32_t h = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_HEIGHT, frame);
        int32_t left = x - h + (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_XOFF, frame);
        if (left < W() && w + h + left >= 0) {
            int32_t bottom = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_YOFF, frame) + y;
            if (bottom >= 0 && bottom - (h >> 1) < H()) {
                uint32_t shade = 0;
                if (g.info.caps &&
                    d2r_load32(k.m, g.info.caps + 0x14u, k.pc) && g.info.shift_loaded)
                    shade = g.info.shift[0];
                uint32_t a[10] = {cel, (uint32_t)x, (uint32_t)y, 0, g.info.width,
                                  g.info.fb_va, g.info.height, g.info.width,
                                  shade, 0};
                d2r_call_guest(c, D2R_D2GFX_D2CMP_BLIT_SHADOW, a, 10);
            }
        }
    }
    leave(&k, 0);
}

/* clip = {x0, x1, y0, y1}. Computes the horizontal span and the
 * (rows skipped below, rows drawn) pair for blit_crop; 0 = draw. */
static int clip_cel(const slot_call *k, uint32_t frame, int32_t x, int32_t y,
                    uint32_t clip, uint32_t out[4]) {
    d2r_cpu *c = k->c;
    int32_t cw = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_WIDTH, frame);
    int32_t ch = (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_HEIGHT, frame);
    int32_t r[4];
    for (int i = 0; i < 4; i++) r[i] = (int32_t)d2r_load32(k->m, clip + 4u * (uint32_t)i, k->pc);
    int32_t x0 = r[0] > 0 ? r[0] : 0, x1 = r[1] < W() ? r[1] : W();
    if (x0 > x1) return 1;
    int32_t left = x + (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_XOFF, frame);
    if (left >= x1 || cw + left < x0) return 1;
    int32_t y0 = r[2] > 0 ? r[2] : 0, y1 = r[3] < H() ? r[3] : H();
    if (y0 > y1) return 1;
    int32_t bottom = y + (int32_t)stdcall1(c, D2R_D2GFX_D2CMP_CEL_YOFF, frame);
    if (bottom < y0 || bottom - ch > y1) return 1;
    int32_t skip = bottom > y1 ? bottom - y1 - 1 : 0;
    int32_t rows = bottom - ch >= y0 ? ch - skip : bottom - skip - y0 + 1;
    if (rows <= 0) fatal(k, "clipped cel has no rows");
    out[0] = (uint32_t)x0;
    out[1] = (uint32_t)x1;
    out[2] = (uint32_t)skip;
    out[3] = (uint32_t)rows;
    return 0;
}

static void s_draw_image_clipped(d2r_cpu *c) {
    slot_call k = enter(c, 38);
    uint32_t cel = k.ecx, q[4];
    int32_t x = (int32_t)k.edx, y = (int32_t)arg(&k, 0);
    if (cel_check(c, cel)) {
        uint32_t frame = d2r_load32(k.m, cel + D2R_D2GFX_CEL_FRAME_OFF, k.pc);
        if (!clip_cel(&k, frame, x, y, arg(&k, 1), q)) {
            int kind;
            uint32_t blend = mode_table(arg(&k, 2), &kind);
            uint32_t a[13] = {cel, (uint32_t)x, (uint32_t)y, q[0], q[1],
                              g.info.fb_va, g.info.height, g.info.width, 0,
                              blend, q[2], q[3], 0};
            d2r_call_guest(c, D2R_D2GFX_D2CMP_BLIT_CROP, a, 13);
        }
    }
    leave(&k, 0);
}

/* ---- tile slots: per-block loop natively, block rendering by D2Gfx ------------- */

static int tile_check(d2r_cpu *c, uint32_t tile) {
    uint32_t a[3] = {tile, 1, 0};
    return d2r_call_guest(c, D2R_D2GFX_D2CMP_TILE_CHECK, a, 3) != 0;
}

/* split 1 = left half only, 2 = right half only. */
static void tile_span(uint32_t split, int32_t *xmin, int32_t *xmax) {
    *xmin = -0x20;
    *xmax = W();
    if (split == 1) *xmax = W() - W() / 2;
    else if (split == 2) *xmin = W() / 2 - 0x20;
}

static void s_draw_floor_tile(d2r_cpu *c) {
    slot_call k = enter(c, 31);
    uint32_t tile = k.ecx;
    if (tile_check(c, tile)) {
        int32_t x = (int32_t)arg(&k, 0) - 0x50;
        uint32_t split = arg(&k, 5);
        if (split == 1) x -= W() / 4;
        else if (split == 2) x += W() / 4;
        uint32_t st[2] = {arg(&k, 1), k.edx};
        guest_call(c, callback(&k, 3), tile, (uint32_t)x, st, 2);
    }
    leave(&k, 0);
}

/* which: 4 = lit (cb4), 6 = lit + extra (cb6), 1 = plain (cb1/cb5). */
static uint32_t tile_blocks(const slot_call *k, int which, uint32_t light,
                            uint32_t split, uint32_t extra) {
    d2r_cpu *c = k->c;
    uint32_t tile = k->ecx;
    if (!tile_check(c, tile)) return 0;
    int32_t x = (int32_t)k->edx, y = (int32_t)arg(k, 0), xmin, xmax;
    tile_span(split, &xmin, &xmax);
    int32_t ymax = H() + 0x20;
    int32_t count = (int32_t)d2r_load32(k->m, tile + 0x50u, k->pc);
    uint32_t blocks = d2r_load32(k->m, tile + 0x54u, k->pc);
    int translucent = which == 1 && g.info.caps &&
                      d2r_load32(k->m, g.info.caps + 0x14u, k->pc) != 0;
    uint32_t quad = which != 1 ? stack_alloc(k, 16) : 0;
    uint32_t drawn = 0;
    for (int32_t i = 0; i < count; i++) {
        uint32_t b = blocks + 0x14u * (uint32_t)i;
        int32_t raw_x = (int16_t)d2r_load16(k->m, b, k->pc);
        int32_t bx = raw_x + x;
        int32_t by = (int16_t)d2r_load16(k->m, b + 2u, k->pc) + y;
        if (bx < xmin || bx >= xmax || by < -0x20 || by >= ymax) continue;
        uint32_t data = d2r_load32(k->m, b + 0x10u, k->pc);
        drawn = 1;
        if (which == 1) {
            uint32_t st[2] = {(uint32_t)by, 0xC0};
            guest_call(c, callback(k, translucent ? 5 : 1), data, (uint32_t)bx,
                       st, translucent ? 2u : 1u);
            continue;
        }
        uint32_t col = (uint32_t)(raw_x >> 5);
        uint32_t lo = d2r_load8(k->m, light + 4u * col, k->pc);
        uint32_t hi = d2r_load8(k->m, light + 4u * col + 4u, k->pc);
        d2r_store32(k->m, quad + 0, lo, k->pc);
        d2r_store32(k->m, quad + 4, hi, k->pc);
        d2r_store32(k->m, quad + 8, hi, k->pc);
        d2r_store32(k->m, quad + 12, lo, k->pc);
        uint32_t st[3] = {(uint32_t)by, quad, extra};
        guest_call(c, callback(k, which == 4 ? 4u : 6u), data, (uint32_t)bx,
                   st, which == 4 ? 2u : 3u);
    }
    return drawn;
}

static void s_draw_lit_tile(d2r_cpu *c) {
    slot_call k = enter(c, 39);
    uint32_t r = tile_blocks(&k, 4, arg(&k, 1), arg(&k, 2), 0);
    leave(&k, r);
}

static void s_draw_lit_tile_ex(d2r_cpu *c) {
    slot_call k = enter(c, 40);
    uint32_t r = tile_blocks(&k, 6, arg(&k, 1), arg(&k, 2), arg(&k, 3));
    leave(&k, r);
}

static void s_draw_tile(d2r_cpu *c) {
    slot_call k = enter(c, 41);
    uint32_t r = tile_blocks(&k, 1, 0, arg(&k, 2), 0);
    leave(&k, r);
}

/* ---- primitive slots: native over the framebuffer ----------------------------- */

/* 16.16 DDA from a to b, n = ceil(length) steps; pixels are plotted from
 * the first on-screen sample until the walk leaves the screen. */
static void dda_line(int32_t ax, int32_t ay, int32_t bx, int32_t by,
                     uint8_t color) {
    int32_t dx = bx - ax, dy = by - ay;
    if (!dx && !dy) return;
    int64_t d2 = (int64_t)dx * dx + (int64_t)dy * dy;
    int32_t n = 0;
    while ((int64_t)n * n < d2) n++;
    int32_t sx = (int32_t)(((int64_t)dx * 65536) / n);
    int32_t sy = (int32_t)(((int64_t)dy * 65536) / n);
    int32_t fx = 0, fy = 0, x = ax, y = ay, i = 0;
#define DDA_STEP(f, s, p) do { f += s; \
        if (f >= 0x10000 || f <= -0x10000) { int32_t q = f / 0x10000; p += q; f -= q * 0x10000; } \
    } while (0)
    for (;;) {                                   /* find the screen */
        if (y >= 0 && y < H() && x >= 0 && x < W()) break;
        DDA_STEP(fx, sx, x);
        DDA_STEP(fy, sy, y);
        if (i >= n) return;
        i++;
    }
    put_pixel(x, y, color);
    for (i++; i < n; i++) {                       /* walk until it leaves */
        DDA_STEP(fx, sx, x);
        if (x < 0 || x >= W()) return;
        DDA_STEP(fy, sy, y);
        if (y < 0 || y >= H()) return;
        put_pixel(x, y, color);
    }
#undef DDA_STEP
}

static void load_rect(const slot_call *k, uint32_t va, int32_t r[4]) {
    for (int i = 0; i < 4; i++) r[i] = (int32_t)d2r_load32(k->m, va + 4u * (uint32_t)i, k->pc);
    if (r[0] > r[2]) fatal(k, "rect x0 > x1");
    if (r[1] > r[3]) fatal(k, "rect y0 > y1");
}

static void s_draw_diamond(d2r_cpu *c) {
    slot_call k = enter(c, 42);
    int32_t r[4];
    load_rect(&k, k.ecx, r);
    uint8_t col = (uint8_t)k.edx;
    uint32_t w = (uint32_t)(r[2] - r[0]), h = (uint32_t)(r[3] - r[1]);
    if (w && h) {
        int32_t xm = r[0] + (int32_t)(w >> 1), ym = r[1] + (int32_t)(h >> 1);
        dda_line(xm, r[1], r[2], ym, col);     /* top -> right   */
        dda_line(r[2], ym, xm, r[3], col);     /* right -> bottom */
        dda_line(xm, r[3], r[0], ym, col);     /* bottom -> left */
        dda_line(r[0], ym, xm, r[1], col);     /* left -> top    */
    }
    leave(&k, 0);
}

static void s_draw_rect_outline(d2r_cpu *c) {
    slot_call k = enter(c, 43);
    int32_t r[4];
    load_rect(&k, k.ecx, r);
    uint8_t col = (uint8_t)k.edx;
    if (r[2] != r[0] && r[3] != r[1]) {
        dda_line(r[0], r[1], r[2], r[1], col);
        dda_line(r[2], r[1], r[2], r[3], col);
        dda_line(r[2], r[3], r[0], r[3], col);
        dda_line(r[0], r[3], r[0], r[1], col);
    }
    leave(&k, 0);
}

/* rect {x0,y0,x1,y1} is clamped in place to [0,w-1] x [0,h-1] (the last
 * column/row is therefore never filled — GDI parity), then filled. */
static void fill_rect_va(const slot_call *k, uint32_t va, uint8_t color) {
    int32_t r[4];
    load_rect(k, va, r);
    if (r[2] < 0 || r[0] >= W() || r[3] < 0 || r[1] >= H()) return;
    if (r[0] < 0) d2r_store32(k->m, va, (uint32_t)(r[0] = 0), k->pc);
    if (r[2] >= W()) d2r_store32(k->m, va + 8, (uint32_t)(r[2] = W() - 1), k->pc);
    if (r[1] < 0) d2r_store32(k->m, va + 4, (uint32_t)(r[1] = 0), k->pc);
    if (r[3] >= H()) d2r_store32(k->m, va + 12, (uint32_t)(r[3] = H() - 1), k->pc);
    fill(r[0], r[1], r[2] - r[0], r[3] - r[1], color);
}

static void s_fill_rect(d2r_cpu *c) {
    slot_call k = enter(c, 44);
    fill_rect_va(&k, k.ecx, (uint8_t)k.edx);
    leave(&k, 0);
}

static void s_draw_point(d2r_cpu *c) {
    slot_call k = enter(c, 45);
    uint8_t size = (uint8_t)k.edx;
    if (size) {
        int32_t x = (int32_t)d2r_load32(k.m, k.ecx, k.pc);
        int32_t y = (int32_t)d2r_load32(k.m, k.ecx + 4, k.pc);
        int32_t s = size - 1;
        uint32_t r = stack_alloc(&k, 16);
        d2r_store32(k.m, r + 0, (uint32_t)(x - s), k.pc);
        d2r_store32(k.m, r + 4, (uint32_t)(y - s), k.pc);
        d2r_store32(k.m, r + 8, (uint32_t)(x + s + 1), k.pc);
        d2r_store32(k.m, r + 12, (uint32_t)(y + s + 1), k.pc);
        fill_rect_va(&k, r, (uint8_t)arg(&k, 0));
    }
    leave(&k, 0);
}

static int32_t clamp_coord(int32_t v, int32_t max) {
    if (v < 0) v = 0;
    return v < max ? v : max;
}

/* Coordinates are clamped to [0,w-1]/[0,h-1]; the span is half-open. */
static void fill_mode(const slot_call *k, int32_t x0, int32_t y0, int32_t x1,
                      int32_t y1, uint8_t color, uint32_t mode) {
    int kind;
    uint32_t lut = mode_table(mode, &kind);
    x0 = clamp_coord(x0, W() - 1);
    x1 = clamp_coord(x1, W() - 1);
    if (x0 == x1) return;
    y0 = clamp_coord(y0, H() - 1);
    y1 = clamp_coord(y1, H() - 1);
    if (y0 == y1) return;
    if (y1 < y0) { fatal(k, "fill y1 < y0"); return; }
    if (kind == 0 || !lut) { fill(x0, y0, x1 - x0, y1 - y0, color); return; }
    uint8_t *p = fb_host();
    uint32_t span = kind == 1 ? 256u : 65536u;
    const uint8_t *t = d2r_mem_host_ptr(k->m, lut, span);
    if (!p || !t) { fatal(k, "draw-mode table not readable"); return; }
    for (int32_t y = y0; y < y1; y++) {
        uint8_t *row = p + (size_t)y * g.info.width;
        for (int32_t x = x0; x < x1; x++)
            row[x] = kind == 1 ? t[row[x]] : t[((uint32_t)row[x] << 8) | color];
    }
}

static void s_fill_rect_mode(d2r_cpu *c) {
    slot_call k = enter(c, 46);
    fill_mode(&k, (int32_t)k.ecx, (int32_t)k.edx, (int32_t)arg(&k, 0),
              (int32_t)arg(&k, 1), (uint8_t)arg(&k, 2), arg(&k, 3));
    leave(&k, 0);
}

static void s_fill_rect_alpha(d2r_cpu *c) {
    slot_call k = enter(c, 47);
    uint8_t alpha = (uint8_t)arg(&k, 3);
    if (alpha) {
        uint32_t mode = alpha >= 0xC0 ? 5u : alpha >= 0x80 ? 2u : alpha >= 0x40 ? 1u : 0u;
        fill_mode(&k, (int32_t)k.ecx, (int32_t)k.edx, (int32_t)arg(&k, 0),
                  (int32_t)arg(&k, 1), (uint8_t)arg(&k, 2), mode);
    }
    leave(&k, 0);
}

/* Bresenham, start pixel included, max(|dx|,|dy|) further steps. */
static void s_draw_line(d2r_cpu *c) {
    slot_call k = enter(c, 48);
    int32_t x = (int32_t)k.ecx, y = (int32_t)k.edx;
    int32_t dx = (int32_t)arg(&k, 0) - x, dy = (int32_t)arg(&k, 1) - y;
    uint8_t col = (uint8_t)arg(&k, 2);
    int32_t sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    put_pixel(x, y, col);
    int32_t major = dx < dy ? dy : dx, minor = dx < dy ? dx : dy, err = 0;
    for (int32_t i = 0; i < major; i++) {
        err += minor;
        if (dx < dy) {
            y += sy;
            if (err > major) { x += sx; err -= major; }
        } else {
            x += sx;
            if (err > major) { y += sy; err -= major; }
        }
        put_pixel(x, y, col);
    }
    leave(&k, 0);
}

static void s_clear(d2r_cpu *c) {
    slot_call k = enter(c, 49);
    clear_fb(k.ecx != 0);
    leave(&k, 0);
}

static void s_debug_text(d2r_cpu *c) {
    slot_call k = enter(c, 50);
    g.info.debug_texts++;
    leave(&k, 0);
}

static void s_draw_panel_block(d2r_cpu *c) {
    slot_call k = enter(c, 52);
    int32_t x = (int32_t)k.ecx, y = (int32_t)k.edx;
    if (x < 1 || x >= W() - 0x50 || y < 1 || y >= H() - 0x50) {
        fatal(&k, "panel block position out of range");
    } else {
        uint32_t a[2] = {g.info.fb_va + (uint32_t)y * g.info.width + (uint32_t)x,
                         g.info.width};
        d2r_call_guest(c, D2R_D2GFX_PANEL_BLIT, a, 2);
    }
    leave(&k, 0);
}

/* ---- table -------------------------------------------------------------------- */

static const d2r_fn g_fns[D2R_D2GFX_SLOT_COUNT] = {
    s_probe, s_init, s_release, s_create_surface, s_destroy_surface,
    s_set_minimized, s_begin_scene, s_end_scene, s_present, s_set_resolution,
    s_read_pixels_rgb, s_set_fullscreen, s_option, s_cutscenes_supported,
    s_play_cutscene, s_query_state, s_smack_open, s_smack_frame,
    s_smack_close, s_driver_data, s_get_resolution, s_set_contrast,
    s_set_gamma, s_gamma_supported, s_persp_center, s_persp_project,
    s_persp_project_scaled, s_persp_reset, s_set_palette, s_set_shift_tables,
    s_set_light_rgb, s_draw_floor_tile, s_draw_image_ex, s_draw_image,
    s_draw_image_colormap, s_draw_image_crop, s_draw_shadow,
    s_draw_shadow_3d, s_draw_image_clipped, s_draw_lit_tile,
    s_draw_lit_tile_ex, s_draw_tile, s_draw_diamond, s_draw_rect_outline,
    s_fill_rect, s_draw_point, s_fill_rect_mode, s_fill_rect_alpha,
    s_draw_line, s_clear, s_debug_text, s_set_3d_tables, s_draw_panel_block,
    s_flush,
};

d2r_fn d2r_d2gfx_slot_fn(uint32_t slot) {
    return slot < D2R_D2GFX_SLOT_COUNT ? g_fns[slot] : NULL;
}

void d2r_d2gfx_get_info(d2r_d2gfx_info *out) {
    if (!out) return;
    *out = g.info;
    out->installed = g.installed;
    out->patched_modes = g.patched;
}

/* ---- install ------------------------------------------------------------------- */

static d2r_target *merge_targets(const d2r_target *base, uint32_t n) {
    d2r_target *m = malloc(sizeof *m * (n + D2R_D2GFX_SLOT_COUNT));
    if (!m) return NULL;
    uint32_t i = 0, j = 0, o = 0;
    while (i < n || j < D2R_D2GFX_SLOT_COUNT) {
        uint32_t nv = j < D2R_D2GFX_SLOT_COUNT ? d2r_d2gfx_native_va(j) : 0;
        if (j >= D2R_D2GFX_SLOT_COUNT || (i < n && base[i].addr < nv)) {
            m[o++] = base[i++];
        } else if (i < n && base[i].addr == nv) {
            free(m);                 /* a lifted function in our region */
            return NULL;
        } else {
            m[o].addr = nv;
            m[o++].fn = g_fns[j++];
        }
    }
    return m;
}

int d2r_d2gfx_install(d2r_memory *mem, const d2r_target *game_targets,
                      uint32_t game_count, uint32_t mode_mask) {
    if (!mem) return -1;
    if (!d2r_mem_is_mapped(mem, D2R_D2GFX_MODE_TABLE, 4u * D2R_D2GFX_MODE_COUNT))
        return -1;
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    if (!d2r_mem_is_mapped(mem, D2R_D2GFX_REGION, D2R_D2GFX_REGION_SIZE) &&
        (!d2r_mem_is_free(mem, D2R_D2GFX_REGION, D2R_D2GFX_REGION_SIZE) ||
         d2r_mem_map(mem, D2R_D2GFX_REGION, D2R_D2GFX_REGION_SIZE, rw) != 0))
        return -1;
    d2r_target *merged = merge_targets(game_targets, game_count);
    if (!merged) return -1;

    if (g.installed) d2r_d2gfx_uninstall(mem);
    d2r_video_backend *vb = g.vb;
    uint32_t *shadow = g.shadow32;
    size_t shadow_px = g.shadow_px;
    memset(&g, 0, sizeof g);
    g.vb = vb;
    g.shadow32 = shadow;
    g.shadow_px = shadow_px;
    g.mem = mem;
    for (int i = 0; i < 256; i++) g.info.palette.c[i] = d2r_rgba_pack(0, 0, 0, 0xFF);
    g.base_targets = game_targets;
    g.base_count = game_count;
    g.merged = merged;

    for (uint32_t s = 0; s < D2R_D2GFX_SLOT_COUNT; s++) {
        d2r_store32(mem, D2R_D2GFX_TABLE_VA + 4u * s, d2r_d2gfx_native_va(s), 0);
        /* marker at each entry VA (nothing executes there): "D2GN", slot */
        d2r_store32(mem, d2r_d2gfx_native_va(s), 0x4E473244u, 0);
        d2r_store32(mem, d2r_d2gfx_native_va(s) + 4u, s, 0);
    }
    int patched = 0;
    for (uint32_t m = 0; m < D2R_D2GFX_MODE_COUNT; m++) {
        uint32_t va = D2R_D2GFX_MODE_TABLE + 4u * m;
        g.orig_modes[m] = d2r_load32(mem, va, 0);
        if (!(mode_mask & D2R_D2GFX_MODE_BIT(m))) continue;
        d2r_store32(mem, va, D2R_D2GFX_TABLE_VA, 0);
        g.patched |= 1u << m;
        patched++;
    }
    d2r_set_targets(merged, game_count + D2R_D2GFX_SLOT_COUNT);
    g.installed = 1;
    return patched;
}

void d2r_d2gfx_uninstall(d2r_memory *mem) {
    if (!g.installed) return;
    for (uint32_t m = 0; m < D2R_D2GFX_MODE_COUNT; m++)
        if (g.patched & (1u << m))
            d2r_store32(mem, D2R_D2GFX_MODE_TABLE + 4u * m, g.orig_modes[m], 0);
    d2r_set_targets(g.base_targets, g.base_count);
    free(g.merged);
    g.merged = NULL;
    g.patched = 0;
    g.installed = 0;
}
