/* metal_video.m — Native Metal Mode B (8bpp GPU-LUT) + MetalFX Spatial Scaler +
 * OLED Extended Dynamic Range (EDR) + Dual-Kawase Emissive Bloom + Shadow Deband +
 * CAMetalDisplayLink 120Hz ProMotion + Thermal Governor for iOS & macOS. */
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/QuartzCore.h>
#import <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#else
#import <AppKit/AppKit.h>
#endif

#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
#import <MetalFX/MetalFX.h>
#endif

#include "host_video.h"
#include "d2r/glide3x.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D2R_METAL_MAX_SURFACES 4
#define D2R_METAL_INFLIGHT 3
#define D2R_GLIDE_RTS 4

typedef enum D2RMetalPreset {
    D2R_PRESET_CLASSIC = 0,
    D2R_PRESET_ENHANCED = 1,
    D2R_PRESET_PIXELART = 2,
    D2R_PRESET_CRT = 3,
    D2R_PRESET_COUNT = 4
} D2RMetalPreset;

typedef struct D2RPresentUniforms {
    float    uv_rect[4];
    float    tex_size[2];
    float    dst_size[2];
    uint32_t bottom_up;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
} D2RPresentUniforms;

typedef struct D2RDecodeUniforms {
    uint32_t src_rect[4];
    uint32_t tex_size[2];
    uint32_t bottom_up;
    uint32_t enable_deband;
    float    deband_threshold;
    float    emissive_threshold;
    float    gamma_exp;
    uint32_t use_gamma_lut;
} D2RDecodeUniforms;

typedef struct D2RGlideUniforms {
    float    fb_size[2];
    uint32_t flags;
    uint32_t _pad0;
} D2RGlideUniforms;

typedef struct D2RGlideBatch {
    int32_t  tex_idx;
    int32_t  pal_idx;
    uint32_t flags;
    uint32_t blend;
    uint32_t vert_offset;
    uint32_t vert_count;
} D2RGlideBatch;

typedef struct D2RBloomUniforms {
    float inv_src_size[2];
    float radius;
    float intensity;
} D2RBloomUniforms;

typedef struct D2RCompositeUniforms {
    float    uv_rect[4];
    float    src_size[2];
    float    dst_size[2];
    uint32_t bottom_up;
    uint32_t mode;
    uint32_t use_upscaled_tex;
    uint32_t output_linear;
    float    edr_headroom;
    float    bloom_strength;
    float    sharpen_strength;
    float    vignette_strength;
    float    time_sec;
    uint32_t frame_index;
    uint32_t _pad0;
    uint32_t _pad1;
} D2RCompositeUniforms;

@interface D2RMetalSurfaceObj : NSObject {
@public
    BOOL live;
    uint32_t w, h;
    BOOL isIndexed8;
    BOOL bottomUp;
    BOOL hasLinearAttempted;
    BOOL isLinear;

    uint8_t *cpuIdx8;
    uint32_t *cpuRgba32;

    id<MTLBuffer>  idxBuf[D2R_METAL_INFLIGHT];
    id<MTLTexture> idxTex[D2R_METAL_INFLIGHT];
    uint32_t       idxPitchBytes;
    uint32_t       slotY0[D2R_METAL_INFLIGHT];
    uint32_t       slotY1[D2R_METAL_INFLIGHT];

    id<MTLTexture> rgbaTex[D2R_METAL_INFLIGHT];
    BOOL           rgbaDirty[D2R_METAL_INFLIGHT];
}
@end

@implementation D2RMetalSurfaceObj
- (void)dealloc {
    free(cpuIdx8);
    cpuIdx8 = NULL;
    free(cpuRgba32);
    cpuRgba32 = NULL;
}
@end

@interface D2RMetalGlideTexObj : NSObject {
@public
    id<MTLTexture> tex;
    uint32_t       w;
    uint32_t       h;
    uint32_t       format;
    uint64_t       lastWriteSeq;
    uint64_t       lastDrawSeq;
}
@end

@implementation D2RMetalGlideTexObj
@end

@interface D2RMetalGlideObj : NSObject {
@public
    pthread_mutex_t lock;
    BOOL            active;
    uint32_t        w;
    uint32_t        h;
    uint32_t        activeW;
    uint32_t        activeH;
    float           gammaExp;

    id<MTLTexture>       rtTex[D2R_GLIDE_RTS];
    id<MTLBuffer>        vtxBuf[D2R_GLIDE_RTS];
    id<MTLTexture>       activeRt;
    id<MTLTexture>       lastSubmittedRt;
    uint32_t             rtCursor;
    uint64_t             swapSeq;
    dispatch_semaphore_t glideSem;

    NSMutableDictionary<NSNumber *, D2RMetalGlideTexObj *> *texCache;
    id<MTLTexture>       curPalTex;
    uint64_t             palWriteSeq;
    uint64_t             palUsedSeq;

    id<MTLTexture>       dummyIdxTex;
    id<MTLTexture>       dummyPalTex;
    id<MTLTexture>       dummyRgbTex;
    id<MTLTexture>       gammaLutTex;
    BOOL                 hasGammaLut;
    uint16_t            *lfbScratch;
    size_t               lfbScratchPx;

    BOOL                 hasClear;
    MTLClearColor        clearColor;
    d2r_glide_vertex    *verts;
    uint32_t             vertCount;
    uint32_t             vertCap;
    D2RGlideBatch       *batches;
    uint32_t             batchCount;
    uint32_t             batchCap;
    NSMutableArray      *batchTextures;
    NSMutableArray      *batchPalettes;
}
@end

@implementation D2RMetalGlideObj
- (instancetype)init {
    self = [super init];
    if (self) {
        pthread_mutex_init(&lock, NULL);
        gammaExp = 1.0f;
        texCache = [NSMutableDictionary dictionary];
        batchTextures = [NSMutableArray array];
        batchPalettes = [NSMutableArray array];
        clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
    }
    return self;
}
- (void)dealloc {
    free(verts);
    verts = NULL;
    free(batches);
    batches = NULL;
    free(lfbScratch);
    lfbScratch = NULL;
    lfbScratchPx = 0u;
    pthread_mutex_destroy(&lock);
}
@end

@class D2RMetalRendererObj;

API_AVAILABLE(ios(17.0), macos(14.0))
@interface D2RMetalDisplayLinkTarget : NSObject <CAMetalDisplayLinkDelegate> {
@public
    struct d2r_sdl_video *video;
}
@end

@interface D2RMetalRendererObj : NSObject {
@public
    id<MTLDevice>               device;
    id<MTLCommandQueue>         queue;
    CAMetalLayer               *layer;
    BOOL                        layerLinear;

    // Legacy single-pass Classic pipelines
    id<MTLRenderPipelineState>  pipeModeB;
    id<MTLRenderPipelineState>  pipeRgba32;

    // Glide3 hardware Metal pipelines (one per d2r_glide_blend mode)
    id<MTLRenderPipelineState>  pipeGlide[4];
    D2RMetalGlideObj           *glide;

    // Multi-pass compute + display pipelines
    id<MTLComputePipelineState> compDecodePalette;
    id<MTLComputePipelineState> compDecodeRgba32;
    id<MTLComputePipelineState> compBloomDownPre;
    id<MTLComputePipelineState> compBloomDown;
    id<MTLComputePipelineState> compBloomUp;
    id<MTLRenderPipelineState>  pipeCompositeHdr;
    id<MTLRenderPipelineState>  pipeCompositeSdr;

    // Intermediate private GPU textures (rebuilt only on size change)
    id<MTLTexture>              decodedTex;
    id<MTLTexture>              bloomDown1Tex;
    id<MTLTexture>              bloomDown2Tex;
    id<MTLTexture>              bloomUpTex;
    id<MTLTexture>              upscaledTex;
    uint32_t                    passSrcW, passSrcH;
    uint32_t                    passDstW, passDstH;
    BOOL                        passForMetalFX;

#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
    id<MTLFXSpatialScaler>      spatialScaler;
    BOOL                        metalFXSupported;
    uint32_t                    mfxSrcW, mfxSrcH, mfxDstW, mfxDstH;
#endif

    id<MTLTexture>              palTex[D2R_METAL_INFLIGHT];
    BOOL                        palDirty[D2R_METAL_INFLIGHT];
    dispatch_semaphore_t        inflightSem;
    D2RMetalSurfaceObj         *surf[D2R_METAL_MAX_SURFACES];

    API_AVAILABLE(ios(17.0), macos(14.0))
    CAMetalDisplayLink         *displayLink;
    API_AVAILABLE(ios(17.0), macos(14.0))
    D2RMetalDisplayLinkTarget  *dlTarget;

    _Atomic(int)                needsPresent;
    BOOL                        loggedActive;
    uint8_t                     loggedMode;
    NSString                   *legacyFilterName;
    D2RMetalPreset              userPreset;
    NSInteger                   thermalState;
    BOOL                        lowPower;
    NSMutableArray             *observers;
    float                       lastEdrHeadroom;
    BOOL                        lastUsedMetalFX;
    uint32_t                    frameCounter;
    Uint64                      startTicksNS;
}
@end

@implementation D2RMetalRendererObj
@end

struct d2r_sdl_video {
    SDL_Window   *window;
    SDL_MetalView metal_view;
    void         *objc_state; /* CFBridgingRetain(D2RMetalRendererObj *) */
    int           fullscreen;
    int           vsync;
    int           content_set;
    int           cx, cy, cw, ch;
    int           source_set;
    int           sx, sy, sw, sh;
    int           front;
    d2r_sdl_video_overlay overlay;
    void         *overlay_user;
    atomic_int    background;
    d2r_palette   last_pal;
    int           has_pal;
    uint32_t      slot_cursor;

    atomic_ullong glide_frames;
    atomic_ullong stat_frames;
    atomic_ullong stat_cpu_us;
    atomic_ullong stat_gpu_us;
    atomic_ullong stat_dirty_rows;
    atomic_uint   stat_last_logged;
};

static const char *preset_to_name(D2RMetalPreset preset) {
    switch (preset) {
    case D2R_PRESET_CLASSIC:  return "classic";
    case D2R_PRESET_PIXELART: return "pixelart";
    case D2R_PRESET_CRT:      return "crt";
    case D2R_PRESET_ENHANCED:
    default:                  return "enhanced";
    }
}

static D2RMetalPreset preset_from_name(const char *name, BOOL *valid_out) {
    if (valid_out) *valid_out = YES;
    if (!name || !name[0]) {
        if (valid_out) *valid_out = NO;
        return D2R_PRESET_ENHANCED;
    }
    if (!strcmp(name, "enhanced") || !strcmp(name, "metalfx"))
        return D2R_PRESET_ENHANCED;
    if (!strcmp(name, "pixelart") || !strcmp(name, "pixel"))
        return D2R_PRESET_PIXELART;
    if (!strcmp(name, "crt"))
        return D2R_PRESET_CRT;
    if (!strcmp(name, "classic") || !strcmp(name, "nearest") || !strcmp(name, "linear"))
        return D2R_PRESET_CLASSIC;
    if (valid_out) *valid_out = NO;
    return D2R_PRESET_ENHANCED;
}

static const char *thermal_name(NSInteger state, BOOL low_power) {
    if (low_power) return "low-power";
    switch ((NSProcessInfoThermalState)state) {
    case NSProcessInfoThermalStateNominal:  return "nominal";
    case NSProcessInfoThermalStateFair:     return "fair";
    case NSProcessInfoThermalStateSerious:  return "serious";
    case NSProcessInfoThermalStateCritical: return "critical";
    default:                                return "unknown";
    }
}

static D2RMetalRendererObj *metal_obj(const d2r_sdl_video *v) {
    return v && v->objc_state ? (__bridge D2RMetalRendererObj *)v->objc_state : nil;
}

static D2RMetalSurfaceObj *shown_surface(const d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m) return nil;
    if (v->front >= 1 && v->front <= D2R_METAL_MAX_SURFACES) {
        D2RMetalSurfaceObj *s = m->surf[v->front - 1];
        if (s && s->live) return s;
    }
    for (int i = 0; i < D2R_METAL_MAX_SURFACES; i++) {
        if (m->surf[i] && m->surf[i]->live) return m->surf[i];
    }
    return nil;
}

static D2RMetalPreset effective_preset(D2RMetalRendererObj *m) {
    if (!m) return D2R_PRESET_CLASSIC;
    if (m->lowPower || m->thermalState >= NSProcessInfoThermalStateSerious)
        return D2R_PRESET_CLASSIC;
    return m->userPreset;
}

