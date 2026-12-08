/* touch_cursor.c — deterministic touch → game-cursor mapping.
 *
 * See d2r/touch_cursor.h for the contract. Implementation notes:
 *
 *  * Fit. The viewport is mapped to a rectangle in touch-space with
 *    rational (integer) scale: contain centers the fitted rect inside
 *    the surface, cover centers the crop. The inverse transform is
 *    gx = (tx - off_x) * view_w / map_w with C99 truncation toward
 *    zero, then clamped to the viewport, so touches on letterbox bars
 *    stick to the nearest game edge.
 *
 *  * Gestures. All slop distances are measured in transformed
 *    touch-space from the contact BEGIN point: DRAG when >= the drag
 *    threshold (inclusive — a move landing exactly on the threshold
 *    begins the drag), TAP when a non-drag contact ends within the tap
 *    window, LIFT when it ends within the lift radius, RELEASE
 *    otherwise. HOLD needs hold_ms of at-rest time: moves within the
 *    hysteresis fraction of the threshold restart the hold timer (true
 *    at-rest jitter), moves in the band beyond it neither restart nor
 *    cancel it, and crossing the threshold kills the pending hold by
 *    becoming a drag. HOLD fires at most once per contact.
 *
 *  * Virtual mode. The cursor is persistent (d2r_touch_cursor_place);
 *    every contact moves it by the scaled touch delta (no jump to the
 *    finger). Per-move displacement d gets the acceleration gain
 *    accel_num/accel_den once d exceeds accel_threshold_px, applied in
 *    touch-space before scaling; the curve is piecewise-linear and
 *    monotone. The result is clamped to the viewport every move.
 *
 *  * Determinism. Integer-only math (int32/int64, C99 truncation, a
 *    binary integer sqrt for drag distances), no clock reads (ms is a
 *    parameter, wrap-safe via uint32 subtraction), no globals; every
 *    call takes the state and config explicitly.
 */
#include "d2r/touch_cursor.h"

#include <string.h>

#define D2R_TOUCH_DIM_MAX ((int64_t)1 << 20)
#define D2R_TOUCH_ACCEL_MAX 4096

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static int cfg_valid(const d2r_touch_cursor_config *cfg)
{
    if (!cfg) return 0;
    if (cfg->touch_w < 1 || cfg->touch_h < 1 ||
        cfg->touch_w > D2R_TOUCH_DIM_MAX || cfg->touch_h > D2R_TOUCH_DIM_MAX)
        return 0;
    if (cfg->view_w < 1 || cfg->view_h < 1 ||
        cfg->view_w > D2R_TOUCH_DIM_MAX || cfg->view_h > D2R_TOUCH_DIM_MAX)
        return 0;
    if (cfg->fit != D2R_TOUCH_FIT_CONTAIN && cfg->fit != D2R_TOUCH_FIT_COVER)
        return 0;
    if (cfg->drag_threshold_px < 1 ||
        (int64_t)cfg->drag_threshold_px > D2R_TOUCH_DIM_MAX)
        return 0;
    if (cfg->lift_radius_px < 0 ||
        (int64_t)cfg->lift_radius_px > D2R_TOUCH_DIM_MAX)
        return 0;
    if (cfg->hysteresis_num < 0 || cfg->hysteresis_den < 1 ||
        (int64_t)cfg->hysteresis_num > D2R_TOUCH_DIM_MAX ||
        (int64_t)cfg->hysteresis_den > D2R_TOUCH_DIM_MAX)
        return 0;
    if (cfg->tap_max_ms < 0 || cfg->hold_ms < 0) return 0;
    if (cfg->accel_num < 1 || cfg->accel_den < 1 ||
        cfg->accel_num > D2R_TOUCH_ACCEL_MAX ||
        cfg->accel_den > D2R_TOUCH_ACCEL_MAX ||
        cfg->accel_num < cfg->accel_den)
        return 0;
    if (cfg->accel_threshold_px < 0) return 0;
    return 1;
}

