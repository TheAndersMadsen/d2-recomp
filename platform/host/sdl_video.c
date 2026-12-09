/* sdl_video.c — SDL3 backend for the d2r video-driver ABI (Mode A).
 *
 * Pipeline per frame (all on the game thread, matching the future game
 * thread of the recompiled process):
 *   1. game writes 8-bit indices into its d2r_surface
 *   2. dirty rects LUT'd into the 32-bit shadow (d2r_palette_apply_rect)
 *   3. d2r_dirty_flush -> upload_indices per rect -> SDL_UpdateTexture
 *   4. present: clear black, draw texture into the letterbox view,
 *      SDL_RenderPresent (vsync via SDL_SetRenderVSync)
 *
 * set_palette uploads a 256x1 SDL_PIXELFORMAT_ABGR8888 texture. Mode A does
 * not sample it, but the hook is exercised so Mode B (GPU LUT) is a drop-in
 * later, and so palette upload cost is measured honestly.
 *
 * The texture format is SDL_PIXELFORMAT_ABGR8888 — SDL3 names its 8888
 * formats by packed VALUE (ABGR8888 = 0xAABBGGRR), which is exactly the
 * d2r_palette / shadow32 layout, and the little-endian memory bytes of such
 * a uint32 are what SDL_UpdateTexture copies. (The SDL_PIXELFORMAT_*32
 * aliases are MEMORY-order and would resolve to the wrong name here.)
 */
#include "host_video.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D2R_SDL_MAX_SURFACES 4

typedef struct d2r_sdl_video_surface {
    int          live;
    SDL_Texture *tex;
    uint32_t     w, h;
    int          smooth;                /* current texture scale mode */
} d2r_sdl_video_surface;

struct d2r_sdl_video {
    SDL_Window   *window;
    SDL_Renderer *renderer;
    SDL_Texture  *pal_tex;              /* 256x1, created on first set_palette */
    int           fullscreen;
    int           vsync;
    int           content_set;          /* confined to cx,cy,cw,ch */
    int           cx, cy, cw, ch;       /* window coordinates */
    int           source_set;           /* only sx,sy,sw,sh of the image shows */
    int           sx, sy, sw, sh;       /* game pixels */
    int           front;                /* handle last presented, 0 = none */
    d2r_sdl_video_overlay overlay;      /* drawn over every frame; may be NULL */
    void         *overlay_user;
    int           grab;                 /* read the next frame back before it is shown */
    SDL_Surface  *grabbed;
    int           background;
    d2r_palette   last_pal;
    int           has_pal;

    d2r_sdl_video_surface surf[D2R_SDL_MAX_SURFACES];
};

/* ------------------------------------------------------------------ *
 * View / letterbox
 * ------------------------------------------------------------------ */

/* The surface a caller means by "the game image": the one last presented,
 * or failing that any live one. The session replaces its surface when the
 * game changes resolution (create the new, destroy the old), so this is not
 * always the first slot. NULL before the first surface exists. */
static const d2r_sdl_video_surface *shown_surface(const d2r_sdl_video *v) {
    if (v->front >= 1 && v->front <= D2R_SDL_MAX_SURFACES && v->surf[v->front - 1].live)
        return &v->surf[v->front - 1];
    for (int i = 0; i < D2R_SDL_MAX_SURFACES; i++)
        if (v->surf[i].live) return &v->surf[i];
    return NULL;
}

/* The part of a game_w x game_h image that is drawn: all of it, or the source
 * rectangle when one is set and lies inside the image. 1 when it is a part. */
static int source_part(const d2r_sdl_video *v, int game_w, int game_h, SDL_Rect *out) {
    out->x = 0; out->y = 0; out->w = game_w; out->h = game_h;
    if (!v->source_set || !v->content_set || v->sx < 0 || v->sy < 0 ||
        v->sx + v->sw > game_w || v->sy + v->sh > game_h ||
        (v->sw == game_w && v->sh == game_h))
        return 0;
    out->x = v->sx; out->y = v->sy; out->w = v->sw; out->h = v->sh;
    return 1;
}