static float current_edr_headroom(d2r_sdl_video *v, D2RMetalRendererObj *m) {
    if (!m || !m->layerLinear) return 1.0f;
#if TARGET_OS_SIMULATOR
    (void)v;
    return 1.0f;
#elif TARGET_OS_IPHONE
    UIScreen *screen = nil;
    if (v && v->window) {
        void *ptr = SDL_GetPointerProperty(SDL_GetWindowProperties(v->window),
                                           SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
        if (ptr) {
            UIWindow *win = (__bridge UIWindow *)ptr;
            screen = win.windowScene.screen;
        }
    }
    if (!screen) {
        for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
            if ([scene isKindOfClass:[UIWindowScene class]]) {
                screen = ((UIWindowScene *)scene).screen;
                if (screen) break;
            }
        }
    }
    CGFloat hr = screen ? screen.currentEDRHeadroom : 1.0;
    if (hr < 1.0) hr = 1.0;
    if (hr > 4.0) hr = 4.0;
    return (float)hr;
#else
    NSScreen *screen = nil;
    if (v && v->window) {
        void *ptr = SDL_GetPointerProperty(SDL_GetWindowProperties(v->window),
                                           SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
        if (ptr) {
            NSWindow *win = (__bridge NSWindow *)ptr;
            screen = win.screen;
        }
    }
    if (!screen) screen = NSScreen.mainScreen;
    CGFloat hr = screen ? screen.maximumExtendedDynamicRangeColorComponentValue : 1.0;
    if (hr < 1.0) hr = 1.0;
    if (hr > 4.0) hr = 4.0;
    return (float)hr;
#endif
}

static void update_display_link_rate(D2RMetalRendererObj *m) {
    if (!m) return;
    if (@available(iOS 17.0, macOS 14.0, *)) {
        if (!m->displayLink) return;
        CAFrameRateRange range;
        if (m->lowPower || m->thermalState >= NSProcessInfoThermalStateSerious) {
            range = CAFrameRateRangeMake(20.0f, 30.0f, 30.0f);
        } else if (m->thermalState >= NSProcessInfoThermalStateFair) {
            range = CAFrameRateRangeMake(20.0f, 60.0f, 60.0f);
        } else {
            range = CAFrameRateRangeMake(30.0f, 120.0f, 120.0f);
        }
        m->displayLink.preferredFrameRateRange = range;
    }
}

static int source_part(const d2r_sdl_video *v, int game_w, int game_h, SDL_Rect *out) {
    out->x = 0; out->y = 0; out->w = game_w; out->h = game_h;
    if (!v->source_set || !v->content_set || v->sx < 0 || v->sy < 0 ||
        v->sx + v->sw > game_w || v->sy + v->sh > game_h ||
        (v->sw == game_w && v->sh == game_h))
        return 0;
    out->x = v->sx; out->y = v->sy; out->w = v->sw; out->h = v->sh;
    return 1;
}

static int current_view(const d2r_sdl_video *v, int game_w, int game_h,
                        d2r_host_view *out) {
    if (!v->content_set) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(v->window, &ww, &wh);
        return d2r_host_fit_view(ww, wh, game_w, game_h, out);
    }
    if (game_w <= 0 || game_h <= 0) return 0;
    int dst_w = v->cw, dst_h = v->ch;
    if ((int64_t)v->cw * game_h <= (int64_t)v->ch * game_w)
        dst_h = (int)((int64_t)v->cw * game_h / game_w);
    else
        dst_w = (int)((int64_t)v->ch * game_w / game_h);
    if (v->cw - dst_w <= 1) dst_w = v->cw;
    if (v->ch - dst_h <= 1) dst_h = v->ch;
    if (dst_w < 1) dst_w = 1;
    if (dst_h < 1) dst_h = 1;
    out->dst_x = v->cx + (v->cw - dst_w) / 2;
    out->dst_y = v->cy + (v->ch - dst_h) / 2;
    out->dst_w = dst_w;
    out->dst_h = dst_h;
    out->game_w = game_w;
    out->game_h = game_h;
    return 1;
}

static BOOL current_frame_source(const d2r_sdl_video *v, D2RMetalRendererObj *m,
                                 D2RMetalSurfaceObj * __strong *surfOut,
                                 id<MTLTexture> __strong *glideTexOut,
                                 uint32_t *wOut, uint32_t *hOut, float *gammaOut) {
    if (surfOut) *surfOut = nil;
    if (glideTexOut) *glideTexOut = nil;
    if (wOut) *wOut = 0u;
    if (hOut) *hOut = 0u;
    if (gammaOut) *gammaOut = 1.0f;
    if (!v || !m) return NO;

    D2RMetalGlideObj *gl = m->glide;
    if (gl) {
        pthread_mutex_lock(&gl->lock);
        if (gl->active && gl->activeRt && gl->activeW > 0u && gl->activeH > 0u) {
            if (glideTexOut) *glideTexOut = gl->activeRt;
            if (wOut) *wOut = gl->activeW;
            if (hOut) *hOut = gl->activeH;
            if (gammaOut) *gammaOut = gl->gammaExp;
            pthread_mutex_unlock(&gl->lock);
            return YES;
        }
        pthread_mutex_unlock(&gl->lock);
    }

    D2RMetalSurfaceObj *s = shown_surface(v);
    if (s && s->live && s->w > 0u && s->h > 0u) {
        if (surfOut) *surfOut = s;
        if (wOut) *wOut = s->w;
        if (hOut) *hOut = s->h;
        return YES;
    }
    return NO;
}

void d2r_sdl_video_get_view(d2r_sdl_video *v, d2r_host_view *out) {
    if (!v || !out) return;
    D2RMetalRendererObj *m = metal_obj(v);
    uint32_t srcW = 0u, srcH = 0u;
    if (!current_frame_source(v, m, NULL, NULL, &srcW, &srcH, NULL)) {
        memset(out, 0, sizeof *out);
        return;
    }
    int game_w = (int)srcW, game_h = (int)srcH;
    SDL_Rect part;
    if (!source_part(v, game_w, game_h, &part)) {
        if (!current_view(v, game_w, game_h, out)) memset(out, 0, sizeof *out);
        return;
    }
    d2r_host_view shown;
    if (!current_view(v, part.w, part.h, &shown)) { memset(out, 0, sizeof *out); return; }
    out->dst_w = (int)((int64_t)shown.dst_w * game_w / part.w);
    out->dst_h = (int)((int64_t)shown.dst_h * game_h / part.h);
    out->dst_x = shown.dst_x - (int)((int64_t)part.x * shown.dst_w / part.w);
    out->dst_y = shown.dst_y - (int)((int64_t)part.y * shown.dst_h / part.h);
    out->game_w = game_w;
    out->game_h = game_h;
}

static void sync_layer_drawable_size(d2r_sdl_video *v, D2RMetalRendererObj *m) {
    if (!v || !v->window || !m || !m->layer) return;
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    SDL_GetWindowSizeInPixels(v->window, &pw, &ph);
    if (ww <= 0 || wh <= 0) return;
    if (pw <= 0 || ph <= 0) { pw = ww; ph = wh; }
    CGFloat scale = (CGFloat)pw / (CGFloat)ww;
    if (fabs(m->layer.contentsScale - scale) > 0.01)
        m->layer.contentsScale = scale;
    CGSize targetSize = CGSizeMake((CGFloat)pw, (CGFloat)ph);
    if (!CGSizeEqualToSize(m->layer.drawableSize, targetSize))
        m->layer.drawableSize = targetSize;
}

void d2r_sdl_video_set_content_rect(d2r_sdl_video *v, int x, int y, int w, int h) {
    if (!v) return;
    v->content_set = w > 0 && h > 0;
    v->cx = x; v->cy = y; v->cw = w; v->ch = h;
    D2RMetalRendererObj *m = metal_obj(v);
    if (m) {
        sync_layer_drawable_size(v, m);
        atomic_store(&m->needsPresent, 1);
    }
}

void d2r_sdl_video_set_source_rect(d2r_sdl_video *v, int x, int y, int w, int h) {
    if (!v) return;
    v->source_set = w > 0 && h > 0;
    v->sx = x; v->sy = y; v->sw = w; v->sh = h;
    D2RMetalRendererObj *m = metal_obj(v);
    if (m) atomic_store(&m->needsPresent, 1);
}

void d2r_sdl_video_set_overlay(d2r_sdl_video *v, d2r_sdl_video_overlay draw, void *user) {
    if (!v) return;
    v->overlay = draw;
    v->overlay_user = user;
}

int d2r_sdl_video_frame_size(d2r_sdl_video *v, int *w, int *h) {
    D2RMetalRendererObj *m = metal_obj(v);
    uint32_t srcW = 0u, srcH = 0u;
    BOOL ok = current_frame_source(v, m, NULL, NULL, &srcW, &srcH, NULL);
    if (w) *w = (int)srcW;
    if (h) *h = (int)srcH;
    return ok ? 1 : 0;
}

void d2r_sdl_video_toggle_fullscreen(d2r_sdl_video *v) {
    if (!v) return;
    v->fullscreen = !v->fullscreen;
    if (!SDL_SetWindowFullscreen(v->window, v->fullscreen))
        SDL_Log("d2r-metal: fullscreen toggle failed: %s", SDL_GetError());
}

void d2r_sdl_video_set_background(d2r_sdl_video *v, int background) {
    if (!v) return;
    int bg = background != 0;
    atomic_store(&v->background, bg);
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m) return;
    if (@available(iOS 17.0, macOS 14.0, *)) {
        if (m->displayLink) {
            m->displayLink.paused = bg ? YES : NO;
        }
    }
    if (!bg) {
        atomic_store(&m->needsPresent, 1);
    }
}

void d2r_sdl_video_drain_gpu(d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->queue) return;
    @autoreleasepool {
        id<MTLCommandBuffer> sync = [m->queue commandBuffer];
        if (sync) {
            [sync commit];
            [sync waitUntilCompleted];
        }
    }
}

int d2r_sdl_video_set_preset(d2r_sdl_video *v, const char *name) {
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m) return 0;
    BOOL ok = NO;
    D2RMetalPreset preset = preset_from_name(name, &ok);
    if (!ok) return 0;
    m->userPreset = preset;
    atomic_store(&m->needsPresent, 1);
    SDL_Log("d2r-metal: visual preset -> %s", preset_to_name(preset));
    return 1;
}

const char *d2r_sdl_video_cycle_preset(d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m) return "classic";
    switch (m->userPreset) {
    case D2R_PRESET_ENHANCED: m->userPreset = D2R_PRESET_PIXELART; break;
    case D2R_PRESET_PIXELART: m->userPreset = D2R_PRESET_CRT; break;
    case D2R_PRESET_CRT:      m->userPreset = D2R_PRESET_CLASSIC; break;
    case D2R_PRESET_CLASSIC:
    default:                  m->userPreset = D2R_PRESET_ENHANCED; break;
    }
    atomic_store(&m->needsPresent, 1);
    const char *name = preset_to_name(m->userPreset);
    [[NSUserDefaults standardUserDefaults] setObject:@(name) forKey:@"d2r_metal_preset"];
    SDL_Log("d2r-metal: cycled visual preset -> %s", name);
    return name;
}

const char *d2r_sdl_video_preset_name(const d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    return m ? preset_to_name(m->userPreset) : "classic";
}

static BOOL ensure_palette_slot(D2RMetalRendererObj *m, uint32_t slot) {
    if (m->palTex[slot]) return YES;
    MTLTextureDescriptor *desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                           width:256
                                                          height:1
                                                       mipmapped:NO];
    desc.storageMode = MTLStorageModeShared;
    desc.usage = MTLTextureUsageShaderRead;
    m->palTex[slot] = [m->device newTextureWithDescriptor:desc];
    if (m->palTex[slot]) m->palDirty[slot] = YES;
    return m->palTex[slot] != nil;
}

static BOOL ensure_idx8_slot(d2r_sdl_video *v, D2RMetalRendererObj *m,
                             D2RMetalSurfaceObj *s, uint32_t slot) {
    if (s->idxTex[slot]) return YES;
    if (!s->hasLinearAttempted) {
        s->hasLinearAttempted = YES;
        MTLTextureDescriptor *desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint
                                                               width:s->w
                                                              height:s->h
                                                           mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        desc.usage = MTLTextureUsageShaderRead;
#if !TARGET_OS_SIMULATOR
        NSUInteger align =
            [m->device minimumLinearTextureAlignmentForPixelFormat:MTLPixelFormatR8Uint];
        uint32_t pitch = s->w;
        if (align > 0u) {
            uint32_t a = (uint32_t)align;
            pitch = (pitch + a - 1u) & ~(a - 1u);
        }
        id<MTLBuffer> buf = [m->device newBufferWithLength:(NSUInteger)pitch * s->h
                                                   options:MTLResourceStorageModeShared];
        id<MTLTexture> tex = buf
            ? [buf newTextureWithDescriptor:desc offset:0 bytesPerRow:pitch]
            : nil;
        if (tex) {
            s->idxBuf[slot] = buf;
            s->idxTex[slot] = tex;
            s->idxPitchBytes = pitch;
            s->isLinear = YES;
        } else {
            s->idxPitchBytes = s->w;
            s->isLinear = NO;
            s->idxTex[slot] = [m->device newTextureWithDescriptor:desc];
        }
#else
        s->idxPitchBytes = s->w;
        s->isLinear = NO;
        s->idxTex[slot] = [m->device newTextureWithDescriptor:desc];
#endif
        if (m->loggedMode != 1u && s->idxTex[slot]) {
            m->loggedActive = YES;
            m->loggedMode = 1u;
            BOOL hasDL = NO;
            if (@available(iOS 17.0, *)) hasDL = m->displayLink != nil;
            float hr = current_edr_headroom(v, m);
            m->lastEdrHeadroom = hr;
            SDL_Log("d2r-metal: active (%s, mode=B-R8Uint, preset=%s, linear=%d, layer=%s, edr=%.2f, displayLink=%d, thermal=%s)",
                    m->device.name.UTF8String,
                    preset_to_name(effective_preset(m)),
                    s->isLinear ? 1 : 0,
                    m->layerLinear ? "RGBA16Float" : "BGRA8Unorm",
                    hr,
                    hasDL ? 1 : 0,
                    thermal_name(m->thermalState, m->lowPower));
        }
        return s->idxTex[slot] != nil;
    }

    MTLTextureDescriptor *desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint
                                                           width:s->w
                                                          height:s->h
                                                       mipmapped:NO];
    desc.storageMode = MTLStorageModeShared;
    desc.usage = MTLTextureUsageShaderRead;
    if (s->isLinear) {
        id<MTLBuffer> buf =
            [m->device newBufferWithLength:(NSUInteger)s->idxPitchBytes * s->h
                                   options:MTLResourceStorageModeShared];
        if (buf) {
            id<MTLTexture> tex = [buf newTextureWithDescriptor:desc
                                                        offset:0
                                                   bytesPerRow:s->idxPitchBytes];
            if (tex) {
                s->idxBuf[slot] = buf;
                s->idxTex[slot] = tex;
                return YES;
            }
        }
    }
    s->idxTex[slot] = [m->device newTextureWithDescriptor:desc];
    return s->idxTex[slot] != nil;
}

