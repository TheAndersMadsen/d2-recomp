/* user32_host_input.h — glue between SDL3 input events and the USER32 shim's
 * d2r_user32_backend table (runtime/include/d2r/user32shim.h).
 *
 * Two thread roles, never mixed (details: docs/platform/USER32_INPUT.md):
 *
 *   EVENT/MAIN thread   owns SDL. Translates SDL events into Win32-shaped
 *                       d2r_host_msg records in a mutex-guarded ring, and
 *                       services requests queued by the guest thread (title,
 *                       size, cursor show/warp, message box).
 *   GUEST thread        owns the lifted Win32 message loop. It only ever
 *                       reaches this module through the installed
 *                       d2r_user32_backend callbacks, which touch the ring
 *                       and small request slots and NEVER call SDL.
 *
 * Event ownership: exactly one party drains SDL events.
 *   D2R_U32_HOST_EVENTS_POLLED  d2r_u32_host_pump() calls SDL_PollEvent
 *                               (SDL_main apps, d2r_host-style loops).
 *   D2R_U32_HOST_EVENTS_PUSHED  SDL owns the queue (SDL_MAIN_USE_CALLBACKS):
 *                               SDL_AppEvent forwards each event to
 *                               d2r_u32_host_handle_sdl_event(); the pump
 *                               NEVER polls. Wrong-mode calls are refused and
 *                               counted (d2r_u32_host_stats), so a second
 *                               consumer cannot steal or duplicate events.
 *
 * SDL may run SDL_AppEvent concurrently with SDL_AppIterate (events pushed
 * from other threads); the event-side state is serialized internally, so
 * handle_sdl_event() may overlap service(). service() itself must not run
 * on two threads at once. No internal lock is held while a services
 * callback, guest callback or SDL call runs.
 *
 * This is a replacement for sdl_input.c's d2r_host_input_pump() on the
 * guest-facing path, not an addition: use one or the other per process. It
 * reuses sdl_input.c's pure helpers (VK/scan/lParam/view math) so key and
 * pointer encodings stay identical.
 *
 * The header is SDL-free; SDL appears only in user32_host_input.c.
 */
#ifndef D2R_USER32_HOST_INPUT_H
#define D2R_USER32_HOST_INPUT_H

#include <stdint.h>

#include "host_input.h"
#include "d2r/user32shim.h"