/* Where the drawn part goes, in WINDOW coordinates: the classic integer
 * letterbox, or the largest aspect-preserving fit inside the content rect
 * when one is set. */
static int current_view(const d2r_sdl_video *v, int game_w, int game_h,
                        d2r_host_view *out) {
    if (!v->content_set) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(v->window, &ww, &wh);
        return d2r_host_fit_view(ww, wh, game_w, game_h, out);
    }
    if (game_w <= 0 || game_h <= 0) return 0;
    /* Whole pixels, exact arithmetic: the caller frames this rectangle and
     * maps touches through it, so a rounding pixel would show. */
    int dst_w = v->cw, dst_h = v->ch;
    if ((int64_t)v->cw * game_h <= (int64_t)v->ch * game_w)
        dst_h = (int)((int64_t)v->cw * game_h / game_w);
    else
        dst_w = (int)((int64_t)v->ch * game_w / game_h);
    /* A rectangle that already has the game's shape was itself rounded to
     * whole pixels; fill it rather than leave the odd pixel beside the image. */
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
    const d2r_sdl_video_surface *s = shown_surface(v);
    int game_w = s ? (int)s->w : 0, game_h = s ? (int)s->h : 0;
    SDL_Rect part;
    if (!source_part(v, game_w, game_h, &part)) {
        if (!current_view(v, game_w, game_h, out)) memset(out, 0, sizeof *out);
        return;
    }
    /* A part of the image fills the view: report where the WHOLE image would
     * lie at that scale (mostly off the rectangle), so mapping a window point
     * through the view still gives the game pixel under it. */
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
    const d2r_sdl_video_surface *s = v ? shown_surface(v) : NULL;
    if (w) *w = s ? (int)s->w : 0;
    if (h) *h = s ? (int)s->h : 0;
    return s != NULL;
}

void d2r_sdl_video_toggle_fullscreen(d2r_sdl_video *v) {
    if (!v) return;
    v->fullscreen = !v->fullscreen;
    if (!SDL_SetWindowFullscreen(v->window, v->fullscreen))
        SDL_Log("d2r_host: fullscreen toggle failed: %s", SDL_GetError());
}

/* ------------------------------------------------------------------ *
 * Backend vtable
 * ------------------------------------------------------------------ */

