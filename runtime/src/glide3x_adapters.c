/* glide3x_adapters.c — native Glide3 (glide3x.dll) ABI shim, state machine,
 * Metal GPU backend bridge, and portable software rasterizer fallback. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/glide3x.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---- Glide3 constants ---------------------------------------------------- */

enum {
    GR_COLORFORMAT_ARGB = 0,
    GR_COLORFORMAT_ABGR = 1,
    GR_COLORFORMAT_RGBA = 2,
    GR_COLORFORMAT_BGRA = 3
};

enum {
    GR_PRIM_POINTS         = 0,
    GR_PRIM_LINE_STRIP     = 1,
    GR_PRIM_LINES          = 2,
    GR_PRIM_POLYGON        = 3,
    GR_PRIM_TRIANGLE_STRIP = 4,
    GR_PRIM_TRIANGLE_FAN   = 5,
    GR_PRIM_TRIANGLES      = 6
};

enum {
    GR_PARAM_XY    = 0x01,
    GR_PARAM_Z     = 0x02,
    GR_PARAM_W     = 0x03,
    GR_PARAM_A     = 0x10,
    GR_PARAM_RGB   = 0x20,
    GR_PARAM_PARGB = 0x30,
    GR_PARAM_ST0   = 0x40,
    GR_PARAM_ST1   = 0x41,
    GR_PARAM_Q0    = 0x50,
    GR_PARAM_Q1    = 0x51
};

enum {
    GR_COMBINE_FUNCTION_ZERO        = 0,
    GR_COMBINE_FUNCTION_LOCAL       = 1,
    GR_COMBINE_FUNCTION_LOCAL_ALPHA = 2,
    GR_COMBINE_FUNCTION_SCALE_OTHER = 3
};

enum {
    GR_COMBINE_FACTOR_ZERO          = 0,
    GR_COMBINE_FACTOR_LOCAL         = 1
};

enum {
    GR_COMBINE_LOCAL_ITERATED = 0,
    GR_COMBINE_LOCAL_CONSTANT = 1
};

enum {
    GR_COMBINE_OTHER_ITERATED = 0,
    GR_COMBINE_OTHER_TEXTURE  = 1,
    GR_COMBINE_OTHER_CONSTANT = 2
};

enum {
    GR_BLEND_ZERO               = 0x0,
    GR_BLEND_SRC_ALPHA          = 0x1,
    GR_BLEND_SRC_COLOR          = 0x2,
    GR_BLEND_DST_ALPHA          = 0x3,
    GR_BLEND_ONE                = 0x4,
    GR_BLEND_ONE_MINUS_SRC_ALPHA = 0x5
};

enum {
    GR_TEXFILTER_POINT_SAMPLED = 0,
    GR_TEXFILTER_BILINEAR      = 1
};

enum {
    GR_LFB_READ_ONLY  = 0,
    GR_LFB_WRITE_ONLY = 1
};

enum {
    GR_BUFFER_FRONTBUFFER = 0,
    GR_BUFFER_BACKBUFFER  = 1
};

enum {
    GR_LFBWRITEMODE_565  = 0,
    GR_LFBWRITEMODE_888  = 4,
    GR_LFBWRITEMODE_8888 = 5
};

#define GLIDE_MAX_TMU_MEM   0x01000000u
#define GLIDE_TEX_MIN_ADDR  0x00100000u
#define GLIDE_TEX_MAX_ADDR  (GLIDE_TEX_MIN_ADDR + GLIDE_MAX_TMU_MEM)

#define GLIDE_SW_TEX_BUCKETS 2048u

/* ---- software fallback texture cache ------------------------------------ */

typedef struct sw_tex {
    int       used;
    uint32_t  addr;
    uint32_t  w, h;
    uint32_t  format;
    uint8_t  *pixels;
    size_t    cap;
} sw_tex;

/* ---- module state -------------------------------------------------------- */

typedef struct glide_state {
    d2r_memory        *mem;
    d2r_glide_backend  backend;
    int                has_backend;
    d2r_video_backend *sw_vb;
    int                sw_surface;
    uint32_t           sw_w, sw_h;
    uint32_t          *fb_rgba;
    uint32_t          *fb_out_rgba;
    size_t             fb_cap_px;
    sw_tex            *sw_texs;
    size_t             sw_tex_count;
    size_t             sw_tex_cap;

    void (*frame_cb)(void *user, uint32_t w, uint32_t h);
    void  *frame_cb_user;

    int       win_open;
    int       logged_open;
    uint32_t  fb_w, fb_h;
    uint32_t  color_format;
    uint32_t  origin;
    uint32_t  clip_x0, clip_y0, clip_x1, clip_y1;

    uint32_t  tex_addr;
    uint32_t  tex_w, tex_h;
    uint32_t  tex_fmt;
    float     tex_s_scale, tex_t_scale;
    int       tex_bilinear;

    uint32_t  cc_fn, cc_fac, cc_loc, cc_oth, cc_inv;
    uint32_t  ac_fn, ac_fac, ac_loc, ac_oth, ac_inv;
    uint32_t  blend_rgb_sf, blend_rgb_df;
    uint32_t  const_color;   /* GR_COLORFORMAT_RGBA: 0xRRGGBBAA */
    int       chromakey_on;
    uint32_t  chromakey_val;
    float     gamma_exp;
    uint8_t   gamma_lut[256 * 4];
    int       gamma_lut_non_identity;

    /* Vertex layout byte offsets (D2Glide defaults from FUN_00509bc0). */
    int32_t   off_xy;
    int32_t   off_pargb;
    int32_t   off_q0;
    int32_t   off_st0;
    int32_t   off_a;
    int32_t   off_rgb;
    int       has_xy;
    int       has_pargb;
    int       has_q0;
    int       has_st0;

    /* Palette entries stored as 0xAABBGGRR (matches RGBA8 vertex/fb byte order). */
    uint32_t  pal_rgba[256];
    uint32_t  pal_argb[256];
    int       has_pal;

    d2r_glide_vertex *scratch_verts;
    uint32_t          scratch_cap;

    int       strings_mapped;
    int       lfb_mapped;
    uint32_t  lfb_lock_type;
    uint32_t  lfb_lock_buffer;
    uint32_t  lfb_lock_mode;
    uint32_t  lfb_lock_w, lfb_lock_h;
} glide_state;

static glide_state g;

/* ---- helpers ------------------------------------------------------------- */