#ifdef __cplusplus
extern "C" {
#endif

union SDL_Event; /* the SDL3 event union; opaque here */

typedef enum d2r_u32_host_event_mode {
    D2R_U32_HOST_EVENTS_POLLED = 0,
    D2R_U32_HOST_EVENTS_PUSHED = 1
} d2r_u32_host_event_mode;

typedef enum d2r_u32_host_text_mode {
    /* SDL text events are ignored; the shim's TranslateMessage synthesizes
     * WM_CHAR with its US-layout approximation. */
    D2R_U32_HOST_TEXT_SYNTH = 0,
    /* SDL text events become WM_CHAR (ANSI/CP1252). A text-capable key-down
     * is held back until the next event so key-down + its WM_CHARs enter the
     * ring atomically; this is what keeps the shim from also synthesizing a
     * second character. Needs services.text_input to enable SDL text. */
    D2R_U32_HOST_TEXT_HOST = 1
} d2r_u32_host_text_mode;

/* Main-thread platform services. Every callback is optional and invoked
 * from service() (also called by pump()), never with an internal lock held.
 * The owner must run service()/pump()/destroy() on the SDL main thread.
 * destroy() also calls text_input to disable it. Event delivery only queues
 * fullscreen requests, including when SDL_AppEvent runs on a worker. */
typedef struct d2r_u32_host_services {
    void *user;
    void (*toggle_fullscreen)(void *user);              /* Alt+Enter       */
    void (*set_title)(void *user, const char *title);
    void (*set_game_size)(void *user, int w, int h);    /* guest asked     */
    void (*show_cursor)(void *user, int visible);
    void (*warp_pointer)(void *user, int win_x, int win_y); /* window px   */
    void (*text_input)(void *user, int enable);         /* SDL_Start/Stop  */
    int  (*message_box)(void *user, const char *text, const char *caption,
                        uint32_t flags);                /* D2R_ID* result  */
} d2r_u32_host_services;

typedef struct d2r_u32_host_config {
    d2r_u32_host_event_mode events;
    d2r_u32_host_text_mode  text;
    /* 1: queue WM_QUIT atomically behind the WM_CLOSE produced by window
     * close / Alt+F4 (what d2r_host's main loop does today); 0: WM_CLOSE
     * only and the owner posts WM_QUIT itself. */
    int post_quit_after_close;
    /* Guest-side wait for a main-thread message box; 0 = until serviced. A
     * timeout before the box started cancels it and returns 0 (failure). */
    uint32_t message_box_timeout_ms;
} d2r_u32_host_config;

typedef struct d2r_u32_host_stats {
    uint32_t posted;          /* messages accepted into the ring          */
    uint32_t dropped;         /* ring full                                */
    uint32_t coalesced;       /* WM_MOUSEMOVE merged into a queued one    */
    uint32_t unmapped_keys;   /* SDL keys with no VK                      */
    uint32_t orphan_key_ups;  /* key/button ups with no tracked down      */
    uint32_t outside_clicks;  /* button-downs on the letterbox bars       */
    uint32_t refused_polls;   /* pump() while events are PUSHED           */
    uint32_t refused_events;  /* handle_sdl_event() while POLLED (outside)*/
    uint32_t focus_releases;  /* held keys/buttons released on focus loss */
    uint32_t dropped_chars;   /* text not in CP1252, or past 48 per event */
} d2r_u32_host_stats;

typedef struct d2r_u32_host d2r_u32_host;

/* services may be NULL (headless: requests are accepted and discarded).
 * config may be NULL (POLLED, TEXT_SYNTH, post_quit_after_close = 1). */
d2r_u32_host *d2r_u32_host_create(const d2r_u32_host_config *config,
                                  const d2r_u32_host_services *services);
void d2r_u32_host_destroy(d2r_u32_host *h);

/* ---- install (guest threads must not be running a message loop) ---- */

/* Fill a backend table bound to `h` (user = h). */
void d2r_u32_host_backend(d2r_u32_host *h, d2r_user32_backend *out);
/* d2r_user32_set_backend(table bound to h); `h` must outlive the install. */
void d2r_u32_host_install(d2r_u32_host *h);
/* Reinstall the shim's headless backend. */
void d2r_u32_host_uninstall(d2r_u32_host *h);

/* ---- event/main thread ---- */

/* The letterbox view the pointer maps through (also the guest client size
 * unless the guest requested one). */
void d2r_u32_host_set_view(d2r_u32_host *h, const d2r_host_view *view);

/* Apply queued guest requests (services) and flush any held-back key-down /
 * pending key-up. Safe in both event modes; call once per loop iteration
 * (SDL_AppIterate in callback apps). */
void d2r_u32_host_service(d2r_u32_host *h);

/* service() + (POLLED only) drain SDL_PollEvent. In PUSHED mode this does not
 * poll and counts a refused poll. */
void d2r_u32_host_pump(d2r_u32_host *h);

/* Translate one SDL event (const union SDL_Event *). PUSHED mode entry
 * (SDL_AppEvent). Returns 1 when the event produced or changed input state,
 * 0 when ignored, -1 when refused because events are POLLED. */
int d2r_u32_host_handle_sdl_event(d2r_u32_host *h, const union SDL_Event *ev);

/* Virtual input: accepted held-state snapshots, usable in either event mode.
 * Calls serialize with SDL event delivery; no platform service runs here.
 * Return 1 for accepted/unchanged, 0 for invalid/full (retry unchanged input).
 * Pointer coordinates are signed 16-bit guest pixels, no letterbox mapping.
 * Buttons: MK_LBUTTON/RBUTTON/MBUTTON only, authoritative for the shared mouse.
 * Merge touch/controller sources before calling; do not independently drive
 * the same key/button through physical and virtual input simultaneously.
 * Keys: VK 1..255 excluding mouse VKs; no repeat generation or host hotkeys.
 * Scan code is zero (virtual source); TranslateMessage can synthesize text.
 */
int d2r_u32_host_virtual_pointer(d2r_u32_host *h, int x, int y,
                                 uint32_t buttons);
int d2r_u32_host_virtual_key(d2r_u32_host *h, uint32_t vk, int down);
/* Release ALL held physical/virtual input. Saturated releases retry in
 * service(); keep servicing and draining until shutdown, then uninstall. */
void d2r_u32_host_cancel_input(d2r_u32_host *h);

/* Window close / Alt+F4 / SDL quit seen (WM_CLOSE already queued). */
int d2r_u32_host_quit_requested(const d2r_u32_host *h);

/* ---- guest-side queue access (the backend calls these) ---- */

/* Post an arbitrary message (test seam; hwnd 0 = main window). 1 posted. */
int d2r_u32_host_post(d2r_u32_host *h, const d2r_host_msg *msg);
/* PeekMessage semantics on the ring. */
int d2r_u32_host_peek(d2r_u32_host *h, d2r_host_msg *out, int remove);

void d2r_u32_host_get_stats(const d2r_u32_host *h, d2r_u32_host_stats *out);

/* ---- pure helpers (unit-tested) ---- */

/* Inverse of d2r_host_map_pointer: game pixel centre -> window pixel.
 * Returns 0 on a degenerate view. */
int d2r_u32_host_game_to_window(const d2r_host_view *v, int game_x,
                                int game_y, int *win_x, int *win_y);
/* Unicode codepoint -> Windows-1252 byte for ANSI WM_CHAR; -1 when not
 * representable. */
int d2r_u32_host_cp1252_from_codepoint(uint32_t cp);

#ifdef __cplusplus
}
#endif
#endif /* D2R_USER32_HOST_INPUT_H */
