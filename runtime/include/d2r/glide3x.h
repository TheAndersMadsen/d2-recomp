/* glide3x.h — portable Glide3 (glide3x.dll) ABI shim + backend interface
 * for native GPU acceleration (Metal on iOS, software fallback on Linux). */
#ifndef D2R_GLIDE3X_H
#define D2R_GLIDE3X_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"
#include "d2r/video_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Synthetic unmapped guest VA block for 45 Glide3 functions (stride 16)
 * and 4 MiB LFB staging window (lazily mapped in grLfbLock). */
#define D2R_GLIDE_REGION       0xD2B00000u
#define D2R_GLIDE_FN_COUNT     45u
#define D2R_GLIDE_STRIDE       16u
#define D2R_GLIDE_STRING_VA    (D2R_GLIDE_REGION + 0x1000u)
#define D2R_GLIDE_LFB_VA       0xD2C00000u
#define D2R_GLIDE_LFB_BYTES    (4u * 1024u * 1024u)

#define D2R_GLIDE_FMT_P8       5u
#define D2R_GLIDE_FMT_RGB565   10u

typedef enum d2r_glide_blend {
    D2R_GLIDE_BLEND_OPAQUE = 0,
    D2R_GLIDE_BLEND_ADD    = 1,
    D2R_GLIDE_BLEND_MUL    = 2,
    D2R_GLIDE_BLEND_ALPHA  = 3
} d2r_glide_blend;

enum {
    D2R_GLIDE_FLAG_TEXTURED  = 1u << 0,
    D2R_GLIDE_FLAG_RGB565    = 1u << 1,
    D2R_GLIDE_FLAG_BILINEAR  = 1u << 2,
    D2R_GLIDE_FLAG_CHROMAKEY = 1u << 3
};

/* Normalized screen-space vertex handed to GPU / SW backends (24 bytes).
 * `u, v` are already normalized in [0, 1] by texture aspect ratio, `q` is
 * kept for projective 1/w perspective interpolation, and `color` is packed
 * RGBA8 (R = low byte, A = bits 24..31). */
typedef struct d2r_glide_vertex {
    float    x;
    float    y;
    float    u;
    float    v;
    float    q;
    uint32_t color;
} d2r_glide_vertex;

typedef struct d2r_glide_backend {
    void *ctx;
    int  (*open_window)(void *ctx, uint32_t w, uint32_t h);
    void (*close_window)(void *ctx);
    void (*set_palette)(void *ctx, const uint32_t argb[256]);
    void (*set_gamma)(void *ctx, float gamma_exp);
    void (*upload_tex)(void *ctx, uint32_t addr, uint32_t w, uint32_t h,
                       uint32_t format, const void *pixels);
    void (*clear)(void *ctx, float r, float g, float b, float a);
    void (*draw_tris)(void *ctx, uint32_t tex_addr, uint32_t flags,
                      uint32_t blend, const d2r_glide_vertex *verts,
                      uint32_t vert_count);
    void (*swap)(void *ctx);
    int  (*read_rgb565)(void *ctx, uint16_t *dst, uint32_t stride_px,
                        uint32_t w, uint32_t h);
    void (*blit_lfb_rgb565)(void *ctx, const uint16_t *src, uint32_t stride_px,
                            uint32_t w, uint32_t h);
    void (*set_gamma_table)(void *ctx, const uint8_t lut_rgba[256 * 4]);
    void (*blit_lfb_bgra32)(void *ctx, const uint8_t *src_bgra, uint32_t stride_bytes,
                            uint32_t w, uint32_t h, int present_now);
} d2r_glide_backend;

const d2r_target *d2r_glide3x_targets(uint32_t *count_out);
uint32_t d2r_glide3x_proc_address(const char *name, uint32_t ordinal, int by_ordinal);

void d2r_glide3x_init(d2r_memory *mem, const d2r_glide_backend *backend,
                      d2r_video_backend *sw_fallback_vb);
void d2r_glide3x_set_frame_callback(void (*cb)(void *user, uint32_t w, uint32_t h),
                                    void *user);
void d2r_glide3x_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_GLIDE3X_H */