static uint32_t pack_rgba(uint8_t r, uint8_t g8, uint8_t b, uint8_t a) {
    return (uint32_t)r | ((uint32_t)g8 << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static void gamma_lut_reset(void) {
    for (uint32_t i = 0; i < 256u; ++i) {
        g.gamma_lut[i * 4u + 0u] = (uint8_t)i;
        g.gamma_lut[i * 4u + 1u] = (uint8_t)i;
        g.gamma_lut[i * 4u + 2u] = (uint8_t)i;
        g.gamma_lut[i * 4u + 3u] = 255u;
    }
    g.gamma_lut_non_identity = 0;
}

static void gamma_lut_refresh_flag(void) {
    int diff = 0;
    for (uint32_t i = 0; i < 256u; ++i) {
        if (g.gamma_lut[i * 4u + 0u] != i ||
            g.gamma_lut[i * 4u + 1u] != i ||
            g.gamma_lut[i * 4u + 2u] != i) {
            diff = 1;
            break;
        }
    }
    g.gamma_lut_non_identity = diff;
}

static void gamma_lut_push(void) {
    if (!g.has_backend) return;
    if (g.backend.set_gamma_table) {
        g.backend.set_gamma_table(g.backend.ctx, g.gamma_lut);
    } else if (g.backend.set_gamma) {
        g.backend.set_gamma(g.backend.ctx, g.gamma_exp);
    }
}

static void lfb_clear_staging(void) {
    if (!g.lfb_mapped || !g.mem) return;
    uint32_t w = g.fb_w ? g.fb_w : 640u;
    uint32_t h = g.fb_h ? g.fb_h : 480u;
    size_t bytes = (size_t)w * (size_t)h * 4u;
    if (bytes > D2R_GLIDE_LFB_BYTES) bytes = D2R_GLIDE_LFB_BYTES;
    void *lfb = d2r_mem_host_ptr(g.mem, D2R_GLIDE_LFB_VA, (uint32_t)bytes);
    if (lfb) memset(lfb, 0, bytes);
}

static void sw_present_fb(void) {
    if (!g.sw_vb || !g.fb_rgba || !g.fb_w || !g.fb_h) return;
    if (!g.sw_surface || g.sw_w != g.fb_w || g.sw_h != g.fb_h) {
        int h = g.sw_vb->create_surface(g.sw_vb->ctx, g.fb_w, g.fb_h);
        if (h > 0) {
            if (g.sw_surface && g.sw_vb->destroy_surface)
                g.sw_vb->destroy_surface(g.sw_vb->ctx, g.sw_surface);
            g.sw_surface = h;
            g.sw_w = g.fb_w;
            g.sw_h = g.fb_h;
        }
    }
    if (g.sw_surface > 0) {
        const uint32_t *src = g.fb_rgba;
        if (g.gamma_lut_non_identity && g.fb_out_rgba) {
            size_t n = (size_t)g.fb_w * g.fb_h;
            for (size_t i = 0; i < n; ++i) {
                uint32_t c = g.fb_rgba[i];
                uint8_t r = g.gamma_lut[(c & 0xffu) * 4u + 0u];
                uint8_t g8 = g.gamma_lut[((c >> 8) & 0xffu) * 4u + 1u];
                uint8_t b = g.gamma_lut[((c >> 16) & 0xffu) * 4u + 2u];
                uint8_t a = (uint8_t)((c >> 24) & 0xffu);
                g.fb_out_rgba[i] = pack_rgba(r, g8, b, a);
            }
            src = g.fb_out_rgba;
        }
        d2r_rect r = {0u, 0u, g.fb_w, g.fb_h};
        g.sw_vb->upload_indices(g.sw_vb->ctx, g.sw_surface, src, g.fb_w, &r);
        g.sw_vb->present(g.sw_vb->ctx, g.sw_surface);
    }
}

static void res_to_dims(uint32_t res, uint32_t *w, uint32_t *h) {
    switch (res) {
    case 0:  *w = 320;  *h = 200;  break;
    case 1:  *w = 320;  *h = 240;  break;
    case 2:  *w = 400;  *h = 256;  break;
    case 3:  *w = 512;  *h = 384;  break;
    case 4:  *w = 640;  *h = 200;  break;
    case 5:  *w = 640;  *h = 350;  break;
    case 6:  *w = 640;  *h = 400;  break;
    case 7:  *w = 640;  *h = 480;  break;
    case 8:  *w = 800;  *h = 600;  break;
    case 9:  *w = 960;  *h = 720;  break;
    case 10: *w = 856;  *h = 480;  break;
    case 11: *w = 512;  *h = 256;  break;
    case 12: *w = 1024; *h = 768;  break;
    case 13: *w = 1280; *h = 1024; break;
    case 14: *w = 1600; *h = 1200; break;
    case 15: *w = 400;  *h = 300;  break;
    default: *w = 800;  *h = 600;  break;
    }
}

static void tex_info_dims(int32_t large_lod, int32_t aspect,
                          uint32_t *w_out, uint32_t *h_out,
                          float *s_scale_out, float *t_scale_out) {
    uint32_t lod = (large_lod >= 0 && large_lod <= 8) ? (uint32_t)large_lod : 8u;
    uint32_t side = 1u << lod;
    uint32_t w = side, h = side;
    if (aspect > 0 && aspect <= 3) {
        h = side >> (uint32_t)aspect;
        if (h == 0u) h = 1u;
    } else if (aspect < 0 && aspect >= -3) {
        w = side >> (uint32_t)(-aspect);
        if (w == 0u) w = 1u;
    }
    float s_scale = (aspect < 0 && aspect >= -3) ? (float)(256u >> (uint32_t)(-aspect)) : 256.0f;
    float t_scale = (aspect > 0 && aspect <= 3)  ? (float)(256u >> (uint32_t)aspect)    : 256.0f;
    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
    if (s_scale_out) *s_scale_out = s_scale;
    if (t_scale_out) *t_scale_out = t_scale;
}

static uint32_t tex_byte_size(uint32_t w, uint32_t h, uint32_t fmt) {
    uint32_t bpp = (fmt == D2R_GLIDE_FMT_RGB565) ? 2u : 1u;
    return w * h * bpp;
}

static d2r_glide_vertex *ensure_scratch(uint32_t need) {
    if (need <= g.scratch_cap && g.scratch_verts) return g.scratch_verts;
    uint32_t cap = g.scratch_cap ? g.scratch_cap : 64u;
    while (cap < need) cap *= 2u;
    d2r_glide_vertex *p = realloc(g.scratch_verts, (size_t)cap * sizeof *p);
    if (!p) return NULL;
    g.scratch_verts = p;
    g.scratch_cap = cap;
    return p;
}

static sw_tex *sw_find_or_alloc_tex(uint32_t addr, int create) {
    for (size_t i = 0; i < g.sw_tex_count; ++i) {
        if (g.sw_texs[i].used && g.sw_texs[i].addr == addr)
            return &g.sw_texs[i];
    }
    if (!create) return NULL;
    for (size_t i = 0; i < g.sw_tex_count; ++i) {
        if (!g.sw_texs[i].used) return &g.sw_texs[i];
    }
    if (g.sw_tex_count == g.sw_tex_cap) {
        size_t ncap = g.sw_tex_cap ? g.sw_tex_cap * 2u : 256u;
        if (ncap > GLIDE_SW_TEX_BUCKETS) ncap = GLIDE_SW_TEX_BUCKETS;
        if (g.sw_tex_count >= ncap) {
            return &g.sw_texs[addr % g.sw_tex_count];
        }
        sw_tex *p = realloc(g.sw_texs, ncap * sizeof *p);
        if (!p) return NULL;
        memset(p + g.sw_tex_cap, 0, (ncap - g.sw_tex_cap) * sizeof *p);
        g.sw_texs = p;
        g.sw_tex_cap = ncap;
    }
    sw_tex *slot = &g.sw_texs[g.sw_tex_count++];
    memset(slot, 0, sizeof *slot);
    slot->used = 1;
    slot->addr = addr;
    return slot;
}

static uint32_t current_blend_mode(void) {
    if (g.blend_rgb_sf == GR_BLEND_ONE && g.blend_rgb_df == GR_BLEND_ONE)
        return D2R_GLIDE_BLEND_ADD;
    if (g.blend_rgb_sf == GR_BLEND_ZERO && g.blend_rgb_df == GR_BLEND_SRC_COLOR)
        return D2R_GLIDE_BLEND_MUL;
    if (g.blend_rgb_sf == GR_BLEND_SRC_ALPHA && g.blend_rgb_df == GR_BLEND_ONE_MINUS_SRC_ALPHA)
        return D2R_GLIDE_BLEND_ALPHA;
    return D2R_GLIDE_BLEND_OPAQUE;
}

static uint32_t current_draw_flags(void) {
    uint32_t flags = 0u;
    int textured = (g.cc_fn == GR_COMBINE_FUNCTION_SCALE_OTHER &&
                    g.cc_oth == GR_COMBINE_OTHER_TEXTURE);
    if (textured && g.tex_w > 0 && g.tex_h > 0) {
        flags |= D2R_GLIDE_FLAG_TEXTURED;
        if (g.tex_fmt == D2R_GLIDE_FMT_RGB565) flags |= D2R_GLIDE_FLAG_RGB565;
        if (g.tex_bilinear) flags |= D2R_GLIDE_FLAG_BILINEAR;
        if (g.chromakey_on && g.tex_fmt != D2R_GLIDE_FMT_RGB565)
            flags |= D2R_GLIDE_FLAG_CHROMAKEY;
    }
    return flags;
}

static uint32_t sw_rgb565_to_rgba(uint16_t p) {
    uint8_t r = (uint8_t)(((p >> 11) & 31u) * 255u / 31u);
    uint8_t g8 = (uint8_t)(((p >> 5) & 63u) * 255u / 63u);
    uint8_t b = (uint8_t)((p & 31u) * 255u / 31u);
    return pack_rgba(r, g8, b, 255u);
}

static void sw_blend_pixel(uint32_t *dst, uint32_t src, uint32_t blend) {
    uint32_t sr = src & 0xffu, sg = (src >> 8) & 0xffu, sb = (src >> 16) & 0xffu, sa = (src >> 24) & 0xffu;
    uint32_t d = *dst;
    uint32_t dr = d & 0xffu, dg = (d >> 8) & 0xffu, db = (d >> 16) & 0xffu;
    uint32_t rr, rg, rb;
    switch (blend) {
    case D2R_GLIDE_BLEND_ADD:
        rr = dr + sr; if (rr > 255u) rr = 255u;
        rg = dg + sg; if (rg > 255u) rg = 255u;
        rb = db + sb; if (rb > 255u) rb = 255u;
        *dst = pack_rgba((uint8_t)rr, (uint8_t)rg, (uint8_t)rb, 255u);
        break;
    case D2R_GLIDE_BLEND_MUL:
        rr = (dr * sr) / 255u;
        rg = (dg * sg) / 255u;
        rb = (db * sb) / 255u;
        *dst = pack_rgba((uint8_t)rr, (uint8_t)rg, (uint8_t)rb, 255u);
        break;
    case D2R_GLIDE_BLEND_ALPHA: {
        uint32_t ia = 255u - sa;
        rr = (sr * sa + dr * ia) / 255u;
        rg = (sg * sa + dg * ia) / 255u;
        rb = (sb * sa + db * ia) / 255u;
        *dst = pack_rgba((uint8_t)rr, (uint8_t)rg, (uint8_t)rb, 255u);
        break;
    }
    case D2R_GLIDE_BLEND_OPAQUE:
    default:
        *dst = pack_rgba((uint8_t)sr, (uint8_t)sg, (uint8_t)sb, 255u);
        break;
    }
}

static void sw_clear(float r, float g8, float b) {
    if (!g.fb_rgba || !g.fb_w || !g.fb_h) return;
    uint8_t rb = (uint8_t)(r <= 0.0f ? 0 : r >= 1.0f ? 255 : (int)(r * 255.0f));
    uint8_t gb = (uint8_t)(g8 <= 0.0f ? 0 : g8 >= 1.0f ? 255 : (int)(g8 * 255.0f));
    uint8_t bb = (uint8_t)(b <= 0.0f ? 0 : b >= 1.0f ? 255 : (int)(b * 255.0f));
    uint32_t c = pack_rgba(rb, gb, bb, 255u);
    size_t n = (size_t)g.fb_w * g.fb_h;
    for (size_t i = 0; i < n; ++i) g.fb_rgba[i] = c;
}

static float edge_fn(float ax, float ay, float bx, float by, float cx, float cy) {
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

static void sw_draw_tris(uint32_t tex_addr, uint32_t flags, uint32_t blend,
                         const d2r_glide_vertex *verts, uint32_t nverts) {
    if (!g.fb_rgba || !g.fb_w || !g.fb_h || nverts < 3u) return;
    const sw_tex *tex = (flags & D2R_GLIDE_FLAG_TEXTURED) ? sw_find_or_alloc_tex(tex_addr, 0) : NULL;
    if ((flags & D2R_GLIDE_FLAG_TEXTURED) && (!tex || !tex->pixels || !tex->w || !tex->h))
        return;

    int cx0 = (int)g.clip_x0, cy0 = (int)g.clip_y0;
    int cx1 = (int)g.clip_x1, cy1 = (int)g.clip_y1;
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 > (int)g.fb_w) cx1 = (int)g.fb_w;
    if (cy1 > (int)g.fb_h) cy1 = (int)g.fb_h;

    for (uint32_t i = 0; i + 2u < nverts; i += 3u) {
        const d2r_glide_vertex *v0 = &verts[i];
        const d2r_glide_vertex *v1 = &verts[i + 1u];
        const d2r_glide_vertex *v2 = &verts[i + 2u];
        float area = edge_fn(v0->x, v0->y, v1->x, v1->y, v2->x, v2->y);
        if (fabsf(area) < 1e-4f) continue;
        float inv_area = 1.0f / area;

        float minx_f = v0->x < v1->x ? (v0->x < v2->x ? v0->x : v2->x) : (v1->x < v2->x ? v1->x : v2->x);
        float maxx_f = v0->x > v1->x ? (v0->x > v2->x ? v0->x : v2->x) : (v1->x > v2->x ? v1->x : v2->x);
        float miny_f = v0->y < v1->y ? (v0->y < v2->y ? v0->y : v2->y) : (v1->y < v2->y ? v1->y : v2->y);
        float maxy_f = v0->y > v1->y ? (v0->y > v2->y ? v0->y : v2->y) : (v1->y > v2->y ? v1->y : v2->y);

        int x0 = (int)floorf(minx_f), x1 = (int)ceilf(maxx_f);
        int y0 = (int)floorf(miny_f), y1 = (int)ceilf(maxy_f);
        if (x0 < cx0) x0 = cx0;
        if (y0 < cy0) y0 = cy0;
        if (x1 > cx1) x1 = cx1;
        if (y1 > cy1) y1 = cy1;
        if (x0 >= x1 || y0 >= y1) continue;

        float r0 = (float)(v0->color & 0xffu), g0 = (float)((v0->color >> 8) & 0xffu);
        float b0 = (float)((v0->color >> 16) & 0xffu), a0 = (float)((v0->color >> 24) & 0xffu);
        float r1 = (float)(v1->color & 0xffu), g1 = (float)((v1->color >> 8) & 0xffu);
        float b1 = (float)((v1->color >> 16) & 0xffu), a1 = (float)((v1->color >> 24) & 0xffu);
        float r2 = (float)(v2->color & 0xffu), g2 = (float)((v2->color >> 8) & 0xffu);
        float b2 = (float)((v2->color >> 16) & 0xffu), a2 = (float)((v2->color >> 24) & 0xffu);

        for (int y = y0; y < y1; ++y) {
            float py = (float)y + 0.5f;
            uint32_t *row = g.fb_rgba + (size_t)y * g.fb_w;
            for (int x = x0; x < x1; ++x) {
                float px = (float)x + 0.5f;
                float w0 = edge_fn(v1->x, v1->y, v2->x, v2->y, px, py) * inv_area;
                float w1 = edge_fn(v2->x, v2->y, v0->x, v0->y, px, py) * inv_area;
                float w2 = 1.0f - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;

                uint32_t vr = (uint32_t)(r0 * w0 + r1 * w1 + r2 * w2 + 0.5f);
                uint32_t vg = (uint32_t)(g0 * w0 + g1 * w1 + g2 * w2 + 0.5f);
                uint32_t vb = (uint32_t)(b0 * w0 + b1 * w1 + b2 * w2 + 0.5f);
                uint32_t va = (uint32_t)(a0 * w0 + a1 * w1 + a2 * w2 + 0.5f);
                if (vr > 255u) vr = 255u;
                if (vg > 255u) vg = 255u;
                if (vb > 255u) vb = 255u;
                if (va > 255u) va = 255u;

                uint32_t src_col;
                if (tex) {
                    float u = v0->u * w0 + v1->u * w1 + v2->u * w2;
                    float v = v0->v * w0 + v1->v * w1 + v2->v * w2;
                    int tx = (int)(u * (float)tex->w);
                    int ty = (int)(v * (float)tex->h);
                    if (tx < 0) tx = 0; else if (tx >= (int)tex->w) tx = (int)tex->w - 1;
                    if (ty < 0) ty = 0; else if (ty >= (int)tex->h) ty = (int)tex->h - 1;
                    uint32_t tc;
                    if (flags & D2R_GLIDE_FLAG_RGB565) {
                        uint16_t p565 = ((const uint16_t *)tex->pixels)[(size_t)ty * tex->w + (size_t)tx];
                        tc = sw_rgb565_to_rgba(p565);
                    } else {
                        uint8_t idx = tex->pixels[(size_t)ty * tex->w + (size_t)tx];
                        if ((flags & D2R_GLIDE_FLAG_CHROMAKEY) && idx == 0u)
                            continue;
                        tc = g.pal_rgba[idx];
                    }
                    uint32_t tr = ((tc & 0xffu) * vr) / 255u;
                    uint32_t tg = (((tc >> 8) & 0xffu) * vg) / 255u;
                    uint32_t tb = (((tc >> 16) & 0xffu) * vb) / 255u;
                    src_col = pack_rgba((uint8_t)tr, (uint8_t)tg, (uint8_t)tb, (uint8_t)va);
                } else {
                    src_col = pack_rgba((uint8_t)vr, (uint8_t)vg, (uint8_t)vb, (uint8_t)va);
                }
                sw_blend_pixel(&row[x], src_col, blend);
            }
        }
    }
}

static uint32_t vert_span(void) {
    uint32_t m = (uint32_t)g.off_xy + 8u;
    if (g.has_pargb && (uint32_t)g.off_pargb + 4u > m) m = (uint32_t)g.off_pargb + 4u;
    if (g.has_q0    && (uint32_t)g.off_q0    + 4u > m) m = (uint32_t)g.off_q0    + 4u;
    if (g.has_st0   && (uint32_t)g.off_st0   + 8u > m) m = (uint32_t)g.off_st0   + 8u;
    return m;
}

static d2r_glide_vertex read_guest_vertex(d2r_memory *mem, uint32_t addr, uint32_t pc) {
    d2r_glide_vertex out;
    memset(&out, 0, sizeof out);
    out.q = 1.0f;

    uint32_t ux = d2r_load32(mem, addr + (uint32_t)g.off_xy, pc);
    uint32_t uy = d2r_load32(mem, addr + (uint32_t)g.off_xy + 4u, pc);
    memcpy(&out.x, &ux, 4);
    memcpy(&out.y, &uy, 4);

    if (g.has_q0) {
        uint32_t uq = d2r_load32(mem, addr + (uint32_t)g.off_q0, pc);
        float q = 1.0f;
        memcpy(&q, &uq, 4);
        if (isfinite(q) && q > 1e-5f) out.q = q;
    }

    if (g.has_st0) {
        uint32_t us = d2r_load32(mem, addr + (uint32_t)g.off_st0, pc);
        uint32_t ut = d2r_load32(mem, addr + (uint32_t)g.off_st0 + 4u, pc);
        float s = 0.0f, t = 0.0f;
        memcpy(&s, &us, 4);
        memcpy(&t, &ut, 4);
        float inv_s = g.tex_s_scale > 0.0f ? (1.0f / g.tex_s_scale) : (1.0f / 256.0f);
        float inv_t = g.tex_t_scale > 0.0f ? (1.0f / g.tex_t_scale) : (1.0f / 256.0f);
        out.u = s * inv_s;
        out.v = t * inv_t;
    }

    uint8_t ir = 255u, ig = 255u, ib = 255u, ia = 255u;
    if (g.has_pargb) {
        uint32_t pargb = d2r_load32(mem, addr + (uint32_t)g.off_pargb, pc);
        ia = (uint8_t)((pargb >> 24) & 0xffu);
        ir = (uint8_t)((pargb >> 16) & 0xffu);
        ig = (uint8_t)((pargb >> 8) & 0xffu);
        ib = (uint8_t)(pargb & 0xffu);
    }

    uint8_t cr = (uint8_t)((g.const_color >> 24) & 0xffu);
    uint8_t cg = (uint8_t)((g.const_color >> 16) & 0xffu);
    uint8_t cb = (uint8_t)((g.const_color >> 8) & 0xffu);
    uint8_t ca = (uint8_t)(g.const_color & 0xffu);

    uint8_t rr = ir, rg = ig, rb = ib, ra = ia;
    if (g.cc_fn == GR_COMBINE_FUNCTION_LOCAL && g.cc_loc == GR_COMBINE_LOCAL_CONSTANT) {
        rr = cr; rg = cg; rb = cb;
    } else if (g.cc_fn == GR_COMBINE_FUNCTION_ZERO) {
        rr = 0; rg = 0; rb = 0;
    } else if (g.cc_fn == GR_COMBINE_FUNCTION_SCALE_OTHER && g.cc_loc == GR_COMBINE_LOCAL_CONSTANT) {
        rr = cr; rg = cg; rb = cb;
    }

    if (g.ac_fn == GR_COMBINE_FUNCTION_ZERO) {
        ra = 255u;
    } else if (g.ac_loc == GR_COMBINE_LOCAL_CONSTANT) {
        ra = ca;
    }
    out.color = pack_rgba(rr, rg, rb, ra);
    return out;
}

static void emit_prim_verts(const d2r_glide_vertex *raw, uint32_t nraw, uint32_t mode) {
    if (!g.win_open || !raw || nraw == 0u) return;
    uint32_t need = 0u;
    switch (mode) {
    case GR_PRIM_TRIANGLES:      need = (nraw / 3u) * 3u; break;
    case GR_PRIM_TRIANGLE_STRIP:
    case GR_PRIM_TRIANGLE_FAN:
    case GR_PRIM_POLYGON:        need = nraw >= 3u ? (nraw - 2u) * 3u : 0u; break;
    case GR_PRIM_LINES:          need = (nraw / 2u) * 6u; break;
    case GR_PRIM_LINE_STRIP:     need = nraw >= 2u ? (nraw - 1u) * 6u : 0u; break;
    case GR_PRIM_POINTS:         need = nraw * 6u; break;
    default:                     return;
    }
    if (!need) return;
    d2r_glide_vertex *out = ensure_scratch(need);
    if (!out) return;

    uint32_t k = 0u;
    if (mode == GR_PRIM_TRIANGLES) {
        for (uint32_t i = 0; i + 2u < nraw; i += 3u) {
            out[k++] = raw[i]; out[k++] = raw[i + 1u]; out[k++] = raw[i + 2u];
        }
    } else if (mode == GR_PRIM_TRIANGLE_STRIP) {
        for (uint32_t i = 0; i + 2u < nraw; ++i) {
            if ((i & 1u) == 0u) {
                out[k++] = raw[i]; out[k++] = raw[i + 1u]; out[k++] = raw[i + 2u];
            } else {
                out[k++] = raw[i + 1u]; out[k++] = raw[i]; out[k++] = raw[i + 2u];
            }
        }
    } else if (mode == GR_PRIM_TRIANGLE_FAN || mode == GR_PRIM_POLYGON) {
        for (uint32_t i = 1u; i + 1u < nraw; ++i) {
            out[k++] = raw[0]; out[k++] = raw[i]; out[k++] = raw[i + 1u];
        }
    } else if (mode == GR_PRIM_LINES || mode == GR_PRIM_LINE_STRIP) {
        uint32_t step = (mode == GR_PRIM_LINES) ? 2u : 1u;
        for (uint32_t i = 0; i + 1u < nraw; i += step) {
            d2r_glide_vertex a = raw[i], b = raw[i + 1u];
            float dx = b.x - a.x, dy = b.y - a.y;
            float len = hypotf(dx, dy);
            float nx = len > 1e-4f ? (-dy / len) * 0.5f : 0.5f;
            float ny = len > 1e-4f ? ( dx / len) * 0.5f : 0.5f;
            d2r_glide_vertex p0 = a, p1 = a, p2 = b, p3 = b;
            p0.x = a.x - nx; p0.y = a.y - ny;
            p1.x = a.x + nx; p1.y = a.y + ny;
            p2.x = b.x + nx; p2.y = b.y + ny;
            p3.x = b.x - nx; p3.y = b.y - ny;
            out[k++] = p0; out[k++] = p1; out[k++] = p2;
            out[k++] = p0; out[k++] = p2; out[k++] = p3;
        }
    } else if (mode == GR_PRIM_POINTS) {
        for (uint32_t i = 0; i < nraw; ++i) {
            d2r_glide_vertex p0 = raw[i], p1 = raw[i], p2 = raw[i], p3 = raw[i];
            p0.x -= 0.5f; p0.y -= 0.5f;
            p1.x += 0.5f; p1.y -= 0.5f;
            p2.x += 0.5f; p2.y += 0.5f;
            p3.x -= 0.5f; p3.y += 0.5f;
            out[k++] = p0; out[k++] = p1; out[k++] = p2;
            out[k++] = p0; out[k++] = p2; out[k++] = p3;
        }
    }
    if (!k) return;

    uint32_t flags = current_draw_flags();
    uint32_t blend = current_blend_mode();
    if (g.has_backend && g.backend.draw_tris) {
        g.backend.draw_tris(g.backend.ctx, g.tex_addr, flags, blend, out, k);
    } else if (g.sw_vb) {
        sw_draw_tris(g.tex_addr, flags, blend, out, k);
    }
}

/* ---- guest stdcall dispatch glue ---------------------------------------- */

static void glide_ret(d2r_cpu *c, uint32_t stack_dwords, uint32_t eax, uint32_t pc) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t ra = d2r_load32(c->mem, esp, pc);
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, ra);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + 4u * stack_dwords);
}

