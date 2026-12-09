/* The real app_main.c launch path (D2R_APPLE_GAME_LAUNCH_REAL) with a stub
 * runner: the launch worker must read app-owned copies of the game and save
 * roots, never the storage behind the platform accessors.
 *
 * Found in the iOS 27.1 simulator on 2026-12-07: apple_platform.m returns
 * NSURL fileSystemRepresentation storage, which is only valid until the
 * caller's autorelease pool drains. app_main.c kept that pointer in
 * launch_cfg and the launcher read it later on the session worker, so on most
 * launches the sandbox root was garbage (first read valid, second read
 * reused memory). The guest then found none of its files and died in its own
 * log writer with ExceptionCode c000000d. The fake platform below hands out
 * scratch storage and overwrites it as soon as the start call returns, which
 * is the same hazard made deterministic.
 *
 * Also covered here: how the app ends a run. The game's own exit closes the
 * app (found the same day: "Exit Diablo II" left it hung on its last frame,
 * because teardown joined guest worker threads that never end); a trap or a
 * run that never reached guest code is reported on the start screen; and the
 * arena outlives any run that executed guest code. */
#define SDL_MAIN_USE_CALLBACKS 1
#define SDL_MAIN_NOIMPL 1
#define SDL_MAIN_HANDLED 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "apple_platform.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef main
#define SDL_AppInit check_app_init
#define SDL_AppEvent check_app_event
#define SDL_AppIterate check_app_iterate
#define SDL_AppQuit check_app_quit
#include "../app_main.c"

#define GAME_ROOT "/volatile/Game Data"
#define SAVE_ROOT "/volatile/Game Data/Save"

struct d2r_apple_platform { d2r_apple_platform_hooks hooks; };
static struct d2r_apple_platform platform;
static int created, destroyed, playing_on, playing_off;
static char scratch_game[64], scratch_save[64];
static int omit_save_root;

