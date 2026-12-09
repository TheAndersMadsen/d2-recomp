/* Apple application shell. SDL callbacks own all native UI/renderer work.
 * The deterministic display oracle lives separately in display_check.c.
 */
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "apple_arena.h"
#include "apple_controls.h"
#include "apple_input_sdl.h"
#include "apple_user32_input.h"
#include "apple_lifecycle.h"
#include "apple_session.h"
#include "apple_platform.h"
#include "apple_play.h"
#include "apple_script.h"
#include "apple_ui.h"
#include "host_video.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#endif
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#ifdef D2R_APPLE_GAME
#include "game_identity.h"
#endif
#ifdef D2R_APPLE_BOOT_WIRING
#include "user32_host_input.h"
#endif
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
#ifndef D2R_NO_WIN32_ALIASES
#define D2R_NO_WIN32_ALIASES 1
#endif
#include "apple_audio.h"
#include "apple_game_launch.h"
#include "d2r/dsound_adapters.h"
#include "d2r/winshim.h"
#endif

enum { D2R_APP_EVENT_CAPACITY = 256, D2R_APP_TEXT_CAPACITY = 256 };
typedef struct d2r_apple_queued_event {
    SDL_Event event;
    char text[D2R_APP_TEXT_CAPACITY];
} d2r_apple_queued_event;
typedef struct d2r_apple_app {
    d2r_sdl_video *video;
    SDL_Window *window;
    SDL_Renderer *renderer;
    d2r_apple_platform *platform;
    d2r_apple_lifecycle *lifecycle;
    d2r_apple_session *session;
    d2r_apple_controls controls;
    d2r_apple_play play;            /* what touches and the controller mean */
    d2r_apple_ui ui;
    d2r_apple_sdl_input input;
    d2r_apple_user32_input guest_input;
    d2r_apple_script *script;       /* scripted input, when asked for */
    int script_failed;
    SDL_Mutex *events_lock;
    d2r_apple_queued_event events[D2R_APP_EVENT_CAPACITY];
    unsigned event_head, event_count;
    int event_overflow, quit, background, audio_paused, files_ready, arena_ready;
    int session_started, session_completed, session_result, registry_reset_done;
    int guest_cursor_visible;
    SDL_AtomicInt in_background;
#ifdef D2R_APPLE_BOOT_WIRING
    d2r_u32_host *boot_host;
    int boot_host_text;
#endif
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    d2r_memory *launch_arena;
    d2r_apple_launch_config launch_cfg;
    char cli_game_dir[1024];
    /* App-owned copies of the launch paths; see own_launch_path(). */
    char launch_game_root[1024];
    char launch_save_root[1024];
    char screenshot_path[1024];
    unsigned max_frames;
    unsigned frames_presented;
    uint64_t last_glide_frames;
    Uint64 timeout_ms;
    Uint64 start_tick;
    int audio_opened;
    /* What the game shows, handed over by the game thread after each frame. */
    SDL_Mutex *state_lock;
    d2r_game_snapshot state;        /* guarded by state_lock */
    int state_fresh;                /* guarded by state_lock */
    d2r_game_snapshot state_seen;   /* the main thread's copy */
    SDL_Mutex *clip_lock;
    char clip_buf[4096];
    uint32_t clip_len;
    int clip_write_pending;
    char script_path[1024];
    char net_log_path[1024];       /* --net-log PATH: the network lane's traffic log, app-owned copy */
    char saves_name[32];            /* --saves NAME: settings and heroes of this run's own */
    int trace;                      /* --trace: say what the controls see and hold */
    uint32_t trace_seen[9];
    uint32_t trace_hud_key, trace_huds; /* the controls as last listed, and how often */
    SDL_JoystickID script_pad;      /* D2R_VIRTUAL_PAD=1: the controller scripts press */
    int snap_layouts;               /* --snap-layouts: a picture of every layout shown */
    uint32_t snap_key, snap_keys[40];
    int snap_count;
    Uint64 snap_due;
    int hook_said;
#endif
    SDL_AtomicInt quit_requested;
    d2r_memory *retained_arena;
    char message[1024];
} d2r_apple_app;

static void set_message(d2r_apple_app *app, const char *message) {
    snprintf(app->message, sizeof app->message, "%s", message);
    SDL_Log("d2r-apple: %s", message);
    if (app->platform) d2r_apple_platform_status(app->platform, app->message);
}
static int save_on_suspend(void *user) {
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    d2r_apple_app *app = user;
    d2r_file_flush_all();
    if (app && !app->launch_cfg.battlenet)
        d2r_runtime_set_clock_freeze(1);
    return 0;
#else
    (void)user;
    /* A guest save entry/callback must be supplied by the reusable game host.
     * Flushing files alone cannot serialize the live game's character state. */
    return -1;
#endif
}
static void keyboard(void *user, int visible) {
    d2r_apple_app *app = user;
    if (!app->window) return;
    /* Declares the game image as the text area first, so the system slides
     * the view up rather than covering the name field and its OK button. */
#ifdef D2R_APPLE_BOOT_WIRING
    if (app->boot_host_text && !visible) app->ui.keyboard = 0;
    else d2r_apple_ui_keyboard(&app->ui, visible);
#else
    d2r_apple_ui_keyboard(&app->ui, visible);
#endif
    d2r_apple_play_keyboard(&app->play, visible);
}
static void platform_keyboard(void *user, int visible) {
    d2r_apple_controls_keyboard(&((d2r_apple_app *)user)->controls, visible);
}
static void platform_control(void *user, d2r_apple_hud_id id, int down) {
    d2r_apple_play_control(&((d2r_apple_app *)user)->play, id, down, SDL_GetTicks());
}
static const char *platform_cycle_preset(void *user) {
    d2r_apple_app *app = user;
    return app && app->video ? d2r_sdl_video_cycle_preset(app->video) : "classic";
}
/* Touches and the controller go to the control layer, which knows what is on
 * screen (apple_input_sdl.h routes them here instead of its plain mapping). */
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
static void trace_touch(d2r_apple_app *app, int64_t finger, int phase, int x, int y, Uint64 now);
#endif
static void route_touch(void *user, int64_t finger, int phase, int x, int y) {
    d2r_apple_app *app = user;
    Uint64 now = SDL_GetTicks();
    d2r_apple_play_touch(&app->play, finger, phase, x, y, now);
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    if (app->trace && phase) trace_touch(app, finger, phase, x, y, now);
#endif
}
/* The input layer numbers controller buttons the way the control layer does. */
#define SAME_BUTTON(name) \
    _Static_assert((int)D2R_APPLE_SDL_BUTTON_##name == (int)D2R_APPLE_PAD_##name, \
                   "apple_input_sdl.h and apple_play.h number controller buttons alike")
SAME_BUTTON(SOUTH); SAME_BUTTON(EAST); SAME_BUTTON(WEST); SAME_BUTTON(NORTH);
SAME_BUTTON(L1); SAME_BUTTON(R1); SAME_BUTTON(L2); SAME_BUTTON(R2);
SAME_BUTTON(UP); SAME_BUTTON(DOWN); SAME_BUTTON(LEFT); SAME_BUTTON(RIGHT);
SAME_BUTTON(START); SAME_BUTTON(BACK); SAME_BUTTON(L3); SAME_BUTTON(R3); SAME_BUTTON(COUNT);
#undef SAME_BUTTON
static void route_button(void *user, int button, int down) {
    d2r_apple_play_pad_button(&((d2r_apple_app *)user)->play, (d2r_apple_pad_button)button, down,
                              SDL_GetTicks());
}
static void route_sticks(void *user, float lx, float ly, float rx, float ry, float dt) {
    d2r_apple_play_pad_sticks(&((d2r_apple_app *)user)->play, lx, ly, rx, ry, dt);
}
static void audio_pause(void *user, int pause) {
    d2r_apple_app *app = user;
    app->audio_paused = pause;
    d2r_apple_session_set_audio_interrupted(app->session, pause);
}
static void sync_cursor_visibility(d2r_apple_app *app) {
    if (!app || !app->window) return;
    if (!app->ui.pads_wanted && !app->guest_cursor_visible)
        (void)SDL_HideCursor();
    else
        (void)SDL_ShowCursor();
    d2r_apple_platform_refresh_pointer(app->platform);
}
#ifdef D2R_APPLE_BOOT_WIRING
enum { D2R_APPLE_BOOT_REFUSED = 3 };
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
/* The launch worker reads launch_cfg's paths on its own thread, long after
 * boot_try_start has returned, so the app must own those bytes. The platform
 * accessors do not guarantee that: on Apple hosts they return NSURL
 * fileSystemRepresentation storage, which is only good until the caller's
 * autorelease pool drains. Holding the pointer made the sandbox root garbage
 * on some launches -- the guest then found none of its files and died in its
 * own log writer (fprintf on a NULL stream, ExceptionCode c000000d). Returns
 * the stored copy, or NULL when the source is absent, empty or does not fit
 * (the launcher refuses a NULL game root). */