static BOOL ensure_rgba32_slot(D2RMetalRendererObj *m, D2RMetalSurfaceObj *s,
                               uint32_t slot) {
    if (s->rgbaTex[slot]) return YES;
    MTLTextureDescriptor *desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                           width:s->w
                                                          height:s->h
                                                       mipmapped:NO];
    desc.storageMode = MTLStorageModeShared;
    desc.usage = MTLTextureUsageShaderRead;
    s->rgbaTex[slot] = [m->device newTextureWithDescriptor:desc];
    return s->rgbaTex[slot] != nil;
}

static BOOL ensure_multipass_resources(D2RMetalRendererObj *m,
                                       uint32_t srcW, uint32_t srcH,
                                       uint32_t dstW, uint32_t dstH,
                                       BOOL wantMetalFX) {
    if (srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) return NO;
    BOOL useMetalFX = NO;

#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
    if (wantMetalFX && m->metalFXSupported &&
        dstW > srcW && dstH > srcH &&
        dstW <= srcW * 4u && dstH <= srcH * 4u) {
        if (!m->spatialScaler || m->mfxSrcW != srcW || m->mfxSrcH != srcH ||
            m->mfxDstW != dstW || m->mfxDstH != dstH) {
            m->spatialScaler = nil;
            MTLFXSpatialScalerDescriptor *sd = [[MTLFXSpatialScalerDescriptor alloc] init];
            sd.inputWidth = srcW;
            sd.inputHeight = srcH;
            sd.outputWidth = dstW;
            sd.outputHeight = dstH;
            sd.colorTextureFormat = MTLPixelFormatRGBA16Float;
            sd.outputTextureFormat = MTLPixelFormatRGBA16Float;
            sd.colorProcessingMode = MTLFXSpatialScalerColorProcessingModeLinear;
            m->spatialScaler = [sd newSpatialScalerWithDevice:m->device];
            m->mfxSrcW = srcW;
            m->mfxSrcH = srcH;
            m->mfxDstW = dstW;
            m->mfxDstH = dstH;
        }
        useMetalFX = m->spatialScaler != nil;
    }
#else
    (void)wantMetalFX;
#endif

    BOOL sameSrc = m->decodedTex && m->passSrcW == srcW && m->passSrcH == srcH;
    BOOL sameMfx = (useMetalFX == m->passForMetalFX) &&
                   (!useMetalFX || (m->upscaledTex && m->passDstW == dstW && m->passDstH == dstH));
    if (sameSrc && sameMfx) return YES;

    MTLTextureUsage colorExtraUsage = 0;
    MTLTextureUsage outExtraUsage = 0;
#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
    if (useMetalFX && m->spatialScaler) {
        colorExtraUsage = m->spatialScaler.colorTextureUsage;
        outExtraUsage = m->spatialScaler.outputTextureUsage;
    }
#endif

    if (!sameSrc || (useMetalFX && !sameMfx)) {
        MTLTextureDescriptor *decDesc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                               width:srcW
                                                              height:srcH
                                                           mipmapped:NO];
        decDesc.storageMode = MTLStorageModePrivate;
        decDesc.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead | colorExtraUsage;
        m->decodedTex = [m->device newTextureWithDescriptor:decDesc];
        if (!m->decodedTex) return NO;

        uint32_t bw1 = srcW / 4u; if (bw1 < 16u) bw1 = 16u;
        uint32_t bh1 = srcH / 4u; if (bh1 < 16u) bh1 = 16u;
        uint32_t bw2 = bw1 / 2u;  if (bw2 < 8u)  bw2 = 8u;
        uint32_t bh2 = bh1 / 2u;  if (bh2 < 8u)  bh2 = 8u;

        MTLTextureDescriptor *b1 =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                               width:bw1
                                                              height:bh1
                                                           mipmapped:NO];
        b1.storageMode = MTLStorageModePrivate;
        b1.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;

        MTLTextureDescriptor *b2 =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                               width:bw2
                                                              height:bh2
                                                           mipmapped:NO];
        b2.storageMode = MTLStorageModePrivate;
        b2.usage = MTLTextureUsageShaderWrite | MTLTextureUsageShaderRead;

        m->bloomDown1Tex = [m->device newTextureWithDescriptor:b1];
        m->bloomDown2Tex = [m->device newTextureWithDescriptor:b2];
        m->bloomUpTex    = [m->device newTextureWithDescriptor:b1];
        if (!m->bloomDown1Tex || !m->bloomDown2Tex || !m->bloomUpTex) return NO;
    }

    if (useMetalFX) {
        if (!m->upscaledTex || m->passDstW != dstW || m->passDstH != dstH) {
            MTLTextureDescriptor *upDesc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                                   width:dstW
                                                                  height:dstH
                                                               mipmapped:NO];
            upDesc.storageMode = MTLStorageModePrivate;
            upDesc.usage = MTLTextureUsageShaderRead | outExtraUsage;
            m->upscaledTex = [m->device newTextureWithDescriptor:upDesc];
        }
    } else {
        m->upscaledTex = nil;
    }

    m->passSrcW = srcW;
    m->passSrcH = srcH;
    m->passDstW = dstW;
    m->passDstH = dstH;
    m->passForMetalFX = useMetalFX && m->upscaledTex != nil;
    return YES;
}

static void sync_slot_resources(d2r_sdl_video *v, D2RMetalRendererObj *m,
                                D2RMetalSurfaceObj *s, uint32_t slot,
                                uint64_t *dirty_rows_out) {
    if (dirty_rows_out) *dirty_rows_out = 0;
    if (ensure_palette_slot(m, slot) && m->palDirty[slot]) {
        [m->palTex[slot] replaceRegion:MTLRegionMake2D(0, 0, 256, 1)
                           mipmapLevel:0
                             withBytes:v->last_pal.c
                           bytesPerRow:256 * sizeof(uint32_t)];
        m->palDirty[slot] = NO;
    }
    if (s->isIndexed8) {
        if (!s->cpuIdx8 || !ensure_idx8_slot(v, m, s, slot)) return;
        uint32_t y0 = s->slotY0[slot];
        uint32_t y1 = s->slotY1[slot];
        if (y1 > s->h) y1 = s->h;
        if (y0 < y1) {
            if (s->isLinear && s->idxBuf[slot]) {
                uint8_t *dst = (uint8_t *)s->idxBuf[slot].contents;
                if (s->idxPitchBytes == s->w) {
                    memcpy(dst + (size_t)y0 * s->w, s->cpuIdx8 + (size_t)y0 * s->w,
                           (size_t)(y1 - y0) * s->w);
                } else {
                    for (uint32_t y = y0; y < y1; ++y) {
                        memcpy(dst + (size_t)y * s->idxPitchBytes,
                               s->cpuIdx8 + (size_t)y * s->w, s->w);
                    }
                }
            } else {
                [s->idxTex[slot] replaceRegion:MTLRegionMake2D(0, y0, s->w, y1 - y0)
                                   mipmapLevel:0
                                     withBytes:s->cpuIdx8 + (size_t)y0 * s->w
                                   bytesPerRow:s->w];
            }
            if (dirty_rows_out) *dirty_rows_out = (uint64_t)(y1 - y0);
            s->slotY0[slot] = s->h;
            s->slotY1[slot] = 0;
        }
    } else if (s->cpuRgba32 && ensure_rgba32_slot(m, s, slot)) {
        if (s->rgbaDirty[slot]) {
            [s->rgbaTex[slot] replaceRegion:MTLRegionMake2D(0, 0, s->w, s->h)
                                mipmapLevel:0
                                  withBytes:s->cpuRgba32
                                bytesPerRow:s->w * sizeof(uint32_t)];
            s->rgbaDirty[slot] = NO;
            if (dirty_rows_out) *dirty_rows_out = s->h;
        }
    }
}

static void dispatch_2d(id<MTLComputeCommandEncoder> comp,
                        id<MTLComputePipelineState> pso,
                        uint32_t w, uint32_t h) {
    [comp setComputePipelineState:pso];
    MTLSize tg = MTLSizeMake(16, 16, 1);
    MTLSize grid = MTLSizeMake((w + 15u) / 16u, (h + 15u) / 16u, 1);
    [comp dispatchThreadgroups:grid threadsPerThreadgroup:tg];
}