/* Exact binary integer square root (no float, deterministic). */
static uint64_t u64_isqrt(uint64_t v)
{
    uint64_t res = 0;
    uint64_t bit = 1ull << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= res + bit) {
            v -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static int64_t sq_i64(int32_t a)
{
    return (int64_t)a * (int64_t)a;
}

static int64_t clamp_i64(int64_t v, int64_t lo, int64_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void emit(d2r_touch_cursor *st, const d2r_touch_cursor_config *cfg,
                 uint8_t type, int32_t x, int32_t y, int32_t dx, int32_t dy,
                 uint32_t ms)
{
    d2r_touch_event e;
    e.type = type;
    e.x = x;
    e.y = y;
    e.dx = dx;
    e.dy = dy;
    e.ms = ms;
    if (st->ev_len < D2R_TOUCH_EVENT_RING) {
        int tail = (st->ev_head + st->ev_len) % D2R_TOUCH_EVENT_RING;
        st->ev[tail] = e;
        st->ev_len++;
    } else {
        st->dropped_events++; /* newest dropped; poll drains the ring */
    }
    if (cfg->event_cb) cfg->event_cb(cfg->event_user, &e);
}

/* Invert (about the axis midpoint) and clamp into [0, dim - 1]. */
static int32_t input_axis(int32_t dim, int invert, int32_t c)
{
    if (c < 0) c = 0;
    if (c > dim - 1) c = dim - 1;
    return invert ? (dim - 1) - c : c;
}

/* Slop distance from the begin point, squared, in touch-space. */
static int64_t begin_dist2(const d2r_touch_cursor *st)
{
    return sq_i64(st->last_x - st->b_x) + sq_i64(st->last_y - st->b_y);
}

/* Hysteresis fraction of the drag threshold, clamped to it. */
static int64_t hysteresis_px(const d2r_touch_cursor_config *cfg)
{
    int64_t h = (int64_t)cfg->drag_threshold_px * cfg->hysteresis_num /
                cfg->hysteresis_den;
    return clamp_i64(h, 0, cfg->drag_threshold_px);
}

/* ------------------------------------------------------------------ */
/* Configuration / fit                                                 */
/* ------------------------------------------------------------------ */

d2r_touch_cursor_config d2r_touch_cursor_default_config(int32_t touch_w,
                                                        int32_t touch_h,
                                                        int32_t view_w,
                                                        int32_t view_h)
{
    d2r_touch_cursor_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.touch_w = touch_w;
    cfg.touch_h = touch_h;
    cfg.view_w = view_w;
    cfg.view_h = view_h;
    cfg.fit = D2R_TOUCH_FIT_CONTAIN;
    cfg.lift_radius_px = 24;
    cfg.drag_threshold_px = 16;
    cfg.hysteresis_num = 1;
    cfg.hysteresis_den = 2;
    cfg.tap_max_ms = 250;
    cfg.hold_ms = 500;
    cfg.accel_num = 2;
    cfg.accel_den = 1;
    cfg.accel_threshold_px = 24;
    return cfg;
}

int d2r_touch_cursor_fit(const d2r_touch_cursor_config *cfg,
                         d2r_touch_fit *out)
{
    int64_t tw, th, vw, vh, mw, mh, ox, oy;
    int width_limited;

    if (!out || !cfg_valid(cfg)) return 0;
    tw = cfg->touch_w;
    th = cfg->touch_h;
    vw = cfg->view_w;
    vh = cfg->view_h;
    if (cfg->fit == D2R_TOUCH_FIT_CONTAIN)
        width_limited = tw * vh <= th * vw;
    else
        width_limited = tw * vh >= th * vw;
    if (width_limited) {
        mw = tw;
        mh = vh * tw / vw;
        if (mh < 1) mh = 1;
        ox = 0;
        oy = (th - mh) / 2; /* contain: >= 0 bars, cover: <= 0 crop */
    } else {
        mh = th;
        mw = vw * th / vh;
        if (mw < 1) mw = 1;
        oy = 0;
        ox = (tw - mw) / 2;
    }
    if (mw > D2R_TOUCH_DIM_MAX || mh > D2R_TOUCH_DIM_MAX) return 0;
    out->off_x = (int32_t)(ox + cfg->pan_x);
    out->off_y = (int32_t)(oy + cfg->pan_y);
    out->map_w = (int32_t)mw;
    out->map_h = (int32_t)mh;
    return 1;
}

/* Touch point -> absolute game pixel (viewport-clamped). */
static void touch_to_game(const d2r_touch_cursor_config *cfg,
                          const d2r_touch_fit *f, int32_t tx, int32_t ty,
                          int32_t *gx, int32_t *gy)
{
    int64_t x = ((int64_t)tx - f->off_x) * cfg->view_w / f->map_w;
    int64_t y = ((int64_t)ty - f->off_y) * cfg->view_h / f->map_h;
    *gx = (int32_t)clamp_i64(x, 0, cfg->view_w - 1);
    *gy = (int32_t)clamp_i64(y, 0, cfg->view_h - 1);
}

/* ------------------------------------------------------------------ */
/* State lifecycle                                                     */
/* ------------------------------------------------------------------ */

void d2r_touch_cursor_init(d2r_touch_cursor *st)
{
    if (!st) return;
    memset(st, 0, sizeof *st); /* mode 0 = D2R_TOUCH_MODE_DIRECT */
}

void d2r_touch_cursor_reset(d2r_touch_cursor *st)
{
    int32_t mode;

    if (!st) return;
    mode = st->mode;
    memset(st, 0, sizeof *st);
    st->mode = mode; /* a host preference, not contact state */
}

int d2r_touch_cursor_set_mode(d2r_touch_cursor *st,
                              const d2r_touch_cursor_config *cfg,
                              int32_t mode)
{
    if (!st || !cfg_valid(cfg)) return 0;
    if (mode != D2R_TOUCH_MODE_DIRECT && mode != D2R_TOUCH_MODE_VIRTUAL)
        return 0;
    if (mode == st->mode) return 1;
    if (st->phase == D2R_TOUCH_PHASE_DRAG) {
        /* Defined cut: end the drag in the old mode; the contact stays
         * active and re-classifies from the current touch position. */
        emit(st, cfg, D2R_TOUCH_EVENT_DRAG_END, st->cursor_x, st->cursor_y,
             st->cursor_x - st->drag_cx, st->cursor_y - st->drag_cy, 0);
        st->phase = D2R_TOUCH_PHASE_ACTIVE;
    }
    /* Re-anchor: drag/tap/lift slop is measured from the begin point. */
    st->b_x = st->last_x;
    st->b_y = st->last_y;
    st->mode = mode;
    return 1;
}

int d2r_touch_cursor_place(d2r_touch_cursor *st,
                           const d2r_touch_cursor_config *cfg,
                           int32_t x, int32_t y)
{
    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase != D2R_TOUCH_PHASE_IDLE) return 0;
    st->cursor_x = (int32_t)clamp_i64(x, 0, cfg->view_w - 1);
    st->cursor_y = (int32_t)clamp_i64(y, 0, cfg->view_h - 1);
    return 1;
}

int d2r_touch_cursor_position(const d2r_touch_cursor *st,
                              int32_t *x, int32_t *y)
{
    if (!st) return 0;
    if (x) *x = st->cursor_x;
    if (y) *y = st->cursor_y;
    return 1;
}

int d2r_touch_cursor_phase(const d2r_touch_cursor *st)
{
    return st ? st->phase : D2R_TOUCH_PHASE_IDLE;
}

/* ------------------------------------------------------------------ */
/* Feed API                                                            */
/* ------------------------------------------------------------------ */

int d2r_touch_begin(d2r_touch_cursor *st,
                    const d2r_touch_cursor_config *cfg,
                    int32_t x, int32_t y, uint32_t ms)
{
    d2r_touch_fit f;
    int32_t nx, ny;

    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase != D2R_TOUCH_PHASE_IDLE) return 1; /* duplicate down */
    if (!d2r_touch_cursor_fit(cfg, &f)) return 0;
    nx = input_axis(cfg->touch_w, cfg->invert_x, x);
    ny = input_axis(cfg->touch_h, cfg->invert_y, y);
    st->phase = D2R_TOUCH_PHASE_ACTIVE;
    st->b_x = nx;
    st->b_y = ny;
    st->last_x = nx;
    st->last_y = ny;
    st->b_ms = ms;
    st->hold_start_ms = ms;
    st->hold_fired = 0;
    st->contacts++;
    if (st->mode == D2R_TOUCH_MODE_DIRECT) {
        /* Direct touch: the cursor jumps to the finger. */
        int32_t gx, gy;
        touch_to_game(cfg, &f, nx, ny, &gx, &gy);
        st->cursor_x = gx;
        st->cursor_y = gy;
        emit(st, cfg, D2R_TOUCH_EVENT_CURSOR, gx, gy, 0, 0, ms);
    }
    return 1;
}