static const char *own_launch_path(char *dst, size_t cap, const char *src) {
    int n = src ? snprintf(dst, cap, "%s", src) : 0;
    if (n <= 0 || (size_t)n >= cap) {
        dst[0] = '\0';
        return NULL;
    }
    return dst;
}
static int boot_run(d2r_apple_session *session, void *user) {
    d2r_apple_app *app = user;
    return d2r_apple_game_launch_run(session, app->boot_host,
                                     app->launch_arena, &app->launch_cfg);
}
/* Game thread, once per frame the game shows: leave a copy for main. */
static void game_state(void *user, const d2r_game_snapshot *snapshot) {
    d2r_apple_app *app = user;
    SDL_LockMutex(app->state_lock);
    app->state = *snapshot;
    app->state_fresh = 1;
    SDL_UnlockMutex(app->state_lock);
}
/* Main: give the control layer the newest look at the game, if there is one. */
static void take_game_state(d2r_apple_app *app) {
    if (!app->state_lock) return;
    SDL_LockMutex(app->state_lock);
    int fresh = app->state_fresh;
    if (fresh) app->state_seen = app->state;
    app->state_fresh = 0;
    SDL_UnlockMutex(app->state_lock);
    if (fresh && app->guest_input.host) {
        d2r_apple_play_snapshot(&app->play, &app->state_seen);
        d2r_apple_platform_game_feedback(app->platform, &app->state_seen);
    }
}
/* --trace: a line for every finger that comes down and one when it goes: where
 * (window points), what it came down on (a control by name, the stick, the
 * picture, ...), the game pixel under it, and on the way out how long it was
 * down and how far it strayed. With the listings of the controls (trace_hud)
 * that is enough to tell afterwards how well a thumb found each key. */
static void trace_touch(d2r_apple_app *app, int64_t finger, int phase, int x, int y, Uint64 now) {
    const d2r_apple_play *p = &app->play;
    const d2r_apple_play_finger *seen = NULL;
    const char *on = d2r_apple_play_finger_on(p, finger, &seen);
    int scripted = (finger & ~(int64_t)0xFFFF) == D2R_APPLE_SCRIPT_FINGER, gx = 0, gy = 0;
    char who[40], game[32] = "-";
    if (scripted) snprintf(who, sizeof who, "f=%lld src=script", (long long)(finger & 0xFFFF));
    else snprintf(who, sizeof who, "f=%llx src=finger", (unsigned long long)finger);
    if (phase > 0) {
        if (d2r_apple_play_to_game(p, x, y, &gx, &gy)) snprintf(game, sizeof game, "%d,%d", gx, gy);
        SDL_Log("d2r-touch: [%llu] down %s at=%d,%d on=%s game=%s mode=%s", (unsigned long long)now, who, x, y,
                on ? on : "none", game, d2r_apple_play_mode_name(p->mode));
        return;
    }
    if (!seen) return; /* a release of something that never came down here */
    int lx = phase == -1 ? x : seen->x, ly = phase == -1 ? y : seen->y;
    SDL_Log("d2r-touch: [%llu] %s %s at=%d,%d on=%s held=%llu reach=%d from=%d,%d", (unsigned long long)now,
            phase == -1 ? "up" : "cancel", who, lx, ly, on ? on : "none",
            (unsigned long long)(now >= seen->t0 ? now - seen->t0 : 0), (int)lroundf(sqrtf((float)seen->reach2)),
            seen->x0, seen->y0);
}
/* --trace: the controls as they are placed, listed again whenever a place, a
 * size or the set of them changes (the stick's ring apart, which follows the
 * thumb on some layouts). */
static void trace_hud(d2r_apple_app *app) {
    const d2r_apple_play *p = &app->play;
    const d2r_apple_layout *l = &p->hud.layout;
    uint32_t key = 2166136261u;
    const int shape[9] = {p->win_w, p->win_h, l->mode, l->game.x, l->game.y, l->game.w, l->game.h,
                          p->hud.shown, p->hud.count};
    for (unsigned i = 0; i < sizeof shape / sizeof shape[0]; ++i) key = (key ^ (uint32_t)shape[i]) * 16777619u;
    for (int i = 0; i < p->hud.count; ++i) {
        const d2r_apple_hud_item *item = &p->hud.items[i];
        if (item->id == D2R_APPLE_HUD_STICK) continue;
        const int placed[5] = {item->id, item->rect.x, item->rect.y, item->rect.w, item->rect.h};
        for (int j = 0; j < 5; ++j) key = (key ^ (uint32_t)placed[j]) * 16777619u;
    }
    if (key == app->trace_hud_key) return;
    app->trace_hud_key = key;
    char text[40];
    snprintf(text, sizeof text, "%u@%llu", ++app->trace_huds, (unsigned long long)SDL_GetTicks());
    d2r_apple_script_hud(p, "d2r-play", text);
}
/* --trace or D2R_PLAY_TRACE=1: one log line whenever what the control layer
 * holds or is offered changes (the mode, what the context key would act on,
 * the mouse buttons and their target, the item labels, which controls a
 * finger is on and which controller buttons are down), for finding out on a
 * device why a press did not do what it should, or what was pressed at all. */
static void trace_play(d2r_apple_app *app) {
    const d2r_apple_play *p = &app->play;
    const d2r_game_snapshot *g = &p->snap;
    uint64_t held = 0;
    uint32_t pad = 0;
    for (int i = 0; i < p->hud.count; ++i)
        if (p->hud.items[i].pressed && p->hud.items[i].id < 64) held |= 1ull << p->hud.items[i].id;
    for (int b = 0; b < D2R_APPLE_PAD_COUNT; ++b)
        if (p->pad[b]) pad |= 1u << b;
    uint32_t seen[9] = {
        (uint32_t)p->mode, p->ctx_role | (uint32_t)p->ctx_type << 8, p->ctx_id,
        (uint32_t)(p->out.left | p->out.right << 1 | p->out.shift << 2 | (p->alt_down != 0) << 3 |
                   ((g->ui & D2R_GAME_UI_BIT(D2R_GAME_UI_ALT)) != 0) << 4 | (g->cursor_item != 0) << 5 |
                   (d2r_game_target_ready() != 0) << 6),
        p->out.word0, p->out.word1, (uint32_t)held, (uint32_t)(held >> 32), pad};
    if (!memcmp(seen, app->trace_seen, sizeof seen)) return;
    memcpy(app->trace_seen, seen, sizeof seen);
    char line[768], names[160] = "";
    size_t used = 0;
    for (int id = 1; id < D2R_APPLE_HUD_COUNT && used + 16 < sizeof names; ++id)
        if (held >> id & 1) used += (size_t)snprintf(names + used, sizeof names - used, "%s%s", used ? "," : "",
                                                     d2r_apple_hud_name(id));
    size_t pads_at = used;
    for (int b = 0; b < D2R_APPLE_PAD_COUNT && used + 16 < sizeof names; ++b)
        if (pad >> b & 1) used += (size_t)snprintf(names + used, sizeof names - used, "%s%s",
                                                   used > pads_at ? "," : " pad=", d2r_apple_pad_name(b));
    SDL_Log("d2r-play: [%llu] %s hook=%d answers=%llu held=%s%s", (unsigned long long)SDL_GetTicks(),
            d2r_apple_script_describe(p, line, sizeof line), d2r_game_target_ready(),
            (unsigned long long)d2r_game_target_answers(), pads_at ? "" : "-", names);
}
/* A picture of the window as it is now. Where the controls are the platform's
 * own views (iOS) the platform takes it, given the renderer's picture for the
 * copy it puts together itself; elsewhere the renderer draws the controls and
 * its picture is the whole of it, saved where the script says. */
static void script_screenshot(void *user, const char *path) {
    d2r_apple_app *app = user;
    if (app->background || SDL_GetAtomicInt(&app->in_background)) return;
    if (app->ui.native) {
        int w = 0, h = 0;
        unsigned char *rgba = d2r_sdl_video_grab_rgba(app->video, &w, &h);
        int saved = d2r_apple_platform_snapshot(app->platform, path, rgba, w, h);
        free(rgba);
        SDL_Log("d2r-apple: %s %s", saved ? "saved a picture of the window as" : "could not save a picture as", path);
        return;
    }
    (void)d2r_sdl_video_redraw(app->video); /* with the controls as they are now */
    if (d2r_sdl_video_save_screenshot(app->video, path))
        SDL_Log("d2r-apple: saved screenshot %s", path);
}
/* --snap-layouts: a picture a little after what is laid out changes to
 * something not seen before in this run (the screen, its shape, where the
 * picture is, the controls and their places), named after it, so that each
 * layout a device shows can be looked at afterwards. Bounded: a run keeps
 * the first forty. */
