/* d2r/video_driver.h — native replacement for the D2GFX/D2GDI/D2DDraw/
 * D2Direct3D/D2Glide stack (ARCHITECTURE §3 "Native reimpl" row, §6 "video").
 *
 * The original seam: game modules call D2GFX ordinal exports; D2GFX dispatches
 * through a function-pointer driver struct filled by whichever backend DLL was
 * selected (GDI / DirectDraw / Direct3D / Glide). We keep the *shape* of that
 * seam — one dispatch table, one indexed surface — but the only backend is a
 * native one. See docs/reversing/VIDEO_ABI.md for the binary-side story and
 * docs/research/apple-targets.md §2.3 for the palette pipeline this serves.
 *
 * Pixel model: the game renders 8-bit palette indices into a CPU surface.
 * Two paths fall out of the same vtable:
 *   Mode A (CPU LUT, implemented in runtime/src/palette.c):
 *       indices --d2r_palette_apply--> 32-bit shadow --upload_indices--> GPU
 *   Mode B (GPU LUT): upload raw indices + 256x1 palette texture; the shader
 *       does the lookup. Cheaper; needs the backend's own R8 upload path, so
 *       Mode B backends additionally implement a raw-index upload behind the
 *       same upload_indices hook (pass src32=NULL contract, backend-defined).
 * The portable tests exercise Mode A end-to-end against the mock backend.
 */
#ifndef D2R_VIDEO_DRIVER_H
#define D2R_VIDEO_DRIVER_H

#include <stddef.h>
#include <stdint.h>

/* C99 `restrict` is a keyword in C but not in standard C++, which made this
 * header impossible to include from C++ (w21-header-check finding). The
 * scoped D2R_RESTRICT macro preserves the exact C restrict semantics in C11
 * and maps to the GCC/Clang `__restrict__` extension (same meaning) in C++;
 * it expands to nothing where neither is available. It is defined here and
 * #undef'd at the end of this header, so nothing leaks to includers. */
#if defined(__cplusplus)
#  if defined(__GNUC__) || defined(__clang__)
#    define D2R_RESTRICT __restrict__
#  else
#    define D2R_RESTRICT
#  endif
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  define D2R_RESTRICT restrict
#else
#  define D2R_RESTRICT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Palette: 256 entries of packed 32-bit color.
 *
 * Entry layout is VALUE-based, endian-independent:
 *   c = 0xAABBGGRR  ->  r = c & 0xFF, g = (c>>8) & 0xFF,
 *                      b = (c>>16) & 0xFF, a = (c>>24) & 0xFF
 * On a little-endian host one entry's memory bytes are therefore
 * R,G,B,A (lowest byte at the lowest address) — NOT B,G,R,A. SDL3
 * names 8888 formats by packed VALUE, so this value is SDL's
 * SDL_PIXELFORMAT_ABGR8888, and the in-tree SDL backend
 * (platform/host/sdl_video.c) creates both its palette and frame
 * textures in that format and uploads the uint32 array as-is.
 * Metal's BGRA8Unorm instead expects memory bytes B,G,R,A (packed
 * value 0xAARRGGBB on LE), so a Metal backend must convert or swizzle
 * per entry — it cannot copy this array raw without trading red and
 * blue. No Metal backend exists in-tree yet (design notes:
 * docs/reversing/VIDEO_ABI.md, docs/research/apple-targets.md §2.3);
 * the SDL_PIXELFORMAT_*32 aliases are MEMORY-order names and would
 * pick the wrong format here. Contract details + boundary test:
 * docs/fleet/VIDEO_PIXEL_CONTRACT.md.
 * ------------------------------------------------------------------ */
typedef struct d2r_palette {
    uint32_t c[256];
} d2r_palette;

static inline uint32_t d2r_rgba_pack(uint8_t r, uint8_t g, uint8_t b,
                                     uint8_t a) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) |
           ((uint32_t)g << 8)  |  (uint32_t)r;
}
static inline uint8_t d2r_rgba_r(uint32_t c) { return (uint8_t)(c & 0xFF); }
static inline uint8_t d2r_rgba_g(uint32_t c) { return (uint8_t)((c >> 8) & 0xFF); }
static inline uint8_t d2r_rgba_b(uint32_t c) { return (uint8_t)((c >> 16) & 0xFF); }
static inline uint8_t d2r_rgba_a(uint32_t c) { return (uint8_t)((c >> 24) & 0xFF); }

/* ------------------------------------------------------------------ *
 * Indexed surface descriptor (the D2 framebuffer, e.g. 640x480x8).
 * pitch is in BYTES (original GDI/DirectDraw surfaces were padded; the
 * recompiled code hands us arbitrary pitches).
 * ------------------------------------------------------------------ */
typedef struct d2r_rect {
    uint32_t x, y, w, h;
} d2r_rect;

typedef struct d2r_surface {
    uint32_t  w, h;
    uint32_t  pitch;     /* bytes per row, >= w                        */
    uint8_t  *indices;   /* w x h bytes of palette indices             */
} d2r_surface;

void d2r_surface_init(d2r_surface *s, uint32_t w, uint32_t h, uint32_t pitch,
                      uint8_t *index_mem);

/* Backend type is forward-declared before first use in prototypes. */
typedef struct d2r_video_backend d2r_video_backend;

/* ------------------------------------------------------------------ *
 * Dirty-rect batch: coalesces per-draw upload regions between frames.
 * Metal cost model (apple-targets.md §2.3): each rect becomes one
 * replaceRegion call; coalescing adjacent rects keeps encoder overhead
 * down without uploading pixels nobody touched.
 * ------------------------------------------------------------------ */
#define D2R_DIRTY_MAX 64