static uint32_t glide_arg(d2r_cpu *c, uint32_t i, uint32_t pc) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    return d2r_load32(c->mem, esp + 4u + 4u * i, pc);
}

/* ---- Glide3 entry implementations --------------------------------------- */

static void fn_guGammaCorrectionRGB(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 0u * D2R_GLIDE_STRIDE;
    uint32_t args[3] = {
        glide_arg(c, 0, pc),
        glide_arg(c, 1, pc),
        glide_arg(c, 2, pc)
    };
    float ch_g[3] = {1.0f, 1.0f, 1.0f};
    for (int ch = 0; ch < 3; ++ch) {
        float v = 1.0f;
        memcpy(&v, &args[ch], 4);
        if (!isfinite(v) || v < 0.35f) v = 0.35f;
        if (v > 3.00f) v = 3.00f;
        ch_g[ch] = v;
    }
    for (int ch = 0; ch < 3; ++ch) {
        float inv_g = 1.0f / ch_g[ch];
        for (uint32_t i = 0; i < 256u; ++i) {
            if (i == 0u) {
                g.gamma_lut[i * 4u + (uint32_t)ch] = 0u;
            } else if (i == 255u) {
                g.gamma_lut[i * 4u + (uint32_t)ch] = 255u;
            } else {
                long q = lrintf(255.0f * powf((float)i / 255.0f, inv_g));
                if (q < 0) q = 0;
                if (q > 255) q = 255;
                g.gamma_lut[i * 4u + (uint32_t)ch] = (uint8_t)q;
            }
            g.gamma_lut[i * 4u + 3u] = 255u;
        }
    }
    gamma_lut_refresh_flag();
    float expv = 1.0f / ch_g[1];
    if (expv < 0.35f) expv = 0.35f;
    if (expv > 2.50f) expv = 2.50f;
    g.gamma_exp = expv;
    gamma_lut_push();
    glide_ret(c, 3, 0, pc);
}

