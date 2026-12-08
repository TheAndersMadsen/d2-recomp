/* touch_cursor_test — exhaustive-ish checks for the touch → cursor
 * mapping module (see d2r/touch_cursor.h).
 *
 * Covers: contain/cover fit math at odd aspect ratios (corners, bars,
 * pans, degenerate equality, rejection), gesture classification edges
 * (threshold exactly hit, tap window boundary, lift radius inclusive,
 * hold restart/band/cancel semantics, hold fires once), virtual-cursor
 * acceleration exactness + monotonicity + edge clamping, mode switching
 * mid-drag, ring overflow, host/cancel paths, determinism (same script
 * through two state pairs per mode, and callback vs polling capture),
 * and a w41-shaped scenario (drag-pan, hover, tap onto a stated game
 * coordinate). Synthetic only; no game data, no clock reads.
 */
#include "d2r/touch_cursor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                        \
    do {                                                                   \
        g_checks++;                                                        \
        if (!(cond)) {                                                     \
            g_failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                  \
    } while (0)

/* Poll one event and check its full shape. */
static void ck_event(d2r_touch_cursor *st, int line, uint8_t type,
                     int32_t x, int32_t y, int32_t dx, int32_t dy,
                     uint32_t ms)
{
    d2r_touch_event e;
    g_checks++;
    if (!d2r_touch_cursor_poll(st, &e)) {
        g_failures++;
        printf("FAIL %s:%d: expected event, ring empty\n", __FILE__, line);
        return;
    }
    if (e.type != type || e.x != x || e.y != y || e.dx != dx || e.dy != dy ||
        e.ms != ms) {
        g_failures++;
        printf("FAIL %s:%d: got type=%u pos=(%d,%d) d=(%d,%d) ms=%u, "
               "want type=%u pos=(%d,%d) d=(%d,%d) ms=%u\n",
               __FILE__, line, e.type, e.x, e.y, e.dx, e.dy, e.ms, type, x, y,
               dx, dy, ms);
    }
}

static void ck_empty(d2r_touch_cursor *st, int line)
{
    d2r_touch_event e;
    g_checks++;
    if (d2r_touch_cursor_poll(st, &e)) {
        g_failures++;
        printf("FAIL %s:%d: unexpected event type=%u\n", __FILE__, line,
               e.type);
    }
}

static int32_t cursor_x(const d2r_touch_cursor *st)
{
    int32_t x = -1, y = -1;
    CHECK(d2r_touch_cursor_position(st, &x, &y));
    return x;
}

static int32_t cursor_y(const d2r_touch_cursor *st)
{
    int32_t x = -1, y = -1;
    CHECK(d2r_touch_cursor_position(st, &x, &y));
    return y;
}

/* Fresh state in the given mode (factory init + mode switch). */
static void fresh(d2r_touch_cursor *st, const d2r_touch_cursor_config *cfg,
                  int32_t mode)
{
    d2r_touch_cursor_init(st);
    CHECK(d2r_touch_cursor_set_mode(st, cfg, mode));
}

/* ------------------------------------------------------------------ */
/* Fit transforms                                                      */
/* ------------------------------------------------------------------ */

static void test_fit_contain_odd(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(1000, 500,
                                                                  640, 480);
    d2r_touch_cursor st;
    d2r_touch_fit f;

    /* 1000x500 surface, 640x480 view: height-limited contain. */
    CHECK(d2r_touch_cursor_fit(&cfg, &f));
    CHECK(f.map_w == 666 && f.map_h == 500);
    CHECK(f.off_x == 167 && f.off_y == 0);

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    /* Exact corners of the mapped rect. */
    CHECK(d2r_touch_begin(&st, &cfg, 167, 0, 0));
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 0);
    CHECK(d2r_touch_end(&st, &cfg, 1));
    CHECK(d2r_touch_begin(&st, &cfg, 167 + 665, 499, 10));
    CHECK(cursor_x(&st) == 639 && cursor_y(&st) == 479);
    CHECK(d2r_touch_end(&st, &cfg, 11));
    /* Letterbox bars clamp to the nearest edge. */
    CHECK(d2r_touch_begin(&st, &cfg, 0, 250, 20));   /* left bar  */
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 240);
    CHECK(d2r_touch_end(&st, &cfg, 21));
    CHECK(d2r_touch_begin(&st, &cfg, 999, 250, 30)); /* right bar */
    CHECK(cursor_x(&st) == 639);
    CHECK(d2r_touch_end(&st, &cfg, 31));
    CHECK(d2r_touch_begin(&st, &cfg, 400, 0, 40));   /* top bar   */
    CHECK(cursor_y(&st) == 0);
    CHECK(d2r_touch_end(&st, &cfg, 41));
    CHECK(d2r_touch_begin(&st, &cfg, 400, 499, 50)); /* bottom    */
    CHECK(cursor_y(&st) == 479);
    CHECK(d2r_touch_end(&st, &cfg, 51));

    /* Rotated: 500x1000 surface, 640x480 view: width-limited. */
    cfg = d2r_touch_cursor_default_config(500, 1000, 640, 480);
    CHECK(d2r_touch_cursor_fit(&cfg, &f));
    CHECK(f.map_w == 500 && f.map_h == 375);
    CHECK(f.off_x == 0 && f.off_y == 312);
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 0, 312, 60));
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 0);
    CHECK(d2r_touch_end(&st, &cfg, 61));
    CHECK(d2r_touch_begin(&st, &cfg, 499, 312 + 374, 70));
    CHECK(cursor_x(&st) == 638 && cursor_y(&st) == 478);
    CHECK(d2r_touch_end(&st, &cfg, 71));
    CHECK(d2r_touch_begin(&st, &cfg, 250, 0, 80)); /* top bar */
    CHECK(cursor_y(&st) == 0);
    CHECK(d2r_touch_end(&st, &cfg, 81));
}