static void encode_surface_pass(d2r_sdl_video *v, D2RMetalRendererObj *m,
                                D2RMetalSurfaceObj *s, id<MTLTexture> glideTex,
                                uint32_t srcW, uint32_t srcH, float glideGamma,
                                uint32_t slot, id<MTLCommandBuffer> cmd,
                                id<MTLTexture> targetTex, int pw, int ph,
                                BOOL offscreen_bgra8) {
    if (srcW == 0u || srcH == 0u) return;
    SDL_Rect part;
    (void)source_part(v, (int)srcW, (int)srcH, &part);
    d2r_host_view view;
    if (!current_view(v, part.w, part.h, &view)) return;

    int ww = 0, wh = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    if (ww <= 0 || wh <= 0 || pw <= 0 || ph <= 0) return;

    double kx = (double)pw / (double)ww;
    double ky = (double)ph / (double)wh;
    double fx = (double)view.dst_x * kx;
    double fy = (double)view.dst_y * ky;
    double fw = (double)view.dst_w * kx;
    double fh = (double)view.dst_h * ky;

    double crop_u0 = 0.0, crop_v0 = 0.0, crop_uw = 1.0, crop_vh = 1.0;
    if (fx < 0.0 || fy < 0.0 || fx + fw > (double)pw || fy + fh > (double)ph) {
        double cx0 = fx < 0.0 ? 0.0 : fx;
        double cy0 = fy < 0.0 ? 0.0 : fy;
        double cx1 = fx + fw > (double)pw ? (double)pw : fx + fw;
        double cy1 = fy + fh > (double)ph ? (double)ph : fy + fh;
        if (cx1 <= cx0 || cy1 <= cy0 || fw <= 0.0 || fh <= 0.0) return;
        crop_u0 = (cx0 - fx) / fw;
        crop_v0 = (cy0 - fy) / fh;
        crop_uw = (cx1 - cx0) / fw;
        crop_vh = (cy1 - cy0) / fh;
        fx = cx0; fy = cy0; fw = cx1 - cx0; fh = cy1 - cy0;
    }

    D2RMetalPreset preset = effective_preset(m);
    BOOL target_linear = (!offscreen_bgra8) && m->layerLinear;
    id<MTLRenderPipelineState> compositePso =
        target_linear ? m->pipeCompositeHdr : m->pipeCompositeSdr;

    id<MTLComputePipelineState> decodePso =
        (glideTex != nil) ? m->compDecodeRgba32 : m->compDecodePalette;
    BOOL can_multipass = (preset != D2R_PRESET_CLASSIC || target_linear) &&
                         compositePso && decodePso && m->compBloomDownPre &&
                         m->compBloomDown && m->compBloomUp;

    uint32_t dstW_px = (uint32_t)llround(fw);
    uint32_t dstH_px = (uint32_t)llround(fh);
    if (dstW_px < 1u) dstW_px = 1u;
    if (dstH_px < 1u) dstH_px = 1u;

    BOOL has_input = (glideTex != nil) ||
                     (s != nil && ((s->isIndexed8 && s->idxTex[slot] && m->palTex[slot]) ||
                                   (!s->isIndexed8 && s->rgbaTex[slot])));
    BOOL use_multipass = NO;
    BOOL use_metalfx = NO;
    if (can_multipass && has_input) {
        BOOL wantFX = (preset == D2R_PRESET_ENHANCED) && !offscreen_bgra8 &&
                      crop_uw > 0.999 && crop_vh > 0.999;
        if (ensure_multipass_resources(m, (uint32_t)part.w, (uint32_t)part.h,
                                       dstW_px, dstH_px, wantFX)) {
            use_multipass = YES;
            use_metalfx = wantFX && m->passForMetalFX && m->upscaledTex != nil;
        }
    }

    if (use_multipass) {
        id<MTLComputeCommandEncoder> comp = [cmd computeCommandEncoder];
        if (comp) {
            D2RDecodeUniforms du;
            memset(&du, 0, sizeof du);
            du.src_rect[0] = (uint32_t)part.x;
            du.src_rect[1] = (uint32_t)part.y;
            du.src_rect[2] = (uint32_t)part.w;
            du.src_rect[3] = (uint32_t)part.h;
            du.tex_size[0] = srcW;
            du.tex_size[1] = srcH;
            du.bottom_up = (glideTex == nil && s && s->isIndexed8 && s->bottomUp) ? 1u : 0u;
            du.enable_deband = (glideTex == nil && preset != D2R_PRESET_CLASSIC) ? 1u : 0u;
            du.deband_threshold = 0.026f;
            du.emissive_threshold = 0.40f;
            du.gamma_exp = (glideTex != nil && glideGamma > 0.01f) ? glideGamma : 1.0f;
            id<MTLTexture> glut = nil;
            BOOL useGlut = NO;
            if (glideTex != nil && m->glide) {
                pthread_mutex_lock(&m->glide->lock);
                glut = m->glide->gammaLutTex;
                useGlut = m->glide->hasGammaLut && glut != nil;
                pthread_mutex_unlock(&m->glide->lock);
            }
            if (!glut && m->glide) glut = m->glide->dummyPalTex;
            du.use_gamma_lut = useGlut ? 1u : 0u;

            if (glideTex != nil) {
                [comp setBytes:&du length:sizeof du atIndex:0];
                [comp setTexture:glideTex atIndex:0];
                [comp setTexture:m->decodedTex atIndex:1];
                [comp setTexture:glut atIndex:2];
                dispatch_2d(comp, m->compDecodeRgba32, (uint32_t)part.w, (uint32_t)part.h);
            } else if (s && s->isIndexed8) {
                [comp setBytes:&du length:sizeof du atIndex:0];
                [comp setTexture:s->idxTex[slot] atIndex:0];
                [comp setTexture:m->palTex[slot] atIndex:1];
                [comp setTexture:m->decodedTex atIndex:2];
                dispatch_2d(comp, m->compDecodePalette, (uint32_t)part.w, (uint32_t)part.h);
            } else if (s) {
                du.use_gamma_lut = 0u;
                [comp setBytes:&du length:sizeof du atIndex:0];
                [comp setTexture:s->rgbaTex[slot] atIndex:0];
                [comp setTexture:m->decodedTex atIndex:1];
                [comp setTexture:(glut ? glut : m->palTex[slot]) atIndex:2];
                dispatch_2d(comp, m->compDecodeRgba32, (uint32_t)part.w, (uint32_t)part.h);
            }

            if (preset != D2R_PRESET_CLASSIC) {
                D2RBloomUniforms bu;
                bu.inv_src_size[0] = 1.0f / (float)part.w;
                bu.inv_src_size[1] = 1.0f / (float)part.h;
                bu.radius = 1.25f;
                bu.intensity = 1.0f;
                [comp setBytes:&bu length:sizeof bu atIndex:0];
                [comp setTexture:m->decodedTex atIndex:0];
                [comp setTexture:m->bloomDown1Tex atIndex:1];
                dispatch_2d(comp, m->compBloomDownPre,
                            (uint32_t)m->bloomDown1Tex.width,
                            (uint32_t)m->bloomDown1Tex.height);

                bu.inv_src_size[0] = 1.0f / (float)m->bloomDown1Tex.width;
                bu.inv_src_size[1] = 1.0f / (float)m->bloomDown1Tex.height;
                bu.radius = 1.35f;
                [comp setBytes:&bu length:sizeof bu atIndex:0];
                [comp setTexture:m->bloomDown1Tex atIndex:0];
                [comp setTexture:m->bloomDown2Tex atIndex:1];
                dispatch_2d(comp, m->compBloomDown,
                            (uint32_t)m->bloomDown2Tex.width,
                            (uint32_t)m->bloomDown2Tex.height);

                bu.inv_src_size[0] = 1.0f / (float)m->bloomDown2Tex.width;
                bu.inv_src_size[1] = 1.0f / (float)m->bloomDown2Tex.height;
                bu.radius = 1.45f;
                bu.intensity = 1.0f;
                [comp setBytes:&bu length:sizeof bu atIndex:0];
                [comp setTexture:m->bloomDown1Tex atIndex:0];
                [comp setTexture:m->bloomDown2Tex atIndex:1];
                [comp setTexture:m->bloomUpTex atIndex:2];
                dispatch_2d(comp, m->compBloomUp,
                            (uint32_t)m->bloomUpTex.width,
                            (uint32_t)m->bloomUpTex.height);
            }
            [comp endEncoding];
        }

#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
        if (use_metalfx && m->spatialScaler) {
            m->spatialScaler.inputContentWidth = (NSUInteger)part.w;
            m->spatialScaler.inputContentHeight = (NSUInteger)part.h;
            m->spatialScaler.colorTexture = m->decodedTex;
            m->spatialScaler.outputTexture = m->upscaledTex;
            [m->spatialScaler encodeToCommandBuffer:cmd];
        }
#endif
    }

    float hr = current_edr_headroom(v, m);
    m->lastEdrHeadroom = hr;
    m->lastUsedMetalFX = use_metalfx;

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = targetTex;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);

    id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:rp];
    if (!enc) return;

    MTLViewport vp = {fx, fy, fw, fh, 0.0, 1.0};
    [enc setViewport:vp];

    if (use_multipass) {
        D2RCompositeUniforms cu;
        memset(&cu, 0, sizeof cu);
        cu.uv_rect[0] = (float)crop_u0;
        cu.uv_rect[1] = (float)crop_v0;
        cu.uv_rect[2] = (float)crop_uw;
        cu.uv_rect[3] = (float)crop_vh;
        cu.src_size[0] = (float)part.w;
        cu.src_size[1] = (float)part.h;
        cu.dst_size[0] = (float)fw;
        cu.dst_size[1] = (float)fh;
        cu.bottom_up = 0u;
        cu.mode = (uint32_t)preset;
        cu.use_upscaled_tex = use_metalfx ? 1u : 0u;
        cu.output_linear = target_linear ? 1u : 0u;
        cu.edr_headroom = hr;
        cu.frame_index = m->frameCounter++;
        cu.time_sec = (float)((double)(SDL_GetTicksNS() - m->startTicksNS) / 1e9);

        switch (preset) {
        case D2R_PRESET_ENHANCED:
            cu.bloom_strength = 0.24f;
            cu.sharpen_strength = use_metalfx ? 0.24f : 0.14f;
            cu.vignette_strength = 0.055f;
            break;
        case D2R_PRESET_PIXELART:
            cu.bloom_strength = 0.18f;
            cu.sharpen_strength = 0.10f;
            cu.vignette_strength = 0.03f;
            break;
        case D2R_PRESET_CRT:
            cu.bloom_strength = 0.26f;
            cu.sharpen_strength = 0.0f;
            cu.vignette_strength = 0.08f;
            break;
        case D2R_PRESET_CLASSIC:
        default:
            cu.bloom_strength = 0.0f;
            cu.sharpen_strength = 0.0f;
            cu.vignette_strength = 0.0f;
            break;
        }

        [enc setRenderPipelineState:compositePso];
        [enc setVertexBytes:&cu length:sizeof cu atIndex:0];
        [enc setFragmentBytes:&cu length:sizeof cu atIndex:0];
        [enc setFragmentTexture:(use_metalfx ? m->upscaledTex : m->decodedTex) atIndex:0];
        [enc setFragmentTexture:(m->bloomUpTex ? m->bloomUpTex : m->decodedTex) atIndex:1];
        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [enc endEncoding];
        return;
    }

    // Legacy single-pass Classic fallback (SDR BGRA8Unorm only)
    D2RPresentUniforms u;
    memset(&u, 0, sizeof u);
    u.uv_rect[0] = (float)(((double)part.x + crop_u0 * (double)part.w) / (double)srcW);
    u.uv_rect[1] = (float)(((double)part.y + crop_v0 * (double)part.h) / (double)srcH);
    u.uv_rect[2] = (float)((crop_uw * (double)part.w) / (double)srcW);
    u.uv_rect[3] = (float)((crop_vh * (double)part.h) / (double)srcH);
    u.tex_size[0] = (float)srcW;
    u.tex_size[1] = (float)srcH;
    u.dst_size[0] = (float)fw;
    u.dst_size[1] = (float)fh;
    u.bottom_up = (glideTex == nil && s && s->isIndexed8 && s->bottomUp) ? 1u : 0u;

    [enc setVertexBytes:&u length:sizeof u atIndex:0];
    if (glideTex != nil && m->pipeRgba32) {
        [enc setRenderPipelineState:m->pipeRgba32];
        [enc setFragmentTexture:glideTex atIndex:0];
    } else if (s && s->isIndexed8 && s->idxTex[slot] && m->palTex[slot] && m->pipeModeB) {
        [enc setRenderPipelineState:m->pipeModeB];
        [enc setFragmentBytes:&u length:sizeof u atIndex:0];
        [enc setFragmentTexture:s->idxTex[slot] atIndex:0];
        [enc setFragmentTexture:m->palTex[slot] atIndex:1];
    } else if (s && s->rgbaTex[slot] && m->pipeRgba32) {
        [enc setRenderPipelineState:m->pipeRgba32];
        [enc setFragmentTexture:s->rgbaTex[slot] atIndex:0];
    } else {
        [enc endEncoding];
        return;
    }
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
}

static void render_drawable_frame(d2r_sdl_video *v, D2RMetalRendererObj *m,
                                id<CAMetalDrawable> drawable) {
    if (!v || !m) return;
    dispatch_semaphore_t sem = m->inflightSem;
    D2RMetalSurfaceObj *s = nil;
    id<MTLTexture> glideTex = nil;
    uint32_t srcW = 0u, srcH = 0u;
    float glideGamma = 1.0f;
    if (!drawable || atomic_load(&v->background) ||
        !current_frame_source(v, m, &s, &glideTex, &srcW, &srcH, &glideGamma)) {
        if (sem) dispatch_semaphore_signal(sem);
        return;
    }

    Uint64 t0 = SDL_GetTicksNS();
    uint32_t slot = v->slot_cursor;
    v->slot_cursor = (slot + 1u) % D2R_METAL_INFLIGHT;
    uint64_t dirty_rows = 0;
    d2r_sdl_video *videoRef = v;
    BOOL committed = NO;

    @autoreleasepool {
        sync_layer_drawable_size(v, m);
        int dw = (int)drawable.texture.width;
        int dh = (int)drawable.texture.height;
        if (dw > 0 && dh > 0) {
            if (!glideTex && s) sync_slot_resources(v, m, s, slot, &dirty_rows);
            id<MTLCommandBuffer> cmd = [m->queue commandBuffer];
            if (cmd) {
                encode_surface_pass(v, m, s, glideTex, srcW, srcH, glideGamma,
                                    slot, cmd, drawable.texture, dw, dh, NO);
                [cmd presentDrawable:drawable];
                [cmd addCompletedHandler:^(id<MTLCommandBuffer> _Nonnull cb) {
                    if (cb.GPUEndTime > cb.GPUStartTime) {
                        uint64_t gpu_us = (uint64_t)((cb.GPUEndTime - cb.GPUStartTime) * 1e6);
                        atomic_fetch_add(&videoRef->stat_gpu_us, gpu_us);
                    }
                    dispatch_semaphore_signal(sem);
                }];
                [cmd commit];
                committed = YES;
            }
        }
    }
    if (!committed) dispatch_semaphore_signal(sem);

    uint8_t modeId = glideTex ? 2u : 1u;
    const char *modeName = glideTex ? "Glide-Metal" : "B-R8Uint";
    if (glideTex && m->loggedMode != modeId) {
        m->loggedActive = YES;
        m->loggedMode = modeId;
        BOOL hasDL = NO;
        if (@available(iOS 17.0, macOS 14.0, *)) hasDL = m->displayLink != nil;
        float hr = current_edr_headroom(v, m);
        m->lastEdrHeadroom = hr;
        SDL_Log("d2r-metal: active (%s, mode=%s, preset=%s, linear=%d, layer=%s, edr=%.2f, displayLink=%d, thermal=%s)",
                m->device.name.UTF8String,
                modeName,
                preset_to_name(effective_preset(m)),
                0,
                m->layerLinear ? "RGBA16Float" : "BGRA8Unorm",
                hr,
                hasDL ? 1 : 0,
                thermal_name(m->thermalState, m->lowPower));
    }

    Uint64 t1 = SDL_GetTicksNS();
    uint64_t cpu_us = (t1 >= t0) ? (t1 - t0) / 1000u : 0u;
    uint64_t nframes = atomic_fetch_add(&v->stat_frames, 1u) + 1u;
    atomic_fetch_add(&v->stat_cpu_us, cpu_us);
    atomic_fetch_add(&v->stat_dirty_rows, dirty_rows);
    if (nframes == 120u || (nframes % 300u) == 0u) {
        uint32_t prev = atomic_exchange(&v->stat_last_logged, (uint32_t)nframes);
        double win = (nframes > prev) ? (double)(nframes - prev) : 1.0;
        uint64_t c = atomic_exchange(&v->stat_cpu_us, 0u);
        uint64_t g = atomic_exchange(&v->stat_gpu_us, 0u);
        uint64_t r = atomic_exchange(&v->stat_dirty_rows, 0u);
        SDL_Log("d2r-metal: frames=%llu mode=%s avg_cpu_ms=%.2f avg_gpu_ms=%.2f avg_dirty_rows=%.1f metalfx=%d edr=%.2f preset=%s thermal=%s",
                (unsigned long long)nframes,
                modeName,
                (double)c / (win * 1000.0),
                (double)g / (win * 1000.0),
                (double)r / win,
                m->lastUsedMetalFX ? 1 : 0,
                m->lastEdrHeadroom,
                preset_to_name(effective_preset(m)),
                thermal_name(m->thermalState, m->lowPower));
    }
}

@implementation D2RMetalDisplayLinkTarget
- (void)metalDisplayLink:(CAMetalDisplayLink *)link needsUpdate:(CAMetalDisplayLinkUpdate *)update {
    (void)link;
    d2r_sdl_video *v = video;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !atomic_load(&m->needsPresent) || atomic_load(&v->background)) return;
    if (!current_frame_source(v, m, NULL, NULL, NULL, NULL, NULL)) return;
    if (dispatch_semaphore_wait(m->inflightSem, DISPATCH_TIME_NOW) != 0)
        return;
    atomic_store(&m->needsPresent, 0);
    id<CAMetalDrawable> drawable = update.drawable;
    if (!drawable) {
        dispatch_semaphore_signal(m->inflightSem);
        return;
    }
    render_drawable_frame(v, m, drawable);
}
@end

static int metal_create_surface(void *ctx, uint32_t w, uint32_t h) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || w == 0 || h == 0 || w > 16384u || h > 16384u) return 0;

    for (int i = 0; i < D2R_METAL_MAX_SURFACES; i++) {
        if (m->surf[i] && m->surf[i]->live) continue;
        D2RMetalSurfaceObj *s = [[D2RMetalSurfaceObj alloc] init];
        s->live = YES;
        s->w = w;
        s->h = h;
        for (int k = 0; k < D2R_METAL_INFLIGHT; k++) {
            s->slotY0[k] = 0;
            s->slotY1[k] = h;
        }
        m->surf[i] = s;
        return i + 1;
    }
    SDL_Log("d2r-metal: surface table full (%d)", D2R_METAL_MAX_SURFACES);
    return 0;
}

static void metal_destroy_surface(void *ctx, int handle) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || handle < 1 || handle > D2R_METAL_MAX_SURFACES) return;
    D2RMetalSurfaceObj *s = m->surf[handle - 1];
    if (!s || !s->live) return;
    s->live = NO;
    m->surf[handle - 1] = nil;
    if (v->front == handle) v->front = 0;
}

static void metal_set_palette(void *ctx, const d2r_palette *pal) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !pal) return;
    if (v->has_pal && memcmp(&v->last_pal, pal, sizeof *pal) == 0)
        return;
    v->last_pal = *pal;
    v->has_pal = 1;
    for (int k = 0; k < D2R_METAL_INFLIGHT; k++) m->palDirty[k] = YES;
}

