/* host_input_test.c — pure-function tests for the host input layer.
 *
 * No window, no video, no threads: everything here goes through the
 * translation helpers declared in host_input.h (implemented in
 * sdl_input.c) plus the message ring exercised single-threaded.
 * Run by `make host` / host.mk.
 */
#include "host_input.h"

#include <SDL3/SDL_keycode.h>
#include <stdio.h>
#include <string.h>

static int failures;
static int checks;

#define CHECK(cond)                                                        \
    do {                                                                   \
        checks++;                                                          \
        if (!(cond)) {                                                     \
            failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);\
        }                                                                  \
    } while (0)

#define CHECK_EQ(got, want)                                                \
    do {                                                                   \
        unsigned long long g_ = (unsigned long long)(got);                 \
        unsigned long long w_ = (unsigned long long)(want);                \
        checks++;                                                          \
        if (g_ != w_) {                                                    \
            failures++;                                                    \
            fprintf(stderr, "FAIL %s:%d: %s == 0x%llX, want 0x%llX\n",     \
                    __FILE__, __LINE__, #got, g_, w_);                     \
        }                                                                  \
    } while (0)

static void test_fit_view(void) {
    d2r_host_view v;

    /* exact 2x: fills the window, no letterbox */
    CHECK(d2r_host_fit_view(1280, 960, 640, 480, &v));
    CHECK_EQ(v.dst_x, 0); CHECK_EQ(v.dst_y, 0);
    CHECK_EQ(v.dst_w, 1280); CHECK_EQ(v.dst_h, 960);

    /* integer scale floored to 2, centered: 1400x1100 window */
    CHECK(d2r_host_fit_view(1400, 1100, 640, 480, &v));
    CHECK_EQ(v.dst_x, 60); CHECK_EQ(v.dst_y, 70);
    CHECK_EQ(v.dst_w, 1280); CHECK_EQ(v.dst_h, 960);

    /* 1080p: min(3, 2.25) -> 2 */
    CHECK(d2r_host_fit_view(1920, 1080, 640, 480, &v));
    CHECK_EQ(v.dst_x, 320); CHECK_EQ(v.dst_y, 60);
    CHECK_EQ(v.dst_w, 1280); CHECK_EQ(v.dst_h, 960);

    /* window smaller than the game: fractional fit, still centered */
    CHECK(d2r_host_fit_view(320, 240, 640, 480, &v));
    CHECK_EQ(v.dst_x, 0); CHECK_EQ(v.dst_y, 0);
    CHECK_EQ(v.dst_w, 320); CHECK_EQ(v.dst_h, 240);

    /* extreme aspect: scale driven by height */
    CHECK(d2r_host_fit_view(1000, 500, 640, 480, &v));
    CHECK_EQ(v.dst_w, 640); CHECK_EQ(v.dst_h, 480);
    CHECK_EQ(v.dst_x, 180); CHECK_EQ(v.dst_y, 10);

    /* 800x600 mode at 2x */
    CHECK(d2r_host_fit_view(1600, 1200, 800, 600, &v));
    CHECK_EQ(v.dst_w, 1600); CHECK_EQ(v.dst_h, 1200);

    /* degenerate args rejected */
    CHECK(!d2r_host_fit_view(0, 100, 640, 480, &v));
    CHECK(!d2r_host_fit_view(100, 100, 0, 480, &v));
    CHECK(!d2r_host_fit_view(100, 100, 640, 480, NULL));
}

static void test_map_pointer(void) {
    d2r_host_view v;
    CHECK(d2r_host_fit_view(1400, 1100, 640, 480, &v)); /* 2x at (60,70) */

    int gx = -99, gy = -99;
    /* top-left of the game image */
    CHECK(d2r_host_map_pointer(&v, 60, 70, &gx, &gy));
    CHECK_EQ(gx, 0); CHECK_EQ(gy, 0);

    /* one full game pixel before the image clamps to 0 (59 would be only
     * half a pixel outside and truncates to 0 legitimately) */
    CHECK(!d2r_host_map_pointer(&v, 58, 70, &gx, &gy));
    CHECK_EQ(gx, 0); CHECK_EQ(gy, 0);

    /* center: (60+640, 70+480) window -> (320,240) game */
    CHECK(d2r_host_map_pointer(&v, 700, 550, &gx, &gy));
    CHECK_EQ(gx, 320); CHECK_EQ(gy, 240);

    /* last game pixel: 60+1279, 70+959 */
    CHECK(d2r_host_map_pointer(&v, 1339, 1029, &gx, &gy));
    CHECK_EQ(gx, 639); CHECK_EQ(gy, 479);

    /* beyond the right/bottom edges clamps */
    CHECK(!d2r_host_map_pointer(&v, 1340, 1030, &gx, &gy));
    CHECK_EQ(gx, 639); CHECK_EQ(gy, 479);

    /* far outside clamps too */
    CHECK(!d2r_host_map_pointer(&v, -500, -500, &gx, &gy));
    CHECK_EQ(gx, 0); CHECK_EQ(gy, 0);

    /* 1x letterboxed view: 1000x800 window, 640x480 game at (180,160) */
    CHECK(d2r_host_fit_view(1000, 800, 640, 480, &v));
    CHECK(d2r_host_map_pointer(&v, 180 + 100, 160 + 200, &gx, &gy));
    CHECK_EQ(gx, 100); CHECK_EQ(gy, 200);
}

static void test_vk_codes(void) {
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_A), 0x41);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_Z), 0x5A);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_0), 0x30);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_9), 0x39);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_ESCAPE), D2R_VK_ESCAPE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RETURN), D2R_VK_RETURN);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_ENTER), D2R_VK_RETURN);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_SPACE), D2R_VK_SPACE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_TAB), D2R_VK_TAB);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_BACKSPACE), D2R_VK_BACK);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_LSHIFT), D2R_VK_SHIFT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RSHIFT), D2R_VK_SHIFT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_LCTRL), D2R_VK_CONTROL);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RCTRL), D2R_VK_CONTROL);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_LALT), D2R_VK_MENU);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RALT), D2R_VK_MENU);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_LEFT), D2R_VK_LEFT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_UP), D2R_VK_UP);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RIGHT), D2R_VK_RIGHT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_DOWN), D2R_VK_DOWN);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_DELETE), D2R_VK_DELETE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_INSERT), D2R_VK_INSERT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_PAGEUP), D2R_VK_PRIOR);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_PAGEDOWN), D2R_VK_NEXT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_HOME), D2R_VK_HOME);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_END), D2R_VK_END);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_F1), 0x70);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_F12), 0x7B);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_0), 0x60);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_9), 0x69);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_PLUS), D2R_VK_ADD);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_MINUS), D2R_VK_SUBTRACT);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_MULTIPLY), D2R_VK_MULTIPLY);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_DIVIDE), D2R_VK_DIVIDE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_KP_PERIOD), D2R_VK_DECIMAL);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_SEMICOLON), 0xBA);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_EQUALS), 0xBB);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_COMMA), 0xBC);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_MINUS), 0xBD);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_PERIOD), 0xBE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_SLASH), 0xBF);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_GRAVE), 0xC0);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_LEFTBRACKET), 0xDB);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_BACKSLASH), 0xDC);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_RIGHTBRACKET), 0xDD);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_APOSTROPHE), 0xDE);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_UNKNOWN), 0);
    CHECK_EQ(d2r_host_vk_from_keycode(SDLK_APPLICATION), 0);
}