static void snap_layouts(d2r_apple_app *app, Uint64 now) {
    enum { SNAP_SETTLE_MS = 700 };
    const d2r_apple_play *p = &app->play;
    const d2r_apple_layout *l = &p->hud.layout;
    /* What is laid out, in one number: the screen and its shape, where the
     * picture is, whether the stick shows its knob, and every control with
     * its place. */
    uint32_t key = 2166136261u;
    const int shape[13] = {(int)p->mode, p->win_w, p->win_h, l->mode, l->game.x, l->game.y, l->game.w, l->game.h,
                           l->safe.w, l->safe.h, p->hud.shown, p->hud.crop.w, p->hud.knob_r > 0};
    for (unsigned i = 0; i < sizeof shape / sizeof shape[0]; ++i) key = (key ^ (uint32_t)shape[i]) * 16777619u;
    for (int i = 0; i < p->hud.count; ++i) {
        const d2r_apple_hud_item *item = &p->hud.items[i];
        const int placed[5] = {item->id, item->rect.x, item->rect.y, item->rect.w, item->rect.h};
        for (int j = 0; j < 5; ++j) key = (key ^ (uint32_t)placed[j]) * 16777619u;
    }
    if (key != app->snap_key) {
        app->snap_key = key;
        app->snap_due = now + SNAP_SETTLE_MS;
        return;
    }
    if (!app->snap_due || now < app->snap_due || !app->guest_input.host) return;
    app->snap_due = 0;
    /* One picture of each: a layout that comes back is not taken again. */
    for (int i = 0; i < app->snap_count; ++i)
        if (app->snap_keys[i] == key) return;
    if (app->snap_count >= (int)(sizeof app->snap_keys / sizeof app->snap_keys[0])) return;
    app->snap_keys[app->snap_count] = key;
    char name[96];
    snprintf(name, sizeof name, "layout-%02d-%s-%dx%d-%dkeys", ++app->snap_count,
             d2r_apple_play_mode_name(p->mode), p->win_w, p->win_h, p->hud.count);
    SDL_Log("d2r-apple: layout picture %s: safe %d,%d %dx%d, image %d,%d %dx%d", name, l->safe.x, l->safe.y,
            l->safe.w, l->safe.h, l->game.x, l->game.y, l->game.w, l->game.h);
    script_screenshot(app, name);
}
/* D2R_VIRTUAL_PAD=1 plugs a controller into SDL for a script to press, so
 * that its `pad` and `sticks` lines go the whole way a real controller's do:
 * SDL's gamepad events and axes, the input layer, the route, the control
 * layer. The buttons in d2r_apple_pad_button's order; the triggers are axes. */
static const Uint8 k_script_pad[D2R_APPLE_PAD_COUNT] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_INVALID,
    SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
static SDL_Joystick *script_pad_joystick(d2r_apple_app *app) {
    SDL_Joystick *joystick = app->script_pad && app->input.gamepad && app->input.gamepad_id == app->script_pad
        ? SDL_GetGamepadJoystick(app->input.gamepad) : NULL;
    if (!joystick && !app->script_failed) {
        SDL_Log("d2r-apple: the script presses a controller that is not connected");
        app->script_failed = 1;
    }
    return joystick;
}
static void script_pad(void *user, d2r_apple_pad_button button, int down) {
    d2r_apple_app *app = user;
    SDL_Joystick *joystick = script_pad_joystick(app);
    if (!joystick || (unsigned)button >= D2R_APPLE_PAD_COUNT) return;
    int ok;
    if (button == D2R_APPLE_PAD_L2 || button == D2R_APPLE_PAD_R2)
        ok = SDL_SetJoystickVirtualAxis(joystick,
            button == D2R_APPLE_PAD_L2 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,
            down ? SDL_JOYSTICK_AXIS_MAX : SDL_JOYSTICK_AXIS_MIN);
    else ok = SDL_SetJoystickVirtualButton(joystick, k_script_pad[button], down != 0);
    if (!ok) SDL_Log("d2r-apple: virtual controller: %s", SDL_GetError());
}
static void script_sticks(void *user, float lx, float ly, float rx, float ry) {
    d2r_apple_app *app = user;
    SDL_Joystick *joystick = script_pad_joystick(app);
    static const SDL_GamepadAxis axes[4] = {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
                                            SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY};
    const float at[4] = {lx, ly, rx, ry};
    for (int i = 0; joystick && i < 4; ++i) {
        float v = at[i] < -1 ? -1 : at[i] > 1 ? 1 : at[i];
        if (!SDL_SetJoystickVirtualAxis(joystick, axes[i], (Sint16)(v * 32767.0f)))
            SDL_Log("d2r-apple: virtual controller: %s", SDL_GetError());
    }
}
/* The script's fingers go out as SDL's touch events and come back through
 * the event queue, the input layer and its route, as a person's do once the
 * system has handed them to SDL. They arrive a pass of the main loop later. */
enum { SCRIPT_TOUCH_DEVICE = 0x5C21 }; /* the touch device a script's fingers say they are on */
static void script_touch(void *user, int64_t finger, int phase, int x, int y) {
    d2r_apple_app *app = user;
    int w = 0, h = 0;
    if (!app->window || !SDL_GetWindowSize(app->window, &w, &h) || w <= 0 || h <= 0) return;
    SDL_Event event;
    SDL_zero(event);
    event.type = phase > 0 ? SDL_EVENT_FINGER_DOWN : phase == 0 ? SDL_EVENT_FINGER_MOTION :
                 phase == -1 ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_CANCELED;
    event.tfinger.timestamp = SDL_GetTicksNS();
    event.tfinger.touchID = (SDL_TouchID)SCRIPT_TOUCH_DEVICE;
    event.tfinger.fingerID = (SDL_FingerID)finger;
    /* The middle of the point, so that it comes back as the same point. */
    event.tfinger.x = ((float)x + 0.5f) / (float)w;
    event.tfinger.y = ((float)y + 0.5f) / (float)h;
    event.tfinger.pressure = phase >= 0 ? 1.0f : 0.0f;
    event.tfinger.windowID = SDL_GetWindowID(app->window);
    if (!SDL_PushEvent(&event)) SDL_Log("d2r-apple: the script's finger was not taken: %s", SDL_GetError());
}
/* Plug it in. Its arrival comes through SDL's event queue like any other
 * controller's, so it is open one or two passes of the main loop later. */
