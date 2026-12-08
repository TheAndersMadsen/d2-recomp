/* d2r/touch_cursor.h — deterministic touch → game-cursor mapping.
 *
 * Pure C11 mapping logic for iPhone/iPad hosts: raw single-finger touch
 * contacts in touch-surface pixels become (a) an absolute game-cursor
 * position clamped to the game viewport and (b) a small classified
 * gesture stream (TAP / DRAG_BEGIN / DRAGGING / DRAG_END / LIFT / HOLD /
 * CANCEL) shaped for the synthesized-mouse pipeline the boot runs use
 * (docs/fleet/outbox/w41-targeted-gameplay.md: movement clicks, hover,
 * attack holds). The SDL3 host shell calls the Feed API from its finger
 * callbacks; everything below it stays host-agnostic.
 *
 * Contract:
 *   * No float anywhere in the mapping math — int32/int64 only, C99
 *     truncation semantics, binary integer sqrt. Same input sequence +
 *     same config → same output sequence on every compiler/platform.
 *   * No globals, no allocation, no I/O, no SDL/Apple includes. All
 *     state lives in the caller-owned d2r_touch_cursor; the config is
 *     passed per call so the host can resize the view mid-stream.
 *     Reentrant: independent struct pairs are independent streams.
 *   * Timestamps are injected (uint32 ms, GetTickCount semantics, wrap
 *     safe for intervals < 2^32). Nothing here reads a clock.
 *   * This module never touches dispatch/winshim/user32 sources; the
 *     production input pipeline is wired by its owners (PROPOSALS in
 *     docs/fleet/TOUCH_CURSOR.md).
 */
#ifndef D2R_TOUCH_CURSOR_H
#define D2R_TOUCH_CURSOR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Modes and phases                                                    */
/* ------------------------------------------------------------------ */

/* How touch positions become cursor positions. Runtime-switchable with
 * d2r_touch_cursor_set_mode (defined mid-contact behavior). */
enum {
    D2R_TOUCH_MODE_DIRECT = 0, /* cursor = touch point through the fit   */
    D2R_TOUCH_MODE_VIRTUAL = 1 /* relative drag moves a persistent cursor */
};

/* Letterbox fit of the game viewport into the touch surface. */
enum {
    D2R_TOUCH_FIT_CONTAIN = 0, /* whole viewport visible, bars around it */
    D2R_TOUCH_FIT_COVER = 1    /* viewport fills surface, edges cropped  */
};

/* Contact lifecycle (query with d2r_touch_cursor_phase). */
enum {
    D2R_TOUCH_PHASE_IDLE = 0,   /* no finger down                       */
    D2R_TOUCH_PHASE_ACTIVE = 1, /* down, movement still below threshold */
    D2R_TOUCH_PHASE_DRAG = 2    /* threshold crossed, dragging          */
};

/* ------------------------------------------------------------------ */
/* Events                                                              */
/* ------------------------------------------------------------------ */

enum {
    D2R_TOUCH_EVENT_NONE = 0,
    /* Cursor moved without a gesture boundary (direct-mode touch moves,
     * sub-threshold virtual-mode drags). x/y = absolute cursor. */
    D2R_TOUCH_EVENT_CURSOR,
    /* Short contact (duration <= tap_max_ms) that stayed within the
     * drag threshold. x/y = cursor, ms = contact duration. */
    D2R_TOUCH_EVENT_TAP,
    /* Movement reached the drag threshold (>=, measured from the touch
     * begin point). First event of a drag; x/y = cursor, dx/dy = 0. */
    D2R_TOUCH_EVENT_DRAG_BEGIN,
    /* Ongoing drag. x/y = cursor, dx/dy = cursor displacement since
     * DRAG_BEGIN. */
    D2R_TOUCH_EVENT_DRAGGING,
    /* Contact ended while dragging. dx/dy = total drag displacement;
     * takes precedence over TAP/LIFT on the same contact. */
    D2R_TOUCH_EVENT_DRAG_END,
    /* Non-drag contact that ended within lift_radius_px of its begin
     * point but outside the tap window (long-press release in place).
     * ms = contact duration. */
    D2R_TOUCH_EVENT_LIFT,
    /* Contact held within the drag threshold for hold_ms (fires at most
     * once per contact, evaluated by d2r_touch_cursor_tick/move).
     * x/y = cursor, ms = held duration. */
    D2R_TOUCH_EVENT_HOLD,
    /* Host-cancelled contact (SDL FINGER_CANCELED, focus loss): aborts
     * without TAP/LIFT/HOLD. */
    D2R_TOUCH_EVENT_CANCEL,
    /* Non-drag contact that ended outside both the tap window and the
     * lift radius (only reachable when lift_radius_px <
     * drag_threshold_px). */
    D2R_TOUCH_EVENT_RELEASE
};

