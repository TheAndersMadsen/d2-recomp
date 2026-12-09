/* The real app_main.c callbacks compiled with D2R_APPLE_BOOT_WIRING=1: import
 * completion arms the wired d2r_apple_session_start call site, the boot_run
 * refusal completes the session with D2R_APPLE_BOOT_REFUSED, and the USER32
 * host is reaped after the join. Host-side proof for MAC_FIRST_RUN gap A1's
 * wired call site; the fake native platform mirrors app_entry_test.c. */
#define SDL_MAIN_USE_CALLBACKS 1
#define SDL_MAIN_NOIMPL 1
#define SDL_MAIN_HANDLED 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "apple_platform.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#undef main
#define SDL_AppInit check_app_init
#define SDL_AppEvent check_app_event
#define SDL_AppIterate check_app_iterate
#define SDL_AppQuit check_app_quit
#include "../app_main.c"
#include <pthread.h>

struct d2r_apple_platform { d2r_apple_platform_hooks hooks; };
static struct d2r_apple_platform platform;
static int created, destroyed, playing_calls;
void d2r_apple_platform_keep_log(void) {}
int d2r_apple_platform_snapshot(d2r_apple_platform *p, const char *name, const unsigned char *rgba, int w, int h) {
    (void)p; (void)name; (void)rgba; (void)w; (void)h; return 0;
}
int d2r_apple_platform_beside(d2r_apple_platform *p, const char *relative, char *out, size_t size) {
    (void)p; (void)relative; (void)out; (void)size; return 0;
}
d2r_apple_platform *d2r_apple_platform_create(SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *hash, char *error, size_t n) {
    (void)error; (void)n;
    assert(SDL_IsMainThread() && window && !hash);
    platform.hooks = *hooks;
    ++created;
    return &platform;
}
void d2r_apple_platform_destroy(d2r_apple_platform *p) {
    assert(SDL_IsMainThread());
    if (p) { assert(p == &platform); ++destroyed; }
}
void d2r_apple_platform_import(d2r_apple_platform *p) {
    assert(SDL_IsMainThread() && p == &platform);
    p->hooks.import_finished(p->hooks.user, 1, "test files ready");
}
void d2r_apple_platform_set_playing(d2r_apple_platform *p, int playing) {
    assert(SDL_IsMainThread() && p == &platform && !playing);
    ++playing_calls;
}
void d2r_apple_platform_set_session_ended(d2r_apple_platform *p, int ended) {
    (void)p; (void)ended;
}
void d2r_apple_platform_background(d2r_apple_platform *p, int background) {
    assert(SDL_IsMainThread() && p == &platform);
    (void)background;
}
void d2r_apple_platform_begin_background_task(d2r_apple_platform *p) { (void)p; }
void d2r_apple_platform_end_background_task(d2r_apple_platform *p) { (void)p; }
int d2r_apple_platform_hud(d2r_apple_platform *p, const d2r_apple_hud *hud) {
    assert(SDL_IsMainThread() && p == &platform && hud);
    return 0;
}
void d2r_apple_platform_status(d2r_apple_platform *p, const char *message) {
    assert(SDL_IsMainThread() && p == &platform && message);
}
void d2r_apple_platform_game_feedback(d2r_apple_platform *p, const d2r_game_snapshot *snap) {
    (void)p; (void)snap;
}
void d2r_apple_platform_set_haptics_enabled(d2r_apple_platform *p, int enabled) {
    (void)p; (void)enabled;
}
void d2r_apple_platform_toast(d2r_apple_platform *p, const char *message) {
    (void)p; (void)message;
}
int d2r_apple_platform_saved_preset(d2r_apple_platform *p, char *out, size_t capacity) {
    (void)p; (void)out; (void)capacity;
    return 0;
}
void d2r_apple_platform_refresh_pointer(d2r_apple_platform *p) { (void)p; }

int main(void) {
    SDL_SetMainReady();
    void *state = NULL;
    char *args[] = {"apple-bootwiring-check", NULL};
    assert(SDL_AppInit(&state, 1, args) == SDL_APP_CONTINUE);
    d2r_apple_app *app = state;
    /* Nothing starts before a completed import. */
    assert(!app->session_completed && !app->files_ready && !app->boot_host);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(!app->session_completed);
    /* A failed import must not arm the wiring. */
    platform.hooks.import_finished(platform.hooks.user, 0, "import failed");
    assert(!app->files_ready && !app->session_completed && !app->boot_host);
    assert(!strcmp(app->message, "import failed"));
    /* A completed import arms the wired start; boot_run refuses at once. */
    platform.hooks.import_finished(platform.hooks.user, 1, "test files ready");
    assert(app->files_ready);
    /* Keyboard events reach the armed session's USER32 host (the on-screen
     * keyboard and hardware keys both arrive as SDL key presses). The host is
     * reaped only by a later iteration on this thread, so its ring can be read
     * here; the refusing boot_run never drains it. */
    assert(app->boot_host);
    SDL_Event key = {0};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_A; key.key.key = SDLK_A; key.key.down = true;
    handle_event(app, &key);
    key.type = SDL_EVENT_KEY_UP; key.key.down = false;
    handle_event(app, &key);
    int key_downs = 0, key_ups = 0;
    for (d2r_host_msg msg; d2r_u32_host_peek(app->boot_host, &msg, 1) == 1;) {
        if (msg.message == D2R_WM_KEYDOWN && msg.wParam == 'A') { assert(!key_ups); ++key_downs; }
        if (msg.message == D2R_WM_KEYUP && msg.wParam == 'A') { assert(key_downs == 1); ++key_ups; }
    }
    assert(key_downs == 1 && key_ups == 1);
    Uint64 until = SDL_GetTicks() + 5000;
    while (!app->session_completed) {
        assert(SDL_GetTicks() < until);
        assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
        SDL_Delay(1);
    }
    assert(app->session_result == D2R_APPLE_BOOT_REFUSED);
    assert(!app->boot_host); /* USER32 host reaped after the successful join */
    assert(strstr(app->message, "result 3"));
    assert(playing_calls == 2); /* AppInit's idle reset + completion's set_playing(0) */
    /* Quitting after the refusal reports the failed result. */
    SDL_Event quit = {0}; quit.type = SDL_EVENT_QUIT;
    assert(SDL_AppEvent(app, &quit) == SDL_APP_CONTINUE);
    assert(SDL_AppIterate(app) == SDL_APP_FAILURE);
    SDL_AppQuit(app, SDL_APP_FAILURE);
    assert(created == 1 && destroyed == 1);
    puts("apple app boot wiring: PASS (import arms start, keyboard events reach the "
         "USER32 host, boot_run refuses with D2R_APPLE_BOOT_REFUSED, USER32 host "
         "reaped after join, failure result on quit)");
    return 0;
}