static void script_pad_attach(d2r_apple_app *app) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.name = "D2 Recomp script controller";
    app->script_pad = SDL_AttachVirtualJoystick(&desc);
    if (!app->script_pad) SDL_Log("d2r-apple: virtual controller: %s", SDL_GetError());
}
static void script_key(void *user, unsigned vk, int down) {
    d2r_apple_app *app = user;
    if (app->boot_host) (void)d2r_u32_host_virtual_key(app->boot_host, vk, down);
}
static void script_quit(void *user, int failed) {
    d2r_apple_app *app = user;
    app->script_failed = failed;
    app->quit = 1;
    d2r_apple_lifecycle_stop(app->lifecycle);
}
static void boot_text_input(void *user, int enabled) {
    d2r_apple_app *app = user;
    if (!app || !app->window) return;
    if (enabled) SDL_StartTextInput(app->window);
    else SDL_StopTextInput(app->window);
}
static void boot_toggle_fullscreen(void *user) {
    d2r_apple_app *app = user;
    if (app && app->video) d2r_sdl_video_toggle_fullscreen(app->video);
}
static void boot_show_cursor(void *user, int visible) {
    d2r_apple_app *app = user;
    if (!app) return;
    app->guest_cursor_visible = visible != 0;
    sync_cursor_visibility(app);
}
static void boot_warp_pointer(void *user, int win_x, int win_y) {
    d2r_apple_app *app = user;
    if (app && app->window && !app->ui.pads_wanted)
        (void)SDL_WarpMouseInWindow(app->window, (float)win_x, (float)win_y);
}
static void boot_set_title(void *user, const char *title) {
    d2r_apple_app *app = user;
    if (app && app->window && title) SDL_SetWindowTitle(app->window, title);
}
static int app_clip_set(void *user, const char *text, uint32_t len) {
    d2r_apple_app *app = user;
    if (!app || !app->clip_lock) return 0;
    SDL_LockMutex(app->clip_lock);
    uint32_t n = (text && len > 0u) ? len : 0u;
    if (n >= sizeof app->clip_buf) n = (uint32_t)(sizeof app->clip_buf - 1u);
    if (n > 0u) memcpy(app->clip_buf, text, n);
    app->clip_buf[n] = '\0';
    app->clip_len = n;
    app->clip_write_pending = 1;
    SDL_UnlockMutex(app->clip_lock);
    return 1;
}
static uint32_t app_clip_get(void *user, char *out, uint32_t cap) {
    d2r_apple_app *app = user;
    if (!app || !app->clip_lock) return 0u;
    SDL_LockMutex(app->clip_lock);
    uint32_t n = app->clip_len;
    if (out) {
        if (cap < n) {
            n = 0u;
        } else if (n > 0u) {
            memcpy(out, app->clip_buf, n);
        }
    }
    SDL_UnlockMutex(app->clip_lock);
    return n;
}
static void clip_sync_push(d2r_apple_app *app) {
    if (!app || !app->clip_lock) return;
    char tmp[4096];
    int send = 0;
    SDL_LockMutex(app->clip_lock);
    if (app->clip_write_pending) {
        memcpy(tmp, app->clip_buf, sizeof tmp);
        tmp[sizeof tmp - 1u] = '\0';
        app->clip_write_pending = 0;
        send = 1;
    }
    SDL_UnlockMutex(app->clip_lock);
    if (send) (void)SDL_SetClipboardText(tmp);
}
static void clip_sync_pull(d2r_apple_app *app) {
    if (!app || !app->clip_lock || !SDL_HasClipboardText()) return;
    char *txt = SDL_GetClipboardText();
    if (!txt) return;
    size_t len = strlen(txt);
    if (len >= sizeof app->clip_buf) len = sizeof app->clip_buf - 1u;
    SDL_LockMutex(app->clip_lock);
    if (!app->clip_write_pending) {
        if (len > 0u) memcpy(app->clip_buf, txt, len);
        app->clip_buf[len] = '\0';
        app->clip_len = (uint32_t)len;
    }
    SDL_UnlockMutex(app->clip_lock);
    SDL_free(txt);
}
static void boot_try_start(d2r_apple_app *app) {
    app->launch_arena = d2r_mem_reserve();
    if (!app->launch_arena) {
        set_message(app, "Game launch: 4 GiB guest arena reservation failed.");
        return;
    }
#if defined(__APPLE__) && TARGET_OS_IPHONE
    const int is_ios_host = 1;
#else
    const int is_ios_host = 0;
#endif
    const int use_host_text = !is_ios_host && !app->ui.pads_wanted;
    const d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED,
        use_host_text ? D2R_U32_HOST_TEXT_HOST : D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    const d2r_u32_host_services svc = {
        .user = app,
        .toggle_fullscreen = !is_ios_host ? boot_toggle_fullscreen : NULL,
        .set_title = !is_ios_host ? boot_set_title : NULL,
        .show_cursor = boot_show_cursor,
        .warp_pointer = !is_ios_host ? boot_warp_pointer : NULL,
        .text_input = use_host_text ? boot_text_input : NULL,
    };
    app->boot_host = d2r_u32_host_create(&cfg, &svc);
    if (!app->boot_host) {
        (void)d2r_mem_destroy(app->launch_arena);
        app->launch_arena = NULL;
        set_message(app, "Game launch: USER32 host creation failed.");
        return;
    }
    const char *game_root = app->cli_game_dir[0]
        ? app->cli_game_dir : d2r_apple_platform_game_root(app->platform);
    app->launch_cfg.game_root = own_launch_path(app->launch_game_root,
        sizeof app->launch_game_root, game_root);
    const char *save_root = d2r_apple_platform_save_root(app->platform);
    char set_root[sizeof app->launch_save_root];
    if (app->saves_name[0]) {
        /* --saves NAME: the settings file of this run is its own, and so is
         * the folder of its heroes (apple_game_launch.h). Without a place
         * for them the game does not start: a run that asked for its own
         * must never come up with the player's. */
        int n = save_root && save_root[0]
            ? snprintf(set_root, sizeof set_root, "%s/%s", save_root, app->saves_name) : 0;
        if (n <= 0 || (size_t)n >= sizeof set_root || !SDL_CreateDirectory(set_root)) {
            d2r_u32_host_destroy(app->boot_host);
            app->boot_host = NULL;
            (void)d2r_mem_destroy(app->launch_arena);
            app->launch_arena = NULL;
            set_message(app, "Game launch: no folder for the saved games named with --saves.");
            return;
        }
        save_root = set_root;
        app->launch_cfg.save_set = app->saves_name;
        SDL_Log("d2r-apple: saved games and settings of this run: %s", app->saves_name);
    }
    app->launch_cfg.save_root = own_launch_path(app->launch_save_root,
        sizeof app->launch_save_root, save_root);
    /* Fingers want things large: touch hosts start the game at 640x480. */
    app->launch_cfg.prefer_small_screen = app->ui.pads_wanted;
    app->launch_cfg.glide_backend = app->launch_cfg.use_glide
        ? d2r_sdl_video_glide_backend(app->video)
        : NULL;
    app->launch_cfg.game_state = game_state;
    app->launch_cfg.game_state_user = app;
#if !(defined(__APPLE__) && TARGET_OS_IPHONE)
    clip_sync_pull(app);
#endif
    app->launch_cfg.clipboard_set = app_clip_set;
    app->launch_cfg.clipboard_get = app_clip_get;
    app->launch_cfg.clipboard_user = app;
    if (app->launch_cfg.enable_audio) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) &&
            d2r_dsound_init(app->launch_arena, D2R_DSOUND_MIX) == 0 &&
            d2r_apple_session_open_audio(app->session, d2r_apple_audio_sdl_hooks(), NULL)) {
            app->audio_opened = 1;
        } else {
            app->launch_cfg.enable_audio = 0;
        }
    }
    if (!d2r_apple_session_start(app->session, app->boot_host, boot_run, app)) {
        if (app->audio_opened) {
            d2r_dsound_shutdown();
            app->audio_opened = 0;
        }
        d2r_u32_host_destroy(app->boot_host);
        app->boot_host = NULL;
        (void)d2r_mem_destroy(app->launch_arena);
        app->launch_arena = NULL;
        set_message(app, "Game launch: session start refused (restart the app to retry).");
        return;
    }
    app->session_started = 1;
    app->boot_host_text = use_host_text;
    app->start_tick = SDL_GetTicks();
    d2r_apple_platform_set_playing(app->platform, 1);
    set_message(app, "Game session started.");
}
#else
/* Boot-integration lane (MAC_FIRST_RUN gap A1): the d2r_apple_session_start
 * call site below is wired and exercised on Linux (d2r-app-bootwiring-check),
 * but boot-owned runtime startup is not linked yet. Per docs/platform/apple.md
 * "Remaining integration work" the run callback must own PE/MPQ/adapter setup,
 * capture-backend installation and guest execution, and the boot barrier must
 * establish verified guest-wide safe points before checkpoint. Until the
 * primary-host consumer lands, boot_run refuses with a distinctive result
 * instead of the app silently never starting. */
static int boot_run(d2r_apple_session *session, void *user) {
    /* No SDL from run; the refusal surfaces through poll_completion's message. */
    (void)session; (void)user;
    return D2R_APPLE_BOOT_REFUSED;
}
static void boot_try_start(d2r_apple_app *app) {
    const d2r_u32_host_config cfg = {D2R_U32_HOST_EVENTS_PUSHED,
        D2R_U32_HOST_TEXT_SYNTH, 0, 0};
    app->boot_host = d2r_u32_host_create(&cfg, NULL);
    if (!app->boot_host) {
        set_message(app, "Experimental boot wiring: USER32 host creation failed.");
        return;
    }
    /* apple.md step 2: boot prepares the PUSHED USER32 host before guest
     * delivery; attachment happens inside start and rolls back on failure.
     * Start is one-shot, so a refusal needs an app restart to retry. */
    if (!d2r_apple_session_start(app->session, app->boot_host, boot_run, app)) {
        d2r_u32_host_destroy(app->boot_host);
        app->boot_host = NULL;
        set_message(app, "Experimental boot wiring: session start refused (restart the app to retry).");
        return;
    }
    app->session_started = 1;
    set_message(app, "Experimental boot wiring armed: the session refuses to boot "
        "until boot-owned runtime startup lands (gap A1).");
}
#endif
#endif
static void import_finished(void *user, int complete, const char *message) {
    d2r_apple_app *app = user;
    app->files_ready = complete;
    if (!app->arena_ready) return; /* Keep the actionable memory failure visible. */
#ifdef D2R_APPLE_BOOT_WIRING
    if (app->session_started || app->session_completed) return;
    if (complete) { boot_try_start(app); return; }
#endif
    set_message(app, complete ? "Game files are ready. Game launch is unavailable in this platform-check build." : message);
}