static int sdl_create_surface(void *ctx, uint32_t w, uint32_t h) {
    d2r_sdl_video *v = ctx;
    if (!v || w == 0 || h == 0 || w > 16384u || h > 16384u) return 0;

    for (int i = 0; i < D2R_SDL_MAX_SURFACES; i++) {
        if (v->surf[i].live) continue;
        SDL_Texture *tex = SDL_CreateTexture(
            v->renderer, SDL_PIXELFORMAT_ABGR8888,
            SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
        if (!tex) {
            SDL_Log("d2r_host: create %ux%u texture failed: %s",
                    w, h, SDL_GetError());
            return 0;
        }
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        v->surf[i].live = 1;
        v->surf[i].tex = tex;
        v->surf[i].w = w;
        v->surf[i].h = h;
        return i + 1;
    }
    SDL_Log("d2r_host: surface table full (%d)", D2R_SDL_MAX_SURFACES);
    return 0;
}

static void sdl_destroy_surface(void *ctx, int handle) {
    d2r_sdl_video *v = ctx;
    if (!v || handle < 1 || handle > D2R_SDL_MAX_SURFACES) return;
    d2r_sdl_video_surface *s = &v->surf[handle - 1];
    if (!s->live) return;
    SDL_DestroyTexture(s->tex);
    memset(s, 0, sizeof *s);
    if (v->front == handle) v->front = 0;
}

static void sdl_set_palette(void *ctx, const d2r_palette *pal) {
    d2r_sdl_video *v = ctx;
    if (!v || !pal) return;
    if (v->has_pal && memcmp(&v->last_pal, pal, sizeof *pal) == 0)
        return;
    v->last_pal = *pal;
    v->has_pal = 1;
    if (!v->pal_tex) {
        v->pal_tex = SDL_CreateTexture(v->renderer, SDL_PIXELFORMAT_ABGR8888,
                                       SDL_TEXTUREACCESS_STREAMING, 256, 1);
        if (!v->pal_tex) {
            SDL_Log("d2r_host: palette texture failed: %s", SDL_GetError());
            return;
        }
        SDL_SetTextureScaleMode(v->pal_tex, SDL_SCALEMODE_NEAREST);
    }
    if (!SDL_UpdateTexture(v->pal_tex, NULL, pal->c, 256 * sizeof(uint32_t)))
        SDL_Log("d2r_host: palette upload failed: %s", SDL_GetError());
}

static void sdl_upload_indices(void *ctx, int handle, const uint32_t *src32,
                               uint32_t src_pitch_px, const d2r_rect *r) {
    d2r_sdl_video *v = ctx;
    if (!v || handle < 1 || handle > D2R_SDL_MAX_SURFACES || !src32 || !r)
        return;
    const d2r_sdl_video_surface *s = &v->surf[handle - 1];
    if (!s->live) return;

    /* Clamp like d2r_palette_apply_rect so a stray rect can't overshoot. */
    SDL_Rect rect;
    rect.x = (int)r->x;
    rect.y = (int)r->y;
    rect.w = (int)r->w;
    rect.h = (int)r->h;
    if (rect.x < 0 || rect.y < 0 || rect.w <= 0 || rect.h <= 0 ||
        rect.x >= (int)s->w || rect.y >= (int)s->h)
        return;
    if (rect.x + rect.w > (int)s->w) rect.w = (int)s->w - rect.x;
    if (rect.y + rect.h > (int)s->h) rect.h = (int)s->h - rect.y;

    uint32_t pitch = src_pitch_px ? src_pitch_px : s->w;
    const uint32_t *src = src32 + (size_t)rect.y * pitch + (size_t)rect.x;
    if (!SDL_UpdateTexture(s->tex, &rect, src, (int)(pitch * sizeof(uint32_t))))
        SDL_Log("d2r_host: rect upload failed: %s", SDL_GetError());
}

static void sdl_present(void *ctx, int handle) {
    d2r_sdl_video *v = ctx;
    if (!v || v->background || handle < 1 || handle > D2R_SDL_MAX_SURFACES) return;
    d2r_sdl_video_surface *s = &v->surf[handle - 1];
    if (!s->live) return;
    v->front = handle;

    SDL_Rect part;
    int cropped = source_part(v, (int)s->w, (int)s->h, &part);
    d2r_host_view view;
    if (!current_view(v, part.w, part.h, &view))
        return;

    /* The view is in window coordinates; a high-density window renders in
     * pixels. Without one the two sizes are equal and the factors are 1. */
    int ww = 0, wh = 0, pw = 0, ph = 0;
    float kx = 1.0f, ky = 1.0f;
    SDL_GetWindowSize(v->window, &ww, &wh);
    if (SDL_GetRenderOutputSize(v->renderer, &pw, &ph) &&
        ww > 0 && wh > 0 && pw > 0 && ph > 0) {
        kx = (float)pw / (float)ww;
        ky = (float)ph / (float)wh;
    }
    SDL_FRect dst = { (float)view.dst_x * kx, (float)view.dst_y * ky,
                      (float)view.dst_w * kx, (float)view.dst_h * ky };

    /* Confined views scale by whatever fits. Nearest sampling is only clean
     * at whole-number scales; anything else gets the pixel-art filter (crisp
     * texel centres, blended edges) or plain linear where that is missing. */
    int smooth = 0;
    if (v->content_set) {
        int out_w = (int)(dst.w + 0.5f), out_h = (int)(dst.h + 0.5f);
        int n = out_w / part.w;
        smooth = !(n >= 1 && out_w == n * part.w && out_h == n * part.h);
    }
    if (smooth != s->smooth) {
        SDL_ScaleMode mode = SDL_SCALEMODE_NEAREST;
        if (smooth) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
            mode = SDL_SCALEMODE_PIXELART;
#else
            mode = SDL_SCALEMODE_LINEAR;
#endif
        }
        if (!SDL_SetTextureScaleMode(s->tex, mode) && smooth)
            SDL_SetTextureScaleMode(s->tex, SDL_SCALEMODE_LINEAR);
        s->smooth = smooth;
    }

    SDL_SetRenderDrawColor(v->renderer, 0, 0, 0, 255);
    SDL_RenderClear(v->renderer);
    if (cropped) {
        SDL_FRect src = { (float)part.x, (float)part.y, (float)part.w, (float)part.h };
        SDL_RenderTexture(v->renderer, s->tex, &src, &dst);
    } else {
        SDL_RenderTexture(v->renderer, s->tex, NULL, &dst);
    }
    if (v->overlay) v->overlay(v->overlay_user);
    if (v->grab && !v->grabbed) v->grabbed = SDL_RenderReadPixels(v->renderer, NULL);
    SDL_RenderPresent(v->renderer);
}

