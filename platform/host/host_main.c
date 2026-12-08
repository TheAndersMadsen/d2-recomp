/* host_main.c — d2r_host: the desktop shell the recompiled game runs in.
 *
 * Threading (docs/platform/HOST.md §3 for the full story): the MAIN thread
 * owns SDL — it pumps OS events and services the window (fullscreen toggle,
 * close). The GAME thread runs the Win32-style message loop and every video
 * backend call, exactly as recompiled Diablo II will. The two meet only in
 * the d2r_host_input ring (host_input.h).
 *
 * Modes:
 *   d2r_host                     animated demo, until the window closes
 *   d2r_host --demo --frames N   draw N frames, exit 0 (headless-verifiable
 *                                with SDL_VIDEO_DRIVER=offscreen)
 *   + --screenshot FILE.ppm      dump the presented window after frame N-1
 *   + --mode WxH                 game mode 640x480 (default) / 800x600
 *   + --window WxH               initial window size (default 2x mode)
 *   + --fps N                    frame pacing cap (default 60; 0 = unbound)
 *   + --novsync                  disable renderer vsync
 *
 * Demo content is fully deterministic so a checker script can recompute it
 * (rules documented at demo_* below).
 */
#include "host_input.h"
#include "host_video.h"
#include "d2r/video_driver.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct host_ctx {
    /* config */
    int  game_w, game_h;
    int  win_w, win_h;
    int  fps;                    /* 0 = unbound                        */
    int  frame_limit;            /* 0 = until quit                     */
    int  vsync;
    char shot_path[512];
    int  take_shot;

    /* live state */
    d2r_sdl_video  *video;
    d2r_host_input *input;
    SDL_AtomicInt   done;        /* game thread finished               */
} host_ctx;

/* ------------------------------------------------------------------ *
 * Demo content — deterministic, mirrored by the verification script.
 *
 * Rules:
 *   base palette: entry i = pack(r=i, g=255-i, b=(i*3)&0xFF, a=255)
 *   frame f (0-based) palette: out[(i+f)&0xFF] = base[i]   (cycle by f)
 *   init (frame 0, full frame):  idx(x,y)    = (x+y)&0xFF
 *   band (every frame):          idx(x,y)    = (x+y+128+f)&0xFF for
 *       x in [bx, bx+160), y in [by, by+120),
 *       bx = (7*f) % (W-160), by = (3*f) % (H-120)
 *   status bar (every frame):    idx(x,y)    = (x/4+f)&0xFF for
 *       y in [H-20, H)
 *   dirty set = FULL frame every frame: the palette cycles per frame and
 *       indexed pixels are cached in the 32-bit texture, so a palette
 *       change invalidates everything (same as a D2 palette-fade frame).
 *       Band + bar rects are added after the full frame and absorbed into
 *       rects[0] — one upload per frame through the coalescing batch.
 * ------------------------------------------------------------------ */

#define D2R_DEMO_BAND_W 160
#define D2R_DEMO_BAND_H 120
#define D2R_DEMO_BAR_H  20

static void demo_base_palette(d2r_palette *p) {
    for (uint32_t i = 0; i < 256; i++) {
        p->c[i] = d2r_rgba_pack((uint8_t)i, (uint8_t)(255u - i),
                                (uint8_t)((i * 3u) & 0xFFu), 0xFF);
    }
}

static void demo_cycle_palette(d2r_palette *out, const d2r_palette *base,
                              uint32_t frame) {
    for (uint32_t i = 0; i < 256; i++)
        out->c[(i + frame) & 0xFFu] = base->c[i];
}

static void demo_band_rect(uint32_t frame, uint32_t w, uint32_t h,
                           d2r_rect *r) {
    r->w = D2R_DEMO_BAND_W < w ? D2R_DEMO_BAND_W : w;
    r->h = D2R_DEMO_BAND_H < h ? D2R_DEMO_BAND_H : h;
    r->x = w > r->w ? (7u * frame) % (w - r->w) : 0;
    r->y = h > r->h ? (3u * frame) % (h - r->h) : 0;
}

static void demo_write_band(d2r_surface *s, const d2r_rect *band,
                            uint32_t frame) {
    for (uint32_t y = 0; y < band->h; y++) {
        uint8_t *row = s->indices + (size_t)(band->y + y) * s->pitch + band->x;
        for (uint32_t x = 0; x < band->w; x++)
            row[x] = (uint8_t)((band->x + x + band->y + y + 128u + frame) &
                               0xFFu);
    }
}