#ifdef D2R_APPLE_GAME_LAUNCH_REAL
/* An app opened by hand on a phone gets no arguments. Options that change
 * nothing about play can therefore also stand in the app's documents, as
 * Logs/launch-options.txt, one word each, and hold for every run until the
 * file is removed: the two that only watch (--trace, --snap-layouts), and
 * --battlenet, the player's own switch for letting the game's Battle.net
 * code reach the Internet (the game still connects only when the player
 * presses Battle.net). Nothing that plays, limits or ends a run is taken
 * from there: what a person opens is theirs to play. */
static void standing_options(d2r_apple_app *app) {
    char path[1024], word[64];
    if (!d2r_apple_platform_beside(app->platform, "Logs/launch-options.txt", path, sizeof path)) return;
    FILE *file = fopen(path, "r");
    if (!file) return;
    while (fscanf(file, "%63s", word) == 1) {
        if (!strcmp(word, "--trace")) app->trace = 1;
        else if (!strcmp(word, "--snap-layouts")) app->snap_layouts = 1;
        else if (!strcmp(word, "--battlenet")) app->launch_cfg.battlenet = 1;
        else if (!strcmp(word, "--glide")) app->launch_cfg.use_glide = 1;
        else if (!strcmp(word, "--gdi")) app->launch_cfg.use_glide = 0;
        else if (!strcmp(word, "--no-haptics")) d2r_apple_platform_set_haptics_enabled(app->platform, 0);
        else if (!strcmp(word, "--metal-preset") && fscanf(file, "%63s", word) == 1)
            (void)d2r_sdl_video_set_preset(app->video, word);
        else SDL_Log("d2r-apple: Logs/launch-options.txt: %s is not taken from a file", word);
    }
    fclose(file);
    SDL_Log("d2r-apple: standing options: trace=%d snap-layouts=%d battlenet=%d",
            app->trace, app->snap_layouts, app->launch_cfg.battlenet);
}
#endif

SDL_AppResult SDL_AppInit(void **appstate, int argc, char **argv) {
    (void)argc; (void)argv;
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    d2r_apple_platform_keep_log();
    d2r_apple_app *app = calloc(1, sizeof *app);
    *appstate = app;
    if (!app) return SDL_APP_FAILURE;
    app->guest_cursor_visible = 1;
    app->events_lock = SDL_CreateMutex();
    app->lifecycle = d2r_apple_lifecycle_create(save_on_suspend, app);
    if (!app->events_lock || !app->lifecycle) return SDL_APP_FAILURE;
#ifdef __APPLE__
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "120");
#else
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "60");
#endif
#ifdef __APPLE__
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "metal");
#endif
    char error[512] = {0};
    /* A desktop build can be given a phone's shape to look at the touch
     * layout (D2R_WINDOW=390x844). On a phone the window is the screen. */
    int win_w = 800, win_h = 600;
    const char *shape = getenv("D2R_WINDOW");
    if (!shape || sscanf(shape, "%dx%d", &win_w, &win_h) != 2 || win_w < 200 || win_h < 150 ||
        win_w > 8192 || win_h > 8192) {
        win_w = 800; win_h = 600;
    }
    app->video = d2r_sdl_video_create_ex("D2 Recomp", 800, 600, win_w, win_h,
        d2r_apple_ui_window_flags(), error, sizeof error);
    if (!app->video || !d2r_sdl_video_init_renderer(app->video, 1, error, sizeof error)) {
        SDL_Log("video: %s", error); return SDL_APP_FAILURE;
    }
    int count = 0;
    SDL_Window **windows = SDL_GetWindows(&count);
    if (windows && count == 1) app->window = windows[0];
    SDL_free(windows);
    if (!app->window) return SDL_APP_FAILURE;
    app->renderer = SDL_GetRenderer(app->window);
    SDL_StopTextInput(app->window);
    /* Attach the session-owned host before guest/event delivery when startup
     * is available. NULL deliberately rejects virtual input in this shell. */
    d2r_apple_user32_input_init(&app->guest_input, &app->controls, NULL, keyboard, app);
    d2r_apple_play_init(&app->play, &app->controls);
    d2r_apple_ui_init(&app->ui, app->window, app->video, &app->play);
    app->session = d2r_apple_session_create(d2r_sdl_video_backend(app->video),
        4096u * 4096u, app->lifecycle, &app->guest_input);
    if (!app->session) return SDL_APP_FAILURE;
    d2r_apple_session_set_destination_indexed8(app->session,
        d2r_sdl_video_indexed8_fn(app->video));
    /* Boot must supply runtime startup and borrowed host before calling start.
     * The platform-check build intentionally leaves this session unstarted. */
    if (!d2r_apple_sdl_input_init(&app->input, &app->controls, app->window))
        SDL_Log("gamepad initialization: %s", SDL_GetError());
    const d2r_apple_sdl_route route = {app, route_touch, route_button, route_sticks};
    d2r_apple_sdl_input_route(&app->input, &route);
    const d2r_apple_platform_hooks hooks = {app, import_finished, audio_pause,
        platform_control, platform_keyboard, platform_cycle_preset};
#ifdef D2R_APPLE_GAME
    const char *hash = D2R_GAME_PE_SHA256;
#else
    const char *hash = NULL;
#endif
    /* Shown until the platform has checked the sandbox for game files; its
     * result (ready, welcome or what is missing) then replaces this. */
    set_message(app, "Checking game files...");
    app->platform = d2r_apple_platform_create(app->window, &hooks, hash, error, sizeof error);
    if (!app->platform) { SDL_Log("platform: %s", error); return SDL_APP_FAILURE; }
    {
        const char *env_preset = getenv("D2R_METAL_PRESET");
        char saved_preset[32] = {0};
        if ((!env_preset || !env_preset[0]) &&
            d2r_apple_platform_saved_preset(app->platform, saved_preset, sizeof saved_preset)) {
            (void)d2r_sdl_video_set_preset(app->video, saved_preset);
        }
    }
    d2r_apple_ui_attach(&app->ui, app->platform);
    d2r_apple_ui_update(&app->ui, 0);
    app->arena_ready = d2r_apple_arena_check(&app->retained_arena, error, sizeof error);
    if (!app->arena_ready) set_message(app, error);
    SDL_Log("%s", error);
    d2r_apple_platform_set_playing(app->platform, 0);
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    app->state_lock = SDL_CreateMutex();
    app->clip_lock = SDL_CreateMutex();
    if (!app->state_lock || !app->clip_lock) return SDL_APP_FAILURE;
    int audio = -1; /* undecided */
#ifdef __APPLE__
    app->launch_cfg.use_glide = 1;
#else
    app->launch_cfg.use_glide = 0;