int d2r_touch_move(d2r_touch_cursor *st,
                   const d2r_touch_cursor_config *cfg,
                   int32_t x, int32_t y, uint32_t ms)
{
    d2r_touch_fit f;
    int32_t nx, ny;
    int64_t dist2, thr2, hyst;
    int64_t ncx, ncy;
    int moved_cursor, became_drag;

    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase == D2R_TOUCH_PHASE_IDLE) return 1; /* orphan motion */
    if (!d2r_touch_cursor_fit(cfg, &f)) return 0;
    nx = input_axis(cfg->touch_w, cfg->invert_x, x);
    ny = input_axis(cfg->touch_h, cfg->invert_y, y);
    dist2 = sq_i64(nx - st->b_x) + sq_i64(ny - st->b_y);
    thr2 = sq_i64(cfg->drag_threshold_px);
    hyst = hysteresis_px(cfg);

    /* HOLD bookkeeping, evaluated against the pre-move state. */
    if (st->phase == D2R_TOUCH_PHASE_ACTIVE && !st->hold_fired) {
        if (dist2 <= hyst * hyst) {
            /* At-rest jitter: restart the hold timer. */
            st->hold_start_ms = ms;
        }
        /* Moves in the band (hyst, thr] neither restart nor cancel the
         * timer; a threshold crossing becomes a drag below, which ends
         * hold eligibility for the contact. */
        if (dist2 <= thr2 &&
            (uint32_t)(ms - st->hold_start_ms) >= (uint32_t)cfg->hold_ms) {
            emit(st, cfg, D2R_TOUCH_EVENT_HOLD, st->cursor_x, st->cursor_y,
                 0, 0, ms - st->hold_start_ms);
            st->hold_fired = 1;
        }
    }

    /* Cursor movement. */
    ncx = st->cursor_x;
    ncy = st->cursor_y;
    moved_cursor = 0;
    if (st->mode == D2R_TOUCH_MODE_DIRECT) {
        int32_t gx, gy;
        touch_to_game(cfg, &f, nx, ny, &gx, &gy);
        ncx = gx;
        ncy = gy;
    } else if (nx != st->last_x || ny != st->last_y) {
        int32_t ddx = nx - st->last_x;
        int32_t ddy = ny - st->last_y;
        int64_t d = u64_isqrt((uint64_t)(sq_i64(ddx) + sq_i64(ddy)));
        int64_t m = d;
        if (d > cfg->accel_threshold_px)
            m = d * cfg->accel_num / cfg->accel_den;
        ncx = st->cursor_x + (((int64_t)ddx * m / d) * cfg->view_w / f.map_w);
        ncy = st->cursor_y + (((int64_t)ddy * m / d) * cfg->view_h / f.map_h);
        ncx = clamp_i64(ncx, 0, cfg->view_w - 1);
        ncy = clamp_i64(ncy, 0, cfg->view_h - 1);
    }
    moved_cursor = ncx != st->cursor_x || ncy != st->cursor_y;
    st->cursor_x = (int32_t)ncx;
    st->cursor_y = (int32_t)ncy;

    /* Drag transition: distance from the begin point, >= threshold. */
    became_drag = 0;
    if (st->phase == D2R_TOUCH_PHASE_ACTIVE && dist2 >= thr2) {
        st->phase = D2R_TOUCH_PHASE_DRAG;
        st->drag_cx = st->cursor_x;
        st->drag_cy = st->cursor_y;
        emit(st, cfg, D2R_TOUCH_EVENT_DRAG_BEGIN, st->cursor_x, st->cursor_y,
             0, 0, ms);
        became_drag = 1;
    }
    if (st->phase == D2R_TOUCH_PHASE_DRAG) {
        emit(st, cfg, D2R_TOUCH_EVENT_DRAGGING, st->cursor_x, st->cursor_y,
             st->cursor_x - st->drag_cx, st->cursor_y - st->drag_cy, ms);
    } else if (moved_cursor && !became_drag) {
        emit(st, cfg, D2R_TOUCH_EVENT_CURSOR, st->cursor_x, st->cursor_y,
             0, 0, ms);
    }
    st->last_x = nx;
    st->last_y = ny;
    return 1;
}