static void test_fit_cover(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(800, 400,
                                                                  640, 480);
    d2r_touch_cursor st;
    d2r_touch_fit f;

    cfg.fit = D2R_TOUCH_FIT_COVER;
    /* Width-limited cover: 800x600 mapped rect, 100px cropped top and
     * bottom. */
    CHECK(d2r_touch_cursor_fit(&cfg, &f));
    CHECK(f.map_w == 800 && f.map_h == 600);
    CHECK(f.off_x == 0 && f.off_y == -100);
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 400, 200, 0)); /* surface center */
    CHECK(cursor_x(&st) == 320 && cursor_y(&st) == 240); /* view center */
    CHECK(d2r_touch_end(&st, &cfg, 5));
    CHECK(d2r_touch_begin(&st, &cfg, 400, 399, 10)); /* bottom edge */
    CHECK(cursor_x(&st) == 320 && cursor_y(&st) == 399);
    CHECK(d2r_touch_end(&st, &cfg, 15));

    /* Pan shifts the window over the mapped rect. */
    cfg.pan_y = 50;
    CHECK(d2r_touch_cursor_fit(&cfg, &f));
    CHECK(f.off_y == -50);
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 400, 200, 20));
    CHECK(cursor_y(&st) == 200);

    /* Degenerate equality: cover == contain at matching aspects. */
    cfg = d2r_touch_cursor_default_config(800, 600, 640, 480);
    {
        d2r_touch_fit fc, fk;
        d2r_touch_cursor_config ck = cfg;
        ck.fit = D2R_TOUCH_FIT_COVER;
        CHECK(d2r_touch_cursor_fit(&cfg, &fc));
        CHECK(d2r_touch_cursor_fit(&ck, &fk));
        CHECK(fc.off_x == fk.off_x && fc.off_y == fk.off_y);
        CHECK(fc.map_w == fk.map_w && fc.map_h == fk.map_h);
    }
}

static void test_fit_reject(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;
    d2r_touch_fit f;

    CHECK(!d2r_touch_cursor_fit(NULL, &f));
    CHECK(!d2r_touch_cursor_fit(&cfg, NULL));
    cfg.touch_w = 0;
    CHECK(!d2r_touch_cursor_fit(&cfg, &f));
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.view_h = -1;
    CHECK(!d2r_touch_cursor_fit(&cfg, &f));
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.fit = 7;
    CHECK(!d2r_touch_cursor_fit(&cfg, &f));
    /* Extreme cover whose mapped rect would overflow the 2^20 cap. */
    cfg = d2r_touch_cursor_default_config(1, 1 << 20, 1 << 20, 1);
    cfg.fit = D2R_TOUCH_FIT_COVER;
    CHECK(!d2r_touch_cursor_fit(&cfg, &f));

    /* Invalid configs reject every feed call. */
    d2r_touch_cursor_init(&st);
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.drag_threshold_px = 0;
    CHECK(!d2r_touch_begin(&st, &cfg, 0, 0, 0));
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.accel_num = 1;
    cfg.accel_den = 2; /* gain < 1 rejected */
    CHECK(!d2r_touch_move(&st, &cfg, 0, 0, 0));
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.hold_ms = -1;
    CHECK(!d2r_touch_cursor_tick(&st, &cfg, 0));
    CHECK(!d2r_touch_begin(&st, NULL, 0, 0, 0));
    CHECK(!d2r_touch_cursor_place(&st, NULL, 0, 0));
    CHECK(!d2r_touch_cursor_poll(NULL, NULL));
}