#endif
    const char *env_vmode = getenv("D2R_VIDEO_MODE");
    if (env_vmode && env_vmode[0]) {
        if (!strcmp(env_vmode, "glide") || !strcmp(env_vmode, "3dfx"))
            app->launch_cfg.use_glide = 1;
        else if (!strcmp(env_vmode, "gdi") || !strcmp(env_vmode, "sw"))
            app->launch_cfg.use_glide = 0;
    }
    standing_options(app);
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--game-dir") && i + 1 < argc) {
            snprintf(app->cli_game_dir, sizeof app->cli_game_dir, "%s", argv[++i]);
        } else if (!strcmp(argv[i], "--script") && i + 1 < argc) {
            snprintf(app->script_path, sizeof app->script_path, "%s", argv[++i]);
        } else if (!strcmp(argv[i], "--max-frames") && i + 1 < argc) {
            app->max_frames = (unsigned)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) {
            app->timeout_ms = (Uint64)strtoul(argv[++i], NULL, 10) * 1000u;
        } else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) {
            snprintf(app->screenshot_path, sizeof app->screenshot_path, "%s", argv[++i]);
        } else if (!strcmp(argv[i], "--saves") && i + 1 < argc) {
            /* A plain name: it becomes a folder beside the player's own. */
            const char *name = argv[++i];
            size_t len = strlen(name);
            if (!len || len >= sizeof app->saves_name ||
                strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != len) {
                SDL_Log("d2r-apple: --saves takes a name of letters, digits, - and _ (at most %d)",
                        (int)sizeof app->saves_name - 1);
                return SDL_APP_FAILURE;
            }
            memcpy(app->saves_name, name, len + 1);
        } else if (!strcmp(argv[i], "--trace")) {
            app->trace = 1;
        } else if (!strcmp(argv[i], "--snap-layouts")) {
            app->snap_layouts = 1;
        } else if (!strcmp(argv[i], "--audio")) {
            audio = 1;
        } else if (!strcmp(argv[i], "--no-audio")) {
            audio = 0;
        } else if (!strcmp(argv[i], "--glide")) {
            app->launch_cfg.use_glide = 1;
        } else if (!strcmp(argv[i], "--gdi")) {
            app->launch_cfg.use_glide = 0;
        } else if (!strcmp(argv[i], "--battlenet")) {
            /* The player's choice: this run's game may reach the Internet
             * and talk to Blizzard's classic Battle.net. Off by default. */
            app->launch_cfg.battlenet = 1;
        } else if (!strcmp(argv[i], "--metal-preset") && i + 1 < argc) {
            (void)d2r_sdl_video_set_preset(app->video, argv[++i]);
        } else if (!strcmp(argv[i], "--no-haptics")) {
            d2r_apple_platform_set_haptics_enabled(app->platform, 0);
        } else if (!strcmp(argv[i], "--net-log") && i + 1 < argc) {
            snprintf(app->net_log_path, sizeof app->net_log_path, "%s", argv[++i]);
        }
    }
    /* Scripts and desktop launchers have no argument vector to extend. */
    const char *env_bnet = getenv("D2R_BATTLENET");
    if (!app->launch_cfg.battlenet && env_bnet && env_bnet[0] && env_bnet[0] != '0')
        app->launch_cfg.battlenet = 1;
    const char *env_netlog = getenv("D2R_NET_LOG");
    if (!app->net_log_path[0] && env_netlog && env_netlog[0])
        snprintf(app->net_log_path, sizeof app->net_log_path, "%s", env_netlog);
    app->launch_cfg.net_log_path = app->net_log_path[0] ? app->net_log_path : NULL;
    if (app->launch_cfg.battlenet)
        SDL_Log("d2r-apple: Battle.net is on for this run: the game may connect to Blizzard's servers");
    const char *env_max = getenv("D2R_PLAYHOST_MAX_FRAMES");
    if (!app->max_frames && env_max && env_max[0])
        app->max_frames = (unsigned)strtoul(env_max, NULL, 10);
    const char *env_to = getenv("D2R_PLAYHOST_TIMEOUT_S");
    if (!app->timeout_ms && env_to && env_to[0])
        app->timeout_ms = (Uint64)strtoul(env_to, NULL, 10) * 1000u;
    const char *env_shot = getenv("D2R_PLAYHOST_SCREENSHOT");
    if (!app->screenshot_path[0] && env_shot && env_shot[0])
        snprintf(app->screenshot_path, sizeof app->screenshot_path, "%s", env_shot);
    /* Scripted touches for unattended checks of the controls (apple_script.h). */
    const char *env_script = getenv("D2R_PLAY_SCRIPT");
    if (!app->script_path[0] && env_script && env_script[0])
        snprintf(app->script_path, sizeof app->script_path, "%s", env_script);
    const char *env_pad = getenv("D2R_VIRTUAL_PAD");
    if (env_pad && env_pad[0] && env_pad[0] != '0') script_pad_attach(app);
    if (app->script_path[0]) {
        d2r_apple_script_host script_host = {app, script_screenshot, script_key, script_quit, NULL, NULL,
                                             script_touch};
        if (app->script_pad) {
            script_host.pad = script_pad;
            script_host.sticks = script_sticks;
        }
        app->script = d2r_apple_script_open(app->script_path, &app->play, &script_host);
        /* A device is not started in a folder of its own: a script named
         * without one is looked for in the app's documents (Logs/x.script). */
        char beside[1024];
        if (!app->script && app->script_path[0] != '/' &&
            d2r_apple_platform_beside(app->platform, app->script_path, beside, sizeof beside))
            app->script = d2r_apple_script_open(beside, &app->play, &script_host);
        if (!app->script) {
            SDL_Log("d2r-apple: cannot read script %s", app->script_path);
            return SDL_APP_FAILURE;
        }
        SDL_Log("d2r-apple: playing script %s", app->script_path);
    }
    const char *env_trace = getenv("D2R_PLAY_TRACE");
    if (env_trace && env_trace[0] && env_trace[0] != '0') app->trace = 1;
    const char *env_hap = getenv("D2R_HAPTICS");
    if (env_hap && env_hap[0] == '0')
        d2r_apple_platform_set_haptics_enabled(app->platform, 0);
    /* Sound is part of the game, so a normal launch has it; --no-audio or
     * D2R_AUDIO=0 turns it off. A bounded automation run (frame or time
     * limit) stays silent unless it asks, so unattended checks do not open an
     * audio device. If the device cannot be opened the game runs silent. */
    const char *env_audio = getenv("D2R_AUDIO");
    if (audio < 0 && env_audio && env_audio[0]) audio = strcmp(env_audio, "0") != 0;
    if (audio < 0) audio = !(app->max_frames > 0 || app->timeout_ms > 0 || app->script);
    app->launch_cfg.enable_audio = audio;
    if (app->arena_ready && (app->cli_game_dir[0] || getenv("D2R_GAME_DIR")))
        d2r_apple_platform_import(app->platform);
#endif
    return SDL_APP_CONTINUE;
}

/* SDL_AppEvent may run on another thread. Copy events (including text) into
 * an owned queue. Native UI, controllers and renderer stay in AppIterate.
 * Lifecycle notification requests the cooperative gate immediately. */
SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
    d2r_apple_app *app = appstate;
    if (!app || !app->events_lock) return SDL_APP_CONTINUE;
    if (event->type == SDL_EVENT_QUIT || event->type == SDL_EVENT_TERMINATING ||
        event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        SDL_SetAtomicInt(&app->quit_requested, 1);
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_DID_ENTER_BACKGROUND) {
        SDL_SetAtomicInt(&app->in_background, 1);
        d2r_apple_lifecycle_pause(app->lifecycle, D2R_APPLE_PAUSE_BACKGROUND, 1);
#if defined(__APPLE__) && defined(D2R_APPLE_GAME_LAUNCH_REAL)
        if (SDL_IsMainThread() && !app->background) {
            app->background = 1;
            d2r_sdl_video_set_background(app->video, 1);
            d2r_sdl_video_drain_gpu(app->video);
            d2r_apple_platform_begin_background_task(app->platform);
            if (app->audio_opened) d2r_dsound_set_paused(1);
            (void)d2r_apple_lifecycle_wait_parked(app->lifecycle, 1500);
            d2r_runtime_set_paused(1);
            (void)d2r_runtime_wait_workers_parked(500);
            d2r_apple_user32_input_cancel(&app->guest_input);
            d2r_apple_platform_background(app->platform, 1);
            d2r_apple_platform_end_background_task(app->platform);
        }
#endif
    } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        SDL_SetAtomicInt(&app->in_background, 0);
#if defined(__APPLE__) && defined(D2R_APPLE_GAME_LAUNCH_REAL)
        if (SDL_IsMainThread()) {
            d2r_runtime_set_clock_freeze(0);
            d2r_runtime_set_paused(0);
            d2r_sdl_video_set_background(app->video, 0);
        }