int d2r_touch_end(d2r_touch_cursor *st,
                  const d2r_touch_cursor_config *cfg, uint32_t ms)
{
    uint32_t dur;
    int64_t dist2, thr2;

    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase == D2R_TOUCH_PHASE_IDLE) return 1; /* duplicate up */
    dur = ms - st->b_ms;
    dist2 = begin_dist2(st);
    thr2 = sq_i64(cfg->drag_threshold_px);
    if (st->phase == D2R_TOUCH_PHASE_DRAG) {
        emit(st, cfg, D2R_TOUCH_EVENT_DRAG_END, st->cursor_x, st->cursor_y,
             st->cursor_x - st->drag_cx, st->cursor_y - st->drag_cy, ms);
    } else if (dist2 <= thr2 && dur <= (uint32_t)cfg->tap_max_ms) {
        emit(st, cfg, D2R_TOUCH_EVENT_TAP, st->cursor_x, st->cursor_y,
             0, 0, dur);
    } else if (dist2 <= sq_i64(cfg->lift_radius_px)) {
        emit(st, cfg, D2R_TOUCH_EVENT_LIFT, st->cursor_x, st->cursor_y,
             0, 0, dur);
    } else {
        emit(st, cfg, D2R_TOUCH_EVENT_RELEASE, st->cursor_x, st->cursor_y,
             0, 0, dur);
    }
    st->phase = D2R_TOUCH_PHASE_IDLE;
    return 1;
}