static void test_scan_codes(void) {
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_ESCAPE), 0x01);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_A), 0x1E);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_Q), 0x10);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_1), 0x02);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_SPACE), 0x39);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_RETURN), 0x1C);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_F12), 0x58);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_KP_5), 0x4C);
    CHECK_EQ(d2r_host_scan1_from_scancode(SDL_SCANCODE_APPLICATION), 0);

    CHECK(d2r_host_scancode_is_extended(SDL_SCANCODE_RCTRL));
    CHECK(d2r_host_scancode_is_extended(SDL_SCANCODE_RALT));
    CHECK(d2r_host_scancode_is_extended(SDL_SCANCODE_LEFT));
    CHECK(d2r_host_scancode_is_extended(SDL_SCANCODE_KP_ENTER));
    CHECK(!d2r_host_scancode_is_extended(SDL_SCANCODE_LCTRL));
    CHECK(!d2r_host_scancode_is_extended(SDL_SCANCODE_LALT));
    CHECK(!d2r_host_scancode_is_extended(SDL_SCANCODE_A));
    CHECK(!d2r_host_scancode_is_extended(SDL_SCANCODE_RSHIFT)); /* 0x36 plain */
}

static void test_lparam_wparam(void) {
    /* KEYDOWN: LShift make (scan 0x2A, prev up, repeat 1) */
    CHECK_EQ(d2r_host_key_lparam(0x2A, 0, 0, 0, 0), 0x002A0001u);
    /* KEYUP: same key, prev state down (bit30), transition up (bit31) */
    CHECK_EQ(d2r_host_key_lparam(0x2A, 0, 0, 1, 1), 0xC02A0001u);
    /* right Ctrl: extended bit 24, set-1 scan still 0x1D */
    CHECK_EQ(d2r_host_key_lparam(0x1D, 1, 0, 0, 0), 0x011D0001u);
    /* SYSKEYDOWN of Enter with Alt: context bit 29 */
    CHECK_EQ(d2r_host_key_lparam(0x1C, 0, 1, 0, 0), 0x201C0001u);
    /* Alt+Enter make, extended KP Enter variant: prev(30)+ctx(29)+ext(24) */
    CHECK_EQ(d2r_host_key_lparam(0x1C, 1, 1, 1, 0), 0x611C0001u);

    /* mouse point: LOWORD=x HIWORD=y */
    CHECK_EQ(d2r_host_point_lparam(100, 200), 0x00C80064u);
    CHECK_EQ(d2r_host_point_lparam(0, 0), 0u);
    CHECK_EQ(d2r_host_point_lparam(-1, -1), 0xFFFFFFFFu);
    CHECK_EQ(d2r_host_point_lparam(639, 479), 0x01DF027Fu);

    /* mouse wParam = MK_ flags */
    CHECK_EQ(d2r_host_mouse_wparam(D2R_MK_LBUTTON), 0x0001u);
    CHECK_EQ(d2r_host_mouse_wparam(D2R_MK_LBUTTON | D2R_MK_SHIFT |
                                   D2R_MK_CONTROL),
             0x000Du);

    /* wheel wParam = HIWORD signed delta (120/notch) | LOWORD flags */
    CHECK_EQ(d2r_host_wheel_wparam(120, 0), 0x00780000u);
    CHECK_EQ(d2r_host_wheel_wparam(-120, D2R_MK_LBUTTON), 0xFF880001u);
    CHECK_EQ(d2r_host_wheel_wparam(240, D2R_MK_CONTROL | D2R_MK_SHIFT),
             0x00F0000Cu);
}