/* ------------------------------------------------------------------ */
/* Input edges: inversion, clamping, duplicate begin, idle no-ops      */
/* ------------------------------------------------------------------ */

static void test_input_edges(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    cfg.invert_x = 1;
    CHECK(d2r_touch_begin(&st, &cfg, 0, 100, 0));
    CHECK(cursor_x(&st) == 639 && cursor_y(&st) == 100);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 639, 100, 0, 0, 0);
    CHECK(d2r_touch_end(&st, &cfg, 1));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 639, 100, 0, 0, 1);

    cfg.invert_y = 1;
    CHECK(d2r_touch_begin(&st, &cfg, 5, 5, 10));
    CHECK(cursor_x(&st) == 634 && cursor_y(&st) == 474);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 634, 474, 0, 0, 10);
    CHECK(d2r_touch_end(&st, &cfg, 20));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 634, 474, 0, 0, 10);

    cfg.invert_x = 0;
    cfg.invert_y = 0;
    /* Out-of-range input clamps into the surface. */
    CHECK(d2r_touch_begin(&st, &cfg, -50, 10000, 20));
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 479);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 0, 479, 0, 0, 20);
    CHECK(d2r_touch_end(&st, &cfg, 30));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 0, 479, 0, 0, 10);
    CHECK(st.contacts == 3);

    /* Duplicate begin is an accepted no-op. */
    CHECK(d2r_touch_begin(&st, &cfg, 300, 300, 40));
    CHECK(st.contacts == 4);
    CHECK(cursor_x(&st) == 300 && cursor_y(&st) == 300);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 300, 300, 0, 0, 40);
    CHECK(d2r_touch_begin(&st, &cfg, 310, 310, 50));
    CHECK(st.contacts == 4);
    CHECK(cursor_x(&st) == 300 && cursor_y(&st) == 300);
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_end(&st, &cfg, 60));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 300, 300, 0, 0, 20);

    /* Motion/end/cancel/tick while idle are accepted no-ops. */
    d2r_touch_cursor_init(&st);
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_IDLE);
    CHECK(d2r_touch_move(&st, &cfg, 10, 10, 70));
    CHECK(d2r_touch_end(&st, &cfg, 80));
    CHECK(d2r_touch_cancel(&st, &cfg));
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 90));
    ck_empty(&st, __LINE__);
    CHECK(st.contacts == 0);
}

/* ------------------------------------------------------------------ */
/* Drag classification                                                 */
/* ------------------------------------------------------------------ */

static void test_drag_threshold_exact(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 108, 100, 10)); /* dist 8 < 16 */
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_ACTIVE);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 108, 100, 0, 0, 10);
    /* Exactly on the threshold: drag begins (>= is inclusive). */
    CHECK(d2r_touch_move(&st, &cfg, 116, 100, 20)); /* dist 16 == thr */
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_DRAG);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 116, 100, 0, 0, 20);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 116, 100, 0, 0, 20);
    CHECK(d2r_touch_move(&st, &cfg, 116, 140, 30));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 116, 140, 0, 40, 30);
    CHECK(d2r_touch_end(&st, &cfg, 40));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 116, 140, 0, 40, 40);
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_IDLE);
}

