/* metal_video.m — Native Metal Mode B (8bpp GPU-LUT) + Mode A fallback
 * implementation of host_video.h for iOS. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <TargetConditionals.h>
#import <UIKit/UIKit.h>

#include "host_video.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D2R_METAL_MAX_SURFACES 4
#define D2R_METAL_INFLIGHT 3

typedef struct D2RPresentUniforms {
    float    uv_rect[4];
    float    tex_size[2];
    float    dst_size[2];
    uint32_t bottom_up;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
} D2RPresentUniforms;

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

@interface D2RMetalRendererObj : NSObject {
@public
    id<MTLDevice>              device;
    id<MTLCommandQueue>        queue;
    CAMetalLayer              *layer;
    id<MTLRenderPipelineState> pipeModeB;
    id<MTLRenderPipelineState> pipeRgba32;
    id<MTLTexture>             palTex[D2R_METAL_INFLIGHT];
    BOOL                       palDirty[D2R_METAL_INFLIGHT];
    dispatch_semaphore_t       inflightSem;
    D2RMetalSurfaceObj        *surf[D2R_METAL_MAX_SURFACES];
    BOOL                       loggedActive;
    NSString                  *filterName;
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

    uint64_t      stat_frames;
    uint64_t      stat_cpu_us;
    uint64_t      stat_dirty_rows;
};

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

void d2r_sdl_video_get_view(d2r_sdl_video *v, d2r_host_view *out) {
    if (!v || !out) return;
    D2RMetalSurfaceObj *s = shown_surface(v);
    int game_w = s ? (int)s->w : 0, game_h = s ? (int)s->h : 0;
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

void d2r_sdl_video_set_content_rect(d2r_sdl_video *v, int x, int y, int w, int h) {
    if (!v) return;
    v->content_set = w > 0 && h > 0;
    v->cx = x; v->cy = y; v->cw = w; v->ch = h;
}

void d2r_sdl_video_set_source_rect(d2r_sdl_video *v, int x, int y, int w, int h) {
    if (!v) return;
    v->source_set = w > 0 && h > 0;
    v->sx = x; v->sy = y; v->sw = w; v->sh = h;
}

void d2r_sdl_video_set_overlay(d2r_sdl_video *v, d2r_sdl_video_overlay draw, void *user) {
    if (!v) return;
    v->overlay = draw;
    v->overlay_user = user;
}

int d2r_sdl_video_frame_size(d2r_sdl_video *v, int *w, int *h) {
    D2RMetalSurfaceObj *s = v ? shown_surface(v) : nil;
    if (w) *w = s ? (int)s->w : 0;
    if (h) *h = s ? (int)s->h : 0;
    return s != nil;
}

void d2r_sdl_video_toggle_fullscreen(d2r_sdl_video *v) {
    if (!v) return;
    v->fullscreen = !v->fullscreen;
    if (!SDL_SetWindowFullscreen(v->window, v->fullscreen))
        SDL_Log("d2r-metal: fullscreen toggle failed: %s", SDL_GetError());
}

void d2r_sdl_video_set_background(d2r_sdl_video *v, int background) {
    if (v) atomic_store(&v->background, background != 0);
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

static BOOL ensure_idx8_slot(D2RMetalRendererObj *m, D2RMetalSurfaceObj *s,
                             uint32_t slot) {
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
        /* MTLSimBuffer asserts unless MTLStorageModePrivate; use shared MTLTexture. */
        s->idxPitchBytes = s->w;
        s->isLinear = NO;
        s->idxTex[slot] = [m->device newTextureWithDescriptor:desc];