static void demo_write_bar(d2r_surface *s, uint32_t frame) {
    for (uint32_t y = s->h >= D2R_DEMO_BAR_H ? s->h - D2R_DEMO_BAR_H : 0;
         y < s->h; y++) {
        uint8_t *row = s->indices + (size_t)y * s->pitch;
        for (uint32_t x = 0; x < s->w; x++)
            row[x] = (uint8_t)((x / 4u + frame) & 0xFFu);
    }
}

/* ------------------------------------------------------------------ *
 * Game thread — the future home of the recompiled engine
 * ------------------------------------------------------------------ */

static void game_pace(uint32_t *next_tick, int fps) {
    if (fps <= 0) return;
    *next_tick += 1000u / (uint32_t)fps;
    uint32_t now = SDL_GetTicks();
    if (*next_tick > now) {
        SDL_Delay(*next_tick - now);
    } else {
        /* fell behind (debugger, slow box): resync instead of bursting */
        *next_tick = now;
    }
}

static int SDLCALL game_thread(void *data) {
    host_ctx *c = data;

    char err[256];
    if (!d2r_sdl_video_init_renderer(c->video, c->vsync, err, sizeof err)) {
        SDL_Log("game: renderer init failed: %s", err);
        SDL_SetAtomicInt(&c->done, 1);
        return 1;
    }

    d2r_video_backend *vb = d2r_sdl_video_backend(c->video);

    uint8_t *idx_mem = malloc((size_t)c->game_w * c->game_h);
    uint32_t *shadow = malloc(sizeof(uint32_t) * (size_t)c->game_w * c->game_h);
    if (!idx_mem || !shadow) {
        SDL_Log("game: out of memory");
        free(idx_mem);
        free(shadow);
        SDL_SetAtomicInt(&c->done, 1);
        return 1;
    }
    d2r_surface s;
    d2r_surface_init(&s, (uint32_t)c->game_w, (uint32_t)c->game_h,
                     (uint32_t)c->game_w, idx_mem);

    int handle = vb->create_surface(vb->ctx, s.w, s.h);
    if (!handle) {
        SDL_Log("game: backend refused %ux%u surface", s.w, s.h);
        d2r_sdl_video_shutdown_renderer(c->video);
        free(idx_mem);
        free(shadow);
        SDL_SetAtomicInt(&c->done, 1);
        return 1;
    }

    d2r_dirty_batch dirty;
    d2r_dirty_init(&dirty, 8); /* weld: 8 px, batches adjacent demo writes */

    d2r_palette base, pal;
    demo_base_palette(&base);
    demo_cycle_palette(&pal, &base, 0);

    uint32_t next_tick = SDL_GetTicks();
    uint32_t frame = 0;

    while (!c->frame_limit || frame < (uint32_t)c->frame_limit) {
        /* The Win32 message loop of the game. */
        d2r_host_msg m;
        while (d2r_host_peek_message(c->input, &m, 1)) {
            if (m.message == D2R_WM_CLOSE || m.message == D2R_WM_QUIT)
                goto out;
        }

        /* --- engine would render here; demo pattern instead ----------
         * The palette cycles EVERY frame, and indexed pixels are cached in
         * the 32-bit texture between uploads — so any palette change makes
         * the whole frame dirty (this is exactly D2's palette-fade frame).
         * The animated band + status bar are the moving content inside it;
         * added after the full frame they exercise the batch absorb path
         * (rect[0] unions everything -> one upload). */
        d2r_rect rects[3];
        uint32_t nrects = 0;
        if (frame == 0) {
            for (uint32_t y = 0; y < s.h; y++) {
                uint8_t *row = s.indices + (size_t)y * s.pitch;
                for (uint32_t x = 0; x < s.w; x++)
                    row[x] = (uint8_t)((x + y) & 0xFFu);
            }
        } else {
            demo_band_rect(frame, s.w, s.h, &rects[nrects]);
            nrects++;
            demo_write_band(&s, &rects[nrects - 1], frame);
            rects[nrects++] = (d2r_rect){ 0, s.h >= D2R_DEMO_BAR_H
                                              ? s.h - D2R_DEMO_BAR_H : 0,
                                          s.w,
                                          s.h >= D2R_DEMO_BAR_H
                                              ? D2R_DEMO_BAR_H : s.h };
            demo_write_bar(&s, frame);
        }
        rects[nrects++] = (d2r_rect){ 0, 0, s.w, s.h }; /* full frame */

        demo_cycle_palette(&pal, &base, frame);
        vb->set_palette(vb->ctx, &pal);

        for (uint32_t i = 0; i < nrects; i++) {
            d2r_palette_apply_rect(&pal, &s, shadow, s.w, &rects[i]);
            d2r_dirty_add(&dirty, &rects[i]);
        }
        d2r_dirty_flush(&dirty, vb, handle, shadow, s.w);
        vb->present(vb->ctx, handle);

        if (c->take_shot && frame == (uint32_t)(c->frame_limit - 1)) {
            if (!d2r_sdl_video_save_screenshot(c->video, c->shot_path))
                SDL_Log("game: screenshot failed");
        }

        frame++;
        game_pace(&next_tick, c->fps);
    }

out:
    vb->destroy_surface(vb->ctx, handle);
    d2r_sdl_video_shutdown_renderer(c->video);
    free(idx_mem);
    free(shadow);
    SDL_SetAtomicInt(&c->done, 1);
    return 0;
}