int d2r_sdl_video_redraw(d2r_sdl_video *v) {
    if (!v || v->background || !v->renderer || !shown_surface(v)) return 0;
    for (int i = 0; i < D2R_SDL_MAX_SURFACES; i++) {
        if (&v->surf[i] != shown_surface(v)) continue;
        sdl_present(v, i + 1);
        return 1;
    }
    return 0;
}

void d2r_sdl_video_set_background(d2r_sdl_video *v, int background) {
    if (v) v->background = background != 0;
}

void d2r_sdl_video_drain_gpu(d2r_sdl_video *v) {
    if (v && v->renderer) (void)SDL_FlushRenderer(v->renderer);
}

int d2r_sdl_video_set_preset(d2r_sdl_video *v, const char *name) {
    (void)v; (void)name;
    return 0;
}

const char *d2r_sdl_video_cycle_preset(d2r_sdl_video *v) {
    (void)v;
    return "classic";
}

const char *d2r_sdl_video_preset_name(const d2r_sdl_video *v) {
    (void)v;
    return "classic";
}

/* ------------------------------------------------------------------ *
 * Lifecycle
 * ------------------------------------------------------------------ */

d2r_video_backend *d2r_sdl_video_backend(d2r_sdl_video *v) {
    static d2r_video_backend vt = {
        "sdl3", NULL,
        sdl_create_surface, sdl_destroy_surface, sdl_set_palette,
        sdl_upload_indices, sdl_present,
    };
    if (!v) return NULL;
    vt.ctx = v;
    return &vt;
}

d2r_video_upload_indexed8_fn d2r_sdl_video_indexed8_fn(d2r_sdl_video *v) {
    (void)v;
    return NULL;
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
        /* default window: 2x integer scale, capped to the desktop */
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

    SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE;
    if (flags & D2R_SDL_VIDEO_HIGH_DENSITY)
        window_flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (flags & D2R_SDL_VIDEO_BORDERLESS)
        window_flags |= SDL_WINDOW_BORDERLESS;
    v->window = SDL_CreateWindow(title ? title : "d2r_host", win_w, win_h,
                                 window_flags);
    if (!v->window) {
        if (err) snprintf(err, errlen, "window: %s", SDL_GetError());
        d2r_sdl_video_destroy(v);
        return NULL;
    }

    SDL_StartTextInput(v->window); /* WM_CHAR events */
    return v;
}

int d2r_sdl_video_init_renderer(d2r_sdl_video *v, int vsync,
                                char *err, size_t errlen) {
    if (!v) return 0;
    if (err && errlen) err[0] = '\0';

    /* Prefer the platform default (GPU-accelerated); fall back to software
     * for headless boxes (SDL_VIDEO_DRIVER=offscreen / dummy). Whichever
     * wins, it stays on THIS thread for its whole life. */
    v->renderer = SDL_CreateRenderer(v->window, NULL);
    if (!v->renderer)
        v->renderer = SDL_CreateRenderer(v->window, "software");
    if (!v->renderer) {
        if (err) snprintf(err, errlen, "renderer: %s", SDL_GetError());
        return 0;
    }
    v->vsync = vsync;
    if (vsync && !SDL_SetRenderVSync(v->renderer, 1))
        SDL_Log("d2r_host: vsync unavailable: %s", SDL_GetError());

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "d2r_host: render backend '%s' (video driver '%s')",
                SDL_GetRendererName(v->renderer), SDL_GetCurrentVideoDriver());
    return 1;
}

