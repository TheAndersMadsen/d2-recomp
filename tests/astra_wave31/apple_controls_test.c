/* Authored Linux C contract tests. Real shared mapper; observed sink only.
 * No SDL event pump, Apple SDK, guest queue or device is exercised here. */
#include "apple_controls.h"
#include <limits.h>
#include <stdio.h>

static unsigned checks, failures;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); } } while (0)
typedef struct fixture {
    d2r_apple_controls c;
    int x, y, calls, reject, keyboard, keys[256];
    uint32_t buttons;
} fixture;
static int pointer(void *user, int x, int y, uint32_t buttons) {
    fixture *f = user;
    if (f->reject) return 0;
    f->x = x; f->y = y; f->buttons = buttons; ++f->calls;
    return 1;
}
static int key(void *user, uint32_t vk, int down) {
    fixture *f = user;
    CHECK(vk < 256);
    if (f->reject || vk >= 256) return 0;
    f->keys[vk] = down;
    return 1;
}
static void keyboard(void *user, int visible) { ((fixture *)user)->keyboard = visible; }
static void init(fixture *f, d2r_host_view view) {
    *f = (fixture){0};
    d2r_apple_control_sink sink = {f, pointer, key, keyboard, NULL};
    d2r_apple_controls_init(&f->c, &sink);
    d2r_apple_controls_view(&f->c, &view);
    d2r_apple_controls_flush(&f->c);
}
static void boundaries(void) {
    const d2r_host_view views[] = {
        {100, 100, 1600, 1200, 800, 600},
        {-100, -50, 2400, 1800, 800, 600},
        {0, 0, 400, 300, 800, 600},
        {13, 29, 777, 583, 800, 600}
    };
    for (unsigned i = 0; i < sizeof views / sizeof *views; ++i) {
        d2r_host_view v = views[i]; fixture f; init(&f, v);
        const int outside[][2] = {
            {v.dst_x - 1, v.dst_y + v.dst_h / 2},
            {v.dst_x + v.dst_w / 2, v.dst_y - 1},
            {v.dst_x + v.dst_w, v.dst_y + v.dst_h / 2},
            {v.dst_x + v.dst_w / 2, v.dst_y + v.dst_h},
            {INT_MIN, INT_MAX}, {INT_MAX, INT_MIN}
        };
        for (unsigned j = 0; j < sizeof outside / sizeof *outside; ++j) {
            int calls = f.calls;
            d2r_apple_controls_touch(&f.c, 0, 1, outside[j][0], outside[j][1]);
            CHECK(!f.c.finger_active && !f.buttons && f.calls == calls);
            d2r_apple_controls_touch(&f.c, 0, 0, v.dst_x, v.dst_y);
            d2r_apple_controls_touch(&f.c, 0, -1, v.dst_x, v.dst_y);
            CHECK(!f.c.finger_active && !f.buttons && f.calls == calls);
            d2r_apple_controls_cancel(&f.c); /* isolate negative-control failures */
        }
        d2r_apple_controls_touch(&f.c, INT64_MIN, 1, v.dst_x, v.dst_y);
        CHECK(f.x == 0 && f.y == 0 && f.buttons == D2R_MK_LBUTTON);
        d2r_apple_controls_touch(&f.c, INT64_MIN, 0,
            v.dst_x + v.dst_w - 1, v.dst_y + v.dst_h - 1);
        CHECK(f.x == (int)((int64_t)(v.dst_w - 1) * v.game_w / v.dst_w));
        CHECK(f.y == (int)((int64_t)(v.dst_h - 1) * v.game_h / v.dst_h));
        CHECK(f.buttons == D2R_MK_LBUTTON);
        d2r_apple_controls_touch(&f.c, INT64_MIN, -1, INT_MAX, INT_MIN);
        CHECK(f.x == 799 && f.y == 0 && !f.buttons && !f.c.finger_active);
        int calls = f.calls;
        d2r_apple_controls_touch(&f.c, INT64_MIN, -1, v.dst_x, v.dst_y);
        CHECK(f.calls == calls); /* duplicate release */
    }
}
static void ownership(void) {
    fixture f; init(&f, (d2r_host_view){100, 20, 1280, 960, 640, 480});
    d2r_apple_controls_touch(&f.c, 7, 1, 300, 220);
    CHECK(f.x == 100 && f.y == 100 && f.buttons == D2R_MK_LBUTTON);
    int calls = f.calls;
    for (int phase = -1; phase <= 1; ++phase)
        d2r_apple_controls_touch(&f.c, 8, phase, 600, 500);
    d2r_apple_controls_touch(&f.c, 7, 1, 600, 500); /* duplicate down */
    CHECK(f.calls == calls && f.x == 100 && f.y == 100);
    CHECK(f.c.finger_active && f.c.finger == 7);
    d2r_apple_controls_action(&f.c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_OVERLAY, 1);
    d2r_apple_controls_action(&f.c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_GAMEPAD, 1);
    d2r_apple_controls_touch(&f.c, 7, -1, 99, 19); /* owner cancel outside */
    CHECK(!f.c.finger_active && f.x == 0 && f.y == 0 && f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_release(&f.c, D2R_APPLE_SOURCE_OVERLAY);
    CHECK(f.buttons == D2R_MK_LBUTTON);
    d2r_apple_controls_release(&f.c, D2R_APPLE_SOURCE_GAMEPAD);
    CHECK(!f.buttons);
    d2r_apple_controls_touch(&f.c, 8, 0, 300, 220);
    CHECK(!f.buttons && !f.c.finger_active); /* no promotion without down */
    d2r_apple_controls_touch(&f.c, 8, 1, 300, 220);
    CHECK(f.c.finger_active && f.buttons == D2R_MK_LBUTTON);
    f.reject = 1;
    d2r_apple_controls_release(&f.c, D2R_APPLE_SOURCE_TOUCH);
    CHECK(!f.c.finger_active && f.buttons == D2R_MK_LBUTTON);
    f.reject = 0; d2r_apple_controls_flush(&f.c);
    CHECK(!f.buttons);
}
static void cancellation(void) {
    fixture f; init(&f, (d2r_host_view){0, 0, 800, 600, 800, 600});
    d2r_apple_controls_touch(&f.c, 1, 1, 123, 234);
    d2r_apple_controls_action(&f.c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_GAMEPAD, 1);
    d2r_apple_controls_action(&f.c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_OVERLAY, 1);
    d2r_apple_controls_keyboard(&f.c, 1);
    f.reject = 1; d2r_apple_controls_cancel(&f.c);
    CHECK(!f.c.finger_active && !f.keyboard);
    CHECK(f.buttons == (D2R_MK_LBUTTON | D2R_MK_RBUTTON) && f.keys[D2R_VK_SHIFT]);
    for (int i = 0; i < D2R_APPLE_ACTION_COUNT; ++i) CHECK(!f.c.held[i]);
    f.reject = 0; d2r_apple_controls_flush(&f.c);
    CHECK(!f.buttons && !f.keys[D2R_VK_SHIFT] && f.x == 123 && f.y == 234);
    int calls = f.calls;
    d2r_apple_controls_touch(&f.c, 1, 0, 555, 444);
    d2r_apple_controls_touch(&f.c, 1, -1, 555, 444);
    d2r_apple_controls_cancel(&f.c);
    CHECK(f.calls == calls && !f.buttons);
    d2r_apple_controls_touch(&f.c, 2, 1, 555, 444);
    CHECK(f.buttons == D2R_MK_LBUTTON && f.x == 555 && f.y == 444);
    f.reject = 1;
    d2r_apple_controls_touch(&f.c, 2, -1, 800, 600);
    CHECK(!f.c.finger_active && f.buttons == D2R_MK_LBUTTON);
    f.reject = 0; d2r_apple_controls_flush(&f.c);
    CHECK(!f.buttons && f.x == 799 && f.y == 599);
}
static void resize(void) {
    fixture f; init(&f, (d2r_host_view){0, 0, 800, 600, 800, 600});
    CHECK(f.x == 400 && f.y == 300);
    d2r_apple_controls_touch(&f.c, 9, 1, 799, 599);
    d2r_host_view v;
    CHECK(d2r_host_fit_view(1800, 1400, 800, 600, &v));
    d2r_apple_controls_view(&f.c, &v);
    d2r_apple_controls_touch(&f.c, 9, 0, 901, 701);
    CHECK(f.x == 400 && f.y == 300 && f.buttons == D2R_MK_LBUTTON);
    CHECK(d2r_host_fit_view(400, 300, 800, 600, &v));
    d2r_apple_controls_view(&f.c, &v);
    d2r_apple_controls_touch(&f.c, 9, 0, 399, 299);
    CHECK(f.x == 798 && f.y == 598 && f.buttons == D2R_MK_LBUTTON);
    v = (d2r_host_view){0, 0, 320, 200, 320, 200};
    d2r_apple_controls_view(&f.c, &v); d2r_apple_controls_flush(&f.c);
    CHECK(f.x == 319 && f.y == 199 && f.buttons == D2R_MK_LBUTTON);
    d2r_host_view bad = v; bad.dst_w = 0;
    d2r_apple_controls_view(&f.c, &bad);
    bad = v; bad.game_w = 16385;
    d2r_apple_controls_view(&f.c, &bad);
    d2r_apple_controls_view(&f.c, NULL);
    d2r_apple_controls_touch(&f.c, 9, -1, 320, 200);
    CHECK(f.x == 319 && f.y == 199 && !f.buttons && !f.c.finger_active);
    d2r_apple_controls_touch(&f.c, 10, 1, 160, 100);
    CHECK(f.x == 160 && f.y == 100 && f.buttons == D2R_MK_LBUTTON);
}
int main(void) {
    boundaries(); ownership(); cancellation(); resize();
    printf("apple_controls_test: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