static void test_tap_lift_release(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    /* Tap: short + low movement. */
    CHECK(d2r_touch_begin(&st, &cfg, 200, 200, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 200, 200, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 202, 201, 50));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 202, 201, 0, 0, 50);
    CHECK(d2r_touch_end(&st, &cfg, 100));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 202, 201, 0, 0, 100);
    /* Long-press release in place: LIFT. */
    CHECK(d2r_touch_begin(&st, &cfg, 200, 200, 1000));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 200, 200, 0, 0, 1000);
    CHECK(d2r_touch_move(&st, &cfg, 202, 201, 1050));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 202, 201, 0, 0, 1050);
    CHECK(d2r_touch_end(&st, &cfg, 1500));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_LIFT, 202, 201, 0, 0, 500);
    /* Tap window boundary: exactly tap_max_ms is a TAP, one more is not */
    CHECK(d2r_touch_begin(&st, &cfg, 300, 300, 2000));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 300, 300, 0, 0, 2000);
    CHECK(d2r_touch_end(&st, &cfg, 2250));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 300, 300, 0, 0, 250);
    CHECK(d2r_touch_begin(&st, &cfg, 300, 300, 3000));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 300, 300, 0, 0, 3000);
    CHECK(d2r_touch_end(&st, &cfg, 3251));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_LIFT, 300, 300, 0, 0, 251);

    /* Lift radius boundary is inclusive (threshold raised above it so
     * the contact never drags; duration beyond the tap window so the
     * radius, not the tap window, decides). */
    cfg.drag_threshold_px = 30;
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 0, 0, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 0, 0, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 24, 0, 10)); /* dist 24 == lift */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 24, 0, 0, 0, 10);
    CHECK(d2r_touch_end(&st, &cfg, 300));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_LIFT, 24, 0, 0, 0, 300);

    /* RELEASE: beyond lift radius, below drag threshold, outside the
     * tap window (needs lift < threshold). */
    cfg = d2r_touch_cursor_default_config(640, 480, 640, 480);
    cfg.lift_radius_px = 10;
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 0, 0, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 0, 0, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 15, 0, 10)); /* 10 < 15 < 16 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 15, 0, 0, 0, 10);
    CHECK(d2r_touch_end(&st, &cfg, 400));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_RELEASE, 15, 0, 0, 0, 400);
}

/* ------------------------------------------------------------------ */
/* HOLD                                                                */
/* ------------------------------------------------------------------ */

static void test_hold(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    /* Still finger: fires once via tick. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 499));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 500));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_HOLD, 100, 100, 0, 0, 500);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 1000));
    ck_empty(&st, __LINE__); /* fires once per contact */
    CHECK(d2r_touch_end(&st, &cfg, 1100));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_LIFT, 100, 100, 0, 0, 1100);

    /* Jitter within the hysteresis (8px) restarts the hold timer. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 105, 100, 100)); /* dist 5 <= 8 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 105, 100, 0, 0, 100);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 599)); /* 599-100 < 500 */
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 600));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_HOLD, 105, 100, 0, 0, 500);
    CHECK(d2r_touch_end(&st, &cfg, 610));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_LIFT, 105, 100, 0, 0, 610);

    /* Movement in the (hyst, thr] band does NOT restart the timer. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 112, 100, 100)); /* dist 12 in band */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 112, 100, 0, 0, 100);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 499));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 500)); /* counted from begin */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_HOLD, 112, 100, 0, 0, 500);

    /* Crossing the threshold becomes a drag: no HOLD ever. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 120, 100, 100)); /* dist 20 >= 16 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 120, 100, 0, 0, 100);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 120, 100, 0, 0, 100);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 5000));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_end(&st, &cfg, 5001));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 120, 100, 0, 0, 5001);

    /* HOLD then drag on the same contact: no double HOLD. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 500));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_HOLD, 100, 100, 0, 0, 500);
    CHECK(d2r_touch_move(&st, &cfg, 200, 100, 600));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 200, 100, 0, 0, 600);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 200, 100, 0, 0, 600);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 60000));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_end(&st, &cfg, 60001));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 200, 100, 0, 0, 60001);
}

/* ------------------------------------------------------------------ */
/* Virtual cursor: acceleration, clamping, tap position                */
/* ------------------------------------------------------------------ */