typedef struct d2r_touch_event {
    uint8_t type;
    int32_t x, y;   /* absolute game-cursor position at the event    */
    int32_t dx, dy; /* drag displacement (DRAGGING/DRAG_END), else 0 */
    uint32_t ms;    /* duration (TAP/LIFT/HOLD), else event time     */
} d2r_touch_event;

/* Optional synchronous sink. Called once per produced event, in order,
 * from inside the feed call. Use the sink OR polling, not both. */
typedef void (*d2r_touch_event_fn)(void *user, const d2r_touch_event *ev);

/* ------------------------------------------------------------------ */
/* Configuration                                                       */
/* ------------------------------------------------------------------ */

typedef struct d2r_touch_cursor_config {
    int32_t touch_w, touch_h;      /* touch surface size in px (<= 2^20) */
    int32_t view_w, view_h;        /* game viewport size in px (<= 2^20) */
    int32_t fit;                   /* D2R_TOUCH_FIT_*                    */
    int32_t pan_x, pan_y;          /* extra offset for the fitted rect   */
    int32_t lift_radius_px;        /* LIFT if end within this of begin   */
    int32_t drag_threshold_px;     /* DRAG_BEGIN when movement >= this   */
    /* Hysteresis fraction of the drag threshold (num/den): touch moves
     * that stay within this distance of the begin point restart the
     * hold timer (true at-rest jitter); moves in the band beyond it do
     * not. 0 <= num, 1 <= den. */
    int32_t hysteresis_num, hysteresis_den;
    int32_t tap_max_ms;            /* max contact duration for a TAP     */
    int32_t hold_ms;               /* at-rest duration for HOLD          */
    /* Virtual-mode acceleration: per-move touch displacement d gets
     * gain num/den (>= 1/1, both <= 4096) once d exceeds
     * accel_threshold_px, else 1:1. Piecewise-linear, monotone. */
    int32_t accel_num, accel_den, accel_threshold_px;
    int32_t invert_x, invert_y;    /* flip axis: c' = dim - 1 - c        */
    d2r_touch_event_fn event_cb;   /* optional synchronous sink          */
    void *event_user;
} d2r_touch_cursor_config;

/* The DIRECT/VIRTUAL mode is STATE, not config: it lives in
 * d2r_touch_cursor.mode (init starts in DIRECT) and is switched at
 * runtime with d2r_touch_cursor_set_mode, so a config cannot silently
 * flip the mode mid-contact. */

/* Sane defaults over the given geometry: contain fit, lift 24 px,
 * threshold 16 px, hysteresis 1/2, tap 250 ms, hold 500 ms, 2/1
 * acceleration above 24 px, no inversion, no sink. The mode is state;
 * pair this with d2r_touch_cursor_init + set_mode. */
d2r_touch_cursor_config d2r_touch_cursor_default_config(int32_t touch_w,
                                                        int32_t touch_h,
                                                        int32_t view_w,
                                                        int32_t view_h);

/* ------------------------------------------------------------------ */
/* Fit transform (the letterbox math, exposed for tests/hosts)          */
/* ------------------------------------------------------------------ */

typedef struct d2r_touch_fit {
    int32_t off_x, off_y; /* touch-space origin of the mapped viewport */
    int32_t map_w, map_h; /* touch-space size of the mapped viewport   */
} d2r_touch_fit;

/* Computes the viewport's rectangle in touch-space for cfg's fit mode
 * (+ pan offsets). Contain centers the fitted rect; cover centers the
 * crop. Returns 0 on NULL, non-positive/oversized dimensions
 * (> 1 << 20) or an unknown fit mode; degenerate extreme-aspect covers
 * whose mapped rect would exceed the 2^20 cap are rejected too. */
int d2r_touch_cursor_fit(const d2r_touch_cursor_config *cfg,
                         d2r_touch_fit *out);

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

#define D2R_TOUCH_EVENT_RING 8