static void fn_grDrawPoint(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 1u * D2R_GLIDE_STRIDE;
    uint32_t va = glide_arg(c, 0, pc);
    uint32_t vs = vert_span();
    if (va && d2r_mem_is_mapped(c->mem, va, vs)) {
        d2r_glide_vertex v = read_guest_vertex(c->mem, va, pc);
        emit_prim_verts(&v, 1u, GR_PRIM_POINTS);
    }
    glide_ret(c, 1, 0, pc);
}

static void fn_grDrawLine(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 2u * D2R_GLIDE_STRIDE;
    uint32_t va1 = glide_arg(c, 0, pc);
    uint32_t va2 = glide_arg(c, 1, pc);
    uint32_t vs = vert_span();
    if (va1 && va2 && d2r_mem_is_mapped(c->mem, va1, vs) &&
        d2r_mem_is_mapped(c->mem, va2, vs)) {
        d2r_glide_vertex v[2];
        v[0] = read_guest_vertex(c->mem, va1, pc);
        v[1] = read_guest_vertex(c->mem, va2, pc);
        emit_prim_verts(v, 2u, GR_PRIM_LINES);
    }
    glide_ret(c, 2, 0, pc);
}

static void fn_grDrawTriangle(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 3u * D2R_GLIDE_STRIDE;
    uint32_t va1 = glide_arg(c, 0, pc);
    uint32_t va2 = glide_arg(c, 1, pc);
    uint32_t va3 = glide_arg(c, 2, pc);
    uint32_t vs = vert_span();
    if (va1 && va2 && va3 &&
        d2r_mem_is_mapped(c->mem, va1, vs) &&
        d2r_mem_is_mapped(c->mem, va2, vs) &&
        d2r_mem_is_mapped(c->mem, va3, vs)) {
        d2r_glide_vertex v[3];
        v[0] = read_guest_vertex(c->mem, va1, pc);
        v[1] = read_guest_vertex(c->mem, va2, pc);
        v[2] = read_guest_vertex(c->mem, va3, pc);
        emit_prim_verts(v, 3u, GR_PRIM_TRIANGLES);
    }
    glide_ret(c, 3, 0, pc);
}

