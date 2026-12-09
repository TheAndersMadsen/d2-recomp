#ifndef D2R_APPLE_PLATFORM_H
#define D2R_APPLE_PLATFORM_H
#include "apple_controls.h"
#include "apple_play.h"
#include <stddef.h>
struct SDL_Window;
typedef struct d2r_apple_platform d2r_apple_platform;
typedef struct d2r_apple_platform_hooks {
    void *user;
    void (*import_finished)(void *user, int complete, const char *message);
    void (*audio_pause)(void *user, int paused);
    /* A control was pressed or released by other means than a touch SDL saw
     * (an accessibility activation). */
    void (*control)(void *user, d2r_apple_hud_id id, int down);
    void (*keyboard)(void *user, int visible);
    const char *(*cycle_visual_preset)(void *user);
} d2r_apple_platform_hooks;
/* A phone shows nobody what the app writes to standard error. Where that
 * goes nowhere (an app started from the home screen), keep it instead:
 * Documents/Logs/last-run.log, and the run before it as previous-run.log,
 * where the Files app and `devicectl device copy from` reach them. With a
 * console attached, and everywhere else, this does nothing. Call it first. */
void d2r_apple_platform_keep_log(void);
/* All entrypoints and callbacks run on main. Files are copied on a serial
 * worker, coordinated with document providers, with security-scoped access.
 * Paths remain valid until destroy. No assets are ever read from the bundle. */
d2r_apple_platform *d2r_apple_platform_create(struct SDL_Window *window,
    const d2r_apple_platform_hooks *hooks, const char *expected_pe_sha256,
    char *error, size_t capacity);
const char *d2r_apple_platform_game_root(d2r_apple_platform *platform);
const char *d2r_apple_platform_save_root(d2r_apple_platform *platform);
void d2r_apple_platform_import(d2r_apple_platform *platform);
void d2r_apple_platform_set_playing(d2r_apple_platform *platform, int playing);
void d2r_apple_platform_set_session_ended(d2r_apple_platform *platform, int ended);
void d2r_apple_platform_background(d2r_apple_platform *platform, int background);
void d2r_apple_platform_begin_background_task(d2r_apple_platform *platform);
void d2r_apple_platform_end_background_task(d2r_apple_platform *platform);
/* What the control layer wants on screen (apple_play.h, window points): where
 * the picture is and every control with its place and state. Called whenever
 * that changed. Returns 1 when the platform shows the controls itself (the
 * native overlay) and 0 when it has none, in which case the caller draws
 * them. The overlay only shows: touches reach the control layer through SDL. */
int d2r_apple_platform_hud(d2r_apple_platform *platform, const d2r_apple_hud *hud);
/* Save a picture of the window -- the game picture with the controls on it,
 * as the person holding the phone sees it -- in Documents/Logs/shots, which
 * the first picture of a run empties. For looking at a layout on a device
 * nobody can photograph from here. Two files: <name>.jpg is what the system
 * says the window shows; <name>-composed.jpg is put together here from the
 * renderer's own picture (`rgba`: w x h pixels of four bytes, rows from the
 * top; may be NULL) with the control views drawn over it, for the case that
 * the system leaves a Metal picture out of its own. Returns 1 when one was
 * written. Only where the controls are native views (iOS): elsewhere it
 * returns 0 and the caller reads its renderer back, controls and all. */
int d2r_apple_platform_snapshot(d2r_apple_platform *platform, const char *name,
                                const unsigned char *rgba, int w, int h);
/* Where a file that a tool put into the app's documents is: `relative` under
 * the folder that holds GameData (Documents on iOS; the game directory on
 * hosts that are simply given one). Returns 0 when it does not fit. */
int d2r_apple_platform_beside(d2r_apple_platform *platform, const char *relative, char *out, size_t size);
/* One-line state for the native start panel ("Checking game files", errors). */
void d2r_apple_platform_status(d2r_apple_platform *platform, const char *message);
/* Gameplay CoreHaptics feedback driven purely by state snapshot diffs. */
void d2r_apple_platform_game_feedback(d2r_apple_platform *platform, const d2r_game_snapshot *snap);
void d2r_apple_platform_set_haptics_enabled(d2r_apple_platform *platform, int enabled);
void d2r_apple_platform_toast(d2r_apple_platform *platform, const char *message);
int d2r_apple_platform_saved_preset(d2r_apple_platform *platform, char *out, size_t capacity);
/* Invalidate iOS/iPadOS UIPointerInteraction state when SDL cursor visibility changes. */
void d2r_apple_platform_refresh_pointer(d2r_apple_platform *platform);
void d2r_apple_platform_destroy(d2r_apple_platform *platform);
#endif