void d2r_sdl_video_destroy(d2r_sdl_video *v) {
    if (!v) return;
    for (int i = 0; i < D2R_SDL_MAX_SURFACES; i++) {
        if (v->surf[i].live) SDL_DestroyTexture(v->surf[i].tex);
    }
    if (v->pal_tex) SDL_DestroyTexture(v->pal_tex);
    if (v->renderer) SDL_DestroyRenderer(v->renderer);
    if (v->window) SDL_DestroyWindow(v->window);
    free(v);
    SDL_Quit();
}

void d2r_sdl_video_shutdown_renderer(d2r_sdl_video *v) {
    if (!v) return;
    if (v->pal_tex) SDL_DestroyTexture(v->pal_tex);
    if (v->renderer) SDL_DestroyRenderer(v->renderer);
    v->pal_tex = NULL;
    v->renderer = NULL;
    v->front = 0;
    for (int i = 0; i < D2R_SDL_MAX_SURFACES; i++) {
        if (v->surf[i].live) {
            SDL_DestroyTexture(v->surf[i].tex);
            memset(&v->surf[i], 0, sizeof v->surf[i]);
        }
    }
}

unsigned char *d2r_sdl_video_grab_rgba(d2r_sdl_video *v, int *w, int *h) {
    if (!v || !w || !h) return NULL;
    v->grab = 1;
    int drawn = d2r_sdl_video_redraw(v);
    v->grab = 0;
    SDL_Surface *shot = v->grabbed;
    v->grabbed = NULL;
    if (!drawn || !shot) {
        if (drawn) SDL_Log("d2r_host: readback failed: %s", SDL_GetError());
        if (shot) SDL_DestroySurface(shot);
        return NULL;
    }
    SDL_Surface *rgba = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(shot);
    unsigned char *out = rgba && rgba->w > 0 && rgba->h > 0
        ? malloc((size_t)rgba->w * (size_t)rgba->h * 4) : NULL;
    if (out) {
        for (int y = 0; y < rgba->h; ++y)
            memcpy(out + (size_t)y * (size_t)rgba->w * 4,
                   (const uint8_t *)rgba->pixels + (size_t)y * (size_t)rgba->pitch, (size_t)rgba->w * 4);
        *w = rgba->w;
        *h = rgba->h;
    }
    if (rgba) SDL_DestroySurface(rgba);
    return out;
}

int d2r_sdl_video_save_screenshot(d2r_sdl_video *v, const char *path) {
    if (!v || !path) return 0;
    SDL_Surface *shot = SDL_RenderReadPixels(v->renderer, NULL);
    if (!shot) {
        SDL_Log("d2r_host: readback failed: %s", SDL_GetError());
        return 0;
    }
    SDL_Surface *rgb = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGB24);
    SDL_DestroySurface(shot);
    if (!rgb) {
        SDL_Log("d2r_host: convert failed: %s", SDL_GetError());
        return 0;
    }

    FILE *f = fopen(path, "wb");
    int ok = f != NULL;
    if (ok) {
        ok = fprintf(f, "P6\n%d %d\n255\n", rgb->w, rgb->h) > 0;
        for (int y = 0; ok && y < rgb->h; y++) {
            const uint8_t *row = (const uint8_t *)rgb->pixels +
                                 (size_t)y * rgb->pitch;
            ok = fwrite(row, 3, (size_t)rgb->w, f) == (size_t)rgb->w;
        }
        ok = fclose(f) == 0 && ok;
    }
    SDL_DestroySurface(rgb);
    if (!ok) SDL_Log("d2r_host: writing %s failed", path);
    return ok;
}

const struct d2r_glide_backend *d2r_sdl_video_glide_backend(d2r_sdl_video *v) {
    (void)v;
    return NULL;
}

uint64_t d2r_sdl_video_glide_frames(const d2r_sdl_video *v) {
    (void)v;
    return 0u;
}
