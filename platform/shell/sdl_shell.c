/* d2r SDL3 shell — platform/shell/sdl_shell.c
 *
 * Sketch of the macOS/iOS window + Metal plumbing around the native video
 * driver (runtime/include/d2r/video_driver.h). This file is NOT built by the
 * runtime test harness: platform/ has no build rules in this repo, and the
 * whole body is inside #ifdef D2R_HAVE_SDL3 so even a stray wildcard compile
 * of it is an empty translation unit. It will be compiled on macOS against
 * SDL3 (zlib) + a custom Metal renderer, per docs/research/apple-targets.md
 * §2.2-2.3 and docs/reversing/VIDEO_ABI.md §3.
 *
 * Division of labor:
 *   - SDL3: window, event loop, keyboard/mouse/gamepad, Metal view hosting.
 *   - Metal (thin custom renderer): R8Uint index texture + 256x1 BGRA8Unorm
 *     palette texture, one full-screen quad, nearest sampling, integer scale.
 *   - This shell never touches game state; it drives one d2r_video_backend.
 *
 * Notation: the Metal bits are written as comments + pseudocode because they
 * need Objective-C (CAMetalLayer) and a shader — added when this file gains
 * a real build target on macOS.
 */
#ifdef D2R_HAVE_SDL3

#include "SDL3/SDL.h"
#include "d2r/video_driver.h"

#include <stdlib.h>

/* ------------------------------------------------------------------ *
 * Renderer state the shell owns on behalf of the backend.
 * ------------------------------------------------------------------ */
typedef struct d2r_shell {
    SDL_Window      *window;
    SDL_MetalView    metal_view;      /* hosts CAMetalLayer               */
    /* CAMetalLayer   *layer;        -- SDL_Metal_GetLayer(view), ObjC  */
    d2r_video_backend backend;        /* Metal impl of the vtable         */
    d2r_surface      surface;         /* the game's 8-bit framebuffer     */
    uint32_t        *shadow32;        /* converted output, w*h pixels     */
    d2r_palette      pal_current;     /* what the GPU holds               */
    d2r_palette      pal_target;      /* fade target                      */
    d2r_dirty_batch  dirty;
    int              quit;
} d2r_shell;

/* Placeholder backend context until the real Metal backend exists. */
static d2r_mock_video sh_backend_ctx_placeholder;

static const uint32_t D2R_W = 640, D2R_H = 480;

/* ------------------------------------------------------------------ *
 * Init: SDL3 video + Metal view. SDL_Metal_CreateView attaches a
 * CAMetalLayer to the window; on iOS the same call works under the SDL
 * UIKit backend, which is why the shell is one file for both targets.
 * ------------------------------------------------------------------ */
static int shell_init(d2r_shell *sh) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 0;
    }

    sh->window = SDL_CreateWindow(
        "d2-recomp",                      /* no Blizzard marks in titles  */
        (int)(D2R_W * 2), (int)(D2R_H * 2), /* default 2x integer scale    */
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
        SDL_WINDOW_METAL);
    if (!sh->window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return 0;
    }

    /* Metal plumbing outline:
     *   sh->metal_view = SDL_Metal_CreateView(sh->window);
     *   CAMetalLayer *layer = SDL_Metal_GetLayer(sh->metal_view);
     *   layer.device = MTLCreateSystemDefaultDevice();
     *   layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
     * Then build the pipeline once (see docs/reversing/VIDEO_ABI.md §3):
     *   - index texture:  MTLTextureDescriptor 640x480 R8Uint
     *   - palette texture: 256x1 BGRA8Unorm, usage ShaderRead | (hostWrite
     *     via replaceRegion per frame)
     *   - render pipeline: full-screen triangle-strip quad; vertex pass-
     *     through; fragment: uint idx = indexTex.sample(sampler, uv).r;
     *     out = paletteTex.sample(sampler, (idx+0.5)/256, 0.5);
     *   - sampler: MTLSamplerMinMagFilterNearest (crisp pixels);
     *     viewport centers a 4:3 integer-scaled rect with letterbox.
     */
    sh->metal_view = SDL_Metal_CreateView(sh->window);

    sh->shadow32 = malloc(sizeof(uint32_t) * D2R_W * D2R_H);
    if (!sh->shadow32) return 0;
    d2r_surface_init(&sh->surface, D2R_W, D2R_H, D2R_W, /* pitch bytes */ NULL);
    sh->surface.indices = malloc(D2R_W * D2R_H);
    if (!sh->surface.indices) return 0;

    sh->backend = *d2r_video_mock(&sh_backend_ctx_placeholder); /* Metal backend here */
    if (!sh->backend.create_surface(sh->backend.ctx, D2R_W, D2R_H)) return 0;
    sh->backend.set_palette(sh->backend.ctx, &sh->pal_current);
    d2r_dirty_init(&sh->dirty, 4 /* weld: 4px, good upload batching */);
    return 1;
}