typedef struct d2r_touch_cursor {
    /* public, read-only for the host */
    int      mode;            /* active mode (set_mode may change it)  */
    int      phase;           /* D2R_TOUCH_PHASE_*                     */
    int32_t  cursor_x, cursor_y; /* absolute game cursor, clamped      */
    uint32_t dropped_events;   /* ring overflow count (newest dropped)  */
    uint32_t contacts;         /* contacts begun since reset            */
    /* implementation state */
    d2r_touch_event ev[D2R_TOUCH_EVENT_RING];
    int      ev_head, ev_len;
    int32_t  b_x, b_y;         /* begin point (transformed input space) */
    int32_t  last_x, last_y;
    uint32_t b_ms, hold_start_ms;
    int      hold_fired;
    int32_t  drag_cx, drag_cy; /* cursor position at DRAG_BEGIN         */
} d2r_touch_cursor;

/* Factory state: idle, empty ring, cursor at 0,0, mode DIRECT. Every
 * state struct must pass through init (or zero-initialization) before
 * first use. */
void d2r_touch_cursor_init(d2r_touch_cursor *st);

/* Clears all contact/gesture/ring state and zeroes the cursor. The
 * selected mode is kept (a host preference, unlike init). */
void d2r_touch_cursor_reset(d2r_touch_cursor *st);

/* Runtime mode switch. Switching mid-contact emits DRAG_END first (if
 * dragging), re-anchors the contact at the current touch position and
 * keeps hold_fired sticky — the new mode classifies the rest of the
 * contact from scratch. cfg is the live config (the DRAG_END event
 * goes through its sink). Returns 0 on NULL / invalid cfg / unknown
 * mode. */
int d2r_touch_cursor_set_mode(d2r_touch_cursor *st,
                              const d2r_touch_cursor_config *cfg,
                              int32_t mode);

/* Current contact phase (D2R_TOUCH_PHASE_*; D2R_TOUCH_PHASE_IDLE when
 * st is NULL). */
int d2r_touch_cursor_phase(const d2r_touch_cursor *st);

/* Moves the persistent virtual cursor (clamped to the viewport).
 * Rejected (0) while a contact is active — it would corrupt drag
 * displacement bookkeeping. */
int d2r_touch_cursor_place(d2r_touch_cursor *st,
                           const d2r_touch_cursor_config *cfg,
                           int32_t x, int32_t y);

/* Current absolute cursor position (1, or 0 on NULL). */
int d2r_touch_cursor_position(const d2r_touch_cursor *st,
                              int32_t *x, int32_t *y);

/* ------------------------------------------------------------------ */
/* Feed API                                                            */
/*                                                                    */
/* Coordinates are touch-surface pixels; inversion and clamping to the */
/* surface happen first. Return values: 1 = accepted (events may have  */
/* been queued; phase-mismatched calls are accepted no-ops — duplicate */
/* begin, motion/end/cancel/tick while idle), 0 = rejected (NULL       */
/* state/config or an invalid config).                                 */
/* ------------------------------------------------------------------ */
int d2r_touch_begin(d2r_touch_cursor *st,
                    const d2r_touch_cursor_config *cfg,
                    int32_t x, int32_t y, uint32_t ms);
int d2r_touch_move(d2r_touch_cursor *st,
                   const d2r_touch_cursor_config *cfg,
                   int32_t x, int32_t y, uint32_t ms);
int d2r_touch_end(d2r_touch_cursor *st,
                  const d2r_touch_cursor_config *cfg, uint32_t ms);
/* SDL FINGER_CANCELED / focus loss: aborts the contact, emitting only
 * CANCEL (never TAP/LIFT/HOLD/DRAG_END). */
int d2r_touch_cancel(d2r_touch_cursor *st,
                     const d2r_touch_cursor_config *cfg);
/* Frame pump: evaluates HOLD with no motion input (a finger that never
 * moves still holds). Call once per host frame with the current ms. */
int d2r_touch_cursor_tick(d2r_touch_cursor *st,
                          const d2r_touch_cursor_config *cfg, uint32_t ms);

/* Pops the oldest queued event (1 + *out, or 0 when empty). */
int d2r_touch_cursor_poll(d2r_touch_cursor *st, d2r_touch_event *out);

#ifdef __cplusplus
}
#endif
#endif /* D2R_TOUCH_CURSOR_H */