static void fn_grVertexLayout(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 4u * D2R_GLIDE_STRIDE;
    uint32_t param = glide_arg(c, 0, pc);
    int32_t off = (int32_t)glide_arg(c, 1, pc);
    uint32_t mode = glide_arg(c, 2, pc);
    int en = mode != 0u;
    switch (param) {
    case GR_PARAM_XY:    g.off_xy = off; g.has_xy = en; break;
    case GR_PARAM_PARGB: g.off_pargb = off; g.has_pargb = en; break;
    case GR_PARAM_Q0:    g.off_q0 = off; g.has_q0 = en; break;
    case GR_PARAM_ST0:   g.off_st0 = off; g.has_st0 = en; break;
    case GR_PARAM_A:     g.off_a = off; break;
    case GR_PARAM_RGB:   g.off_rgb = off; break;
    default: break;
    }
    glide_ret(c, 3, 0, pc);
}

static void fn_grDrawVertexArray(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 5u * D2R_GLIDE_STRIDE;
    uint32_t mode = glide_arg(c, 0, pc);
    uint32_t count = glide_arg(c, 1, pc);
    uint32_t ptrs_va = glide_arg(c, 2, pc);
    uint32_t vs = vert_span();
    if (count > 0u && count <= 4096u && ptrs_va &&
        d2r_mem_is_mapped(c->mem, ptrs_va, count * 4u)) {
        d2r_glide_vertex stack_buf[64];
        d2r_glide_vertex *raw = (count <= 64u) ? stack_buf
            : (d2r_glide_vertex *)malloc((size_t)count * sizeof *raw);
        if (raw) {
            int ok = 1;
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t vva = d2r_load32(c->mem, ptrs_va + i * 4u, pc);
                if (!vva || !d2r_mem_is_mapped(c->mem, vva, vs)) { ok = 0; break; }
                raw[i] = read_guest_vertex(c->mem, vva, pc);
            }
            if (ok) emit_prim_verts(raw, count, mode);
            if (raw != stack_buf) free(raw);
        }
    }
    glide_ret(c, 3, 0, pc);
}

static void fn_grDrawVertexArrayContiguous(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 6u * D2R_GLIDE_STRIDE;
    uint32_t mode = glide_arg(c, 0, pc);
    uint32_t count = glide_arg(c, 1, pc);
    uint32_t pts_va = glide_arg(c, 2, pc);
    uint32_t stride = glide_arg(c, 3, pc);
    uint32_t vs = vert_span();
    if (stride < 8u) stride = 28u;
    if (count > 0u && count <= 4096u && pts_va &&
        d2r_mem_is_mapped(c->mem, pts_va, (count - 1u) * stride + vs)) {
        d2r_glide_vertex stack_buf[64];
        d2r_glide_vertex *raw = (count <= 64u) ? stack_buf
            : (d2r_glide_vertex *)malloc((size_t)count * sizeof *raw);
        if (raw) {
            for (uint32_t i = 0; i < count; ++i)
                raw[i] = read_guest_vertex(c->mem, pts_va + i * stride, pc);
            emit_prim_verts(raw, count, mode);
            if (raw != stack_buf) free(raw);
        }
    }
    glide_ret(c, 4, 0, pc);
}

static void fn_grBufferClear(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 7u * D2R_GLIDE_STRIDE;
    uint32_t col = glide_arg(c, 0, pc);
    float r = (float)((col >> 24) & 0xffu) / 255.0f;
    float g8 = (float)((col >> 16) & 0xffu) / 255.0f;
    float b = (float)((col >> 8) & 0xffu) / 255.0f;
    lfb_clear_staging();
    if (g.has_backend && g.backend.clear) {
        g.backend.clear(g.backend.ctx, r, g8, b, 1.0f);
    } else if (g.sw_vb) {
        sw_clear(r, g8, b);
    }
    glide_ret(c, 3, 0, pc);
}

static void fn_grBufferSwap(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 8u * D2R_GLIDE_STRIDE;
    if (g.win_open) {
        if (g.has_backend && g.backend.swap) {
            g.backend.swap(g.backend.ctx);
        } else if (g.sw_vb && g.fb_rgba && g.fb_w && g.fb_h) {
            sw_present_fb();
        }
        if (g.frame_cb) g.frame_cb(g.frame_cb_user, g.fb_w, g.fb_h);
    }
    glide_ret(c, 1, 0, pc);
}

static void fn_grFinish(d2r_cpu *c) {
    glide_ret(c, 0, 0, D2R_GLIDE_REGION + 9u * D2R_GLIDE_STRIDE);
}

static void fn_grSstWinOpen(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 10u * D2R_GLIDE_STRIDE;
    uint32_t res = glide_arg(c, 1, pc);
    uint32_t fmt = glide_arg(c, 3, pc);
    uint32_t org = glide_arg(c, 4, pc);
    uint32_t w = 800u, h = 600u;
    res_to_dims(res, &w, &h);
    g.fb_w = w;
    g.fb_h = h;
    g.color_format = fmt;
    g.origin = org;
    g.clip_x0 = 0u; g.clip_y0 = 0u; g.clip_x1 = w; g.clip_y1 = h;
    g.win_open = 1;
    lfb_clear_staging();

    if (!g.logged_open || g.sw_w != w || g.sw_h != h) {
        g.logged_open = 1;
        fprintf(stderr, "d2r-glide3x: grSstWinOpen %ux%u (backend=%s)\n",
                w, h, g.has_backend ? "metal" : (g.sw_vb ? "software" : "null"));
    }

    int ok = 1;
    if (g.has_backend && g.backend.open_window) {
        ok = g.backend.open_window(g.backend.ctx, w, h);
    } else if (g.sw_vb) {
        size_t px = (size_t)w * h;
        if (px > g.fb_cap_px) {
            uint32_t *buf = realloc(g.fb_rgba, px * sizeof *buf);
            uint32_t *obuf = realloc(g.fb_out_rgba, px * sizeof *obuf);
            if (!buf || !obuf) {
                if (buf) g.fb_rgba = buf;
                if (obuf) g.fb_out_rgba = obuf;
                ok = 0;
            } else {
                g.fb_rgba = buf;
                g.fb_out_rgba = obuf;
                g.fb_cap_px = px;
            }
        }
        if (g.fb_rgba) memset(g.fb_rgba, 0, px * sizeof *g.fb_rgba);
        if (g.fb_out_rgba) memset(g.fb_out_rgba, 0, px * sizeof *g.fb_out_rgba);
    }
    if (ok && g.gamma_lut_non_identity) gamma_lut_push();
    glide_ret(c, 7, ok ? 1u : 0u, pc);
}

static void fn_grSstWinClose(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 11u * D2R_GLIDE_STRIDE;
    if (g.win_open) {
        g.win_open = 0;
        if (g.has_backend && g.backend.close_window)
            g.backend.close_window(g.backend.ctx);
    }
    glide_ret(c, 1, 1u, pc);
}

static void fn_grSstSelect(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 12u * D2R_GLIDE_STRIDE);
}

static void fn_grAlphaBlendFunction(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 13u * D2R_GLIDE_STRIDE;
    g.blend_rgb_sf = glide_arg(c, 0, pc);
    g.blend_rgb_df = glide_arg(c, 1, pc);
    glide_ret(c, 4, 0, pc);
}

static void fn_grAlphaCombine(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 14u * D2R_GLIDE_STRIDE;
    g.ac_fn  = glide_arg(c, 0, pc);
    g.ac_fac = glide_arg(c, 1, pc);
    g.ac_loc = glide_arg(c, 2, pc);
    g.ac_oth = glide_arg(c, 3, pc);
    g.ac_inv = glide_arg(c, 4, pc);
    glide_ret(c, 5, 0, pc);
}

static void fn_grChromakeyMode(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 15u * D2R_GLIDE_STRIDE;
    g.chromakey_on = glide_arg(c, 0, pc) != 0u;
    glide_ret(c, 1, 0, pc);
}

static void fn_grChromakeyValue(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 16u * D2R_GLIDE_STRIDE;
    g.chromakey_val = glide_arg(c, 0, pc);
    glide_ret(c, 1, 0, pc);
}

static void fn_grClipWindow(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 17u * D2R_GLIDE_STRIDE;
    g.clip_x0 = glide_arg(c, 0, pc);
    g.clip_y0 = glide_arg(c, 1, pc);
    g.clip_x1 = glide_arg(c, 2, pc);
    g.clip_y1 = glide_arg(c, 3, pc);
    glide_ret(c, 4, 0, pc);
}