void d2r_apple_platform_keep_log(void) {}
int d2r_apple_platform_snapshot(d2r_apple_platform *p, const char *name, const unsigned char *rgba, int w, int h) {
    (void)p; (void)name; (void)rgba; (void)w; (void)h; return 0;
}
int d2r_apple_platform_beside(d2r_apple_platform *p, const char *relative, char *out, size_t size) {
    (void)p; (void)relative; (void)out; (void)size; return 0;
}
d2r_apple_platform *d2r_apple_platform_create(SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *hash, char *error, size_t n) {
    (void)error; (void)n; (void)hash;
    assert(SDL_IsMainThread() && window);
    platform.hooks = *hooks;
    ++created;
    return &platform;
}
void d2r_apple_platform_destroy(d2r_apple_platform *p) {
    assert(SDL_IsMainThread());
    if (p) { assert(p == &platform); ++destroyed; }
}
const char *d2r_apple_platform_game_root(d2r_apple_platform *p) {
    assert(SDL_IsMainThread() && p == &platform);
    return scratch_game;
}
const char *d2r_apple_platform_save_root(d2r_apple_platform *p) {
    assert(SDL_IsMainThread() && p == &platform);
    return omit_save_root ? NULL : scratch_save;
}
void d2r_apple_platform_import(d2r_apple_platform *p) {
    assert(SDL_IsMainThread() && p == &platform);
    p->hooks.import_finished(p->hooks.user, 1, "test files ready");
}
void d2r_apple_platform_set_playing(d2r_apple_platform *p, int playing) {
    assert(SDL_IsMainThread() && p == &platform);
    if (playing) ++playing_on; else ++playing_off;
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

/* Stub runner in place of apple_game_launch.c. Runs on the session worker;
 * waits until main has overwritten the accessor storage, then reads the
 * configured paths the way the real launcher does (more than once). */
static SDL_Semaphore *scribbled;
static SDL_AtomicInt run_calls, run_waited, run_game_ok, run_save_ok;
enum { END_EXIT, END_TRAP, END_REFUSED };
static int run_ending;
int d2r_apple_game_launch_run(d2r_apple_session *session, d2r_u32_host *boot_host,
                              d2r_memory *arena, d2r_apple_launch_config *cfg) {
    assert(session && boot_host && arena && cfg);
    SDL_SetAtomicInt(&run_waited, SDL_WaitSemaphoreTimeout(scribbled, 5000) ? 1 : 0);
    char exe[256];
    snprintf(exe, sizeof exe, "%s/Game.exe", cfg->game_root ? cfg->game_root : "(null)");
    int game_ok = cfg->game_root && !strcmp(cfg->game_root, GAME_ROOT) &&
        !strcmp(exe, GAME_ROOT "/Game.exe");
    int save_ok = omit_save_root ? cfg->save_root == NULL
        : (cfg->save_root && !strcmp(cfg->save_root, SAVE_ROOT));
    SDL_SetAtomicInt(&run_game_ok, game_ok);
    SDL_SetAtomicInt(&run_save_ok, save_ok);
    SDL_AddAtomicInt(&run_calls, 1);
    if (run_ending == END_REFUSED) return 4; /* e.g. the image failed to load */
    cfg->threads_retained = 1;               /* guest code ran */
    if (run_ending == END_TRAP) {
        cfg->trapped = 1;
        snprintf(cfg->trap_msg, sizeof cfg->trap_msg, "CPU trap at 0x00401000: test");
        return 8;
    }
    cfg->guest_exit_code = 0;
    return 0;
}

static void run_once(int without_save_root, int ending) {
    omit_save_root = without_save_root;
    run_ending = ending;
    snprintf(scratch_game, sizeof scratch_game, "%s", GAME_ROOT);
    snprintf(scratch_save, sizeof scratch_save, "%s", SAVE_ROOT);
    SDL_SetAtomicInt(&run_calls, 0);
    created = destroyed = playing_on = playing_off = 0;

    void *state = NULL;
    char *args[] = {"apple-launchpaths-check", "--no-audio", NULL};
    assert(SDL_AppInit(&state, 2, args) == SDL_APP_CONTINUE);
    d2r_apple_app *app = state;
    assert(app->arena_ready && !app->files_ready && !app->boot_host);
    assert(!app->launch_cfg.enable_audio);

    /* A completed import starts the session; the worker is now inside the
     * stub runner, parked until the accessor storage has been destroyed. */
    platform.hooks.import_finished(platform.hooks.user, 1, "test files ready");
    assert(app->files_ready && app->boot_host && app->launch_arena);
    assert(strstr(app->message, "Game session started."));
    assert(playing_on == 1);
    memset(scratch_game, '#', sizeof scratch_game - 1);
    memset(scratch_save, '#', sizeof scratch_save - 1);

    /* The launch configuration points at app-owned bytes, not at the
     * accessor's storage, and still holds the original paths. */
    assert(app->launch_cfg.game_root == app->launch_game_root);
    assert(!strcmp(app->launch_cfg.game_root, GAME_ROOT));
    if (without_save_root) {
        assert(app->launch_cfg.save_root == NULL);
    } else {
        assert(app->launch_cfg.save_root == app->launch_save_root);
        assert(!strcmp(app->launch_cfg.save_root, SAVE_ROOT));
    }
    SDL_SignalSemaphore(scribbled);

    Uint64 until = SDL_GetTicks() + 10000;
    while (!app->session_completed) {
        assert(SDL_GetTicks() < until);
        assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
        SDL_Delay(1);
    }
    /* What the worker saw after the scribble. */
    assert(SDL_GetAtomicInt(&run_calls) == 1);
    assert(SDL_GetAtomicInt(&run_waited) == 1);
    assert(SDL_GetAtomicInt(&run_game_ok) == 1);
    assert(SDL_GetAtomicInt(&run_save_ok) == 1);
    assert(!app->boot_host);
    if (ending == END_EXIT) {
        /* The game's own exit: the app leaves by itself on the next pass,
         * without showing the start screen again, and keeps the arena for
         * the guest's worker threads. */
        assert(app->session_result == 0 && app->quit && app->launch_arena);
        assert(strstr(app->message, "Game session started."));
        assert(playing_off == 1); /* AppInit's idle reset only */
        assert(SDL_AppIterate(app) == SDL_APP_SUCCESS);
        assert(app->launch_arena);
        SDL_AppQuit(app, SDL_APP_SUCCESS);
        assert(created == 1 && destroyed == 1);
        return;
    }
    /* A failed run stays up and says so. */
    assert(!app->quit && playing_off == 2);
    if (ending == END_TRAP) {
        assert(app->session_result == 8 && app->launch_arena);
        assert(strstr(app->message, "The game stopped unexpectedly."));
        assert(strstr(app->message, "CPU trap at 0x00401000: test"));
    } else {
        /* Guest code never ran: nothing uses the arena any more. */
        assert(app->session_result == 4 && !app->launch_arena);
        assert(strstr(app->message, "Game session ended with result 4."));
    }
    assert(SDL_AppIterate(app) == SDL_APP_CONTINUE);
    SDL_Event quit = {0}; quit.type = SDL_EVENT_QUIT;
    assert(SDL_AppEvent(app, &quit) == SDL_APP_CONTINUE);
    assert(SDL_AppIterate(app) == SDL_APP_FAILURE);
    SDL_AppQuit(app, SDL_APP_FAILURE);
    assert(created == 1 && destroyed == 1);
}

/* Whether a launch asks for sound: on for a normal start, off for a bounded
 * automation run unless it asks, and always overridable. */
static void expect_audio(int argc, char **argv, const char *env, int expected) {
    if (env) SDL_setenv_unsafe("D2R_AUDIO", env, 1);
    else SDL_unsetenv_unsafe("D2R_AUDIO");
    void *state = NULL;
    assert(SDL_AppInit(&state, argc, argv) == SDL_APP_CONTINUE);
    d2r_apple_app *app = state;
    assert(app->launch_cfg.enable_audio == expected);
    SDL_AppQuit(app, SDL_APP_SUCCESS);
    SDL_unsetenv_unsafe("D2R_AUDIO");
}

int main(void) {
    SDL_SetMainReady();
    /* The launch options also come from the environment; keep them out. */
    SDL_unsetenv_unsafe("D2R_GAME_DIR");
    SDL_unsetenv_unsafe("D2R_PLAYHOST_MAX_FRAMES");
    SDL_unsetenv_unsafe("D2R_PLAYHOST_TIMEOUT_S");
    SDL_unsetenv_unsafe("D2R_PLAYHOST_SCREENSHOT");
    scribbled = SDL_CreateSemaphore(0);
    assert(scribbled);

    /* An overlong or absent path is refused (NULL), never truncated. */
    char small[8];
    assert(own_launch_path(small, sizeof small, "1234567") == small);
    assert(!strcmp(small, "1234567"));
    assert(own_launch_path(small, sizeof small, "12345678") == NULL && small[0] == '\0');
    assert(own_launch_path(small, sizeof small, "") == NULL);
    assert(own_launch_path(small, sizeof small, NULL) == NULL);

    char *plain[] = {"check", NULL};
    char *bounded[] = {"check", "--max-frames", "5", NULL};
    char *bounded_loud[] = {"check", "--timeout", "5", "--audio", NULL};
    char *quiet[] = {"check", "--no-audio", NULL};
    expect_audio(1, plain, NULL, 1);
    expect_audio(3, bounded, NULL, 0);
    expect_audio(4, bounded_loud, NULL, 1);
    expect_audio(2, quiet, NULL, 0);
    expect_audio(2, quiet, "1", 0);   /* the argument wins over the variable */
    expect_audio(1, plain, "0", 0);
    expect_audio(3, bounded, "1", 1);

    run_once(0, END_EXIT);
    run_once(1, END_EXIT);
    run_once(0, END_TRAP);
    run_once(0, END_REFUSED);
    SDL_DestroySemaphore(scribbled);
    puts("apple app launch paths: PASS (worker reads app-owned game/save roots after "
         "the platform accessor storage is overwritten, absent save root stays NULL, "
         "overlong paths refused; the game's own exit closes the app and keeps the "
         "arena, a trap and a refused run are reported; sound is on unless the run is "
         "bounded or says otherwise)");
    return 0;
}
