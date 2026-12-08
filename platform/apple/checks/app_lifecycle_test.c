/* Callbacks invoked directly using SDL's offscreen backend. This verifies
 * partial-init cleanup, foreground/background gating and finite-frame exit.
 * Build app_main.c with SDL_MAIN_NOIMPL for this test's ordinary C main.
 */
#define SDL_MAIN_USE_CALLBACKS 1
#define SDL_MAIN_NOIMPL 1
#define SDL_MAIN_HANDLED 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
/* Retain callback prototypes, but supply this test's ordinary C entrypoint. */
#undef main

static int d2r_check_event(void *app, Uint32 type) {
    SDL_Event event = {0};
    event.type = type;
    return SDL_AppEvent(app, &event) == SDL_APP_CONTINUE;
}

int main(void) {
    SDL_SetMainReady();
    void *app = NULL;
    char *args[] = {"check", "--frames", "2", "--novsync", NULL};
    SDL_AppResult result = SDL_AppInit(&app, 4, args);
    int ok = result == SDL_APP_CONTINUE;
    if (ok) {
        ok = d2r_check_event(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
        for (int i = 0; ok && i < 4; ++i)
            ok = SDL_AppIterate(app) == SDL_APP_CONTINUE;
        ok = ok && d2r_check_event(app, SDL_EVENT_DID_ENTER_FOREGROUND);
        ok = ok && SDL_AppIterate(app) == SDL_APP_CONTINUE;
        ok = ok && SDL_AppIterate(app) == SDL_APP_SUCCESS;
    }
    SDL_AppQuit(app, result);
    char *bad[] = {"check", "--frames", "-1", NULL};
    app = NULL;
    result = SDL_AppInit(&app, 3, bad);
    ok = ok && result == SDL_APP_FAILURE;
    SDL_AppQuit(app, result);
    char *help[] = {"check", "--help", NULL};
    app = NULL;
    result = SDL_AppInit(&app, 2, help);
    ok = ok && result == SDL_APP_SUCCESS;
    SDL_AppQuit(app, result);
    if (!ok) return 1;
    puts("apple shell lifecycle: PASS (background pause, resume, 2-frame exit, bad args, help cleanup)");
    return 0;
}