static void fn_grColorCombine(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 18u * D2R_GLIDE_STRIDE;
    g.cc_fn  = glide_arg(c, 0, pc);
    g.cc_fac = glide_arg(c, 1, pc);
    g.cc_loc = glide_arg(c, 2, pc);
    g.cc_oth = glide_arg(c, 3, pc);
    g.cc_inv = glide_arg(c, 4, pc);
    glide_ret(c, 5, 0, pc);
}

static void fn_grColorMask(d2r_cpu *c) {
    glide_ret(c, 2, 0, D2R_GLIDE_REGION + 19u * D2R_GLIDE_STRIDE);
}

static void fn_grConstantColorValue(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 20u * D2R_GLIDE_STRIDE;
    g.const_color = glide_arg(c, 0, pc);
    glide_ret(c, 1, 0, pc);
}

static void fn_grDepthBufferFunction(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 21u * D2R_GLIDE_STRIDE);
}

static void fn_grDepthBufferMode(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 22u * D2R_GLIDE_STRIDE);
}

static void fn_grDepthMask(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 23u * D2R_GLIDE_STRIDE);
}

static void fn_grDitherMode(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 24u * D2R_GLIDE_STRIDE);
}

static void fn_grLoadGammaTable(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 25u * D2R_GLIDE_STRIDE;
    uint32_t n = glide_arg(c, 0, pc);
    uint32_t red_va = glide_arg(c, 1, pc);
    uint32_t green_va = glide_arg(c, 2, pc);
    uint32_t blue_va = glide_arg(c, 3, pc);
    if (n >= 16u && n <= 1024u && red_va && green_va && blue_va &&
        d2r_mem_is_mapped(c->mem, red_va, n * 4u) &&
        d2r_mem_is_mapped(c->mem, green_va, n * 4u) &&
        d2r_mem_is_mapped(c->mem, blue_va, n * 4u)) {
        const uint32_t vas[3] = {red_va, green_va, blue_va};
        for (uint32_t i = 0; i < 256u; ++i) {
            uint32_t idx = (i * (n - 1u) + 127u) / 255u;
            if (idx >= n) idx = n - 1u;
            for (uint32_t ch = 0; ch < 3u; ++ch) {
                uint32_t v = d2r_load32(c->mem, vas[ch] + idx * 4u, pc);
                if (v > 255u) v = 255u;
                g.gamma_lut[i * 4u + ch] = (uint8_t)v;
            }
            g.gamma_lut[i * 4u + 3u] = 255u;
        }
        gamma_lut_refresh_flag();
        uint32_t mid = g.gamma_lut[128u * 4u + 1u];
        if (mid > 0u && mid < 255u) {
            float expv = logf((float)mid / 255.0f) / logf(0.5f);
            if (expv < 0.35f) expv = 0.35f;
            if (expv > 2.50f) expv = 2.50f;
            g.gamma_exp = expv;
        } else {
            g.gamma_exp = 1.0f;
        }
        gamma_lut_push();
    }
    glide_ret(c, 4, 0, pc);
}

static void fn_grGet(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 26u * D2R_GLIDE_STRIDE;
    uint32_t pname = glide_arg(c, 0, pc);
    uint32_t plength = glide_arg(c, 1, pc);
    uint32_t params_va = glide_arg(c, 2, pc);
    uint32_t val = 0u;
    int valid = 1;
    switch (pname) {
    case 0x05u: val = 256u; break;                 /* GR_GAMMA_TABLE_ENTRIES */
    case 0x0au: val = 256u; break;                 /* GR_MAX_TEXTURE_SIZE */
    case 0x0bu: val = 3u;   break;                 /* GR_MAX_TEXTURE_ASPECT_RATIO */
    case 0x0eu: val = 1u;   break;                 /* GR_MEMORY_UMA */
    case 0x0fu: val = 1u;   break;                 /* GR_NUM_BOARDS */
    case 0x11u: val = 2u;   break;                 /* GR_NUM_FB */
    case 0x13u: val = 1u;   break;                 /* GR_NUM_TMU */
    case 0x24u: val = 8u;   break;                 /* GR_TEXTURE_ALIGN */
    case 0x25u: val = GLIDE_MAX_TMU_MEM; break;    /* GR_TEXTURE_UMA_SIZE */
    case 0x2au: val = 8u;   break;                 /* GR_BITS_GAMMA */
    default:    valid = 0;  break;
    }
    uint32_t written = 0u;
    if (valid && params_va && plength >= 4u && d2r_mem_is_mapped(c->mem, params_va, 4u)) {
        d2r_store32(c->mem, params_va, val, pc);
        written = 4u;
    }
    glide_ret(c, 3, written, pc);
}

static void fn_grGetString(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 27u * D2R_GLIDE_STRIDE;
    uint32_t pname = glide_arg(c, 0, pc);
    if (!g.strings_mapped && g.mem) {
        if (d2r_mem_map(g.mem, D2R_GLIDE_STRING_VA, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0) {
            void *p = d2r_mem_host_ptr(g.mem, D2R_GLIDE_STRING_VA, 256u);
            if (p) {
                memset(p, 0, 256u);
                strcpy((char *)p + 0,   "3Dfx Interactive");
                strcpy((char *)p + 32,  "Voodoo3 (Metal)");
                strcpy((char *)p + 64,  "3.0");
                g.strings_mapped = 1;
            }
        }
    }
    uint32_t ret = 0u;
    if (g.strings_mapped) {
        if (pname == 0x03u)      ret = D2R_GLIDE_STRING_VA + 64u; /* VERSION */
        else if (pname == 0x04u) ret = D2R_GLIDE_STRING_VA + 0u;  /* VENDOR */
        else                     ret = D2R_GLIDE_STRING_VA + 32u; /* RENDERER/HARDWARE */
    }
    glide_ret(c, 1, ret, pc);
}

static void fn_grGetProcAddress(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 28u * D2R_GLIDE_STRIDE;
    uint32_t str_va = glide_arg(c, 0, pc);
    uint32_t addr = 0u;
    if (str_va) {
        char buf[64];
        size_t i = 0;
        for (; i + 1u < sizeof buf; ++i) {
            if (!d2r_mem_is_mapped(c->mem, str_va + (uint32_t)i, 1u)) break;
            char ch = (char)d2r_load8(c->mem, str_va + (uint32_t)i, pc);
            buf[i] = ch;
            if (!ch) break;
        }
        buf[sizeof buf - 1u] = '\0';
        addr = d2r_glide3x_proc_address(buf, 0u, 0);
    }
    glide_ret(c, 1, addr, pc);
}

static void fn_grEnable(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 29u * D2R_GLIDE_STRIDE);
}

static void fn_grDisable(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 30u * D2R_GLIDE_STRIDE);
}

static void fn_grCoordinateSpace(d2r_cpu *c) {
    glide_ret(c, 1, 0, D2R_GLIDE_REGION + 31u * D2R_GLIDE_STRIDE);
}

static void fn_grTexTextureMemRequired(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 32u * D2R_GLIDE_STRIDE;
    uint32_t info_va = glide_arg(c, 1, pc);
    uint32_t sz = 0u;
    if (info_va && d2r_mem_is_mapped(c->mem, info_va, 20u)) {
        int32_t large_lod = (int32_t)d2r_load32(c->mem, info_va + 4u, pc);
        int32_t aspect = (int32_t)d2r_load32(c->mem, info_va + 8u, pc);
        uint32_t fmt = d2r_load32(c->mem, info_va + 12u, pc);
        uint32_t w = 0u, h = 0u;
        tex_info_dims(large_lod, aspect, &w, &h, NULL, NULL);
        sz = tex_byte_size(w, h, fmt);
    }
    glide_ret(c, 2, sz, pc);
}

static void fn_grTexMinAddress(d2r_cpu *c) {
    glide_ret(c, 1, GLIDE_TEX_MIN_ADDR, D2R_GLIDE_REGION + 33u * D2R_GLIDE_STRIDE);
}

static void fn_grTexMaxAddress(d2r_cpu *c) {
    glide_ret(c, 1, GLIDE_TEX_MAX_ADDR, D2R_GLIDE_REGION + 34u * D2R_GLIDE_STRIDE);
}

static void fn_grTexSource(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 35u * D2R_GLIDE_STRIDE;
    uint32_t addr = glide_arg(c, 1, pc);
    uint32_t info_va = glide_arg(c, 3, pc);
    g.tex_addr = addr;
    if (info_va && d2r_mem_is_mapped(c->mem, info_va, 20u)) {
        int32_t large_lod = (int32_t)d2r_load32(c->mem, info_va + 4u, pc);
        int32_t aspect = (int32_t)d2r_load32(c->mem, info_va + 8u, pc);
        uint32_t fmt = d2r_load32(c->mem, info_va + 12u, pc);
        tex_info_dims(large_lod, aspect, &g.tex_w, &g.tex_h, &g.tex_s_scale, &g.tex_t_scale);
        g.tex_fmt = fmt;
    }
    glide_ret(c, 4, 0, pc);
}

static void fn_grTexCombine(d2r_cpu *c) {
    glide_ret(c, 7, 0, D2R_GLIDE_REGION + 36u * D2R_GLIDE_STRIDE);
}