static void test_virtual_accel(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(2048, 2048,
                                                                  2048, 2048);
    d2r_touch_cursor st;
    int32_t dx;
    int32_t prev_disp;
    int32_t dy;

    cfg.accel_threshold_px = 24;

    /* Begin does not move the cursor. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 1024, 1024));
    CHECK(d2r_touch_begin(&st, &cfg, 500, 500, 0));
    CHECK(cursor_x(&st) == 1024 && cursor_y(&st) == 1024);
    ck_empty(&st, __LINE__);
    /* Sub-threshold slow move: 1:1. */
    CHECK(d2r_touch_move(&st, &cfg, 510, 500, 10));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 1034, 1024, 0, 0, 10);
    /* Fast move (d = 31 > 24): doubled. */
    CHECK(d2r_touch_move(&st, &cfg, 541, 500, 20));
    CHECK(cursor_x(&st) == 1096);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 1096, 1024, 0, 0, 20);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 1096, 1024, 0, 0, 20);
    CHECK(d2r_touch_end(&st, &cfg, 30));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 1096, 1024, 0, 0, 30);

    /* Acceleration exactness + monotonicity over a 1-axis sweep. */
    prev_disp = -1;
    for (dx = 0; dx <= 300; dx++) {
        int32_t disp;
        fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
        CHECK(d2r_touch_cursor_place(&st, &cfg, 1024, 1024));
        CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
        CHECK(d2r_touch_move(&st, &cfg, 100 + dx, 100, 1));
        disp = cursor_x(&st) - 1024;
        CHECK(disp >= prev_disp); /* monotone nondecreasing */
        if (dx <= 24)
            CHECK(disp == dx); /* 1:1 below the accel threshold */
        else
            CHECK(disp == 2 * dx); /* exact 2x gain above it */
        prev_disp = disp;
    }

    /* Two-axis: displacement magnitude is monotone in |delta|. */
    prev_disp = -1;
    for (dy = 0; dy <= 300; dy += 10) {
        int64_t sx, sy, mag2;
        fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
        CHECK(d2r_touch_cursor_place(&st, &cfg, 1024, 1024));
        CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
        CHECK(d2r_touch_move(&st, &cfg, 300, 100 + dy, 1));
        sx = (int64_t)cursor_x(&st) - 1024;
        sy = (int64_t)cursor_y(&st) - 1024;
        mag2 = sx * sx + sy * sy;
        CHECK(mag2 >= prev_disp);
        prev_disp = (int32_t)mag2;
    }

    /* Edge clamping: bottom-left and top-right corners stick. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 0, 0));
    CHECK(d2r_touch_begin(&st, &cfg, 500, 500, 0));
    CHECK(d2r_touch_move(&st, &cfg, 300, 300, 1)); /* fast, negative */
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 0);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 0, 0, 0, 0, 1);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 0, 0, 0, 0, 1);
    CHECK(d2r_touch_move(&st, &cfg, 100, 100, 2));
    CHECK(cursor_x(&st) == 0 && cursor_y(&st) == 0);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 0, 0, 0, 0, 2);
    CHECK(d2r_touch_end(&st, &cfg, 3));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 0, 0, 0, 0, 3);

    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 2047, 2047));
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    CHECK(d2r_touch_move(&st, &cfg, 300, 300, 1));
    CHECK(cursor_x(&st) == 2047 && cursor_y(&st) == 2047);

    /* TAP reports the cursor position, not the touch position. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 777, 444));
    CHECK(d2r_touch_begin(&st, &cfg, 50, 50, 0));
    CHECK(d2r_touch_end(&st, &cfg, 50));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 777, 444, 0, 0, 50);

    /* place() clamps and refuses mid-contact (virtual: begin must not
     * move the parked cursor). */
    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 99999, -5));
    CHECK(cursor_x(&st) == 2047 && cursor_y(&st) == 0);
    CHECK(d2r_touch_begin(&st, &cfg, 10, 10, 0));
    CHECK(!d2r_touch_cursor_place(&st, &cfg, 1, 1));
    CHECK(cursor_x(&st) == 2047);
}

/* ------------------------------------------------------------------ */
/* Mode switching (mid-drag behavior is defined)                       */
/* ------------------------------------------------------------------ */