int d2r_touch_cancel(d2r_touch_cursor *st,
                     const d2r_touch_cursor_config *cfg)
{
    int32_t dx = 0, dy = 0;

    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase == D2R_TOUCH_PHASE_IDLE) return 1;
    if (st->phase == D2R_TOUCH_PHASE_DRAG) {
        dx = st->cursor_x - st->drag_cx;
        dy = st->cursor_y - st->drag_cy;
    }
    emit(st, cfg, D2R_TOUCH_EVENT_CANCEL, st->cursor_x, st->cursor_y,
         dx, dy, 0);
    st->phase = D2R_TOUCH_PHASE_IDLE;
    return 1;
}

int d2r_touch_cursor_tick(d2r_touch_cursor *st,
                          const d2r_touch_cursor_config *cfg, uint32_t ms)
{
    if (!st || !cfg_valid(cfg)) return 0;
    if (st->phase != D2R_TOUCH_PHASE_ACTIVE || st->hold_fired) return 1;
    if (begin_dist2(st) <= sq_i64(cfg->drag_threshold_px) &&
        (uint32_t)(ms - st->hold_start_ms) >= (uint32_t)cfg->hold_ms) {
        emit(st, cfg, D2R_TOUCH_EVENT_HOLD, st->cursor_x, st->cursor_y,
             0, 0, ms - st->hold_start_ms);
        st->hold_fired = 1;
    }
    return 1;
}

int d2r_touch_cursor_poll(d2r_touch_cursor *st, d2r_touch_event *out)
{
    if (!st || !out) return 0;
    if (st->ev_len == 0) return 0;
    *out = st->ev[st->ev_head];
    st->ev_head = (st->ev_head + 1) % D2R_TOUCH_EVENT_RING;
    st->ev_len--;
    return 1;
}