#endif
        if (!m->loggedActive && s->idxTex[slot]) {
            m->loggedActive = YES;
            SDL_Log("d2r-metal: active (%s, mode=B-R8Uint, linear=%d, filter=%s)",
                    m->device.name.UTF8String, s->isLinear ? 1 : 0,
                    m->filterName ? m->filterName.UTF8String : "pixelart");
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
        if (!s->cpuIdx8 || !ensure_idx8_slot(m, s, slot)) return;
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

static void encode_surface_pass(d2r_sdl_video *v, D2RMetalRendererObj *m,
                                D2RMetalSurfaceObj *s, uint32_t slot,
                                id<MTLCommandBuffer> cmd, id<MTLTexture> targetTex,
                                int pw, int ph) {
    SDL_Rect part;
    (void)source_part(v, (int)s->w, (int)s->h, &part);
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

    D2RPresentUniforms u;
    memset(&u, 0, sizeof u);
    u.uv_rect[0] = (float)part.x / (float)s->w;
    u.uv_rect[1] = (float)part.y / (float)s->h;
    u.uv_rect[2] = (float)part.w / (float)s->w;
    u.uv_rect[3] = (float)part.h / (float)s->h;

    if (fx < 0.0 || fy < 0.0 || fx + fw > (double)pw || fy + fh > (double)ph) {
        double cx0 = fx < 0.0 ? 0.0 : fx;
        double cy0 = fy < 0.0 ? 0.0 : fy;
        double cx1 = fx + fw > (double)pw ? (double)pw : fx + fw;
        double cy1 = fy + fh > (double)ph ? (double)ph : fy + fh;
        if (cx1 <= cx0 || cy1 <= cy0 || fw <= 0.0 || fh <= 0.0) return;
        float nu0 = u.uv_rect[0] + (float)((cx0 - fx) / fw) * u.uv_rect[2];
        float nv0 = u.uv_rect[1] + (float)((cy0 - fy) / fh) * u.uv_rect[3];
        float nuw = (float)((cx1 - cx0) / fw) * u.uv_rect[2];
        float nvh = (float)((cy1 - cy0) / fh) * u.uv_rect[3];
        u.uv_rect[0] = nu0; u.uv_rect[1] = nv0;
        u.uv_rect[2] = nuw; u.uv_rect[3] = nvh;
        fx = cx0; fy = cy0; fw = cx1 - cx0; fh = cy1 - cy0;
    }

    u.tex_size[0] = (float)s->w;
    u.tex_size[1] = (float)s->h;
    u.dst_size[0] = (float)fw;
    u.dst_size[1] = (float)fh;
    u.bottom_up = s->isIndexed8 && s->bottomUp ? 1u : 0u;

    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = targetTex;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);

    id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:rp];
    if (!enc) return;

    MTLViewport vp = {fx, fy, fw, fh, 0.0, 1.0};
    [enc setViewport:vp];
    [enc setVertexBytes:&u length:sizeof u atIndex:0];

    if (s->isIndexed8 && s->idxTex[slot] && m->palTex[slot]) {
        [enc setRenderPipelineState:m->pipeModeB];
        [enc setFragmentBytes:&u length:sizeof u atIndex:0];
        [enc setFragmentTexture:s->idxTex[slot] atIndex:0];
        [enc setFragmentTexture:m->palTex[slot] atIndex:1];
    } else if (s->rgbaTex[slot]) {
        [enc setRenderPipelineState:m->pipeRgba32];
        [enc setFragmentTexture:s->rgbaTex[slot] atIndex:0];
    } else {
        [enc endEncoding];
        return;
    }

    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [enc endEncoding];
}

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

    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(v->window, &ww, &wh);
    SDL_GetWindowSizeInPixels(v->window, &pw, &ph);
    if (ww <= 0 || wh <= 0) return;
    if (pw <= 0 || ph <= 0) { pw = ww; ph = wh; }

    Uint64 t0 = SDL_GetTicksNS();
    if (dispatch_semaphore_wait(
            m->inflightSem, dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC)) != 0)
        return;

    uint32_t slot = v->slot_cursor;
    v->slot_cursor = (slot + 1u) % D2R_METAL_INFLIGHT;
    uint64_t dirty_rows = 0;
    dispatch_semaphore_t sem = m->inflightSem;
    BOOL signaled = NO;

    @autoreleasepool {
        CGFloat scale = (CGFloat)pw / (CGFloat)ww;
        if (fabs(m->layer.contentsScale - scale) > 0.01)
            m->layer.contentsScale = scale;
        CGSize targetSize = CGSizeMake((CGFloat)pw, (CGFloat)ph);
        if (!CGSizeEqualToSize(m->layer.drawableSize, targetSize))
            m->layer.drawableSize = targetSize;

        sync_slot_resources(v, m, s, slot, &dirty_rows);
        id<CAMetalDrawable> drawable = [m->layer nextDrawable];
        id<MTLCommandBuffer> cmd = drawable ? [m->queue commandBuffer] : nil;
        if (drawable && cmd) {
            encode_surface_pass(v, m, s, slot, cmd, drawable.texture, pw, ph);
            [cmd presentDrawable:drawable];
            [cmd addCompletedHandler:^(id<MTLCommandBuffer> _Nonnull cb) {
                (void)cb;
                dispatch_semaphore_signal(sem);
            }];
            [cmd commit];
            signaled = YES;
        }
    }
    if (!signaled) dispatch_semaphore_signal(sem);

    Uint64 t1 = SDL_GetTicksNS();
    v->stat_frames++;
    v->stat_cpu_us += (t1 >= t0) ? (t1 - t0) / 1000u : 0u;
    v->stat_dirty_rows += dirty_rows;
    if ((v->stat_frames % 300u) == 0u) {
        SDL_Log("d2r-metal: frames=%llu avg_cpu_ms=%.2f avg_dirty_rows=%.1f",
                (unsigned long long)v->stat_frames,
                (double)v->stat_cpu_us / 300000.0,
                (double)v->stat_dirty_rows / 300.0);
        v->stat_cpu_us = 0;
        v->stat_dirty_rows = 0;
    }
}