static void metal_upload_indices(void *ctx, int handle, const uint32_t *src32,
                                 uint32_t src_pitch_px, const d2r_rect *r) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || handle < 1 || handle > D2R_METAL_MAX_SURFACES || !src32 || !r)
        return;
    D2RMetalSurfaceObj *s = m->surf[handle - 1];
    if (!s || !s->live) return;

    uint32_t x = r->x, y = r->y, w = r->w, h = r->h;
    if (!w || !h || x >= s->w || y >= s->h) return;
    if (w > s->w - x) w = s->w - x;
    if (h > s->h - y) h = s->h - y;

    if (!s->cpuRgba32) {
        s->cpuRgba32 = calloc((size_t)s->w * s->h, sizeof(uint32_t));
        if (!s->cpuRgba32) return;
    }
    s->isIndexed8 = NO;
    uint32_t pitch = src_pitch_px ? src_pitch_px : s->w;
    for (uint32_t row = 0; row < h; ++row) {
        memcpy(s->cpuRgba32 + (size_t)(y + row) * s->w + x,
               src32 + (size_t)(y + row) * pitch + x,
               (size_t)w * sizeof(uint32_t));
    }
    for (int k = 0; k < D2R_METAL_INFLIGHT; k++) s->rgbaDirty[k] = YES;
}

static void metal_upload_indexed8(void *ctx, int handle, const uint8_t *src8,
                                  uint32_t src_pitch_bytes, const d2r_rect *r,
                                  int bottom_up) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || handle < 1 || handle > D2R_METAL_MAX_SURFACES || !src8 || !r)
        return;
    D2RMetalSurfaceObj *s = m->surf[handle - 1];
    if (!s || !s->live) return;

    uint32_t x = r->x, y = r->y, w = r->w, h = r->h;
    if (!w || !h || x >= s->w || y >= s->h) return;
    if (w > s->w - x) w = s->w - x;
    if (h > s->h - y) h = s->h - y;

    if (!s->cpuIdx8) {
        s->cpuIdx8 = calloc((size_t)s->w * s->h, 1);
        if (!s->cpuIdx8) return;
    }
    BOOL flip = bottom_up != 0;
    BOOL full_reset = !s->isIndexed8 || s->bottomUp != flip;
    s->isIndexed8 = YES;
    s->bottomUp = flip;
    uint32_t pitch = src_pitch_bytes ? src_pitch_bytes : s->w;
    if (x == 0 && w == s->w && pitch == s->w) {
        memcpy(s->cpuIdx8 + (size_t)y * s->w, src8 + (size_t)y * pitch,
               (size_t)h * s->w);
    } else {
        for (uint32_t row = 0; row < h; ++row) {
            memcpy(s->cpuIdx8 + (size_t)(y + row) * s->w + x,
                   src8 + (size_t)(y + row) * pitch + x, w);
        }
    }
    for (int k = 0; k < D2R_METAL_INFLIGHT; k++) {
        if (full_reset) {
            s->slotY0[k] = 0;
            s->slotY1[k] = s->h;
        } else {
            if (y < s->slotY0[k]) s->slotY0[k] = y;
            if (y + h > s->slotY1[k]) s->slotY1[k] = y + h;
        }
    }
}

static void metal_present(void *ctx, int handle) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->layer || atomic_load(&v->background) ||
        handle < 1 || handle > D2R_METAL_MAX_SURFACES)
        return;
    D2RMetalSurfaceObj *s = m->surf[handle - 1];
    if (!s || !s->live) return;
    v->front = handle;

    if (@available(iOS 17.0, macOS 14.0, *)) {
        if (m->displayLink) {
            // Non-blocking: CAMetalDisplayLink renders on next display vsync with zero stall.
            sync_layer_drawable_size(v, m);
            atomic_store(&m->needsPresent, 1);
            return;
        }
    }

    int ww = 0, wh = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    if (ww <= 0 || wh <= 0) return;

    if (dispatch_semaphore_wait(
            m->inflightSem, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0)
        return;

    id<CAMetalDrawable> drawable = nil;
    @autoreleasepool {
        drawable = [m->layer nextDrawable];
    }
    if (!drawable) {
        dispatch_semaphore_signal(m->inflightSem);
        return;
    }
    render_drawable_frame(v, m, drawable);
}

int d2r_sdl_video_redraw(d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->layer || atomic_load(&v->background)) return 0;
    if (!current_frame_source(v, m, NULL, NULL, NULL, NULL, NULL)) return 0;

    if (@available(iOS 17.0, macOS 14.0, *)) {
        if (m->displayLink) {
            atomic_store(&m->needsPresent, 1);
            return 1;
        }
    }

    int ww = 0, wh = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    if (ww <= 0 || wh <= 0) return 0;
    if (dispatch_semaphore_wait(
            m->inflightSem, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0)
        return 0;
    id<CAMetalDrawable> drawable = nil;
    @autoreleasepool {
        drawable = [m->layer nextDrawable];
    }
    if (!drawable) {
        dispatch_semaphore_signal(m->inflightSem);
        return 0;
    }
    render_drawable_frame(v, m, drawable);
    return 1;
}

d2r_video_backend *d2r_sdl_video_backend(d2r_sdl_video *v) {
    static d2r_video_backend vt = {
        "metal", NULL,
        metal_create_surface, metal_destroy_surface, metal_set_palette,
        metal_upload_indices, metal_present,
    };
    if (!v) return NULL;
    vt.ctx = v;
    return &vt;
}

d2r_video_upload_indexed8_fn d2r_sdl_video_indexed8_fn(d2r_sdl_video *v) {
    (void)v;
    return metal_upload_indexed8;
}

d2r_sdl_video *d2r_sdl_video_create(const char *title, int game_w, int game_h,
                                    int win_w, int win_h,
                                    char *err, size_t errlen) {
    return d2r_sdl_video_create_ex(title, game_w, game_h, win_w, win_h, 0,
                                   err, errlen);
}

d2r_sdl_video *d2r_sdl_video_create_ex(const char *title, int game_w, int game_h,
                                       int win_w, int win_h, unsigned flags,
                                       char *err, size_t errlen) {
    if (err && errlen) err[0] = '\0';
    if (game_w <= 0 || game_h <= 0) {
        if (err) snprintf(err, errlen, "bad game mode %dx%d", game_w, game_h);
        return NULL;
    }
    if (win_w <= 0 || win_h <= 0) {
        win_w = game_w * 2;
        win_h = game_h * 2;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        if (err) snprintf(err, errlen, "SDL_Init: %s", SDL_GetError());
        return NULL;
    }

    d2r_sdl_video *v = calloc(1, sizeof *v);
    if (!v) {
        if (err) snprintf(err, errlen, "out of memory");
        SDL_Quit();
        return NULL;
    }

    SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_METAL;
    if (flags & D2R_SDL_VIDEO_HIGH_DENSITY) window_flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (flags & D2R_SDL_VIDEO_BORDERLESS) window_flags |= SDL_WINDOW_BORDERLESS;

    v->window = SDL_CreateWindow(title ? title : "d2r_host", win_w, win_h,
                                 window_flags);
    if (!v->window) {
        if (err) snprintf(err, errlen, "window: %s", SDL_GetError());
        d2r_sdl_video_destroy(v);
        return NULL;
    }
    SDL_StartTextInput(v->window);
    return v;
}

static id<MTLRenderPipelineState> make_render_pso(id<MTLDevice> dev,
                                                  id<MTLLibrary> lib,
                                                  NSString *vertName,
                                                  NSString *fragName,
                                                  MTLPixelFormat fmt,
                                                  char *err, size_t errlen) {
    id<MTLFunction> vf = [lib newFunctionWithName:vertName];
    id<MTLFunction> ff = [lib newFunctionWithName:fragName];
    if (!vf || !ff) {
        if (err) snprintf(err, errlen, "missing Metal shader %s / %s",
                          vertName.UTF8String, fragName.UTF8String);
        return nil;
    }
    MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = vf;
    desc.fragmentFunction = ff;
    desc.colorAttachments[0].pixelFormat = fmt;
    NSError *nserr = nil;
    id<MTLRenderPipelineState> pso =
        [dev newRenderPipelineStateWithDescriptor:desc error:&nserr];
    if (!pso && err) {
        snprintf(err, errlen, "pipeline %s: %s", fragName.UTF8String,
                 nserr ? nserr.localizedDescription.UTF8String : "failed");
    }
    return pso;
}

static id<MTLComputePipelineState> make_compute_pso(id<MTLDevice> dev,
                                                    id<MTLLibrary> lib,
                                                    NSString *kernName) {
    id<MTLFunction> kf = [lib newFunctionWithName:kernName];
    if (!kf) return nil;
    NSError *nserr = nil;
    id<MTLComputePipelineState> pso =
        [dev newComputePipelineStateWithFunction:kf error:&nserr];
    if (!pso) {
        SDL_Log("d2r-metal: compute shader %s skipped: %s", kernName.UTF8String,
                nserr ? nserr.localizedDescription.UTF8String : "failed");
    }
    return pso;
}

static id<MTLRenderPipelineState> make_glide_pso(id<MTLDevice> dev,
                                                 id<MTLLibrary> lib,
                                                 uint32_t blendMode,
                                                 char *err, size_t errlen) {
    id<MTLFunction> vf = [lib newFunctionWithName:@"d2r_glide_vertex"];
    id<MTLFunction> ff = [lib newFunctionWithName:@"d2r_glide_fragment"];
    if (!vf || !ff) {
        if (err) snprintf(err, errlen, "missing Glide Metal shader functions");
        return nil;
    }
    MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = vf;
    desc.fragmentFunction = ff;
    MTLRenderPipelineColorAttachmentDescriptor *att = desc.colorAttachments[0];
    att.pixelFormat = MTLPixelFormatRGBA16Float;
    if (blendMode == D2R_GLIDE_BLEND_ADD) {
        att.blendingEnabled = YES;
        att.rgbBlendOperation = MTLBlendOperationAdd;
        att.alphaBlendOperation = MTLBlendOperationAdd;
        att.sourceRGBBlendFactor = MTLBlendFactorOne;
        att.destinationRGBBlendFactor = MTLBlendFactorOne;
        att.sourceAlphaBlendFactor = MTLBlendFactorOne;
        att.destinationAlphaBlendFactor = MTLBlendFactorZero;
    } else if (blendMode == D2R_GLIDE_BLEND_MUL) {
        att.blendingEnabled = YES;
        att.rgbBlendOperation = MTLBlendOperationAdd;
        att.alphaBlendOperation = MTLBlendOperationAdd;
        att.sourceRGBBlendFactor = MTLBlendFactorZero;
        att.destinationRGBBlendFactor = MTLBlendFactorSourceColor;
        att.sourceAlphaBlendFactor = MTLBlendFactorOne;
        att.destinationAlphaBlendFactor = MTLBlendFactorZero;
    } else if (blendMode == D2R_GLIDE_BLEND_ALPHA) {
        att.blendingEnabled = YES;
        att.rgbBlendOperation = MTLBlendOperationAdd;
        att.alphaBlendOperation = MTLBlendOperationAdd;
        att.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
        att.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        att.sourceAlphaBlendFactor = MTLBlendFactorOne;
        att.destinationAlphaBlendFactor = MTLBlendFactorZero;
    } else {
        att.blendingEnabled = NO;
    }
    NSError *nserr = nil;
    id<MTLRenderPipelineState> pso = [dev newRenderPipelineStateWithDescriptor:desc error:&nserr];
    if (!pso && err) {
        snprintf(err, errlen, "glide pipeline %u: %s", blendMode,
                 nserr ? nserr.localizedDescription.UTF8String : "failed");
    }
    return pso;
}

static float glide_f16_to_f32(uint16_t h) {
    uint32_t s = (uint32_t)(h & 0x8000u) << 16;
    uint32_t e = (h >> 10) & 0x1fu;
    uint32_t m = h & 0x3ffu;
    uint32_t bits;
    if (e == 0u) {
        if (m == 0u) {
            bits = s;
        } else {
            int32_t ee = 0;
            while ((m & 0x400u) == 0u) { m <<= 1; ee--; }
            ee += 113;
            m &= ~0x400u;
            bits = s | ((uint32_t)ee << 23) | (m << 13);
        }
    } else if (e == 31u) {
        bits = s | 0x7f800000u | (m << 13);
    } else {
        bits = s | ((e + 112u) << 23) | (m << 13);
    }
    float f = 0.0f;
    memcpy(&f, &bits, 4);
    return f;
}

static uint16_t glide_f32_to_f16(float x) {
    uint32_t bits = 0u;
    memcpy(&bits, &x, 4);
    uint16_t s = (uint16_t)((bits >> 16) & 0x8000u);
    int32_t e = (int32_t)((bits >> 23) & 0xffu) - 112;
    uint32_t m = bits & 0x7fffffu;
    if (e <= 0) {
        if (e < -10) return s;
        m = (m | 0x800000u) >> (1 - e);
        return (uint16_t)(s | (m >> 13));
    }
    if (e >= 31) return (uint16_t)(s | 0x7bffu);
    return (uint16_t)(s | ((uint32_t)e << 10) | (m >> 13));
}