static void test_utf8(void) {
    uint32_t cp = 0;
    int n;

    n = d2r_host_utf8_next("A", &cp);
    CHECK_EQ(n, 1); CHECK_EQ(cp, 'A');

    n = d2r_host_utf8_next("\xC3\xA9x", &cp);       /* U+00E9 é */
    CHECK_EQ(n, 2); CHECK_EQ(cp, 0xE9);

    n = d2r_host_utf8_next("\xE2\x9C\x94!", &cp);   /* U+2714 ✔ */
    CHECK_EQ(n, 3); CHECK_EQ(cp, 0x2714);

    n = d2r_host_utf8_next("\xF0\x9F\x98\x80", &cp);/* U+1F600 */
    CHECK_EQ(n, 4); CHECK_EQ(cp, 0x1F600);

    n = d2r_host_utf8_next("", &cp);                /* end of string */
    CHECK_EQ(n, 0);

    n = d2r_host_utf8_next("\x80", &cp);            /* stray continuation */
    CHECK_EQ(n, 1); CHECK_EQ(cp, 0xFFFD);

    n = d2r_host_utf8_next("\xC3", &cp);            /* truncated 2-byte */
    CHECK_EQ(n, 1); CHECK_EQ(cp, 0xFFFD);

    n = d2r_host_utf8_next("\xC0\x80", &cp);        /* overlong NUL */
    CHECK_EQ(n, 1); CHECK_EQ(cp, 0xFFFD);

    n = d2r_host_utf8_next("\xED\xA0\x80", &cp);    /* surrogate U+D800 */
    CHECK_EQ(n, 1); CHECK_EQ(cp, 0xFFFD);
}