/* ------------------------------------------------------------------ *
 * Events: Esc/q/close quits (mission: "keyboard quit"). Mouse/touch and
 * gamepad input feed the recompiled engine's input layer in later shells.
 * ------------------------------------------------------------------ */
static void shell_pump_events(d2r_shell *sh) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
            sh->quit = 1;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (ev.key.scancode == SDL_SCANCODE_ESCAPE ||
                ev.key.scancode == SDL_SCANCODE_Q) {
                sh->quit = 1;
            }
            break;
        default:
            break;
        }
    }
}

/* ------------------------------------------------------------------ *
 * One frame: the game hooks would write indices before this call.
 *   1. animate palette toward target (fixed point; torch flicker is just
 *      D2 mutating palette entries — re-uploading 1 KB/frame is free)
 *   2. LUT dirty regions into the 32-bit shadow (Mode A; Mode B would
 *      upload R8 indices + palette and let the shader LUT instead)
 *   3. flush dirty rects as replaceRegion uploads, present the drawable
 * ------------------------------------------------------------------ */
static void shell_frame(d2r_shell *sh) {
    d2r_palette_fade_step(&sh->pal_current, &sh->pal_target, 8);
    sh->backend.set_palette(sh->backend.ctx, &sh->pal_current);

    /* Demo: convert the dirty set the game produced this frame.
     * (The real shell calls into recompiled D2Client/D2CMP first.) */
    d2r_rect whole = { 0, 0, D2R_W, D2R_H };
    d2r_palette_apply_rect(&sh->pal_current, &sh->surface, sh->shadow32,
                           D2R_W, &whole);
    d2r_dirty_add(&sh->dirty, &whole);

    d2r_dirty_flush(&sh->dirty, &sh->backend, 1, sh->shadow32, D2R_W);
    sh->backend.present(sh->backend.ctx, 1);
}

static void shell_shutdown(d2r_shell *sh) {
    sh->backend.destroy_surface(sh->backend.ctx, 1);
    free(sh->shadow32);
    free(sh->surface.indices);
    /* SDL_Metal_DestroyView(sh->metal_view); */
    SDL_DestroyWindow(sh->window);
    SDL_Quit();
}

int SDL_main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    d2r_shell sh;
    memset(&sh, 0, sizeof sh);
    if (!shell_init(&sh)) {
        shell_shutdown(&sh);
        return 1;
    }
    while (!sh.quit) {
        shell_pump_events(&sh);
        shell_frame(&sh);
        /* Present is vsync-paced by CAMetalLayer; SDL3 exposes
         * SDL_SetRenderVSync analogues for the Metal path via the layer's
         * maximumDrawableCount + presentation interval. */
    }
    shell_shutdown(&sh);
    return 0;
}

#else  /* !D2R_HAVE_SDL3 — inert translation unit so nothing else builds it */
typedef int d2r_sdl_shell_disabled_t;
#endif /* D2R_HAVE_SDL3 */