static void test_mode_switch(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(2048, 2048,
                                                                  2048, 2048);
    d2r_touch_cursor st;

    cfg.accel_num = 1; /* 1:1 so displacements are hand-checkable */
    cfg.accel_den = 1;

    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 1000, 1000));
    CHECK(d2r_touch_begin(&st, &cfg, 500, 500, 0));
    CHECK(d2r_touch_move(&st, &cfg, 520, 500, 10)); /* dist 20 >= 16 */
    CHECK(cursor_x(&st) == 1020);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 1020, 1000, 0, 0, 10);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 1020, 1000, 0, 0, 10);
    CHECK(d2r_touch_move(&st, &cfg, 560, 500, 20)); /* +40, 1:1 */
    CHECK(cursor_x(&st) == 1060);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 1060, 1000, 40, 0, 20);

    /* Mid-drag switch: DRAG_END in the old mode, contact stays active */
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, D2R_TOUCH_MODE_DIRECT));
    CHECK(st.mode == D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_ACTIVE);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 1060, 1000, 40, 0, 0);
    ck_empty(&st, __LINE__);
    /* Direct mode: cursor snaps to the finger; classification restarts
     * from the re-anchored begin point. */
    CHECK(d2r_touch_move(&st, &cfg, 560, 540, 30)); /* dist 40 >= 16 */
    CHECK(cursor_x(&st) == 560 && cursor_y(&st) == 540);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 560, 540, 0, 0, 30);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 560, 540, 0, 0, 30);
    CHECK(d2r_touch_end(&st, &cfg, 40));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 560, 540, 0, 0, 40);

    /* Idle switch: silent. Same-mode switch: silent no-op. Bad: 0. */
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL));
    ck_empty(&st, __LINE__);
    CHECK(!d2r_touch_cursor_set_mode(&st, &cfg, 5));
    CHECK(!d2r_touch_cursor_set_mode(NULL, &cfg, D2R_TOUCH_MODE_DIRECT));

    /* Mid-ACTIVE (pre-drag) switch: no events, fresh slop anchor. */
    CHECK(d2r_touch_begin(&st, &cfg, 500, 500, 100)); /* virtual: silent */
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, D2R_TOUCH_MODE_DIRECT));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_ACTIVE);
    CHECK(d2r_touch_move(&st, &cfg, 505, 500, 110)); /* dist 5, fresh */
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_ACTIVE);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 505, 500, 0, 0, 110);
    CHECK(d2r_touch_end(&st, &cfg, 120));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 505, 500, 0, 0, 20);
}

/* ------------------------------------------------------------------ */
/* Cancel + reset                                                      */
/* ------------------------------------------------------------------ */

static void test_cancel_reset(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 0));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_move(&st, &cfg, 140, 100, 10));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 140, 100, 0, 0, 10);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 140, 100, 0, 0, 10);
    CHECK(d2r_touch_cancel(&st, &cfg));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CANCEL, 140, 100, 0, 0, 0);
    CHECK(d2r_touch_cursor_phase(&st) == D2R_TOUCH_PHASE_IDLE);
    CHECK(d2r_touch_end(&st, &cfg, 20)); /* late up: silent */
    ck_empty(&st, __LINE__);

    /* Cancel during ACTIVE: no hold afterwards. */
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 100));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 100, 100, 0, 0, 100);
    CHECK(d2r_touch_cancel(&st, &cfg));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CANCEL, 100, 100, 0, 0, 0);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 100000));
    ck_empty(&st, __LINE__);

    /* Reset keeps the mode and zeroes everything else. */
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL));
    CHECK(st.contacts == 2 && st.dropped_events == 0);
    d2r_touch_cursor_reset(&st);
    CHECK(st.mode == D2R_TOUCH_MODE_VIRTUAL);
    CHECK(st.phase == D2R_TOUCH_PHASE_IDLE);
    CHECK(st.cursor_x == 0 && st.cursor_y == 0);
    CHECK(st.contacts == 0 && st.ev_len == 0);
    /* Init is the full factory reset (mode back to DIRECT). */
    d2r_touch_cursor_init(&st);
    CHECK(st.mode == D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_cursor_phase(NULL) == D2R_TOUCH_PHASE_IDLE);
}

/* ------------------------------------------------------------------ */
/* Ring overflow                                                       */
/* ------------------------------------------------------------------ */

static void test_ring_overflow(void)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;
    int i;

    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    /* 10 tap contacts = 20 events into an 8-slot ring nobody drains. */
    for (i = 0; i < 10; i++) {
        CHECK(d2r_touch_begin(&st, &cfg, i, i, (uint32_t)(i * 100)));
        CHECK(d2r_touch_end(&st, &cfg, (uint32_t)(i * 100 + 10)));
    }
    CHECK(st.dropped_events == 12);
    for (i = 0; i < 4; i++) {
        ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, i, i, 0, 0,
                 (uint32_t)(i * 100));
        ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, i, i, 0, 0, 10);
    }
    ck_empty(&st, __LINE__);
    CHECK(st.dropped_events == 12); /* sticky count */
}