static void fn_grTexFilterMode(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 37u * D2R_GLIDE_STRIDE;
    uint32_t minf = glide_arg(c, 1, pc);
    uint32_t magf = glide_arg(c, 2, pc);
    g.tex_bilinear = (minf == GR_TEXFILTER_BILINEAR || magf == GR_TEXFILTER_BILINEAR);
    glide_ret(c, 3, 0, pc);
}

static void fn_grTexDownloadMipMap(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 38u * D2R_GLIDE_STRIDE;
    uint32_t addr = glide_arg(c, 1, pc);
    uint32_t info_va = glide_arg(c, 3, pc);
    if (info_va && d2r_mem_is_mapped(c->mem, info_va, 20u)) {
        int32_t large_lod = (int32_t)d2r_load32(c->mem, info_va + 4u, pc);
        int32_t aspect = (int32_t)d2r_load32(c->mem, info_va + 8u, pc);
        uint32_t fmt = d2r_load32(c->mem, info_va + 12u, pc);
        uint32_t data_va = d2r_load32(c->mem, info_va + 16u, pc);
        uint32_t w = 0u, h = 0u;
        tex_info_dims(large_lod, aspect, &w, &h, NULL, NULL);
        uint32_t bytes = tex_byte_size(w, h, fmt);
        const void *px = (data_va && bytes > 0u) ? d2r_mem_host_ptr(c->mem, data_va, bytes) : NULL;
        if (px) {
            if (g.has_backend && g.backend.upload_tex) {
                g.backend.upload_tex(g.backend.ctx, addr, w, h, fmt, px);
            } else if (g.sw_vb) {
                sw_tex *slot = sw_find_or_alloc_tex(addr, 1);
                if (slot) {
                    if (bytes > slot->cap) {
                        uint8_t *nb = realloc(slot->pixels, bytes);
                        if (nb) { slot->pixels = nb; slot->cap = bytes; }
                    }
                    if (slot->pixels && slot->cap >= bytes) {
                        memcpy(slot->pixels, px, bytes);
                        slot->used = 1;
                        slot->addr = addr;
                        slot->w = w;
                        slot->h = h;
                        slot->format = fmt;
                    }
                }
            }
        }
    }
    glide_ret(c, 4, 0, pc);
}

static void fn_grTexDownloadTable(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 39u * D2R_GLIDE_STRIDE;
    uint32_t type = glide_arg(c, 0, pc);
    uint32_t data_va = glide_arg(c, 1, pc);
    /* GR_TEXTABLE_PALETTE = 2: 256 dwords of 0xAARRGGBB */
    if (type == 2u && data_va && d2r_mem_is_mapped(c->mem, data_va, 256u * 4u)) {
        for (uint32_t i = 0; i < 256u; ++i) {
            uint32_t argb = d2r_load32(c->mem, data_va + i * 4u, pc);
            g.pal_argb[i] = argb;
            g.pal_rgba[i] = pack_rgba((uint8_t)((argb >> 16) & 0xffu),
                                      (uint8_t)((argb >> 8) & 0xffu),
                                      (uint8_t)(argb & 0xffu), 255u);
        }
        g.has_pal = 1;
        if (g.has_backend && g.backend.set_palette)
            g.backend.set_palette(g.backend.ctx, g.pal_argb);
    }
    glide_ret(c, 2, 0, pc);
}

static void fn_grTexMipMapMode(d2r_cpu *c) {
    glide_ret(c, 3, 0, D2R_GLIDE_REGION + 40u * D2R_GLIDE_STRIDE);
}

static void fn_grLfbLock(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 41u * D2R_GLIDE_STRIDE;
    uint32_t type = glide_arg(c, 0, pc);
    uint32_t buffer = glide_arg(c, 1, pc);
    uint32_t write_mode = glide_arg(c, 2, pc);
    uint32_t info_va = glide_arg(c, 5, pc);
    if (!g.lfb_mapped && g.mem) {
        if (d2r_mem_map(g.mem, D2R_GLIDE_LFB_VA, D2R_GLIDE_LFB_BYTES,
                        D2R_PROT_READ | D2R_PROT_WRITE) == 0)
            g.lfb_mapped = 1;
    }
    uint32_t ok = 0u;
    uint32_t w = g.fb_w ? g.fb_w : 640u, h = g.fb_h ? g.fb_h : 480u;
    uint32_t actual_mode = GR_LFBWRITEMODE_565;
    uint32_t bpp = 2u;
    if (type == GR_LFB_WRITE_ONLY &&
        (write_mode == GR_LFBWRITEMODE_888 || write_mode == GR_LFBWRITEMODE_8888)) {
        actual_mode = write_mode;
        bpp = 4u;
    }
    uint32_t stride_bytes = w * bpp;
    if (g.lfb_mapped && info_va && d2r_mem_is_mapped(c->mem, info_va, 20u) &&
        (size_t)stride_bytes * h <= D2R_GLIDE_LFB_BYTES) {
        uint8_t *lfb_u8 = (uint8_t *)d2r_mem_host_ptr(c->mem, D2R_GLIDE_LFB_VA,
                                                      stride_bytes * h);
        if (lfb_u8) {
            if (type == GR_LFB_READ_ONLY) {
                uint16_t *lfb = (uint16_t *)lfb_u8;
                int got = 0;
                if (g.has_backend && g.backend.read_rgb565)
                    got = g.backend.read_rgb565(g.backend.ctx, lfb, w, w, h);
                if (!got && g.fb_rgba && g.fb_w == w && g.fb_h == h) {
                    for (size_t i = 0, n = (size_t)w * h; i < n; ++i) {
                        uint32_t rgba = g.fb_rgba[i];
                        uint16_t r5 = (uint16_t)(((rgba & 0xffu) >> 3) & 31u);
                        uint16_t g6 = (uint16_t)((((rgba >> 8) & 0xffu) >> 2) & 63u);
                        uint16_t b5 = (uint16_t)((((rgba >> 16) & 0xffu) >> 3) & 31u);
                        lfb[i] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
                    }
                    got = 1;
                }
                if (!got) memset(lfb, 0, (size_t)stride_bytes * h);
            }
            g.lfb_lock_type = type;
            g.lfb_lock_buffer = buffer;
            g.lfb_lock_mode = actual_mode;
            g.lfb_lock_w = w;
            g.lfb_lock_h = h;
            d2r_store32(c->mem, info_va + 0u, 20u, pc);               /* size */
            d2r_store32(c->mem, info_va + 4u, D2R_GLIDE_LFB_VA, pc);  /* lfbPtr */
            d2r_store32(c->mem, info_va + 8u, stride_bytes, pc);      /* strideInBytes */
            d2r_store32(c->mem, info_va + 12u, actual_mode, pc);      /* writeMode */
            d2r_store32(c->mem, info_va + 16u, 0u, pc);               /* GR_ORIGIN_UPPER_LEFT */
            ok = 1u;
        }
    }
    glide_ret(c, 6, ok, pc);
}

static void fn_grLfbUnlock(d2r_cpu *c) {
    uint32_t pc = D2R_GLIDE_REGION + 42u * D2R_GLIDE_STRIDE;
    if (g.lfb_mapped && g.lfb_lock_type == GR_LFB_WRITE_ONLY &&
        g.lfb_lock_w > 0u && g.lfb_lock_h > 0u) {
        int is_32 = (g.lfb_lock_mode == GR_LFBWRITEMODE_888 ||
                     g.lfb_lock_mode == GR_LFBWRITEMODE_8888);
        int present_now = (g.lfb_lock_buffer == GR_BUFFER_FRONTBUFFER);
        if (is_32) {
            uint32_t stride_bytes = g.lfb_lock_w * 4u;
            const uint8_t *lfb = (const uint8_t *)d2r_mem_host_ptr(
                c->mem, D2R_GLIDE_LFB_VA, stride_bytes * g.lfb_lock_h);
            if (lfb) {
                if (g.has_backend && g.backend.blit_lfb_bgra32) {
                    g.backend.blit_lfb_bgra32(g.backend.ctx, lfb, stride_bytes,
                                              g.lfb_lock_w, g.lfb_lock_h, present_now);
                } else if (g.sw_vb && g.fb_rgba &&
                           g.lfb_lock_w <= g.fb_w && g.lfb_lock_h <= g.fb_h) {
                    for (uint32_t y = 0; y < g.lfb_lock_h; ++y) {
                        const uint8_t *sr = lfb + (size_t)y * stride_bytes;
                        uint32_t *dr = g.fb_rgba + (size_t)y * g.fb_w;
                        for (uint32_t x = 0; x < g.lfb_lock_w; ++x) {
                            uint8_t b = sr[x * 4u + 0u];
                            uint8_t g8 = sr[x * 4u + 1u];
                            uint8_t r = sr[x * 4u + 2u];
                            dr[x] = pack_rgba(r, g8, b, 255u);
                        }
                    }
                    if (present_now) sw_present_fb();
                }
                if (present_now && g.frame_cb)
                    g.frame_cb(g.frame_cb_user, g.fb_w, g.fb_h);
            }
        } else {
            const uint16_t *lfb = (const uint16_t *)d2r_mem_host_ptr(
                c->mem, D2R_GLIDE_LFB_VA, g.lfb_lock_w * 2u * g.lfb_lock_h);
            if (lfb) {
                if (g.has_backend && g.backend.blit_lfb_rgb565) {
                    g.backend.blit_lfb_rgb565(g.backend.ctx, lfb, g.lfb_lock_w,
                                              g.lfb_lock_w, g.lfb_lock_h);
                } else if (g.sw_vb && g.fb_rgba &&
                           g.lfb_lock_w <= g.fb_w && g.lfb_lock_h <= g.fb_h) {
                    for (uint32_t y = 0; y < g.lfb_lock_h; ++y) {
                        const uint16_t *sr = lfb + (size_t)y * g.lfb_lock_w;
                        uint32_t *dr = g.fb_rgba + (size_t)y * g.fb_w;
                        for (uint32_t x = 0; x < g.lfb_lock_w; ++x)
                            dr[x] = sw_rgb565_to_rgba(sr[x]);
                    }
                }
            }
        }
    }
    glide_ret(c, 2, 1u, pc);
}