static BOOL ensure_glide_dummies(D2RMetalRendererObj *m) {
    D2RMetalGlideObj *gl = m->glide;
    if (!gl || !m->device) return NO;
    if (!gl->dummyIdxTex) {
        MTLTextureDescriptor *d =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint
                                                               width:1 height:1 mipmapped:NO];
        d.storageMode = MTLStorageModeShared;
        d.usage = MTLTextureUsageShaderRead;
        gl->dummyIdxTex = [m->device newTextureWithDescriptor:d];
        uint8_t zero = 0u;
        if (gl->dummyIdxTex) {
            [gl->dummyIdxTex replaceRegion:MTLRegionMake2D(0, 0, 1, 1)
                               mipmapLevel:0 withBytes:&zero bytesPerRow:1];
        }
    }
    if (!gl->dummyPalTex) {
        MTLTextureDescriptor *d =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                               width:256 height:1 mipmapped:NO];
        d.storageMode = MTLStorageModeShared;
        d.usage = MTLTextureUsageShaderRead;
        gl->dummyPalTex = [m->device newTextureWithDescriptor:d];
        if (gl->dummyPalTex) {
            uint32_t rgba[256];
            for (uint32_t i = 0; i < 256u; i++)
                rgba[i] = i | (i << 8) | (i << 16) | (0xffu << 24);
            [gl->dummyPalTex replaceRegion:MTLRegionMake2D(0, 0, 256, 1)
                               mipmapLevel:0 withBytes:rgba bytesPerRow:256 * 4u];
        }
    }
    if (!gl->dummyRgbTex) {
        MTLTextureDescriptor *d =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                               width:1 height:1 mipmapped:NO];
        d.storageMode = MTLStorageModeShared;
        d.usage = MTLTextureUsageShaderRead;
        gl->dummyRgbTex = [m->device newTextureWithDescriptor:d];
        uint32_t white = 0xffffffffu;
        if (gl->dummyRgbTex) {
            [gl->dummyRgbTex replaceRegion:MTLRegionMake2D(0, 0, 1, 1)
                               mipmapLevel:0 withBytes:&white bytesPerRow:4];
        }
    }
    if (!gl->gammaLutTex && gl->dummyPalTex) {
        gl->gammaLutTex = gl->dummyPalTex;
    }
    return gl->dummyIdxTex && gl->dummyPalTex && gl->dummyRgbTex;
}

static int glide_open_window(void *ctx, uint32_t w, uint32_t h) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide || !m->device || w == 0u || h == 0u || w > 4096u || h > 4096u)
        return 0;
    d2r_sdl_video_drain_gpu(v);
    D2RMetalGlideObj *gl = m->glide;
    @autoreleasepool {
        id<MTLTexture> newRts[D2R_GLIDE_RTS];
        MTLTextureDescriptor *desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                               width:w height:h mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        for (uint32_t i = 0; i < D2R_GLIDE_RTS; i++) {
            newRts[i] = [m->device newTextureWithDescriptor:desc];
            if (!newRts[i]) return 0;
        }
        pthread_mutex_lock(&gl->lock);
        for (uint32_t i = 0; i < D2R_GLIDE_RTS; i++) {
            gl->rtTex[i] = newRts[i];
        }
        gl->w = w;
        gl->h = h;
        gl->activeW = 0u;
        gl->activeH = 0u;
        gl->activeRt = nil;
        gl->lastSubmittedRt = nil;
        gl->active = YES;
        pthread_mutex_unlock(&gl->lock);

        gl->vertCount = 0u;
        gl->batchCount = 0u;
        [gl->batchTextures removeAllObjects];
        [gl->batchPalettes removeAllObjects];
        [gl->texCache removeAllObjects];
        gl->curPalTex = nil;
        gl->hasClear = NO;
        ensure_glide_dummies(m);
        return 1;
    }
}

static void glide_close_window(void *ctx) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide) return;
    d2r_sdl_video_drain_gpu(v);
    D2RMetalGlideObj *gl = m->glide;
    pthread_mutex_lock(&gl->lock);
    gl->active = NO;
    gl->activeRt = nil;
    gl->lastSubmittedRt = nil;
    gl->activeW = 0u;
    gl->activeH = 0u;
    pthread_mutex_unlock(&gl->lock);
    gl->vertCount = 0u;
    gl->batchCount = 0u;
    [gl->batchTextures removeAllObjects];
    [gl->batchPalettes removeAllObjects];
    gl->hasClear = NO;
}

static void glide_set_palette(void *ctx, const uint32_t argb[256]) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide || !m->device || !argb) return;
    D2RMetalGlideObj *gl = m->glide;
    uint32_t rgba[256];
    for (int i = 0; i < 256; i++) {
        uint32_t c = argb[i];
        uint32_t r = (c >> 16) & 0xffu;
        uint32_t g8 = (c >> 8) & 0xffu;
        uint32_t b = c & 0xffu;
        rgba[i] = r | (g8 << 8) | (b << 16) | (0xffu << 24);
    }
    @autoreleasepool {
        uint64_t lastSeq = gl->palWriteSeq > gl->palUsedSeq ? gl->palWriteSeq : gl->palUsedSeq;
        BOOL canReuse = (gl->curPalTex != nil) &&
                        (gl->swapSeq >= lastSeq + D2R_GLIDE_RTS);
        if (!canReuse) {
            MTLTextureDescriptor *desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                   width:256 height:1 mipmapped:NO];
            desc.storageMode = MTLStorageModeShared;
            desc.usage = MTLTextureUsageShaderRead;
            id<MTLTexture> pt = [m->device newTextureWithDescriptor:desc];
            if (!pt) return;
            gl->curPalTex = pt;
        }
        [gl->curPalTex replaceRegion:MTLRegionMake2D(0, 0, 256, 1)
                         mipmapLevel:0
                           withBytes:rgba
                         bytesPerRow:256 * sizeof(uint32_t)];
        gl->palWriteSeq = gl->swapSeq;
    }
}

static void glide_set_gamma(void *ctx, float gamma_exp) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide) return;
    if (gamma_exp < 0.35f) gamma_exp = 0.35f;
    if (gamma_exp > 2.50f) gamma_exp = 2.50f;
    pthread_mutex_lock(&m->glide->lock);
    m->glide->gammaExp = gamma_exp;
    pthread_mutex_unlock(&m->glide->lock);
    atomic_store(&m->needsPresent, 1);
}

static void glide_set_gamma_table(void *ctx, const uint8_t lut_rgba[256 * 4]) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide || !m->device || !lut_rgba) return;
    @autoreleasepool {
        MTLTextureDescriptor *desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                               width:256 height:1 mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        desc.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> nt = [m->device newTextureWithDescriptor:desc];
        if (!nt) return;
        [nt replaceRegion:MTLRegionMake2D(0, 0, 256, 1)
              mipmapLevel:0
                withBytes:lut_rgba
              bytesPerRow:256u * 4u];
        pthread_mutex_lock(&m->glide->lock);
        m->glide->gammaLutTex = nt;
        m->glide->hasGammaLut = YES;
        pthread_mutex_unlock(&m->glide->lock);
    }
    atomic_store(&m->needsPresent, 1);
}

static void glide_upload_tex(void *ctx, uint32_t addr, uint32_t w, uint32_t h,
                             uint32_t format, const void *pixels) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide || !m->device || !pixels || w == 0u || h == 0u || w > 2048u || h > 2048u)
        return;
    D2RMetalGlideObj *gl = m->glide;
    @autoreleasepool {
        NSNumber *key = @(addr);
        D2RMetalGlideTexObj *obj = gl->texCache[key];
        if (!obj) {
            obj = [[D2RMetalGlideTexObj alloc] init];
            gl->texCache[key] = obj;
        }
        uint64_t lastSeq = obj->lastWriteSeq > obj->lastDrawSeq ? obj->lastWriteSeq : obj->lastDrawSeq;
        BOOL canReuse = (obj->tex != nil) && obj->w == w && obj->h == h && obj->format == format &&
                        (gl->swapSeq >= lastSeq + D2R_GLIDE_RTS);
        if (!canReuse) {
            MTLPixelFormat pf = (format == D2R_GLIDE_FMT_RGB565)
                ? MTLPixelFormatRGBA8Unorm : MTLPixelFormatR8Uint;
            MTLTextureDescriptor *desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pf
                                                                   width:w height:h mipmapped:NO];
            desc.storageMode = MTLStorageModeShared;
            desc.usage = MTLTextureUsageShaderRead;
            id<MTLTexture> nt = [m->device newTextureWithDescriptor:desc];
            if (!nt) return;
            obj->tex = nt;
        }
        if (format == D2R_GLIDE_FMT_RGB565) {
            size_t count = (size_t)w * h;
            uint32_t stackTmp[4096];
            uint32_t *tmp = (count <= 4096u) ? stackTmp : (uint32_t *)malloc(count * 4u);
            if (!tmp) return;
            const uint16_t *src = (const uint16_t *)pixels;
            for (size_t i = 0; i < count; i++) {
                uint16_t p = src[i];
                uint32_t r = ((p >> 11) & 31u) * 255u / 31u;
                uint32_t g8 = ((p >> 5) & 63u) * 255u / 63u;
                uint32_t b = (p & 31u) * 255u / 31u;
                tmp[i] = r | (g8 << 8) | (b << 16) | (0xffu << 24);
            }
            [obj->tex replaceRegion:MTLRegionMake2D(0, 0, w, h)
                       mipmapLevel:0
                         withBytes:tmp
                       bytesPerRow:(NSUInteger)w * 4u];
            if (tmp != stackTmp) free(tmp);
        } else {
            [obj->tex replaceRegion:MTLRegionMake2D(0, 0, w, h)
                       mipmapLevel:0
                         withBytes:pixels
                       bytesPerRow:(NSUInteger)w];
        }
        obj->w = w;
        obj->h = h;
        obj->format = format;
        obj->lastWriteSeq = gl->swapSeq;
    }
}

static void glide_clear(void *ctx, float r, float g8, float b, float a) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide) return;
    D2RMetalGlideObj *gl = m->glide;
    gl->hasClear = YES;
    gl->clearColor = MTLClearColorMake(r, g8, b, a);
    gl->vertCount = 0u;
    gl->batchCount = 0u;
    [gl->batchTextures removeAllObjects];
    [gl->batchPalettes removeAllObjects];
}

static void glide_draw_tris(void *ctx, uint32_t tex_addr, uint32_t flags,
                            uint32_t blend, const d2r_glide_vertex *verts,
                            uint32_t vert_count) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!m || !m->glide || !verts || vert_count < 3u) return;
    D2RMetalGlideObj *gl = m->glide;

    id texRef = [NSNull null];
    if (flags & D2R_GLIDE_FLAG_TEXTURED) {
        D2RMetalGlideTexObj *cached = gl->texCache[@(tex_addr)];
        if (!cached || !cached->tex) return;
        cached->lastDrawSeq = gl->swapSeq;
        texRef = cached->tex;
    }
    id palRef = gl->curPalTex ? (id)gl->curPalTex : (id)gl->dummyPalTex;
    if (!palRef) palRef = [NSNull null];
    else if (gl->curPalTex) gl->palUsedSeq = gl->swapSeq;

    if (gl->vertCount + vert_count > gl->vertCap) {
        uint32_t ncap = gl->vertCap ? gl->vertCap : 2048u;
        while (ncap < gl->vertCount + vert_count) ncap *= 2u;
        d2r_glide_vertex *nv = realloc(gl->verts, (size_t)ncap * sizeof *nv);
        if (!nv) return;
        gl->verts = nv;
        gl->vertCap = ncap;
    }
    uint32_t voff = gl->vertCount;
    memcpy(gl->verts + voff, verts, (size_t)vert_count * sizeof *verts);
    gl->vertCount += vert_count;

    if (gl->batchCount > 0u) {
        D2RGlideBatch *prev = &gl->batches[gl->batchCount - 1u];
        id prevTex = gl->batchTextures[(NSUInteger)prev->tex_idx];
        id prevPal = gl->batchPalettes[(NSUInteger)prev->pal_idx];
        if (prev->flags == flags && prev->blend == blend &&
            prevTex == texRef && prevPal == palRef &&
            prev->vert_offset + prev->vert_count == voff) {
            prev->vert_count += vert_count;
            return;
        }
    }

    if (gl->batchCount == gl->batchCap) {
        uint32_t ncap = gl->batchCap ? gl->batchCap * 2u : 256u;
        D2RGlideBatch *nb = realloc(gl->batches, (size_t)ncap * sizeof *nb);
        if (!nb) return;
        gl->batches = nb;
        gl->batchCap = ncap;
    }
    int32_t tidx = (int32_t)gl->batchTextures.count;
    [gl->batchTextures addObject:texRef];
    int32_t pidx;
    if (gl->batchPalettes.count > 0u && gl->batchPalettes.lastObject == palRef) {
        pidx = (int32_t)(gl->batchPalettes.count - 1u);
    } else {
        pidx = (int32_t)gl->batchPalettes.count;
        [gl->batchPalettes addObject:palRef];
    }
    D2RGlideBatch *b = &gl->batches[gl->batchCount++];
    b->tex_idx = tidx;
    b->pal_idx = pidx;
    b->flags = flags;
    b->blend = blend;
    b->vert_offset = voff;
    b->vert_count = vert_count;
}

static void glide_reset_queued(D2RMetalGlideObj *gl) {
    gl->vertCount = 0u;
    gl->batchCount = 0u;
    [gl->batchTextures removeAllObjects];
    [gl->batchPalettes removeAllObjects];
    gl->hasClear = NO;
}

