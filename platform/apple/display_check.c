/* Synthetic display check, shared by the macOS/iOS bundles. No game launch.
 * SDL owns the event loop; renderer/window operations stay on the main thread.
 * host_input.c's polling translator is not driven by this callback shell.
 */
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "host_video.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { D2R_CHECK_W = 640, D2R_CHECK_H = 480 };

typedef struct d2r_apple_app {
    d2r_sdl_video *video;
    d2r_video_backend *backend;
    d2r_surface surface;
    d2r_palette palette;
    uint32_t *rgba;
    int handle;
    unsigned frames, frame_limit;
    const char *screenshot;
    SDL_AtomicInt paused;
} d2r_apple_app;

static void d2r_apple_usage(void) {
    puts("usage: d2r-shell [--frames N] [--screenshot FILE.ppm] [--novsync]");
    puts("Synthetic palette display check; game startup is not connected.");
}

SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv) {
    int vsync = 1;
    d2r_apple_app *app = calloc(1, sizeof *app);
    *appstate = app; /* AppQuit cleans partial initialization on every exit. */
    if (!app) return SDL_APP_FAILURE;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--frames")) {
            if (++i == argc) goto bad_args;
            char *end;
            errno = 0;
            unsigned long n = strtoul(argv[i], &end, 10);
            if (errno || *end || end == argv[i] || argv[i][0] < '0' ||
                argv[i][0] > '9' || n == 0 || n > UINT_MAX) goto bad_args;
            app->frame_limit = (unsigned)n;
        } else if (!strcmp(argv[i], "--screenshot")) {
            if (++i == argc) goto bad_args;
            app->screenshot = argv[i];
        } else if (!strcmp(argv[i], "--novsync")) {
            vsync = 0;
        } else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            d2r_apple_usage();
            return SDL_APP_SUCCESS;
        } else {
            goto bad_args;
        }
    }
    if (app->screenshot && !app->frame_limit) goto bad_args;

    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "60");
    char err[256];
    app->video = d2r_sdl_video_create("D2 Recomp — display check",
        D2R_CHECK_W, D2R_CHECK_H, D2R_CHECK_W, D2R_CHECK_H, err, sizeof err);
    if (!app->video || !d2r_sdl_video_init_renderer(app->video, vsync, err, sizeof err)) {
        SDL_Log("d2r-shell: video: %s", err);
        return SDL_APP_FAILURE;
    }
    /* The host starts text input for a game; this check needs no keyboard UI. */
    int window_count = 0;
    SDL_Window **windows = SDL_GetWindows(&window_count);
    if (!windows) return SDL_APP_FAILURE;
    for (int i = 0; i < window_count; ++i) SDL_StopTextInput(windows[i]);
    SDL_free(windows);
    app->backend = d2r_sdl_video_backend(app->video);
    app->handle = app->backend->create_surface(app->backend->ctx, D2R_CHECK_W, D2R_CHECK_H);
    if (!app->handle) return SDL_APP_FAILURE;

    app->surface.indices = malloc(D2R_CHECK_W * D2R_CHECK_H);
    app->rgba = malloc(D2R_CHECK_W * D2R_CHECK_H * sizeof *app->rgba);
    if (!app->surface.indices || !app->rgba) return SDL_APP_FAILURE;
    d2r_surface_init(&app->surface, D2R_CHECK_W, D2R_CHECK_H,
                    D2R_CHECK_W, app->surface.indices);
    for (unsigned i = 0; i < 256; ++i)
        app->palette.c[i] = 0xff000000u | i | ((255u - i) << 8) | ((i ^ 0x55u) << 16);
    for (unsigned y = 0; y < D2R_CHECK_H; ++y)
        for (unsigned x = 0; x < D2R_CHECK_W; ++x)
            app->surface.indices[y * D2R_CHECK_W + x] = (uint8_t)((x / 8 + y / 8) & 255u);

    const d2r_rect whole = {0, 0, D2R_CHECK_W, D2R_CHECK_H};
    d2r_palette_apply_rect(&app->palette, &app->surface, app->rgba, D2R_CHECK_W, &whole);
    app->backend->set_palette(app->backend->ctx, &app->palette);
    app->backend->upload_indices(app->backend->ctx, app->handle, app->rgba, D2R_CHECK_W, &whole);
    SDL_Log("d2r-shell: synthetic display check; game startup is not connected");
    return SDL_APP_CONTINUE;

bad_args:
    d2r_apple_usage();
    return SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
    d2r_apple_app *app = appstate;
    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_TERMINATING:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_KEY_DOWN:
        if (event->key.key == SDLK_ESCAPE) return SDL_APP_SUCCESS;
        break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        SDL_SetAtomicInt(&app->paused, 1);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        SDL_SetAtomicInt(&app->paused, 0);
        break;
    default:
        break;
    }
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
    d2r_apple_app *app = appstate;
    if (SDL_GetAtomicInt(&app->paused)) return SDL_APP_CONTINUE;
    app->backend->present(app->backend->ctx, app->handle);
    ++app->frames;
    if (app->frame_limit && app->frames >= app->frame_limit) {
        if (app->screenshot && !d2r_sdl_video_save_screenshot(app->video, app->screenshot))
            return SDL_APP_FAILURE;
        SDL_Log("d2r-shell: completed %u synthetic frames", app->frames);
        return SDL_APP_SUCCESS;
    }
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    (void)result;
    d2r_apple_app *app = appstate;
    if (!app) return;
    free(app->rgba);
    free(app->surface.indices);
    d2r_sdl_video_destroy(app->video);
    free(app);
}