/* ------------------------------------------------------------------ *
 * Main thread — SDL event pump + window services
 * ------------------------------------------------------------------ */

static void on_fullscreen_toggle(void *user) {
    d2r_sdl_video_toggle_fullscreen((d2r_sdl_video *)user);
}

static void usage(FILE *out, const char *argv0) {
    fprintf(out,
        "usage: %s [--demo] [--frames N] [--screenshot FILE.ppm]\n"
        "          [--mode WxH] [--window WxH] [--fps N] [--novsync]\n",
        argv0);
}

int main(int argc, char **argv) {
    host_ctx c;
    memset(&c, 0, sizeof c);
    c.game_w = 640;
    c.game_h = 480;
    c.fps = 60;
    c.vsync = 1;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--demo") || !strcmp(argv[i], "--frames")) {
            if (!strcmp(argv[i], "--frames")) {
                if (++i >= argc) { usage(stderr, argv[0]); return 2; }
                c.frame_limit = atoi(argv[i]);
                if (c.frame_limit < 0) c.frame_limit = 0;
            }
        } else if (!strcmp(argv[i], "--screenshot")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            snprintf(c.shot_path, sizeof c.shot_path, "%s", argv[i]);
            c.take_shot = 1;
        } else if (!strcmp(argv[i], "--mode")) {
            if (++i >= argc || sscanf(argv[i], "%dx%d", &c.game_w,
                                      &c.game_h) != 2 ||
                c.game_w <= 0 || c.game_h <= 0) {
                usage(stderr, argv[0]);
                return 2;
            }
        } else if (!strcmp(argv[i], "--window")) {
            if (++i >= argc || sscanf(argv[i], "%dx%d", &c.win_w,
                                      &c.win_h) != 2 ||
                c.win_w <= 0 || c.win_h <= 0) {
                usage(stderr, argv[0]);
                return 2;
            }
        } else if (!strcmp(argv[i], "--fps")) {
            if (++i >= argc) { usage(stderr, argv[0]); return 2; }
            c.fps = atoi(argv[i]);
        } else if (!strcmp(argv[i], "--novsync")) {
            c.vsync = 0;
        } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            usage(stdout, argv[0]);
            return 0;
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(stderr, argv[0]);
            return 2;
        }
    }

    char err[256];
    c.video = d2r_sdl_video_create("d2r_host", c.game_w, c.game_h,
                                   c.win_w, c.win_h, err, sizeof err);
    if (!c.video) {
        fprintf(stderr, "d2r_host: video init failed: %s\n", err);
        return 1;
    }

    c.input = d2r_host_input_create();
    if (!c.input) {
        fprintf(stderr, "d2r_host: input init failed\n");
        d2r_sdl_video_destroy(c.video);
        return 1;
    }
    d2r_host_input_set_fullscreen_cb(c.input, on_fullscreen_toggle, c.video);

    SDL_Thread *game = SDL_CreateThread(game_thread, "d2r-game", &c);
    if (!game) {
        fprintf(stderr, "d2r_host: game thread: %s\n", SDL_GetError());
        d2r_host_input_destroy(c.input);
        d2r_sdl_video_destroy(c.video);
        return 1;
    }

    while (!SDL_GetAtomicInt(&c.done)) {
        /* report the letterbox view so the pump maps mouse into game space */
        d2r_host_view view;
        d2r_sdl_video_get_view(c.video, &view);
        d2r_host_input_set_view(c.input, &view);

        d2r_host_input_pump(c.input);
        if (d2r_host_input_quit(c.input)) {
            /* one WM_QUIT after WM_CLOSE, PostQuitMessage-style */
            static int posted;
            if (!posted) {
                posted = 1;
                d2r_host_msg q;
                memset(&q, 0, sizeof q);
                q.message = D2R_WM_QUIT;
                q.time = (uint32_t)SDL_GetTicks();
                d2r_host_input_post(c.input, &q);
            }
        }
        SDL_Delay(4); /* event loop idle tick; pacing lives in game_thread */
    }

    SDL_WaitThread(game, NULL);
    d2r_host_input_destroy(c.input);
    d2r_sdl_video_destroy(c.video); /* also SDL_Quit */
    return 0;
}