static void glide_swap(void *ctx) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->glide || !m->queue) return;
    D2RMetalGlideObj *gl = m->glide;

    if (atomic_load(&v->background)) {
        glide_reset_queued(gl);
        return;
    }

    pthread_mutex_lock(&gl->lock);
    BOOL active = gl->active;
    uint32_t w = gl->w, h = gl->h;
    id<MTLTexture> prevRt = gl->lastSubmittedRt;
    pthread_mutex_unlock(&gl->lock);
    if (!active || w == 0u || h == 0u) {
        glide_reset_queued(gl);
        return;
    }

    dispatch_semaphore_t gsem = gl->glideSem;
    if (!gsem || dispatch_semaphore_wait(
            gsem, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0) {
        glide_reset_queued(gl);
        return;
    }

    BOOL committed = NO;
    id<MTLTexture> publishedRt = nil;
    @autoreleasepool {
        uint32_t slot = gl->rtCursor % D2R_GLIDE_RTS;
        gl->rtCursor++;
        id<MTLTexture> rt = gl->rtTex[slot];
        if (gl->vertCount > 0u) {
            size_t need = (size_t)gl->vertCount * sizeof(d2r_glide_vertex);
            if (!gl->vtxBuf[slot] || gl->vtxBuf[slot].length < need) {
                size_t cap = (need + 4095u) & ~(size_t)4095u;
                gl->vtxBuf[slot] = [m->device newBufferWithLength:cap
                                                         options:MTLResourceStorageModeShared];
            }
            if (gl->vtxBuf[slot]) {
                memcpy(gl->vtxBuf[slot].contents, gl->verts, need);
            }
        }
        id<MTLCommandBuffer> cmd = rt ? [m->queue commandBuffer] : nil;
        if (cmd) {
            BOOL preservePrev = (!gl->hasClear && prevRt != nil && prevRt != rt &&
                                 prevRt.width == rt.width && prevRt.height == rt.height);
            if (preservePrev) {
                id<MTLBlitCommandEncoder> blit = [cmd blitCommandEncoder];
                if (blit) {
                    [blit copyFromTexture:prevRt
                              sourceSlice:0 sourceLevel:0
                             sourceOrigin:MTLOriginMake(0, 0, 0)
                               sourceSize:MTLSizeMake(rt.width, rt.height, 1)
                                toTexture:rt
                         destinationSlice:0 destinationLevel:0
                        destinationOrigin:MTLOriginMake(0, 0, 0)];
                    [blit endEncoding];
                }
            }
            MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = rt;
            rp.colorAttachments[0].loadAction = preservePrev ? MTLLoadActionLoad : MTLLoadActionClear;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            rp.colorAttachments[0].clearColor =
                gl->hasClear ? gl->clearColor : MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
            id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:rp];
            if (enc) {
                MTLViewport vp = {0.0, 0.0, (double)w, (double)h, 0.0, 1.0};
                [enc setViewport:vp];
                if (gl->vertCount > 0u && gl->vtxBuf[slot]) {
                    [enc setVertexBuffer:gl->vtxBuf[slot] offset:0 atIndex:0];
                }
                uint32_t curBlend = 0xffffffffu;
                uint32_t curFlags = 0xffffffffu;
                for (uint32_t i = 0; i < gl->batchCount && gl->vtxBuf[slot]; i++) {
                    const D2RGlideBatch *b = &gl->batches[i];
                    id<MTLRenderPipelineState> pso = m->pipeGlide[b->blend & 3u];
                    if (!pso) continue;
                    if (b->blend != curBlend) {
                        [enc setRenderPipelineState:pso];
                        curBlend = b->blend;
                    }
                    if (b->flags != curFlags) {
                        D2RGlideUniforms gu;
                        gu.fb_size[0] = (float)w;
                        gu.fb_size[1] = (float)h;
                        gu.flags = b->flags;
                        gu._pad0 = 0u;
                        [enc setVertexBytes:&gu length:sizeof gu atIndex:1];
                        [enc setFragmentBytes:&gu length:sizeof gu atIndex:0];
                        curFlags = b->flags;
                    }
                    id texObj = gl->batchTextures[(NSUInteger)b->tex_idx];
                    id palObj = gl->batchPalettes[(NSUInteger)b->pal_idx];
                    id<MTLTexture> tReal = (texObj && texObj != [NSNull null]) ? (id<MTLTexture>)texObj : nil;
                    id<MTLTexture> pReal = (palObj && palObj != [NSNull null]) ? (id<MTLTexture>)palObj : gl->dummyPalTex;
                    id<MTLTexture> idxBind =
                        ((b->flags & D2R_GLIDE_FLAG_TEXTURED) && !(b->flags & D2R_GLIDE_FLAG_RGB565) && tReal)
                        ? tReal : gl->dummyIdxTex;
                    id<MTLTexture> rgbBind =
                        ((b->flags & D2R_GLIDE_FLAG_TEXTURED) && (b->flags & D2R_GLIDE_FLAG_RGB565) && tReal)
                        ? tReal : gl->dummyRgbTex;
                    [enc setFragmentTexture:idxBind atIndex:0];
                    [enc setFragmentTexture:pReal atIndex:1];
                    [enc setFragmentTexture:rgbBind atIndex:2];
                    [enc drawPrimitives:MTLPrimitiveTypeTriangle
                            vertexStart:b->vert_offset
                            vertexCount:b->vert_count];
                }
                [enc endEncoding];
            }
            NSArray *keepTex = [gl->batchTextures copy];
            NSArray *keepPal = [gl->batchPalettes copy];
            [cmd addCompletedHandler:^(id<MTLCommandBuffer> _Nonnull cb) {
                (void)cb;
                (void)keepTex;
                (void)keepPal;
                dispatch_semaphore_signal(gsem);
            }];
            [cmd commit];
            committed = YES;
            publishedRt = rt;
        }
    }
    if (!committed) {
        dispatch_semaphore_signal(gsem);
        glide_reset_queued(gl);
        return;
    }

    pthread_mutex_lock(&gl->lock);
    if (gl->active && gl->w == w && gl->h == h) {
        gl->activeRt = publishedRt;
        gl->activeW = w;
        gl->activeH = h;
        gl->lastSubmittedRt = publishedRt;
    }
    pthread_mutex_unlock(&gl->lock);
    glide_reset_queued(gl);
    gl->swapSeq++;
    atomic_fetch_add(&v->glide_frames, 1u);
    atomic_store(&m->needsPresent, 1);
}

static int glide_read_rgb565(void *ctx, uint16_t *dst, uint32_t stride_px,
                             uint32_t w, uint32_t h) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->glide || !dst || w == 0u || h == 0u || atomic_load(&v->background))
        return 0;
    D2RMetalGlideObj *gl = m->glide;
    d2r_sdl_video_drain_gpu(v);

    id<MTLTexture> src = nil;
    pthread_mutex_lock(&gl->lock);
    src = gl->activeRt;
    pthread_mutex_unlock(&gl->lock);
    if (!src || src.width < w || src.height < h) return 0;

    @autoreleasepool {
        size_t npx = (size_t)w * h;
        uint16_t *tmp = malloc(npx * 8u);
        if (!tmp) return 0;
        [src getBytes:tmp
          bytesPerRow:(NSUInteger)w * 8u
           fromRegion:MTLRegionMake2D(0, 0, w, h)
          mipmapLevel:0];
        for (uint32_t y = 0; y < h; y++) {
            const uint16_t *sr = tmp + (size_t)y * w * 4u;
            uint16_t *dr = dst + (size_t)y * stride_px;
            for (uint32_t x = 0; x < w; x++) {
                float r = glide_f16_to_f32(sr[x * 4u + 0u]);
                float g8 = glide_f16_to_f32(sr[x * 4u + 1u]);
                float b = glide_f16_to_f32(sr[x * 4u + 2u]);
                if (r < 0.0f) r = 0.0f; else if (r > 1.0f) r = 1.0f;
                if (g8 < 0.0f) g8 = 0.0f; else if (g8 > 1.0f) g8 = 1.0f;
                if (b < 0.0f) b = 0.0f; else if (b > 1.0f) b = 1.0f;
                uint16_t r5 = (uint16_t)llroundf(r * 31.0f);
                uint16_t g6 = (uint16_t)llroundf(g8 * 63.0f);
                uint16_t b5 = (uint16_t)llroundf(b * 31.0f);
                dr[x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
            }
        }
        free(tmp);
    }
    return 1;
}

static void glide_blit_lfb_rgb565(void *ctx, const uint16_t *src, uint32_t stride_px,
                                  uint32_t w, uint32_t h) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->glide || !src || w == 0u || h == 0u || atomic_load(&v->background))
        return;
    D2RMetalGlideObj *gl = m->glide;
    d2r_sdl_video_drain_gpu(v);

    pthread_mutex_lock(&gl->lock);
    BOOL ok = gl->active && gl->w >= w && gl->h >= h;
    uint32_t slot = gl->rtCursor % D2R_GLIDE_RTS;
    gl->rtCursor++;
    id<MTLTexture> rt = ok ? gl->rtTex[slot] : nil;
    pthread_mutex_unlock(&gl->lock);
    if (!rt) return;

    @autoreleasepool {
        size_t npx = (size_t)w * h;
        uint16_t *tmp = malloc(npx * 8u);
        if (!tmp) return;
        const uint16_t one = glide_f32_to_f16(1.0f);
        for (uint32_t y = 0; y < h; y++) {
            const uint16_t *sr = src + (size_t)y * stride_px;
            uint16_t *dr = tmp + (size_t)y * w * 4u;
            for (uint32_t x = 0; x < w; x++) {
                uint16_t p = sr[x];
                dr[x * 4u + 0u] = glide_f32_to_f16((float)((p >> 11) & 31u) / 31.0f);
                dr[x * 4u + 1u] = glide_f32_to_f16((float)((p >> 5) & 63u) / 63.0f);
                dr[x * 4u + 2u] = glide_f32_to_f16((float)(p & 31u) / 31.0f);
                dr[x * 4u + 3u] = one;
            }
        }
        [rt replaceRegion:MTLRegionMake2D(0, 0, w, h)
              mipmapLevel:0
                withBytes:tmp
              bytesPerRow:(NSUInteger)w * 8u];
        free(tmp);
    }
    pthread_mutex_lock(&gl->lock);
    gl->activeRt = rt;
    gl->lastSubmittedRt = rt;
    gl->activeW = w;
    gl->activeH = h;
    pthread_mutex_unlock(&gl->lock);
    atomic_store(&m->needsPresent, 1);
}

static void glide_blit_lfb_bgra32(void *ctx, const uint8_t *src_bgra,
                                  uint32_t stride_bytes, uint32_t w, uint32_t h,
                                  int present_now) {
    d2r_sdl_video *v = ctx;
    D2RMetalRendererObj *m = metal_obj(v);
    if (!v || !m || !m->glide || !src_bgra || w == 0u || h == 0u || atomic_load(&v->background))
        return;
    static uint16_t u8_to_f16[256];
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        for (uint32_t i = 0; i < 256u; i++) {
            u8_to_f16[i] = glide_f32_to_f16((float)i / 255.0f);
        }
    });

    D2RMetalGlideObj *gl = m->glide;
    pthread_mutex_lock(&gl->lock);
    BOOL ok = gl->active && gl->w >= w && gl->h >= h;
    uint32_t slot = gl->rtCursor % D2R_GLIDE_RTS;
    if (ok) {
        for (uint32_t probe = 0u; probe < D2R_GLIDE_RTS; probe++) {
            uint32_t cand = (gl->rtCursor + probe) % D2R_GLIDE_RTS;
            if (gl->rtTex[cand] != gl->activeRt && gl->rtTex[cand] != gl->lastSubmittedRt) {
                slot = cand;
                break;
            }
        }
    }
    gl->rtCursor = slot + 1u;
    id<MTLTexture> rt = ok ? gl->rtTex[slot] : nil;
    size_t npx = (size_t)w * h;
    if (ok && npx > gl->lfbScratchPx) {
        uint16_t *nb = realloc(gl->lfbScratch, npx * 8u);
        if (nb) {
            gl->lfbScratch = nb;
            gl->lfbScratchPx = npx;
        }
    }
    uint16_t *tmp = (ok && gl->lfbScratch && gl->lfbScratchPx >= npx) ? gl->lfbScratch : NULL;
    if (rt && tmp) {
        const uint16_t one = u8_to_f16[255];
        for (uint32_t y = 0; y < h; y++) {
            const uint8_t *sr = src_bgra + (size_t)y * stride_bytes;
            uint16_t *dr = tmp + (size_t)y * w * 4u;
            for (uint32_t x = 0; x < w; x++) {
                dr[x * 4u + 0u] = u8_to_f16[sr[x * 4u + 2u]];
                dr[x * 4u + 1u] = u8_to_f16[sr[x * 4u + 1u]];
                dr[x * 4u + 2u] = u8_to_f16[sr[x * 4u + 0u]];
                dr[x * 4u + 3u] = one;
            }
        }
        [rt replaceRegion:MTLRegionMake2D(0, 0, w, h)
              mipmapLevel:0
                withBytes:tmp
              bytesPerRow:(NSUInteger)w * 8u];
        gl->activeRt = rt;
        gl->lastSubmittedRt = rt;
        gl->activeW = w;
        gl->activeH = h;
    }
    pthread_mutex_unlock(&gl->lock);
    if (rt && tmp && present_now) {
        atomic_fetch_add(&v->glide_frames, 1u);
        atomic_store(&m->needsPresent, 1);
    }
}

const d2r_glide_backend *d2r_sdl_video_glide_backend(d2r_sdl_video *v) {
    static d2r_glide_backend gb = {
        NULL,
        glide_open_window,
        glide_close_window,
        glide_set_palette,
        glide_set_gamma,
        glide_upload_tex,
        glide_clear,
        glide_draw_tris,
        glide_swap,
        glide_read_rgb565,
        glide_blit_lfb_rgb565,
        glide_set_gamma_table,
        glide_blit_lfb_bgra32,
    };
    if (!v || !metal_obj(v)) return NULL;
    gb.ctx = v;
    return &gb;
}

uint64_t d2r_sdl_video_glide_frames(const d2r_sdl_video *v) {
    return v ? (uint64_t)atomic_load(&v->glide_frames) : 0u;
}

