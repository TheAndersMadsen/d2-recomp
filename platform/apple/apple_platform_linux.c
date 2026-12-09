/* Portable Linux/POSIX platform adapter for d2r-playhost (app_main.c).
 * Supplies the game directory from D2R_GAME_DIR (or current working directory)
 * and invokes import_finished on request so app_main.c's real Gap A1 boot path
 * can be exercised natively on Linux ARM64 with SDL3.
 */
#include "apple_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct d2r_apple_platform {
    d2r_apple_platform_hooks hooks;
    char game_root[1024];
    char save_root[1024];
    int playing;
    int background;
};

void d2r_apple_platform_keep_log(void) {} /* standard error is read here */

d2r_apple_platform *d2r_apple_platform_create(struct SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *expected_pe_sha256,
    char *error, size_t capacity) {
    (void)window;
    (void)expected_pe_sha256;
    if (!hooks) {
        if (error && capacity) snprintf(error, capacity, "missing platform hooks");
        return NULL;
    }
    d2r_apple_platform *p = (d2r_apple_platform *)calloc(1, sizeof *p);
    if (!p) {
        if (error && capacity) snprintf(error, capacity, "platform allocation failed");
        return NULL;
    }
    p->hooks = *hooks;
    const char *env_dir = getenv("D2R_GAME_DIR");
    if (env_dir && env_dir[0]) {
        snprintf(p->game_root, sizeof p->game_root, "%s", env_dir);
    } else {
        snprintf(p->game_root, sizeof p->game_root, ".");
    }
    const char *save_dir = getenv("D2R_SAVE_DIR");
    if (save_dir && save_dir[0]) {
        snprintf(p->save_root, sizeof p->save_root, "%s", save_dir);
    } else {
        snprintf(p->save_root, sizeof p->save_root, "%s", p->game_root);
    }
    return p;
}

const char *d2r_apple_platform_game_root(d2r_apple_platform *platform) {
    return platform ? platform->game_root : NULL;
}

const char *d2r_apple_platform_save_root(d2r_apple_platform *platform) {
    return platform ? platform->save_root : NULL;
}

int d2r_apple_platform_snapshot(d2r_apple_platform *platform, const char *name,
                                const unsigned char *rgba, int w, int h) {
    (void)platform; (void)name; (void)rgba; (void)w; (void)h;
    return 0; /* the controls are drawn by the renderer here: read that back */
}
int d2r_apple_platform_beside(d2r_apple_platform *platform, const char *relative, char *out, size_t size) {
    if (!platform || !relative || !relative[0] || relative[0] == '/' || !out || !size) return 0;
    return (size_t)snprintf(out, size, "%s/%s", platform->game_root, relative) < size;
}

void d2r_apple_platform_import(d2r_apple_platform *platform) {
    if (!platform || !platform->hooks.import_finished) return;
    platform->hooks.import_finished(platform->hooks.user, 1, "Game files ready.");
}

void d2r_apple_platform_set_playing(d2r_apple_platform *platform, int playing) {
    if (platform) platform->playing = playing;
}

void d2r_apple_platform_set_session_ended(d2r_apple_platform *platform, int ended) {
    (void)platform; (void)ended;
}

void d2r_apple_platform_background(d2r_apple_platform *platform, int background) {
    if (platform) platform->background = background;
}

void d2r_apple_platform_begin_background_task(d2r_apple_platform *platform) {
    (void)platform;
}

void d2r_apple_platform_end_background_task(d2r_apple_platform *platform) {
    (void)platform;
}

int d2r_apple_platform_hud(d2r_apple_platform *platform, const d2r_apple_hud *hud) {
    (void)platform; (void)hud;
    return 0; /* no native overlay on this host: the shell draws the controls */
}

void d2r_apple_platform_status(d2r_apple_platform *platform, const char *message) {
    (void)platform; (void)message; /* app_main draws the message itself */
}

void d2r_apple_platform_game_feedback(d2r_apple_platform *platform, const d2r_game_snapshot *snap) {
    (void)platform; (void)snap;
}

void d2r_apple_platform_set_haptics_enabled(d2r_apple_platform *platform, int enabled) {
    (void)platform; (void)enabled;
}

void d2r_apple_platform_toast(d2r_apple_platform *platform, const char *message) {
    (void)platform; (void)message;
}

int d2r_apple_platform_saved_preset(d2r_apple_platform *platform, char *out, size_t capacity) {
    (void)platform; (void)out; (void)capacity;
    return 0;
}

void d2r_apple_platform_refresh_pointer(d2r_apple_platform *platform) {
    (void)platform;
}

void d2r_apple_platform_destroy(d2r_apple_platform *platform) {
    free(platform);
}