typedef struct d2r_dirty_batch {
    d2r_rect rects[D2R_DIRTY_MAX];
    uint32_t count;      /* live rects                                 */
    uint32_t weld;       /* merge rects separated by <= weld pixels    */
    /* stats (diagnostics) */
    uint32_t merges;     /* coalesce operations performed              */
    uint32_t absorbs;    /* adds absorbed into rects[0] because full   */
} d2r_dirty_batch;

void     d2r_dirty_init(d2r_dirty_batch *b, uint32_t weld);
void     d2r_dirty_add(d2r_dirty_batch *b, const d2r_rect *r);
uint32_t d2r_dirty_flush(d2r_dirty_batch *b, d2r_video_backend *vb,
                         int surface, const uint32_t *src32,
                         uint32_t src_pitch_px);

/* ------------------------------------------------------------------ *
 * Backend vtable — the replacement driver struct.
 *
 * Per-hook backend mapping (SDL3 + custom Metal renderer on CAMetalLayer,
 * per apple-targets.md §2.2-2.3):
 *
 * create_surface:
 *     Metal: allocate MTLPixelFormatR8Uint texture w x h (index store)
 *     SDL3:  SDL_Metal_CreateView already done by the shell; this hook only
 *            creates GPU-side storage, so a plain texture creation.
 * destroy_surface:
 *     Metal: release the id<MTLTexture> (ARC release).
 * set_palette:
 *     Metal: MTLTexture replaceRegion on a 256x1 MTLPixelFormatBGRA8Unorm
 *            "palette texture", MTLRegionMake2D(0,0,256,1). 1 KB/frame.
 * upload_indices:
 *     Metal: MTLTexture replaceRegion with MTLRegionMake2D(r->x, r->y,
 *            r->w, r->h) sourcing one row of src32 per slice (src32 is the
 *            32-bit shadow from d2r_palette_apply_rect, pitch in pixels).
 *     SDL3 fallback: SDL_RenderGeometry / SDL_UpdateTexture equivalent.
 * present:
 *     Metal: encode single full-screen quad (nearest sampler), scale to
 *     integer multiple + letterbox, presentDrawable on CAMetalLayer.
 *     SDL3:  SDL_RenderPresent equivalent / SDL_AcquireGPUSwapchainTexture.
 * ------------------------------------------------------------------ */
struct d2r_video_backend {
    const char *name;
    void       *ctx;     /* backend state (Metal renderer, mock, ...)    */

    int  (*create_surface)(void *ctx, uint32_t w, uint32_t h);
    void (*destroy_surface)(void *ctx, int handle);
    void (*set_palette)(void *ctx, const d2r_palette *pal);
    void (*upload_indices)(void *ctx, int handle, const uint32_t *src32,
                           uint32_t src_pitch_px, const d2r_rect *r);
    void (*present)(void *ctx, int handle);
};

/* Optional Mode B 8-bit indexed upload hook registered separately so
 * d2r_video_backend's 7-field ABI stays unchanged. */
typedef void (*d2r_video_upload_indexed8_fn)(
    void *ctx, int handle, const uint8_t *src8,
    uint32_t src_pitch_bytes, const d2r_rect *r, int bottom_up);

/* ------------------------------------------------------------------ *
 * Mode A hot path — implemented in runtime/src/palette.c.
 * d2r_palette_apply_row is the SIMD seam: swap the inner loop for
 * NEON (vqtbl4-u32 style) or SSE without touching callers.
 * ------------------------------------------------------------------ */
void d2r_palette_apply_row(const d2r_palette *D2R_RESTRICT pal,
                           const uint8_t *D2R_RESTRICT src,
                           uint32_t *D2R_RESTRICT dst, uint32_t count);

void d2r_palette_apply(const d2r_palette *D2R_RESTRICT pal,
                       const uint8_t *D2R_RESTRICT src_indices,
                       uint32_t *D2R_RESTRICT dst32, size_t count);

void d2r_palette_apply_rect(const d2r_palette *D2R_RESTRICT pal,
                            const d2r_surface *D2R_RESTRICT src,
                            uint32_t *D2R_RESTRICT dst32, uint32_t dst_pitch_px,
                            const d2r_rect *rect);

/* Palette animation/fade helpers (fixed point, 0..256 = 8.8 weight of b).
 * lerp blends two palettes exactly; fade_step moves cur toward target by
 * <= step per channel with saturation — torch flicker / light-level fades. */
void d2r_palette_lerp(d2r_palette *D2R_RESTRICT out,
                      const d2r_palette *D2R_RESTRICT a,
                      const d2r_palette *D2R_RESTRICT b, uint32_t t);
void d2r_palette_fade_step(d2r_palette *D2R_RESTRICT cur,
                           const d2r_palette *D2R_RESTRICT target,
                           int32_t step);

/* ------------------------------------------------------------------ *
 * Mock backend (defined in palette.c, used by palette_test.c): records
 * every vtable call so tests can assert the upload/present sequence.
 * One live mock at a time (the returned struct is a shared static).
 * ------------------------------------------------------------------ */
#define D2R_MOCK_MAX_UPLOADS 256

typedef struct d2r_mock_video {
    uint32_t palette_sets;
    uint32_t presents;
    int      surfaces_created;
    int      surfaces_destroyed;
    d2r_rect uploaded[D2R_MOCK_MAX_UPLOADS];
    uint32_t upload_count;
    uint64_t upload_pixels;      /* sum of uploaded rect areas            */
    int      has_surface;
    uint32_t w, h;
} d2r_mock_video;

d2r_video_backend *d2r_video_mock(d2r_mock_video *mv);

#ifdef __cplusplus
}
#endif

#undef D2R_RESTRICT /* scoped: no macro leaks to includers */
#endif /* D2R_VIDEO_DRIVER_H */
