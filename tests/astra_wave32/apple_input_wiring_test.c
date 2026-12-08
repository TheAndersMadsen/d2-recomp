/* Authored SDL events, real bridge/controls/mapper, accepting or rejecting sink.
 * Linux dummy backend only: no OS capture or Apple device evidence. */
#include "apple_input_sdl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; \
    fprintf(stderr, "line %d: %s\n", __LINE__, #expr); } } while (0)
typedef struct fixture {
    d2r_apple_controls c;
    d2r_apple_sdl_input in;
    SDL_Window *window;
    int x, y, reject, keyboard, keys[256];
    uint32_t buttons;
} fixture;
static int pointer(void *user, int x, int y, uint32_t buttons) {
    fixture *f = user;
    if (f->reject) return 0;
    f->x = x; f->y = y; f->buttons = buttons; return 1;
}
static int key(void *user, uint32_t vk, int down) {
    fixture *f = user;
    if (f->reject) return 0;
    CHECK(vk < 256);
    if (vk < 256) f->keys[vk] = down;
    return 1;
}
static void keyboard(void *user, int visible) {
    ((fixture *)user)->keyboard = visible;
}
static int event(fixture *f, Uint32 type, SDL_FingerID id, float x, float y) {
    SDL_Event e = {0}; e.type = type;
    e.tfinger.windowID = SDL_GetWindowID(f->window);
    e.tfinger.fingerID = id; e.tfinger.x = x; e.tfinger.y = y;
    return d2r_apple_sdl_input_event(&f->in, &e);
}
static void publish(fixture *f, int w, int h) {
    int actual_w = 0, actual_h = 0;
    CHECK(SDL_SetWindowSize(f->window, w, h));
    CHECK(SDL_GetWindowSize(f->window, &actual_w, &actual_h));
    CHECK(actual_w == w && actual_h == h);
    d2r_host_view view;
    CHECK(d2r_host_fit_view(actual_w, actual_h, 800, 600, &view));
    d2r_apple_controls_view(&f->c, &view);
    d2r_apple_sdl_input_tick(&f->in);
}
static void boundaries(fixture *f) {
    publish(f, 800, 600);
    const float outside[][2] = {{-0.0001f, .5f}, {.5f, -0.0001f},
        {1, .5f}, {.5f, 1}, {NAN, .5f}, {.5f, INFINITY}};
    for (unsigned i = 0; i < sizeof outside / sizeof outside[0]; ++i) {
        CHECK(event(f, SDL_EVENT_FINGER_DOWN, 10, outside[i][0], outside[i][1]) == 1);
        CHECK(!f->c.finger_active && !f->buttons);
        d2r_apple_controls_cancel(&f->c);
    }
    publish(f, 1800, 1400);
    /* One pixel outside top/left of 2x content: shared mapper regression. */
    CHECK(event(f, SDL_EVENT_FINGER_DOWN, 10, 99.5f/1800, .5f));
    CHECK(!f->c.finger_active && !f->buttons);
    d2r_apple_controls_cancel(&f->c);
    CHECK(event(f, SDL_EVENT_FINGER_DOWN, 10, .5f, 99.5f/1400));
    CHECK(!f->c.finger_active && !f->buttons);
    d2r_apple_controls_cancel(&f->c);
    CHECK(event(f, SDL_EVENT_FINGER_DOWN, 10, 901.5f/1800, 701.5f/1400));
    CHECK(f->x == 400 && f->y == 300 && f->buttons == D2R_MK_LBUTTON);
    CHECK(event(f, SDL_EVENT_FINGER_UP, 10, -1, 2));
    CHECK(!f->buttons && !f->c.finger_active && f->x == 0 && f->y == 599);
}
static void releases(fixture *f) {
    publish(f, 800, 600);
    const Uint32 types[] = {SDL_EVENT_FINGER_UP, SDL_EVENT_FINGER_CANCELED};
    for (unsigned i = 0; i < 2; ++i) {
        for (int missing_window = 0; missing_window < 2; ++missing_window) {
            CHECK(event(f, SDL_EVENT_FINGER_DOWN, 23, .25f, .5f));
            CHECK(f->c.finger_active && f->buttons == D2R_MK_LBUTTON);
            d2r_apple_controls_action(&f->c, D2R_APPLE_LEFT, D2R_APPLE_SOURCE_OVERLAY, 1);
            if (missing_window) f->in.window = NULL; /* real SDL query failure */
            float x = missing_window ? .5f : NAN;
            CHECK(event(f, types[i], 24, x, .5f));
            CHECK(f->c.finger_active && f->c.finger == 23);
            CHECK(event(f, types[i], 23, x, .5f));
            CHECK(!f->c.finger_active && f->c.held[D2R_APPLE_LEFT] == (1u << D2R_APPLE_SOURCE_OVERLAY));
            CHECK(!(f->c.held[D2R_APPLE_LEFT] & (1u << D2R_APPLE_SOURCE_TOUCH)));
            CHECK(f->buttons == D2R_MK_LBUTTON && f->x == 200 && f->y == 300);
            f->in.window = f->window;
            d2r_apple_controls_release(&f->c, D2R_APPLE_SOURCE_OVERLAY);
            CHECK(!f->buttons);
            d2r_apple_controls_cancel(&f->c);
        }
    }
    CHECK(event(f, SDL_EVENT_FINGER_DOWN, 30, .5f, .5f));
    f->reject = 1;
    CHECK(event(f, SDL_EVENT_FINGER_CANCELED, 30, NAN, INFINITY));
    CHECK(!f->c.finger_active && f->buttons == D2R_MK_LBUTTON);
    f->reject = 0; d2r_apple_sdl_input_tick(&f->in);
    CHECK(!f->buttons);
    d2r_apple_controls_cancel(&f->c);
}
static void focus(fixture *f) {
    const Uint32 types[] = {SDL_EVENT_WINDOW_FOCUS_LOST, SDL_EVENT_WILL_ENTER_BACKGROUND};
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(event(f, SDL_EVENT_FINGER_DOWN, 40, .5f, .5f));
        d2r_apple_controls_action(&f->c, D2R_APPLE_RIGHT, D2R_APPLE_SOURCE_GAMEPAD, 1);
        d2r_apple_controls_action(&f->c, D2R_APPLE_SHIFT, D2R_APPLE_SOURCE_OVERLAY, 1);
        d2r_apple_controls_keyboard(&f->c, 1);
        SDL_Event e = {0}; e.type = types[i]; e.window.windowID = SDL_GetWindowID(f->window);
        CHECK(d2r_apple_sdl_input_event(&f->in, &e) == 0); /* caller still notified */
        CHECK(!f->buttons && !f->keys[D2R_VK_SHIFT] && !f->keyboard && !f->c.finger_active);
        CHECK(event(f, SDL_EVENT_FINGER_MOTION, 40, .7f, .7f));
        CHECK(!f->buttons && !f->c.finger_active);
    }
}
static void geometry(fixture *f) {
    publish(f, 800, 600);
    CHECK(SDL_SetWindowSize(f->window, 1800, 1400));
    SDL_Event e = {0}; e.type = SDL_EVENT_WINDOW_RESIZED;
    e.window.windowID = SDL_GetWindowID(f->window); e.window.data1 = 1800; e.window.data2 = 1400;
    CHECK(d2r_apple_sdl_input_event(&f->in, &e) == 0);
    CHECK(event(f, SDL_EVENT_FINGER_DOWN, 50, .25f, .25f));
    CHECK(f->x == 450 && f->y == 350); /* stale view: explicit caller obligation */
    publish(f, 1800, 1400);
    CHECK(event(f, SDL_EVENT_FINGER_MOTION, 50, .25f, .25f));
    CHECK(f->x == 175 && f->y == 125 && f->buttons == D2R_MK_LBUTTON);
    publish(f, 400, 300);
    CHECK(event(f, SDL_EVENT_FINGER_MOTION, 50, .5f, .5f));
    CHECK(f->x == 400 && f->y == 300 && f->buttons == D2R_MK_LBUTTON);
    CHECK(event(f, SDL_EVENT_FINGER_UP, 50, 1, 1));
    CHECK(f->x == 799 && f->y == 599 && !f->buttons);
}
int main(void) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 2;
    fixture f = {0};
    f.window = SDL_CreateWindow("authored Apple input wiring", 800, 600,
                                 SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    if (!f.window) { SDL_Quit(); return 2; }
    d2r_apple_control_sink sink = {&f, pointer, key, keyboard, NULL};
    d2r_apple_controls_init(&f.c, &sink);
    if (!d2r_apple_sdl_input_init(&f.in, &f.c, f.window)) return 2;
    boundaries(&f); releases(&f); focus(&f); geometry(&f);
    d2r_apple_sdl_input_destroy(&f.in);
    SDL_DestroyWindow(f.window); SDL_Quit();
    printf("apple_input_wiring_test: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