static void test_queue(void) {
    d2r_host_input *in = d2r_host_input_create();
    CHECK(in != NULL);
    if (!in) return;

    CHECK(!d2r_host_input_quit(in));

    d2r_host_msg m;
    memset(&m, 0, sizeof m);

    /* empty queue: peek returns 0 in both modes */
    CHECK(!d2r_host_peek_message(in, &m, 0));
    CHECK(!d2r_host_peek_message(in, &m, 1));

    /* FIFO order */
    for (uint32_t i = 0; i < 5; i++) {
        m.message = D2R_WM_KEYDOWN;
        m.wParam = i;
        CHECK(d2r_host_input_post(in, &m));
    }
    for (uint32_t i = 0; i < 5; i++) {
        CHECK(d2r_host_peek_message(in, &m, 1));
        CHECK_EQ(m.message, D2R_WM_KEYDOWN);
        CHECK_EQ(m.wParam, i);
    }
    CHECK(!d2r_host_peek_message(in, &m, 1));

    /* PM_NOREMOVE semantics: peek(remove=0) leaves the message */
    m.message = D2R_WM_CHAR;
    m.wParam = 'X';
    CHECK(d2r_host_input_post(in, &m));
    CHECK(d2r_host_peek_message(in, &m, 0));
    CHECK_EQ(m.wParam, 'X');
    CHECK(d2r_host_peek_message(in, &m, 0));
    CHECK_EQ(m.wParam, 'X');
    CHECK(d2r_host_peek_message(in, &m, 1));
    CHECK_EQ(m.wParam, 'X');
    CHECK(!d2r_host_peek_message(in, &m, 0));

    /* overflow drops the newest, counter not exposed but no corruption */
    for (uint32_t i = 0; i < D2R_HOST_MSG_MAX + 32u; i++) {
        m.message = D2R_WM_MOUSEMOVE;
        m.wParam = i;
        d2r_host_input_post(in, &m);
    }
    uint32_t got = 0;
    while (d2r_host_peek_message(in, &m, 1)) {
        CHECK_EQ(m.message, D2R_WM_MOUSEMOVE);
        got++;
    }
    CHECK_EQ(got, D2R_HOST_MSG_MAX);

    /* queue wraps head==tail boundary correctly */
    for (uint32_t round = 0; round < 3u * D2R_HOST_MSG_MAX; round++) {
        m.message = D2R_WM_QUIT;
        m.wParam = round;
        CHECK(d2r_host_input_post(in, &m));
        CHECK(d2r_host_peek_message(in, &m, 1));
        CHECK_EQ(m.wParam, round);
    }

    d2r_host_input_destroy(in);
}

int main(void) {
    test_fit_view();
    test_map_pointer();
    test_vk_codes();
    test_scan_codes();
    test_lparam_wparam();
    test_utf8();
    test_queue();

    printf("host_input_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