#endif
        d2r_apple_lifecycle_pause(app->lifecycle, D2R_APPLE_PAUSE_BACKGROUND, 0);
    }
    /* Drop payload-bearing event kinds we do not consume. The original SDL
     * event owns those pointers and they cannot be retained by memcpy. */
    if (event->type == SDL_EVENT_DROP_FILE || event->type == SDL_EVENT_DROP_TEXT ||
        event->type == SDL_EVENT_TEXT_EDITING || event->type == SDL_EVENT_TEXT_EDITING_CANDIDATES)
        return SDL_APP_CONTINUE;
    SDL_LockMutex(app->events_lock);
    if (app->event_count == D2R_APP_EVENT_CAPACITY) app->event_overflow = 1;
    else {
        unsigned slot = (app->event_head + app->event_count++) % D2R_APP_EVENT_CAPACITY;
        app->events[slot].event = *event;
        if (event->type == SDL_EVENT_TEXT_INPUT)
            snprintf(app->events[slot].text, sizeof app->events[slot].text, "%s", event->text.text ? event->text.text : "");
    }
    SDL_UnlockMutex(app->events_lock);
    return SDL_APP_CONTINUE;
}
static void handle_event(d2r_apple_app *app, SDL_Event *event) {
    int host_consumed = 0;
    int real_mouse =
        (event->type == SDL_EVENT_MOUSE_MOTION && event->motion.which != SDL_TOUCH_MOUSEID) ||
        ((event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
          event->type == SDL_EVENT_MOUSE_BUTTON_UP) && event->button.which != SDL_TOUCH_MOUSEID) ||
        (event->type == SDL_EVENT_MOUSE_WHEEL && event->wheel.which != SDL_TOUCH_MOUSEID);
    if (real_mouse) {
        if (d2r_apple_ui_refresh_input_mode(&app->ui, 1, 0))
            sync_cursor_visibility(app);
        d2r_apple_play_pc_input(&app->play);
    }
    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_TERMINATING:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        app->quit = 1; d2r_apple_lifecycle_stop(app->lifecycle); break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        d2r_apple_user32_input_cancel(&app->guest_input);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        app->input.last_tick = SDL_GetTicks();
#if defined(D2R_APPLE_GAME_LAUNCH_REAL) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
        clip_sync_pull(app);
#endif
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_CLIPBOARD_UPDATE:
#if defined(D2R_APPLE_GAME_LAUNCH_REAL) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
        clip_sync_pull(app);
#endif
        break;
    case SDL_EVENT_MOUSE_ADDED:
    case SDL_EVENT_MOUSE_REMOVED:
    case SDL_EVENT_KEYBOARD_ADDED:
    case SDL_EVENT_KEYBOARD_REMOVED:
        if (d2r_apple_ui_refresh_input_mode(&app->ui, 0, 0)) {
            if (!app->ui.pads_wanted) d2r_apple_play_pc_input(&app->play);
            sync_cursor_visibility(app);
        }
        break;
    case SDL_EVENT_FINGER_DOWN: {
        SDL_TouchDeviceType dtype = SDL_GetTouchDeviceType(event->tfinger.touchID);
        if (dtype == SDL_TOUCH_DEVICE_DIRECT &&
            d2r_apple_ui_refresh_input_mode(&app->ui, 0, 1))
            sync_cursor_visibility(app);
        break;
    }
    case SDL_EVENT_KEY_DOWN:
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
        if ((event->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && event->key.key == SDLK_V)
            clip_sync_pull(app);
#ifdef __APPLE__
        if ((event->key.mod & SDL_KMOD_GUI) && event->key.key == SDLK_M) {
            const char *preset = platform_cycle_preset(app);
            char toast[64];
            snprintf(toast, sizeof toast, "Display: %s", preset ? preset : "classic");
            d2r_apple_platform_toast(app->platform, toast);
            SDL_Log("d2r-apple: Metal preset -> %s", preset ? preset : "classic");
            host_consumed = 1;
        }
#if !TARGET_OS_IPHONE
        if ((event->key.mod & SDL_KMOD_GUI) && event->key.key == SDLK_RETURN) {
            d2r_sdl_video_toggle_fullscreen(app->video);
            host_consumed = 1;
        }
#endif
#endif
#endif
#ifdef __APPLE__
        if ((event->key.mod & SDL_KMOD_GUI) && event->key.key == SDLK_O) {
            d2r_apple_platform_import(app->platform);
            host_consumed = 1;
        }
#else
        if ((event->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) &&
            event->key.key == SDLK_O && !app->session_started) {
            d2r_apple_platform_import(app->platform);
            host_consumed = 1;
        }
#endif
        if (!host_consumed && !app->ui.pads_wanted)
            d2r_apple_play_pc_input(&app->play);
        break;
    default: break;
    }
    d2r_apple_sdl_input_event(&app->input, event);
#ifdef D2R_APPLE_BOOT_WIRING
    /* Keyboard and mouse input reach the guest through the session's USER32
     * host. Desktop runs use TEXT_HOST so international keys reach WM_CHAR;
     * real mouse motion/clicks/wheel bypass the touch/controller layer on
     * every host (including iPadOS/iOS when a hardware pointer is used). */
    if (!host_consumed && app->boot_host) {
        int forward = real_mouse ||
                      event->type == SDL_EVENT_KEY_DOWN ||
                      event->type == SDL_EVENT_KEY_UP ||
                      event->type == SDL_EVENT_TEXT_INPUT ||
                      event->type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
                      event->type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                      event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
                      event->type == SDL_EVENT_DID_ENTER_FOREGROUND;
        if (forward) (void)d2r_u32_host_handle_sdl_event(app->boot_host, event);
    }
#endif
    (void)host_consumed;
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST)
        d2r_apple_user32_input_cancel(&app->guest_input);
}
/* Completion is independent of quit and foreground presentation. Keep the
 * result after join so later shutdown cannot discard a failed run. */