/* ------------------------------------------------------------------ */
/* Determinism                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
    d2r_touch_event *ev;
    int n;
    int cap;
} evlog;

static void log_cb(void *user, const d2r_touch_event *e)
{
    evlog *log = (evlog *)user;
    if (log->n == log->cap) {
        int ncap = log->cap ? log->cap * 2 : 256;
        d2r_touch_event *nev =
            (d2r_touch_event *)realloc(log->ev, (size_t)ncap * sizeof *nev);
        if (!nev) abort();
        log->ev = nev;
        log->cap = ncap;
    }
    log->ev[log->n++] = *e;
}

static uint32_t rng_state;

static uint32_t xr(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

typedef struct {
    int32_t cursor_x, cursor_y;
    int phase;
    uint32_t dropped_events, contacts;
} final_state;

static void run_script(uint32_t seed, int32_t mode, int use_cb,
                       evlog *log, final_state *fin)
{
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;
    uint32_t ms = 0;
    int i;

    rng_state = seed;
    d2r_touch_cursor_init(&st);
    CHECK(d2r_touch_cursor_set_mode(&st, &cfg, mode));
    log->n = 0;
    cfg.event_cb = use_cb ? log_cb : NULL;
    cfg.event_user = log;
    CHECK(d2r_touch_cursor_place(&st, &cfg, 320, 240));
    for (i = 0; i < 4000; i++) {
        uint32_t op = xr() % 100;
        ms += 1 + xr() % 40;
        if (op < 18) {
            CHECK(d2r_touch_begin(&st, &cfg, (int32_t)(xr() % 640),
                                  (int32_t)(xr() % 480), ms));
        } else if (op < 78) {
            CHECK(d2r_touch_move(&st, &cfg, (int32_t)(xr() % 640),
                                 (int32_t)(xr() % 480), ms));
        } else if (op < 88) {
            CHECK(d2r_touch_end(&st, &cfg, ms));
        } else if (op < 94) {
            CHECK(d2r_touch_cursor_tick(&st, &cfg, ms));
        } else if (op < 97) {
            int32_t m = (xr() & 1) ? D2R_TOUCH_MODE_DIRECT
                                   : D2R_TOUCH_MODE_VIRTUAL;
            CHECK(d2r_touch_cursor_set_mode(&st, &cfg, m));
        } else {
            /* place() refuses mid-contact; both outcomes are checked */
            int ok = d2r_touch_cursor_place(&st, &cfg,
                                            (int32_t)(xr() % 640),
                                            (int32_t)(xr() % 480));
            CHECK(ok == (d2r_touch_cursor_phase(&st) ==
                         D2R_TOUCH_PHASE_IDLE));
        }
        if (!use_cb) {
            d2r_touch_event e;
            while (d2r_touch_cursor_poll(&st, &e)) log_cb(log, &e);
        }
    }
    fin->cursor_x = st.cursor_x;
    fin->cursor_y = st.cursor_y;
    fin->phase = st.phase;
    fin->dropped_events = st.dropped_events;
    fin->contacts = st.contacts;
}

static int logs_equal(const evlog *a, const evlog *b)
{
    int i;
    if (a->n != b->n) return 0;
    for (i = 0; i < a->n; i++) {
        const d2r_touch_event *x = &a->ev[i], *y = &b->ev[i];
        if (x->type != y->type || x->x != y->x || x->y != y->y ||
            x->dx != y->dx || x->dy != y->dy || x->ms != y->ms)
            return 0;
    }
    return 1;
}

static void test_determinism(void)
{
    evlog a, b, c;
    final_state fa, fb, fc;
    int32_t mode;

    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    memset(&c, 0, sizeof c);
    for (mode = D2R_TOUCH_MODE_DIRECT; mode <= D2R_TOUCH_MODE_VIRTUAL;
         mode++) {
        run_script(0xd2a1c055u, mode, 1, &a, &fa);
        run_script(0xd2a1c055u, mode, 0, &b, &fb);
        run_script(0xd2a1c055u, mode, 1, &c, &fc);
        CHECK(a.n > 1000); /* the script must actually exercise things */
        CHECK(logs_equal(&a, &b)); /* callback vs polling capture */
        CHECK(logs_equal(&a, &c)); /* same capture path, same outputs */
        CHECK(fa.cursor_x == fc.cursor_x && fa.cursor_y == fc.cursor_y);
        CHECK(fa.phase == fc.phase);
        CHECK(fa.dropped_events == fc.dropped_events);
        CHECK(fa.contacts == fc.contacts);
    }
    /* Different seeds diverge (guards against a stuck constant log). */
    run_script(0xd2a1c055u, D2R_TOUCH_MODE_VIRTUAL, 1, &a, &fa);
    run_script(0x0badf00du, D2R_TOUCH_MODE_VIRTUAL, 1, &b, &fb);
    CHECK(!logs_equal(&a, &b));
    free(a.ev);
    free(b.ev);
    free(c.ev);
}

