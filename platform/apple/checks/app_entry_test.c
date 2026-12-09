/* Actual app_main.c callbacks with an explicit fake native platform. This
 * exercises portable entry/lifecycle closure, not Objective-C or a game. */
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
#include <stdatomic.h>
#include <pthread.h>

struct d2r_apple_platform { d2r_apple_platform_hooks hooks; };
static struct d2r_apple_platform platform;
static int fail_platform, created, destroyed, background_calls, background_value;
static int imports, playing_calls;
void d2r_apple_platform_keep_log(void) {}
int d2r_apple_platform_snapshot(d2r_apple_platform *p, const char *name, const unsigned char *rgba, int w, int h) {
    (void)p; (void)name; (void)rgba; (void)w; (void)h; return 0;
}
int d2r_apple_platform_beside(d2r_apple_platform *p, const char *relative, char *out, size_t size) {
    (void)p; (void)relative; (void)out; (void)size; return 0;
}
d2r_apple_platform *d2r_apple_platform_create(SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *hash, char *error, size_t n) {
    assert(SDL_IsMainThread() && window && !hash);
    if (fail_platform) { snprintf(error, n, "injected native setup failure"); return NULL; }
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
    ++imports;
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
    ++background_calls; background_value = background;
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
static void event(void *app, Uint32 type) {
    SDL_Event e = {0}; e.type = type;
    assert(SDL_AppEvent(app, &e) == SDL_APP_CONTINUE);
}
static int producer(void *app) {
    /* Notifications survive a full input queue. All platform hooks must still
     * run on main, never on this SDL_AppEvent caller. */
    for (int i = 0; i < 300; ++i) event(app, SDL_EVENT_MOUSE_MOTION);
    event(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
    event(app, SDL_EVENT_DID_ENTER_BACKGROUND);
    return 0;
}

#ifdef D2R_TEST_JOIN_WRAP
static atomic_int join_calls;
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_pthread_join(pthread_t thread, void **result) {
    atomic_fetch_add(&join_calls, 1);
    return __real_pthread_join(thread, result);
}
#endif
static atomic_int finish_run;
static int synthetic_run(d2r_apple_session *session, void *user) {
    assert(!SDL_IsMainThread());
    Uint64 until = SDL_GetTicks() + 5000;
    while (!atomic_load(&finish_run)) {
        assert(SDL_GetTicks() < until);
        SDL_Delay(1);
    }
    (void)session;
    return *(int *)user;
}
static void completion_case(int result, int background, int quit_running) {
    void *state = NULL;
    char *args[] = {"apple-completion-check", NULL};
    assert(SDL_AppInit(&state, 1, args) == SDL_APP_CONTINUE);
    d2r_apple_app *app = state;
    assert(!app->session_completed);
    char initial[sizeof app->message];
    memcpy(initial, app->message, sizeof initial);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(!app->session_completed && !strcmp(initial, app->message));
    d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL);
    assert(host);
    atomic_store(&finish_run, 0);
    assert(d2r_apple_session_start(app->session, host, synthetic_run, &result));
    if (background) event(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
    if (quit_running) event(app, SDL_EVENT_QUIT);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(!app->session_completed && app->guest_input.host == host);
    int playing_before = playing_calls;
#ifdef D2R_TEST_JOIN_WRAP
    int joins_before = atomic_load(&join_calls);
#endif
    atomic_store(&finish_run, 1);
    Uint64 until = SDL_GetTicks() + 5000;
    SDL_AppResult expected = quit_running ? (result ? SDL_APP_FAILURE : SDL_APP_SUCCESS) : SDL_APP_CONTINUE;
    SDL_AppResult iteration;
    do {
        assert(SDL_GetTicks() < until);
        iteration = SDL_AppIterate(app);
        SDL_Delay(1);
    } while (!app->session_completed);
    assert(iteration == expected && app->session_result == result);
    assert(!app->guest_input.host && playing_calls == playing_before + 1);
    assert(strstr(app->message, result ? "result -37" : "completed"));
    assert(!app->quit || quit_running);
    if (!quit_running) {
        assert(!d2r_apple_session_stopping(app->session));
        for (int i = 0; i < 3; ++i) assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
        assert(playing_calls == playing_before + 1);
        if (background) {
            event(app, SDL_EVENT_DID_ENTER_FOREGROUND);
            assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
        }
        event(app, SDL_EVENT_QUIT);
    }
    expected = result ? SDL_APP_FAILURE : SDL_APP_SUCCESS;
    assert(SDL_AppIterate(app) == expected);
    SDL_AppQuit(app, expected);
#ifdef D2R_TEST_JOIN_WRAP
    assert(atomic_load(&join_calls) == joins_before + 1);
#endif
    d2r_u32_host_destroy(host); /* borrowed until app reaped the worker */
}

int main(void) {
    SDL_SetMainReady();
    void *app = NULL;
    char *args[] = {"apple-entry-check", NULL};
    assert(SDL_AppInit(&app, 1, args) == SDL_APP_CONTINUE);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    event(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
    event(app, SDL_EVENT_DID_ENTER_BACKGROUND);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(background_calls == 1 && background_value == 1);
    event(app, SDL_EVENT_DID_ENTER_FOREGROUND);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(background_calls == 2 && background_value == 0);
    SDL_Thread *thread = SDL_CreateThread(producer, "apple-event-test", app);
    assert(thread); SDL_WaitThread(thread, NULL);
    assert(background_calls == 2);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(background_calls == 3 && background_value == 1);
    event(app, SDL_EVENT_DID_ENTER_FOREGROUND);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(background_calls == 4 && background_value == 0);
    platform.hooks.audio_pause(platform.hooks.user, 1);
    event(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
    event(app, SDL_EVENT_DID_ENTER_FOREGROUND);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    assert(background_calls == 4); /* no stale transient native activation */
    platform.hooks.audio_pause(platform.hooks.user, 0);
    SDL_Event key = {0}; key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_O; key.key.mod = SDL_KMOD_CTRL;
    assert(SDL_AppEvent(app, &key) == SDL_APP_CONTINUE);
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE && imports == 1);
    for (int i = 0; i < 300; ++i) event(app, SDL_EVENT_MOUSE_MOTION);
    event(app, SDL_EVENT_QUIT);
    assert(SDL_AppIterate(app) == SDL_APP_SUCCESS);
    SDL_AppQuit(app, SDL_APP_SUCCESS);
    assert(created == 1 && destroyed == 1);
    completion_case(0, 0, 0);
    completion_case(-37, 1, 0);
    completion_case(-37, 0, 1);
    assert(created == destroyed);
    fail_platform = 1; app = NULL;
    assert(SDL_AppInit(&app, 1, args) == SDL_APP_FAILURE);
    SDL_AppQuit(app, SDL_APP_FAILURE);
    assert(created == destroyed);
    SDL_AppQuit(NULL, SDL_APP_FAILURE);
    puts("apple app entry: PASS (native mock, coalesced lifecycle, worker events, overflow/quit, import, partial cleanup, natural completion/result, background reaping, single join, running shutdown)");
    return 0;
}