static int poll_completion(d2r_apple_app *app) {
    if (app->session_completed) return 1;
    int result;
    int state = d2r_apple_session_poll_completion(app->session, &result);
    if (state == 1) {
        app->session_completed = 1;
        app->session_result = result;
        d2r_apple_platform_set_session_ended(app->platform, 1);
#ifdef D2R_APPLE_BOOT_WIRING
        /* The USER32 host is borrowed until the worker is reaped; joined here. */
        if (app->boot_host) {
            d2r_u32_host_destroy(app->boot_host);
            app->boot_host = NULL;
            app->boot_host_text = 0;
        }
#endif
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
        /* Guest worker threads outlive the run (apple_game_launch.h) and go
         * on using the arena and the DirectSound objects in it, so neither is
         * torn down under them: the session has already closed the output
         * device, and SDL_AppQuit parks the arena until the process exits.
         * (Freeing the sound objects here made the game's audio thread fault
         * on an unmapped page, aborting the app after a clean run.) */
        if (app->audio_opened && !app->launch_cfg.threads_retained) {
            d2r_dsound_shutdown();
            app->audio_opened = 0;
        }
        if (!app->launch_cfg.threads_retained && !app->registry_reset_done) {
            d2r_registry_reset();
            app->registry_reset_done = 1;
        }
        if (app->launch_arena && !app->launch_cfg.threads_retained) {
            (void)d2r_mem_destroy(app->launch_arena);
            app->launch_arena = NULL;
        }
        /* The game's own exit ends the app as well: there is nothing left to
         * show, and its worker threads rule out a second run in this process.
         * A stop the host asked for, or a failed run, is reported instead. */
        if (!result && !app->launch_cfg.stopped_by_host && !app->launch_cfg.trapped &&
            !app->quit) {
            SDL_Log("d2r-apple: the game exited (code %u); closing the app",
                    app->launch_cfg.guest_exit_code);
            app->quit = 1;
            d2r_apple_lifecycle_stop(app->lifecycle);
            return state;
        }
#endif
        d2r_apple_platform_set_playing(app->platform, 0);
        char message[400];
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
        if (app->launch_cfg.trapped) snprintf(message, sizeof message,
            "The game stopped unexpectedly. Close the app and open it again "
            "to keep playing. (%s)", app->launch_cfg.trap_msg);
        else
#endif
        if (result) snprintf(message, sizeof message,
            "Game session ended with result %d.", result);
        else snprintf(message, sizeof message, "Game session completed.");
        set_message(app, message);
    }
    return state;
}
SDL_AppResult SDL_AppIterate(void *appstate) {
    d2r_apple_app *app = appstate;
    /* Before any event is interpreted: what the window is like now (safe
     * area, rotation, whether a game is attached) and the newest look at the
     * game; then put where the control layer wants the picture on screen. */
    d2r_apple_ui_update(&app->ui, app->guest_input.host != NULL);
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    take_game_state(app);
    (void)d2r_apple_ui_apply(&app->ui);
#endif
    for (;;) {
        d2r_apple_queued_event queued;
        SDL_LockMutex(app->events_lock);
        if (app->event_overflow) {
            app->event_overflow = 0;
            app->event_count = 0;
            SDL_UnlockMutex(app->events_lock);
            d2r_apple_user32_input_cancel(&app->guest_input);
            SDL_Log("Input queue overflow: releasing held input");
            continue;
        }
        if (!app->event_count) { SDL_UnlockMutex(app->events_lock); break; }
        queued = app->events[app->event_head];
        app->event_head = (app->event_head + 1) % D2R_APP_EVENT_CAPACITY;
        --app->event_count;
        SDL_UnlockMutex(app->events_lock);
        if (queued.event.type == SDL_EVENT_TEXT_INPUT) queued.event.text.text = queued.text;
        /* Touch conversion queries the current window size, so publish its
         * matching view before every queued event, outside the queue lock. */
        d2r_host_view event_view = {0};
        d2r_sdl_video_get_view(app->video, &event_view);
        d2r_apple_controls_view(&app->controls, &event_view);
#ifdef D2R_APPLE_BOOT_WIRING
        if (app->boot_host && event_view.dst_w > 0 && event_view.dst_h > 0)
            d2r_u32_host_set_view(app->boot_host, &event_view);
#endif
        handle_event(app, &queued.event);
    }
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    clip_sync_push(app);
#endif
    if (SDL_GetAtomicInt(&app->quit_requested)) app->quit = 1;
    d2r_apple_lifecycle_status lifecycle;
    d2r_apple_lifecycle_snapshot(app->lifecycle, &lifecycle);
    int background = !!(lifecycle.reasons & D2R_APPLE_PAUSE_BACKGROUND);
    if (background != app->background) {
        app->background = background;
        d2r_sdl_video_set_background(app->video, background);
        if (background) {
            d2r_sdl_video_drain_gpu(app->video);
            d2r_apple_user32_input_cancel(&app->guest_input);
        } else {
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
            d2r_runtime_set_clock_freeze(0);
            d2r_runtime_set_paused(0);
#endif
        }
        d2r_apple_platform_background(app->platform, background);
    }
    if (app->quit) {
        (void)d2r_apple_session_stop(app->session);
        (void)d2r_apple_session_pump(app->session, 0);
        int joined = d2r_apple_session_try_join(app->session, NULL);
        if (joined != 1) return joined < 0 ? SDL_APP_FAILURE : SDL_APP_CONTINUE;
        /* Read the result after the successful join: completion can race with
         * any earlier poll while the stop request is being handled. */
        if (poll_completion(app) < 0) return SDL_APP_FAILURE;
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    if (app->session_completed && !app->quit && (app->max_frames > 0 || app->timeout_ms > 0)) {
        app->quit = 1;
        d2r_apple_lifecycle_stop(app->lifecycle);
    }
#endif
        return app->session_result || app->script_failed ? SDL_APP_FAILURE : SDL_APP_SUCCESS;
    }
    int active_fg = !app->background && !SDL_GetAtomicInt(&app->in_background);
    int frame = d2r_apple_session_pump(app->session, active_fg);
    if (frame < 0) SDL_Log("Game frame submission: %d", frame);
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    uint64_t gframes = d2r_sdl_video_glide_frames(app->video);
    if (gframes > app->last_glide_frames) {
        uint64_t delta = gframes - app->last_glide_frames;
        app->last_glide_frames = gframes;
        app->frames_presented += (unsigned)delta;
        if (frame == 0) frame = 1;
        if (active_fg) (void)d2r_sdl_video_redraw(app->video);
    } else if (frame > 0) {
        ++app->frames_presented;
    }
    if (app->files_ready && !app->quit) {
        int hit_frames = app->max_frames > 0 && app->frames_presented >= app->max_frames;
        int hit_timeout = app->timeout_ms > 0 && app->start_tick > 0 &&
            (SDL_GetTicks() - app->start_tick) >= app->timeout_ms;
        if (hit_frames || hit_timeout) {
            if (app->screenshot_path[0] && active_fg) {
                if (d2r_sdl_video_save_screenshot(app->video, app->screenshot_path))
                    SDL_Log("d2r-apple: saved screenshot %s", app->screenshot_path);
            }
            SDL_Log("d2r-apple: stopping after %u presented frames (gdi_presents=%u, glide_presents=%u, iat=%u/%u)",
                    app->frames_presented, app->launch_cfg.gdi_presents,
                    app->launch_cfg.glide_presents,
                    app->launch_cfg.iat_bound, app->launch_cfg.iat_total);
            app->quit = 1;
            d2r_apple_lifecycle_stop(app->lifecycle);
        }
    }
#endif
    if (poll_completion(app) < 0) return SDL_APP_FAILURE;
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    if (app->session_completed && !app->quit && (app->max_frames > 0 || app->timeout_ms > 0)) {
        app->quit = 1;
        d2r_apple_lifecycle_stop(app->lifecycle);
    }
#endif
    /* Leaving on the next pass: keep the last game frame up until then. */
    if (app->quit) return SDL_APP_CONTINUE;
    if (app->background) return SDL_APP_CONTINUE;
    d2r_host_view view;
    d2r_sdl_video_get_view(app->video, &view);
    d2r_apple_controls_view(&app->controls, &view);
#ifdef D2R_APPLE_BOOT_WIRING
    if (app->boot_host && view.dst_w > 0 && view.dst_h > 0)
        d2r_u32_host_set_view(app->boot_host, &view);
#endif
    d2r_apple_sdl_input_tick(&app->input);
    /* Timed parts of the controls: presses that are due, what a tap turned
     * out to be on. Then show the controls if they changed and the game did
     * not just draw a frame with them. */
    if (app->script && !d2r_apple_script_tick(app->script, SDL_GetTicks())) {
        app->script_failed |= d2r_apple_script_failed(app->script);
        d2r_apple_script_close(app->script);
        app->script = NULL;
    }
    d2r_apple_play_tick(&app->play, SDL_GetTicks());
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    if (app->trace) { trace_hud(app); trace_play(app); }
    if (app->snap_layouts) snap_layouts(app, SDL_GetTicks());
    /* Once a run: the game has come by the hook that names its target, so a
     * key can act on a thing whatever lies under the cursor (game_control.h). */
    if (!app->hook_said && d2r_game_target_ready()) {
        app->hook_said = 1;
        SDL_Log("d2r-apple: the game asks the target hook at %08x: keys can name what they act on",
                (unsigned)D2R_GAME_SELECTED_UNIT);
    }
#endif
    if (d2r_apple_ui_apply(&app->ui) && frame <= 0 && app->guest_input.host)
        d2r_apple_ui_show(&app->ui);
    /* An attached guest owns the display even when no new frame is ready. */
    if (frame > 0 || app->guest_input.host) return SDL_APP_CONTINUE;
    /* Hosts with a native start panel cover this; the others read it. */
    if (!app->ui.native && app->renderer)
        d2r_apple_ui_draw_idle(&app->ui, "D2 Recomp", app->message);
    return SDL_APP_CONTINUE;
}
void SDL_AppQuit(void *appstate, SDL_AppResult result) {
    (void)result;
    d2r_apple_app *app = appstate;
    if (!app) return;
    d2r_apple_lifecycle_stop(app->lifecycle);
    if (app->session) {
        (void)d2r_apple_session_stop(app->session);
        if (d2r_apple_session_try_join(app->session, NULL) != 1 ||
            !d2r_apple_session_destroy(app->session)) {
            /* Unexpected forced SDL exit: keep borrowed resources alive rather
             * than freeing memory under a running guest. Normal quit joins in
             * AppIterate. Boot must define a platform termination policy. */
            SDL_Log("Session still running during forced shutdown; resources retained");
            return;
        }
    }
#ifdef D2R_APPLE_BOOT_WIRING
    /* Reached when the session never completed; poll_completion already
     * reaped the host otherwise. Keep it alive in the early-return above. */
    if (app->boot_host) {
        d2r_u32_host_destroy(app->boot_host);
        app->boot_host = NULL;
    }
#endif
#ifdef D2R_APPLE_GAME_LAUNCH_REAL
    if (app->audio_opened && !app->launch_cfg.threads_retained) {
        d2r_dsound_shutdown();
        app->audio_opened = 0;
    }
    if (app->launch_arena && !app->launch_cfg.threads_retained && !app->registry_reset_done) {
        d2r_registry_reset();
        app->registry_reset_done = 1;
    }
    /* Once the guest has run, the launcher leaves its worker threads alone
     * until process exit (apple_game_launch.h), so their arena has to
     * outlive this function as well. Destroying it here let such
     * a thread wake on unmapped memory and abort the process after a clean
     * "DONE rc=0" (about one d2r-playhost run in seven on Linux). The OS
     * reclaims the reservation at exit; the static keeps it reachable. */
    if (app->launch_arena && app->launch_cfg.threads_retained) {
        static d2r_memory *arena_kept_until_exit;
        arena_kept_until_exit = app->launch_arena;
        (void)arena_kept_until_exit;
        app->launch_arena = NULL;
    }
    if (app->launch_arena) {
        (void)d2r_mem_destroy(app->launch_arena);
        app->launch_arena = NULL;
    }
    if (app->state_lock) SDL_DestroyMutex(app->state_lock);
    if (app->clip_lock) SDL_DestroyMutex(app->clip_lock);
#endif
    if (app->script) d2r_apple_script_close(app->script);
    d2r_apple_platform_destroy(app->platform);
    d2r_apple_sdl_input_destroy(&app->input);
    d2r_apple_lifecycle_destroy(app->lifecycle);
    if (app->retained_arena) (void)d2r_mem_destroy(app->retained_arena);
    d2r_sdl_video_destroy(app->video);
    SDL_DestroyMutex(app->events_lock);
    free(app);
}