/* ------------------------------------------------------------------ */
/* w41-shaped scenario: drag-pan, hover, tap onto a game coordinate    */
/* ------------------------------------------------------------------ */

static void test_w41_scenario(void)
{
    /* Blood Moor acquisition shape from w41: pan the cursor toward the
     * observed monster, hover, then attack-tap. Stated target: game
     * coordinate (548, 352) (the run-3 hover pixel). */
    d2r_touch_cursor_config cfg = d2r_touch_cursor_default_config(640, 480,
                                                                  640, 480);
    d2r_touch_cursor st;

    cfg.accel_num = 1; /* 1:1 so each drag step is the finger delta */
    cfg.accel_den = 1;

    fresh(&st, &cfg, D2R_TOUCH_MODE_VIRTUAL);
    CHECK(d2r_touch_cursor_place(&st, &cfg, 320, 240)); /* deck center */

    /* Drag-pan: three move steps land the cursor exactly on target. */
    CHECK(d2r_touch_begin(&st, &cfg, 300, 300, 0));
    CHECK(d2r_touch_move(&st, &cfg, 360, 360, 50)); /* +60,+60 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_BEGIN, 380, 300, 0, 0, 50);
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 380, 300, 0, 0, 50);
    CHECK(d2r_touch_move(&st, &cfg, 428, 320, 100)); /* +68,-40 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 448, 260, 68, -40, 100);
    CHECK(d2r_touch_move(&st, &cfg, 528, 412, 200)); /* +100,+92 */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAGGING, 548, 352, 168, 52, 200);
    /* Hover: hold position over several frames; dragging, so no HOLD. */
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 300));
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 400));
    ck_empty(&st, __LINE__);
    CHECK(d2r_touch_end(&st, &cfg, 450));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_DRAG_END, 548, 352, 168, 52, 450);
    CHECK(cursor_x(&st) == 548 && cursor_y(&st) == 352);

    /* Attack tap on the hovered spot: begin elsewhere (virtual mode
     * leaves the cursor parked), rest, release inside the tap window. */
    CHECK(d2r_touch_begin(&st, &cfg, 100, 100, 500));
    ck_empty(&st, __LINE__);
    CHECK(cursor_x(&st) == 548 && cursor_y(&st) == 352);
    CHECK(d2r_touch_cursor_tick(&st, &cfg, 600));
    ck_empty(&st, __LINE__); /* 100ms held < 500ms hold */
    CHECK(d2r_touch_end(&st, &cfg, 700));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 548, 352, 0, 0, 200);
    CHECK(cursor_x(&st) == 548 && cursor_y(&st) == 352);

    /* Direct-mode variant: hover straight to the coordinate, tap. */
    fresh(&st, &cfg, D2R_TOUCH_MODE_DIRECT);
    CHECK(d2r_touch_begin(&st, &cfg, 548, 352, 1000));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 548, 352, 0, 0, 1000);
    CHECK(cursor_x(&st) == 548 && cursor_y(&st) == 352);
    CHECK(d2r_touch_move(&st, &cfg, 550, 353, 1050)); /* slop, no drag */
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_CURSOR, 550, 353, 0, 0, 1050);
    CHECK(d2r_touch_end(&st, &cfg, 1100));
    ck_event(&st, __LINE__, D2R_TOUCH_EVENT_TAP, 550, 353, 0, 0, 100);
}

/* ------------------------------------------------------------------ */

int main(void)
{
    test_fit_contain_odd();
    test_fit_cover();
    test_fit_reject();
    test_input_edges();
    test_drag_threshold_exact();
    test_tap_lift_release();
    test_hold();
    test_virtual_accel();
    test_mode_switch();
    test_cancel_reset();
    test_ring_overflow();
    test_determinism();
    test_w41_scenario();

    printf("touch_cursor_test: %d checks, %d failures\n", g_checks,
           g_failures);
    return g_failures != 0;
}