static void fn_grGlideInit(d2r_cpu *c) {
    glide_ret(c, 0, 0, D2R_GLIDE_REGION + 43u * D2R_GLIDE_STRIDE);
}

static void fn_grGlideShutdown(d2r_cpu *c) {
    glide_ret(c, 0, 0, D2R_GLIDE_REGION + 44u * D2R_GLIDE_STRIDE);
}

/* ---- export table & lifecycle ------------------------------------------- */

typedef struct glide_fn_entry {
    const char *decorated;
    const char *plain;
    d2r_fn      fn;
} glide_fn_entry;

static const glide_fn_entry g_entries[D2R_GLIDE_FN_COUNT] = {
    {"_guGammaCorrectionRGB@12",          "guGammaCorrectionRGB",          fn_guGammaCorrectionRGB},
    {"_grDrawPoint@4",                    "grDrawPoint",                   fn_grDrawPoint},
    {"_grDrawLine@8",                     "grDrawLine",                    fn_grDrawLine},
    {"_grDrawTriangle@12",                "grDrawTriangle",                fn_grDrawTriangle},
    {"_grVertexLayout@12",                "grVertexLayout",                fn_grVertexLayout},
    {"_grDrawVertexArray@12",             "grDrawVertexArray",             fn_grDrawVertexArray},
    {"_grDrawVertexArrayContiguous@16",   "grDrawVertexArrayContiguous",   fn_grDrawVertexArrayContiguous},
    {"_grBufferClear@12",                 "grBufferClear",                 fn_grBufferClear},
    {"_grBufferSwap@4",                   "grBufferSwap",                  fn_grBufferSwap},
    {"_grFinish@0",                       "grFinish",                      fn_grFinish},
    {"_grSstWinOpen@28",                  "grSstWinOpen",                  fn_grSstWinOpen},
    {"_grSstWinClose@4",                  "grSstWinClose",                 fn_grSstWinClose},
    {"_grSstSelect@4",                    "grSstSelect",                   fn_grSstSelect},
    {"_grAlphaBlendFunction@16",          "grAlphaBlendFunction",          fn_grAlphaBlendFunction},
    {"_grAlphaCombine@20",                "grAlphaCombine",                fn_grAlphaCombine},
    {"_grChromakeyMode@4",                "grChromakeyMode",               fn_grChromakeyMode},
    {"_grChromakeyValue@4",               "grChromakeyValue",              fn_grChromakeyValue},
    {"_grClipWindow@16",                  "grClipWindow",                  fn_grClipWindow},
    {"_grColorCombine@20",                "grColorCombine",                fn_grColorCombine},
    {"_grColorMask@8",                    "grColorMask",                   fn_grColorMask},
    {"_grConstantColorValue@4",           "grConstantColorValue",          fn_grConstantColorValue},
    {"_grDepthBufferFunction@4",          "grDepthBufferFunction",         fn_grDepthBufferFunction},
    {"_grDepthBufferMode@4",              "grDepthBufferMode",             fn_grDepthBufferMode},
    {"_grDepthMask@4",                    "grDepthMask",                   fn_grDepthMask},
    {"_grDitherMode@4",                   "grDitherMode",                  fn_grDitherMode},
    {"_grLoadGammaTable@16",              "grLoadGammaTable",              fn_grLoadGammaTable},
    {"_grGet@12",                         "grGet",                         fn_grGet},
    {"_grGetString@4",                    "grGetString",                   fn_grGetString},
    {"_grGetProcAddress@4",               "grGetProcAddress",              fn_grGetProcAddress},
    {"_grEnable@4",                       "grEnable",                      fn_grEnable},
    {"_grDisable@4",                      "grDisable",                     fn_grDisable},
    {"_grCoordinateSpace@4",              "grCoordinateSpace",             fn_grCoordinateSpace},
    {"_grTexTextureMemRequired@8",        "grTexTextureMemRequired",       fn_grTexTextureMemRequired},
    {"_grTexMinAddress@4",                "grTexMinAddress",               fn_grTexMinAddress},
    {"_grTexMaxAddress@4",                "grTexMaxAddress",               fn_grTexMaxAddress},
    {"_grTexSource@16",                   "grTexSource",                   fn_grTexSource},
    {"_grTexCombine@28",                  "grTexCombine",                  fn_grTexCombine},
    {"_grTexFilterMode@12",               "grTexFilterMode",               fn_grTexFilterMode},
    {"_grTexDownloadMipMap@16",           "grTexDownloadMipMap",           fn_grTexDownloadMipMap},
    {"_grTexDownloadTable@8",             "grTexDownloadTable",            fn_grTexDownloadTable},
    {"_grTexMipMapMode@12",              "grTexMipMapMode",               fn_grTexMipMapMode},
    {"_grLfbLock@24",                     "grLfbLock",                     fn_grLfbLock},
    {"_grLfbUnlock@8",                    "grLfbUnlock",                   fn_grLfbUnlock},
    {"_grGlideInit@0",                    "grGlideInit",                   fn_grGlideInit},
    {"_grGlideShutdown@0",                "grGlideShutdown",               fn_grGlideShutdown},
};

static d2r_target g_targets[D2R_GLIDE_FN_COUNT];
static int        g_targets_ready;

const d2r_target *d2r_glide3x_targets(uint32_t *count_out) {
    if (!g_targets_ready) {
        for (uint32_t i = 0; i < D2R_GLIDE_FN_COUNT; ++i) {
            g_targets[i].addr = D2R_GLIDE_REGION + i * D2R_GLIDE_STRIDE;
            g_targets[i].fn = g_entries[i].fn;
        }
        g_targets_ready = 1;
    }
    if (count_out) *count_out = D2R_GLIDE_FN_COUNT;
    return g_targets;
}

uint32_t d2r_glide3x_proc_address(const char *name, uint32_t ordinal, int by_ordinal) {
    if (by_ordinal) {
        (void)ordinal;
        return 0u;
    }
    if (!name || !name[0]) return 0u;
    for (uint32_t i = 0; i < D2R_GLIDE_FN_COUNT; ++i) {
        if (strcmp(name, g_entries[i].decorated) == 0 ||
            strcmp(name, g_entries[i].plain) == 0) {
            return D2R_GLIDE_REGION + i * D2R_GLIDE_STRIDE;
        }
    }
    return 0u;
}

void d2r_glide3x_init(d2r_memory *mem, const d2r_glide_backend *backend,
                      d2r_video_backend *sw_fallback_vb) {
    d2r_glide3x_shutdown();
    g.mem = mem;
    if (backend) {
        g.backend = *backend;
        g.has_backend = 1;
    }
    g.sw_vb = sw_fallback_vb;
    g.const_color = 0xffffffffu;
    g.tex_s_scale = 256.0f;
    g.tex_t_scale = 256.0f;
    g.chromakey_on = 1;
    g.chromakey_val = 0xffu;
    g.gamma_exp = 1.0f;
    gamma_lut_reset();
    g.off_xy = 0;    g.has_xy = 1;
    g.off_pargb = 8; g.has_pargb = 1;
    g.off_q0 = 12;   g.has_q0 = 1;
    g.off_st0 = 16;  g.has_st0 = 1;
    g.cc_fn = GR_COMBINE_FUNCTION_SCALE_OTHER;
    g.cc_fac = GR_COMBINE_FACTOR_LOCAL;
    g.cc_loc = GR_COMBINE_LOCAL_ITERATED;
    g.cc_oth = GR_COMBINE_OTHER_TEXTURE;
    g.blend_rgb_sf = GR_BLEND_ONE;
    g.blend_rgb_df = GR_BLEND_ZERO;
}

void d2r_glide3x_set_frame_callback(void (*cb)(void *user, uint32_t w, uint32_t h),
                                    void *user) {
    g.frame_cb = cb;
    g.frame_cb_user = user;
}

void d2r_glide3x_shutdown(void) {
    if (g.win_open && g.has_backend && g.backend.close_window)
        g.backend.close_window(g.backend.ctx);
    if (g.sw_vb && g.sw_surface && g.sw_vb->destroy_surface)
        g.sw_vb->destroy_surface(g.sw_vb->ctx, g.sw_surface);
    for (size_t i = 0; i < g.sw_tex_count; ++i) free(g.sw_texs[i].pixels);
    free(g.sw_texs);
    free(g.fb_rgba);
    free(g.fb_out_rgba);
    free(g.scratch_verts);
    memset(&g, 0, sizeof g);
}