int d2r_sdl_video_init_renderer(d2r_sdl_video *v, int vsync,
                                char *err, size_t errlen) {
    if (err && errlen) err[0] = '\0';
    if (!v || !v->window) {
        if (err) snprintf(err, errlen, "renderer: no window");
        return 0;
    }
    if (v->objc_state) return 1;
    v->vsync = vsync;

    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (!dev) {
            if (err) snprintf(err, errlen, "Metal device unavailable");
            return 0;
        }
        v->metal_view = SDL_Metal_CreateView(v->window);
        if (!v->metal_view) {
            if (err) snprintf(err, errlen, "SDL_Metal_CreateView: %s", SDL_GetError());
            return 0;
        }
        /* Keep userInteractionEnabled untouched: on UIKit SDL_uikitmetalview
         * is the rootViewController's touch-receiving view. */
        CAMetalLayer *layer = (__bridge CAMetalLayer *)SDL_Metal_GetLayer(v->metal_view);
        if (!layer) {
            if (err) snprintf(err, errlen, "SDL_Metal_GetLayer returned NULL");
            SDL_Metal_DestroyView(v->metal_view);
            v->metal_view = NULL;
            return 0;
        }
        layer.device = dev;
        layer.framebufferOnly = YES;
        layer.maximumDrawableCount = D2R_METAL_INFLIGHT;
        layer.opaque = YES;

        id<MTLCommandQueue> queue = [dev newCommandQueue];
        if (!queue) {
            if (err) snprintf(err, errlen, "Metal command queue failed");
            SDL_Metal_DestroyView(v->metal_view);
            v->metal_view = NULL;
            return 0;
        }

        NSError *nserr = nil;
        NSURL *url = [[NSBundle mainBundle] URLForResource:@"d2r_palette"
                                             withExtension:@"metallib"];
        id<MTLLibrary> lib = url ? [dev newLibraryWithURL:url error:&nserr] : nil;
        if (!lib) lib = [dev newDefaultLibrary];
        if (!lib) {
            if (err) snprintf(err, errlen, "d2r_palette.metallib unavailable: %s",
                              nserr ? nserr.localizedDescription.UTF8String : "not found");
            SDL_Metal_DestroyView(v->metal_view);
            v->metal_view = NULL;
            return 0;
        }

        const char *env_filter = getenv("D2R_METAL_FILTER");
        NSString *frag = @"d2r_fragment_palette_pixelart";
        NSString *fname = @"pixelart";
        if (env_filter && !strcmp(env_filter, "nearest")) {
            frag = @"d2r_fragment_palette_nearest";
            fname = @"nearest";
        } else if (env_filter && !strcmp(env_filter, "linear")) {
            frag = @"d2r_fragment_palette_linear";
            fname = @"linear";
        }

        id<MTLRenderPipelineState> pipeB =
            make_render_pso(dev, lib, @"d2r_vertex", frag, MTLPixelFormatBGRA8Unorm, err, errlen);
        id<MTLRenderPipelineState> pipeRgba =
            pipeB ? make_render_pso(dev, lib, @"d2r_vertex", @"d2r_fragment_rgba32",
                                    MTLPixelFormatBGRA8Unorm, err, errlen) : nil;
        if (!pipeB || !pipeRgba) {
            SDL_Metal_DestroyView(v->metal_view);
            v->metal_view = NULL;
            return 0;
        }

        id<MTLRenderPipelineState> pipeCompSdr =
            make_render_pso(dev, lib, @"d2r_vertex_composite", @"d2r_fragment_composite",
                            MTLPixelFormatBGRA8Unorm, NULL, 0);
        id<MTLRenderPipelineState> pipeCompHdr = nil;
        const char *env_sdr = getenv("D2R_METAL_SDR");
        BOOL wantHdr = !(env_sdr && env_sdr[0] && env_sdr[0] != '0');
        if (wantHdr) {
            pipeCompHdr = make_render_pso(dev, lib, @"d2r_vertex_composite",
                                          @"d2r_fragment_composite",
                                          MTLPixelFormatRGBA16Float, NULL, 0);
        }

        BOOL layerLinear = NO;
        if (pipeCompHdr) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
            if (cs) {
                layer.pixelFormat = MTLPixelFormatRGBA16Float;
                layer.colorspace = cs;
                layer.wantsExtendedDynamicRangeContent = YES;
                CGColorSpaceRelease(cs);
                layerLinear = YES;
            }
        }
        if (!layerLinear) {
            layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
            layer.wantsExtendedDynamicRangeContent = NO;
        }

        D2RMetalRendererObj *m = [[D2RMetalRendererObj alloc] init];
        m->device = dev;
        m->queue = queue;
        m->layer = layer;
        m->layerLinear = layerLinear;
        m->pipeModeB = pipeB;
        m->pipeRgba32 = pipeRgba;
        m->pipeCompositeSdr = pipeCompSdr;
        m->pipeCompositeHdr = pipeCompHdr;
        m->pipeGlide[D2R_GLIDE_BLEND_OPAQUE] = make_glide_pso(dev, lib, D2R_GLIDE_BLEND_OPAQUE, NULL, 0);
        m->pipeGlide[D2R_GLIDE_BLEND_ADD]    = make_glide_pso(dev, lib, D2R_GLIDE_BLEND_ADD, NULL, 0);
        m->pipeGlide[D2R_GLIDE_BLEND_MUL]    = make_glide_pso(dev, lib, D2R_GLIDE_BLEND_MUL, NULL, 0);
        m->pipeGlide[D2R_GLIDE_BLEND_ALPHA]  = make_glide_pso(dev, lib, D2R_GLIDE_BLEND_ALPHA, NULL, 0);
        m->glide = [[D2RMetalGlideObj alloc] init];
        m->glide->glideSem = dispatch_semaphore_create(D2R_GLIDE_RTS);
        (void)ensure_glide_dummies(m);
        m->compDecodePalette = make_compute_pso(dev, lib, @"d2r_kernel_decode_palette");
        m->compDecodeRgba32 = make_compute_pso(dev, lib, @"d2r_kernel_decode_rgba32");
        m->compBloomDownPre = make_compute_pso(dev, lib, @"d2r_kernel_bloom_downsample_prefilter");
        m->compBloomDown = make_compute_pso(dev, lib, @"d2r_kernel_bloom_downsample");
        m->compBloomUp = make_compute_pso(dev, lib, @"d2r_kernel_bloom_upsample");
        m->inflightSem = dispatch_semaphore_create(D2R_METAL_INFLIGHT);
        m->legacyFilterName = fname;
        m->startTicksNS = SDL_GetTicksNS();

        const char *env_preset = getenv("D2R_METAL_PRESET");
        if (env_preset && env_preset[0]) {
            m->userPreset = preset_from_name(env_preset, NULL);
        } else if (env_filter && env_filter[0]) {
            m->userPreset = preset_from_name(env_filter, NULL);
        } else {
            m->userPreset = D2R_PRESET_ENHANCED;
        }

#if !TARGET_OS_SIMULATOR && defined(D2R_HAVE_METALFX)
        const char *env_mfx = getenv("D2R_METALFX");
        BOOL allowFX = !(env_mfx && env_mfx[0] && env_mfx[0] == '0');
        m->metalFXSupported = allowFX && [MTLFXSpatialScalerDescriptor supportsDevice:dev];
#endif

        NSProcessInfo *pi = [NSProcessInfo processInfo];
        m->thermalState = (NSInteger)pi.thermalState;
        m->lowPower = pi.lowPowerModeEnabled;
        m->observers = [NSMutableArray array];

        __weak D2RMetalRendererObj *weakM = m;
        NSNotificationCenter *nc = NSNotificationCenter.defaultCenter;
        [m->observers addObject:[nc addObserverForName:NSProcessInfoThermalStateDidChangeNotification
                                                object:pi
                                                 queue:NSOperationQueue.mainQueue
                                            usingBlock:^(NSNotification *note) {
            (void)note;
            D2RMetalRendererObj *rm = weakM;
            if (!rm) return;
            rm->thermalState = (NSInteger)[NSProcessInfo processInfo].thermalState;
            update_display_link_rate(rm);
            atomic_store(&rm->needsPresent, 1);
            SDL_Log("d2r-metal: thermal state -> %s (preset=%s)",
                    thermal_name(rm->thermalState, rm->lowPower),
                    preset_to_name(effective_preset(rm)));
        }]];
        [m->observers addObject:[nc addObserverForName:NSProcessInfoPowerStateDidChangeNotification
                                                object:pi
                                                 queue:NSOperationQueue.mainQueue
                                            usingBlock:^(NSNotification *note) {
            (void)note;
            D2RMetalRendererObj *rm = weakM;
            if (!rm) return;
            rm->lowPower = [NSProcessInfo processInfo].lowPowerModeEnabled;
            update_display_link_rate(rm);
            atomic_store(&rm->needsPresent, 1);
            SDL_Log("d2r-metal: power state -> %s (preset=%s)",
                    thermal_name(rm->thermalState, rm->lowPower),
                    preset_to_name(effective_preset(rm)));
        }]];

        v->objc_state = (void *)CFBridgingRetain(m);

        const char *env_dl = getenv("D2R_METAL_DISPLAYLINK");
        BOOL allowDL = vsync && !(env_dl && env_dl[0] && env_dl[0] == '0');
        if (allowDL) {
            if (@available(iOS 17.0, macOS 14.0, *)) {
                D2RMetalDisplayLinkTarget *tgt = [[D2RMetalDisplayLinkTarget alloc] init];
                tgt->video = v;
                CAMetalDisplayLink *dl = [[CAMetalDisplayLink alloc] initWithMetalLayer:layer];
                if (dl) {
                    dl.delegate = tgt;
                    dl.preferredFrameLatency = 1.0f;
                    m->dlTarget = tgt;
                    m->displayLink = dl;
                    update_display_link_rate(m);
                    [dl addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
                }
            }
        }

        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "d2r_host: render backend 'metal' (device '%s', video driver '%s')",
                    dev.name.UTF8String, SDL_GetCurrentVideoDriver());
        return 1;
    }
}

void d2r_sdl_video_shutdown_renderer(d2r_sdl_video *v) {
    if (!v) return;
    D2RMetalRendererObj *m_pre = metal_obj(v);
    if (m_pre) {
        if (@available(iOS 17.0, macOS 14.0, *)) {
            if (m_pre->displayLink) {
                [m_pre->displayLink invalidate];
                m_pre->displayLink = nil;
            }
            if (m_pre->dlTarget) {
                m_pre->dlTarget->video = NULL;
                m_pre->dlTarget = nil;
            }
        }
        for (id tok in m_pre->observers) {
            [NSNotificationCenter.defaultCenter removeObserver:tok];
        }
        [m_pre->observers removeAllObjects];
    }
    d2r_sdl_video_drain_gpu(v);
    if (v->objc_state) {
        D2RMetalRendererObj *m = (D2RMetalRendererObj *)CFBridgingRelease(v->objc_state);
        v->objc_state = NULL;
        (void)m;
    }
    if (v->metal_view) {
        SDL_Metal_DestroyView(v->metal_view);
        v->metal_view = NULL;
    }
    v->front = 0;
}

void d2r_sdl_video_destroy(d2r_sdl_video *v) {
    if (!v) return;
    d2r_sdl_video_shutdown_renderer(v);
    if (v->window) SDL_DestroyWindow(v->window);
    free(v);
    SDL_Quit();
}

unsigned char *d2r_sdl_video_grab_rgba(d2r_sdl_video *v, int *w, int *h) {
    if (!v || !w || !h || atomic_load(&v->background)) return NULL;
    d2r_sdl_video_drain_gpu(v);
    D2RMetalRendererObj *m = metal_obj(v);
    D2RMetalSurfaceObj *s = nil;
    id<MTLTexture> glideTex = nil;
    uint32_t srcW = 0u, srcH = 0u;
    float glideGamma = 1.0f;
    if (!m || !current_frame_source(v, m, &s, &glideTex, &srcW, &srcH, &glideGamma))
        return NULL;

    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    SDL_GetWindowSizeInPixels(v->window, &pw, &ph);
    if (ww <= 0 || wh <= 0) return NULL;
    if (pw <= 0 || ph <= 0) { pw = ww; ph = wh; }

    unsigned char *out = malloc((size_t)pw * (size_t)ph * 4u);
    if (!out) return NULL;

    @autoreleasepool {
        MTLTextureDescriptor *desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                               width:(NSUInteger)pw
                                                              height:(NSUInteger)ph
                                                           mipmapped:NO];
        desc.storageMode = MTLStorageModeShared;
        desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        id<MTLTexture> off = [m->device newTextureWithDescriptor:desc];
        id<MTLCommandBuffer> cmd = off ? [m->queue commandBuffer] : nil;
        if (!off || !cmd) { free(out); return NULL; }

        uint32_t slot = v->slot_cursor;
        v->slot_cursor = (slot + 1u) % D2R_METAL_INFLIGHT;
        if (!glideTex && s) sync_slot_resources(v, m, s, slot, NULL);
        encode_surface_pass(v, m, s, glideTex, srcW, srcH, glideGamma,
                            slot, cmd, off, pw, ph, YES);
        [cmd commit];
        [cmd waitUntilCompleted];

        NSUInteger rowBytes = (NSUInteger)pw * 4u;
        [off getBytes:out
          bytesPerRow:rowBytes
           fromRegion:MTLRegionMake2D(0, 0, (NSUInteger)pw, (NSUInteger)ph)
          mipmapLevel:0];
        for (size_t i = 0, n = (size_t)pw * (size_t)ph; i < n; ++i) {
            uint8_t b = out[i * 4u + 0u];
            uint8_t r = out[i * 4u + 2u];
            out[i * 4u + 0u] = r;
            out[i * 4u + 2u] = b;
            out[i * 4u + 3u] = 255u;
        }
    }
    *w = pw;
    *h = ph;
    return out;
}

int d2r_sdl_video_save_screenshot(d2r_sdl_video *v, const char *path) {
    if (!v || !path || atomic_load(&v->background)) return 0;
    int w = 0, h = 0;
    unsigned char *rgba = d2r_sdl_video_grab_rgba(v, &w, &h);
    if (!rgba || w <= 0 || h <= 0) {
        free(rgba);
        return 0;
    }
    FILE *f = fopen(path, "wb");
    int ok = f != NULL;
    if (ok) ok = fprintf(f, "P6\n%d %d\n255\n", w, h) > 0;
    for (int y = 0; ok && y < h; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)w * 4u;
        for (int x = 0; ok && x < w; ++x) {
            if (fwrite(row + (size_t)x * 4u, 1, 3, f) != 3) ok = 0;
        }
    }
    if (f) ok = fclose(f) == 0 && ok;
    free(rgba);
    if (!ok) SDL_Log("d2r-metal: writing %s failed", path);
    return ok;
}