int d2r_sdl_video_redraw(d2r_sdl_video *v) {
    D2RMetalRendererObj *m = metal_obj(v);
    D2RMetalSurfaceObj *s = v ? shown_surface(v) : nil;
    if (!v || !m || !s || atomic_load(&v->background)) return 0;
    for (int i = 0; i < D2R_METAL_MAX_SURFACES; i++) {
        if (m->surf[i] == s) {
            metal_present(v, i + 1);
            return 1;
        }
    }
    return 0;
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

static id<MTLRenderPipelineState> make_pipeline(id<MTLDevice> dev,
                                                id<MTLLibrary> lib,
                                                NSString *fragName,
                                                char *err, size_t errlen) {
    id<MTLFunction> vf = [lib newFunctionWithName:@"d2r_vertex"];
    id<MTLFunction> ff = [lib newFunctionWithName:fragName];
    if (!vf || !ff) {
        if (err) snprintf(err, errlen, "missing Metal shader %s", fragName.UTF8String);
        return nil;
    }
    MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = vf;
    desc.fragmentFunction = ff;
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    NSError *nserr = nil;
    id<MTLRenderPipelineState> pso =
        [dev newRenderPipelineStateWithDescriptor:desc error:&nserr];
    if (!pso && err) {
        snprintf(err, errlen, "pipeline %s: %s", fragName.UTF8String,
                 nserr ? nserr.localizedDescription.UTF8String : "failed");
    }
    return pso;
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
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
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
        id<MTLRenderPipelineState> pipeB = make_pipeline(dev, lib, frag, err, errlen);
        id<MTLRenderPipelineState> pipeRgba =
            pipeB ? make_pipeline(dev, lib, @"d2r_fragment_rgba32", err, errlen) : nil;
        if (!pipeB || !pipeRgba) {
            SDL_Metal_DestroyView(v->metal_view);
            v->metal_view = NULL;
            return 0;
        }

        D2RMetalRendererObj *m = [[D2RMetalRendererObj alloc] init];
        m->device = dev;
        m->queue = queue;
        m->layer = layer;
        m->pipeModeB = pipeB;
        m->pipeRgba32 = pipeRgba;
        m->inflightSem = dispatch_semaphore_create(D2R_METAL_INFLIGHT);
        m->filterName = fname;
        v->objc_state = (void *)CFBridgingRetain(m);
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "d2r_host: render backend 'metal' (device '%s', video driver '%s')",
                    dev.name.UTF8String, SDL_GetCurrentVideoDriver());
        return 1;
    }
}

void d2r_sdl_video_shutdown_renderer(d2r_sdl_video *v) {
    if (!v) return;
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
    D2RMetalSurfaceObj *s = shown_surface(v);
    if (!m || !s) return NULL;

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
        sync_slot_resources(v, m, s, slot, NULL);
        encode_surface_pass(v, m, s, slot, cmd, off, pw, ph);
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
