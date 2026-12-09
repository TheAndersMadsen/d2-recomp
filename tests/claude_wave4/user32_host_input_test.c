/* user32_host_input_test.c — synthetic tests for platform/host/
 * user32_host_input.{h,c}.
 *
 * SDL events are built by hand (no window, no video driver). Three layers:
 *   1. translator unit tests: key/mouse/focus/quit/text -> d2r_host_msg ring
 *   2. event ownership (POLLED vs PUSHED) against the real SDL event queue
 *   3. end-to-end through the REAL runtime/src/user32shim.c: install the
 *      backend, then PeekMessageA/GetMessageA/TranslateMessage/DispatchMessageA,
 *      GetKeyState, cursor/title/size services, blocking GetMessage wakeups
 *      and main-thread message-box servicing.
 *
 * Build/run: see docs/platform/USER32_INPUT.md.
 */
#include "user32_host_input.h"

#include <SDL3/SDL.h>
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

/* ------------------------------------------------------------------ */
/* Fake guest wndproc (strong symbol over the shim's weak default)      */
/* ------------------------------------------------------------------ */
#define FAKE_WNDPROC 0x00401000u
static struct { uint32_t hwnd, msg, wparam, lparam; } g_calls[64];
static int g_ncalls;

uint32_t d2r_call_guest_wndproc(uint32_t fn, uint32_t hwnd, uint32_t msg,
                                uint32_t wparam, uint32_t lparam) {
    (void)fn;
    if (g_ncalls < 64) {
        g_calls[g_ncalls].hwnd = hwnd;
        g_calls[g_ncalls].msg = msg;
        g_calls[g_ncalls].wparam = wparam;
        g_calls[g_ncalls].lparam = lparam;
        g_ncalls++;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Recording services                                                   */
/* ------------------------------------------------------------------ */
typedef struct rec {
    int fullscreen, text_input_calls, text_input_last;
    SDL_ThreadID fullscreen_thread;
    int title_calls, size_calls, size_w, size_h;
    int cursor_calls, cursor_visible;
    int warp_calls, warp_x, warp_y;
    int box_calls, box_result;
    char title[64], box_text[64];
    SDL_ThreadID box_thread;
} rec;

static void rec_fullscreen(void *u) {
    rec *r = u;
    r->fullscreen++;
    r->fullscreen_thread = SDL_GetCurrentThreadID();
}
static void rec_title(void *u, const char *t) {
    rec *r = u;
    r->title_calls++;
    snprintf(r->title, sizeof r->title, "%s", t);
}
static void rec_size(void *u, int w, int h) {
    rec *r = u;
    r->size_calls++;
    r->size_w = w;
    r->size_h = h;
}
static void rec_cursor(void *u, int v) {
    rec *r = u;
    r->cursor_calls++;
    r->cursor_visible = v;
}
static void rec_warp(void *u, int x, int y) {
    rec *r = u;
    r->warp_calls++;
    r->warp_x = x;
    r->warp_y = y;
}
static void rec_text(void *u, int on) {
    rec *r = u;
    r->text_input_calls++;
    r->text_input_last = on;
}
static int rec_box(void *u, const char *text, const char *cap, uint32_t fl) {
    rec *r = u;
    (void)cap; (void)fl;
    r->box_calls++;
    r->box_thread = SDL_GetCurrentThreadID();
    snprintf(r->box_text, sizeof r->box_text, "%s", text);
    return r->box_result;
}

static d2r_u32_host_services services_for(rec *r) {
    d2r_u32_host_services s;
    memset(&s, 0, sizeof s);
    s.user = r;
    s.toggle_fullscreen = rec_fullscreen;
    s.set_title = rec_title;
    s.set_game_size = rec_size;
    s.show_cursor = rec_cursor;
    s.warp_pointer = rec_warp;
    s.text_input = rec_text;
    s.message_box = rec_box;
    return s;
}

static d2r_u32_host *make(rec *r, d2r_u32_host_event_mode ev,
                          d2r_u32_host_text_mode text, int quit_after,
                          uint32_t box_timeout) {
    d2r_u32_host_config c;
    memset(&c, 0, sizeof c);
    c.events = ev;
    c.text = text;
    c.post_quit_after_close = quit_after;
    c.message_box_timeout_ms = box_timeout;
    d2r_u32_host_services s = services_for(r);
    d2r_u32_host *h = d2r_u32_host_create(&c, &s);
    d2r_host_view v;
    d2r_host_fit_view(1400, 1100, 640, 480, &v); /* 2x at (60,70) */
    d2r_u32_host_set_view(h, &v);
    return h;
}

/* Default-mode handle used by translator tests (PUSHED: direct feeding). */
static d2r_u32_host *make_pushed(rec *r) {
    return make(r, D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 1, 0);
}

/* ------------------------------------------------------------------ */
/* Event builders + drain                                               */
/* ------------------------------------------------------------------ */
static SDL_Event key_ev(int down, SDL_Scancode sc, SDL_Keycode key, int repeat) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.key = key;
    e.key.down = down != 0;
    e.key.repeat = repeat != 0;
    return e;
}
static SDL_Event text_ev(const char *t) {
    static char store[16][32];
    static int n;
    char *s = store[n++ % 16];
    snprintf(s, 32, "%s", t);
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = s;
    return e;
}
static SDL_Event motion_ev(float x, float y) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x;
    e.motion.y = y;
    return e;
}
static SDL_Event button_ev(int down, uint8_t button, float x, float y) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.button = button;
    e.button.down = down != 0;
    e.button.x = x;
    e.button.y = y;
    return e;
}
static SDL_Event wheel_ev(int32_t notches, float x, float y) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.integer_y = notches;
    e.wheel.mouse_x = x;
    e.wheel.mouse_y = y;
    return e;
}
static SDL_Event simple_ev(uint32_t type) {
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = type;
    return e;
}

static int feed(d2r_u32_host *h, SDL_Event e) {
    return d2r_u32_host_handle_sdl_event(h, &e);
}

static int drain(d2r_u32_host *h, d2r_host_msg *out, int max) {
    int n = 0;
    while (n < max && d2r_u32_host_peek(h, &out[n], 1)) n++;
    return n;
}

/* ------------------------------------------------------------------ */
/* 1. Pure helpers                                                      */
/* ------------------------------------------------------------------ */
static void test_helpers(void) {
    d2r_host_view v;
    CHECK(d2r_host_fit_view(1400, 1100, 640, 480, &v));
    int wx, wy, gx, gy;
    CHECK(d2r_u32_host_game_to_window(&v, 0, 0, &wx, &wy));
    CHECK_EQ(wx, 61); CHECK_EQ(wy, 71);       /* centre of the 2x2 block */
    CHECK(d2r_u32_host_game_to_window(&v, 639, 479, &wx, &wy));
    CHECK_EQ(wx, 60 + 1279); CHECK_EQ(wy, 70 + 959);
    /* round trip: every warped point maps back to the same game pixel */
    int ok = 1;
    for (int y = 0; y < 480; y += 17)
        for (int x = 0; x < 640; x += 13) {
            d2r_u32_host_game_to_window(&v, x, y, &wx, &wy);
            d2r_host_map_pointer(&v, wx, wy, &gx, &gy);
            if (gx != x || gy != y) ok = 0;
        }
    CHECK(ok);
    CHECK(d2r_u32_host_game_to_window(&v, -5, 9999, &wx, &wy)); /* clamps */
    CHECK_EQ(wx, 61); CHECK_EQ(wy, 70 + 959);
    d2r_host_view bad = v;
    bad.game_w = 0;
    CHECK(!d2r_u32_host_game_to_window(&bad, 0, 0, &wx, &wy));
    CHECK(!d2r_u32_host_game_to_window(NULL, 0, 0, &wx, &wy));

    CHECK_EQ(d2r_u32_host_cp1252_from_codepoint('A'), 'A');
    CHECK_EQ(d2r_u32_host_cp1252_from_codepoint(0xE9), 0xE9);
    CHECK_EQ(d2r_u32_host_cp1252_from_codepoint(0x20AC), 0x80);
    CHECK_EQ(d2r_u32_host_cp1252_from_codepoint(0x2122), 0x99);
    CHECK_EQ(d2r_u32_host_cp1252_from_codepoint(0x0178), 0x9F);
    CHECK(d2r_u32_host_cp1252_from_codepoint(0x0416) < 0);
    CHECK(d2r_u32_host_cp1252_from_codepoint(0x81) < 0);
    CHECK(d2r_u32_host_cp1252_from_codepoint(0x1F600) < 0);
}

/* ------------------------------------------------------------------ */
/* 2. Keyboard: lParam, held-key up/down sequencing, Alt context        */
/* ------------------------------------------------------------------ */
static void test_keys(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[16];

    /* 'A': down, two auto-repeats, up. Scan 0x1E, not extended. */
    CHECK_EQ(feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0)), 1);
    CHECK_EQ(feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 1)), 1);
    CHECK_EQ(feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 1)), 1);
    CHECK_EQ(feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0)), 1);
    CHECK_EQ(drain(h, m, 16), 4);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN); CHECK_EQ(m[0].wParam, 'A');
    CHECK_EQ(m[0].lParam, 0x001E0001u);               /* fresh press   */
    CHECK_EQ(m[1].lParam, 0x401E0001u);               /* prev-down set */
    CHECK_EQ(m[2].lParam, 0x401E0001u);
    CHECK_EQ(m[3].message, D2R_WM_KEYUP);
    CHECK_EQ(m[3].lParam, 0xC01E0001u);               /* up + prev     */
    CHECK_EQ(m[0].hwnd, 0u);

    /* Overlapping holds keep their order; each up carries its own scan. */
    feed(h, key_ev(1, SDL_SCANCODE_LEFT, SDLK_LEFT, 0));      /* extended */
    feed(h, key_ev(1, SDL_SCANCODE_SPACE, SDLK_SPACE, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LEFT, SDLK_LEFT, 0));
    feed(h, key_ev(0, SDL_SCANCODE_SPACE, SDLK_SPACE, 0));
    CHECK_EQ(drain(h, m, 16), 4);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN); CHECK_EQ(m[0].wParam, D2R_VK_LEFT);
    CHECK_EQ(m[0].lParam & 0x01000000u, 0x01000000u);
    CHECK_EQ(m[1].message, D2R_WM_KEYDOWN); CHECK_EQ(m[1].wParam, D2R_VK_SPACE);
    CHECK_EQ(m[2].message, D2R_WM_KEYUP);   CHECK_EQ(m[2].wParam, D2R_VK_LEFT);
    CHECK_EQ(m[2].lParam & 0x01000000u, 0x01000000u);
    CHECK_EQ(m[3].message, D2R_WM_KEYUP);   CHECK_EQ(m[3].wParam, D2R_VK_SPACE);

    /* A key-up with no tracked down (focus came back mid-hold) is dropped. */
    CHECK_EQ(feed(h, key_ev(0, SDL_SCANCODE_B, SDLK_B, 0)), 0);
    /* An unmapped key never reaches the guest. */
    CHECK_EQ(feed(h, key_ev(1, SDL_SCANCODE_UNKNOWN + 1, 0, 0)), 0);
    CHECK_EQ(drain(h, m, 16), 0);

    /* Alt context: Alt down is SYS with context; Alt+X SYS ctx; X up while
     * Alt held SYS ctx; Alt up SYS without ctx; X after Alt gone is plain. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_X, SDLK_X, 0));
    feed(h, key_ev(0, SDL_SCANCODE_X, SDLK_X, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_X, SDLK_X, 0));
    feed(h, key_ev(0, SDL_SCANCODE_X, SDLK_X, 0));
    CHECK_EQ(drain(h, m, 16), 6);
    CHECK_EQ(m[0].message, D2R_WM_SYSKEYDOWN); CHECK_EQ(m[0].wParam, D2R_VK_MENU);
    CHECK_EQ(m[0].lParam & 0x20000000u, 0x20000000u);
    CHECK_EQ(m[1].message, D2R_WM_SYSKEYDOWN); CHECK_EQ(m[1].wParam, 'X');
    CHECK_EQ(m[1].lParam & 0x20000000u, 0x20000000u);
    CHECK_EQ(m[2].message, D2R_WM_SYSKEYUP);   CHECK_EQ(m[2].wParam, 'X');
    CHECK_EQ(m[2].lParam & 0x20000000u, 0x20000000u);
    CHECK_EQ(m[3].message, D2R_WM_SYSKEYUP);   CHECK_EQ(m[3].wParam, D2R_VK_MENU);
    CHECK_EQ(m[3].lParam & 0x20000000u, 0u);
    CHECK_EQ(m[4].message, D2R_WM_KEYDOWN);
    CHECK_EQ(m[5].message, D2R_WM_KEYUP);
    CHECK_EQ(m[5].lParam & 0x20000000u, 0u);

    /* F10 is a SYS key even without Alt. */
    feed(h, key_ev(1, SDL_SCANCODE_F10, SDLK_F10, 0));
    feed(h, key_ev(0, SDL_SCANCODE_F10, SDLK_F10, 0));
    CHECK_EQ(drain(h, m, 16), 2);
    CHECK_EQ(m[0].message, D2R_WM_SYSKEYDOWN);
    CHECK_EQ(m[1].message, D2R_WM_SYSKEYUP);

    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.orphan_key_ups, 1); CHECK_EQ(st.unmapped_keys, 1);
    d2r_u32_host_destroy(h);
}

/* ------------------------------------------------------------------ */
/* 3. Host-owned combos + close/quit                                    */
/* ------------------------------------------------------------------ */
static void test_host_combos_and_quit(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[16];

    /* Alt+Enter: fullscreen once (repeats do not retoggle), swallowed down
     * and up; the Alt key itself still reaches the guest. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 1));
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    CHECK_EQ(r.fullscreen, 0); /* queued until main-thread service */
    d2r_u32_host_service(h);
    CHECK_EQ(r.fullscreen, 1);
    CHECK_EQ(drain(h, m, 16), 2);
    CHECK_EQ(m[0].message, D2R_WM_SYSKEYDOWN); CHECK_EQ(m[0].wParam, D2R_VK_MENU);
    CHECK_EQ(m[1].message, D2R_WM_SYSKEYUP);
    CHECK(!d2r_u32_host_quit_requested(h));

    /* Plain Enter is a normal key. */
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    CHECK_EQ(drain(h, m, 16), 2);
    CHECK_EQ(m[0].wParam, D2R_VK_RETURN);

    /* Alt+F4: WM_CLOSE then WM_QUIT exactly once; later close ignored. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_F4, SDLK_F4, 0));
    CHECK(d2r_u32_host_quit_requested(h));
    feed(h, simple_ev(SDL_EVENT_QUIT));
    feed(h, simple_ev(SDL_EVENT_WINDOW_CLOSE_REQUESTED));
    int n = drain(h, m, 16);
    CHECK_EQ(n, 3);                          /* Alt down, CLOSE, QUIT */
    CHECK_EQ(m[1].message, D2R_WM_CLOSE);
    CHECK_EQ(m[2].message, D2R_WM_QUIT);
    d2r_u32_host_destroy(h);

    /* Ctrl+Alt+Q closes; quit-after-close disabled leaves WM_QUIT to us. */
    memset(&r, 0, sizeof r);
    h = make(&r, D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 0, 0);
    feed(h, key_ev(1, SDL_SCANCODE_LCTRL, SDLK_LCTRL, 0));
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_Q, SDLK_Q, 0));
    n = drain(h, m, 16);
    CHECK_EQ(n, 3);
    CHECK_EQ(m[2].message, D2R_WM_CLOSE);
    CHECK(d2r_u32_host_quit_requested(h));
    d2r_u32_host_destroy(h);

    /* Window-close button alone. */
    memset(&r, 0, sizeof r);
    h = make_pushed(&r);
    feed(h, simple_ev(SDL_EVENT_WINDOW_CLOSE_REQUESTED));
    CHECK_EQ(drain(h, m, 16), 2);
    CHECK_EQ(m[0].message, D2R_WM_CLOSE);
    d2r_u32_host_destroy(h);
}

/* Every key the guest saw go down also went up (fresh downs vs ups per
 * VK, repeats ignored) and no up arrived without its down. */
static int keys_balanced(const d2r_host_msg *m, int n) {
    int held[256];
    memset(held, 0, sizeof held);
    for (int i = 0; i < n; i++) {
        uint32_t vk = m[i].wParam & 0xFFu;
        int down = m[i].message == D2R_WM_KEYDOWN ||
                   m[i].message == D2R_WM_SYSKEYDOWN;
        int up = m[i].message == D2R_WM_KEYUP ||
                 m[i].message == D2R_WM_SYSKEYUP;
        if (down && !(m[i].lParam & 0x40000000u)) held[vk]++;
        if (up && --held[vk] < 0) return 0;
    }
    for (int i = 0; i < 256; i++)
        if (held[i]) return 0;
    return 1;
}
static int count_vk(const d2r_host_msg *m, int n, uint32_t vk) {
    int c = 0;
    for (int i = 0; i < n; i++)
        if ((m[i].message == D2R_WM_KEYDOWN || m[i].message == D2R_WM_SYSKEYDOWN ||
             m[i].message == D2R_WM_KEYUP || m[i].message == D2R_WM_SYSKEYUP) &&
            m[i].wParam == vk)
            c++;
    return c;
}

/* A press is owned wholly by the host combo or wholly by the guest. */
static void test_combo_press_ownership(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[32];

    /* Enter reached the guest BEFORE Alt: its Alt-held repeat and its up
     * stay the guest's (no fullscreen, no stuck Enter). */
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 1));
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    int n = drain(h, m, 32);
    CHECK_EQ(n, 5);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN);    CHECK_EQ(m[0].wParam, D2R_VK_RETURN);
    CHECK_EQ(m[2].message, D2R_WM_SYSKEYDOWN); CHECK_EQ(m[2].wParam, D2R_VK_RETURN);
    CHECK_EQ(m[2].lParam & 0x40000000u, 0x40000000u);  /* repeat */
    CHECK_EQ(m[3].message, D2R_WM_SYSKEYUP);   CHECK_EQ(m[3].wParam, D2R_VK_RETURN);
    CHECK(keys_balanced(m, n));
    CHECK_EQ(r.fullscreen, 0);

    /* Same for F4: no close, the up is delivered. */
    feed(h, key_ev(1, SDL_SCANCODE_F4, SDLK_F4, 0));
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_F4, SDLK_F4, 1));
    feed(h, key_ev(0, SDL_SCANCODE_F4, SDLK_F4, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    n = drain(h, m, 32);
    CHECK(keys_balanced(m, n));
    CHECK_EQ(count_vk(m, n, 0x73u /* VK_F4 */), 3);
    CHECK(!d2r_u32_host_quit_requested(h));

    /* Delivered Enter + Alt, then focus loss: the safety net releases the
     * delivered Enter (it is not mistaken for a swallowed combo). */
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 1));
    feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
    n = drain(h, m, 32);
    CHECK(keys_balanced(m, n));
    CHECK_EQ(count_vk(m, n, D2R_VK_RETURN), 3);
    feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_GAINED));
    drain(h, m, 32);

    /* Swallowed Alt+Enter whose repeats continue after Alt is released:
     * still host-owned, nothing of Enter reaches the guest, one toggle. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 1));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 1));
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    n = drain(h, m, 32);
    CHECK(keys_balanced(m, n));
    CHECK_EQ(count_vk(m, n, D2R_VK_RETURN), 0);
    CHECK_EQ(r.fullscreen, 0); /* queued until main-thread service */
    d2r_u32_host_service(h);
    CHECK_EQ(r.fullscreen, 1);
    /* ...and the next plain press is an ordinary fresh key. */
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    n = drain(h, m, 32);
    CHECK_EQ(n, 2);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN); CHECK_EQ(m[0].lParam, 0x001C0001u);

    /* Alt+F4 swallowed, Alt released, F4 repeats then up: closes once and
     * no F4 message at all reaches the guest. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_F4, SDLK_F4, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_F4, SDLK_F4, 1));
    feed(h, key_ev(0, SDL_SCANCODE_F4, SDLK_F4, 0));
    n = drain(h, m, 32);
    CHECK(keys_balanced(m, n));
    CHECK_EQ(count_vk(m, n, 0x73u), 0);
    CHECK(d2r_u32_host_quit_requested(h));
    d2r_u32_host_destroy(h);
}

/* ------------------------------------------------------------------ */
/* 4. Pointer: window->game coords, buttons, MK flags, wheel, coalesce  */
/* ------------------------------------------------------------------ */
static void test_pointer(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[32];

    /* view: 2x at (60,70). Window (260,270) -> game (100,100). */
    feed(h, motion_ev(260.0f, 270.0f));
    CHECK_EQ(drain(h, m, 32), 1);
    CHECK_EQ(m[0].message, D2R_WM_MOUSEMOVE);
    CHECK_EQ(m[0].lParam, d2r_host_point_lparam(100, 100));
    CHECK_EQ(m[0].wParam, 0u);
    CHECK_EQ(m[0].pt_x, 100); CHECK_EQ(m[0].pt_y, 100);

    /* Bars clamp to the edge (the Win32 cursor sticks at the client edge). */
    feed(h, motion_ev(-50.5f, 5000.0f));
    CHECK_EQ(drain(h, m, 32), 1);
    CHECK_EQ(m[0].lParam, d2r_host_point_lparam(0, 479));

    /* Consecutive motion coalesces into the last queued WM_MOUSEMOVE. */
    feed(h, motion_ev(100.0f, 100.0f));
    feed(h, motion_ev(160.0f, 170.0f));
    feed(h, motion_ev(260.0f, 270.0f));
    CHECK_EQ(drain(h, m, 32), 1);
    CHECK_EQ(m[0].lParam, d2r_host_point_lparam(100, 100));
    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.coalesced, 2);

    /* Buttons carry their own MK bit on down, not on up. */
    feed(h, button_ev(1, SDL_BUTTON_LEFT, 260.0f, 270.0f));
    feed(h, motion_ev(262.0f, 272.0f));
    feed(h, button_ev(1, SDL_BUTTON_RIGHT, 262.0f, 272.0f));
    feed(h, button_ev(0, SDL_BUTTON_LEFT, 262.0f, 272.0f));
    feed(h, button_ev(0, SDL_BUTTON_RIGHT, 262.0f, 272.0f));
    feed(h, button_ev(1, SDL_BUTTON_MIDDLE, 262.0f, 272.0f));
    feed(h, button_ev(0, SDL_BUTTON_MIDDLE, 262.0f, 272.0f));
    int n = drain(h, m, 32);
    CHECK_EQ(n, 7);
    CHECK_EQ(m[0].message, D2R_WM_LBUTTONDOWN); CHECK_EQ(m[0].wParam, D2R_MK_LBUTTON);
    CHECK_EQ(m[1].message, D2R_WM_MOUSEMOVE);   CHECK_EQ(m[1].wParam, D2R_MK_LBUTTON);
    CHECK_EQ(m[1].lParam, d2r_host_point_lparam(101, 101));
    CHECK_EQ(m[2].message, D2R_WM_RBUTTONDOWN);
    CHECK_EQ(m[2].wParam, D2R_MK_LBUTTON | D2R_MK_RBUTTON);
    CHECK_EQ(m[3].message, D2R_WM_LBUTTONUP);   CHECK_EQ(m[3].wParam, D2R_MK_RBUTTON);
    CHECK_EQ(m[4].message, D2R_WM_RBUTTONUP);   CHECK_EQ(m[4].wParam, 0u);
    CHECK_EQ(m[5].message, D2R_WM_MBUTTONDOWN); CHECK_EQ(m[5].wParam, D2R_MK_MBUTTON);
    CHECK_EQ(m[6].message, D2R_WM_MBUTTONUP);

    /* Held Shift/Ctrl show up in MK_ flags (tracked, not polled). */
    feed(h, key_ev(1, SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RCTRL, SDLK_RCTRL, 0));
    feed(h, button_ev(1, SDL_BUTTON_LEFT, 260.0f, 270.0f));
    feed(h, button_ev(0, SDL_BUTTON_LEFT, 260.0f, 270.0f));
    n = drain(h, m, 32);
    CHECK_EQ(n, 4);
    CHECK_EQ(m[2].wParam, D2R_MK_LBUTTON | D2R_MK_SHIFT | D2R_MK_CONTROL);
    CHECK_EQ(m[3].wParam, D2R_MK_SHIFT | D2R_MK_CONTROL);
    feed(h, key_ev(0, SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, 0));
    feed(h, key_ev(0, SDL_SCANCODE_RCTRL, SDLK_RCTRL, 0));
    drain(h, m, 32);

    /* A click on a letterbox bar is host chrome: down and its up vanish;
     * motion afterwards is unaffected. A stray up is dropped too. */
    CHECK_EQ(feed(h, button_ev(1, SDL_BUTTON_LEFT, 10.0f, 10.0f)), 0);
    CHECK_EQ(feed(h, button_ev(0, SDL_BUTTON_LEFT, 260.0f, 270.0f)), 0);
    CHECK_EQ(feed(h, button_ev(0, SDL_BUTTON_LEFT, 260.0f, 270.0f)), 0);
    CHECK_EQ(drain(h, m, 32), 0);
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.outside_clicks, 1);
    /* X buttons are not forwarded. */
    CHECK_EQ(feed(h, button_ev(1, SDL_BUTTON_X1, 260.0f, 270.0f)), 0);

    /* Wheel: 120 per notch, positive away from the user, 16-bit wrap. */
    feed(h, wheel_ev(2, 260.0f, 270.0f));
    feed(h, wheel_ev(-1, 260.0f, 270.0f));
    CHECK_EQ(feed(h, wheel_ev(0, 260.0f, 270.0f)), 0);
    CHECK_EQ(drain(h, m, 32), 2);
    CHECK_EQ(m[0].message, D2R_WM_MOUSEWHEEL);
    CHECK_EQ(m[0].wParam, d2r_host_wheel_wparam(240, 0));
    CHECK_EQ(m[1].wParam, d2r_host_wheel_wparam(-120, 0));
    CHECK_EQ((int16_t)(m[1].wParam >> 16), -120);
    CHECK_EQ(m[0].lParam, d2r_host_point_lparam(100, 100));

    /* Fractional smooth scroll (trackpad / Magic Mouse) accumulates until a notch. */
    SDL_Event smooth = wheel_ev(0, 260.0f, 270.0f);
    smooth.wheel.y = 0.4f;
    CHECK_EQ(feed(h, smooth), 0);
    smooth.wheel.y = 0.4f;
    CHECK_EQ(feed(h, smooth), 0);
    smooth.wheel.y = 0.4f;
    CHECK_EQ(feed(h, smooth), 1);
    CHECK_EQ(drain(h, m, 32), 1);
    CHECK_EQ(m[0].message, D2R_WM_MOUSEWHEEL);
    CHECK_EQ(m[0].wParam, d2r_host_wheel_wparam(120, 0));
    smooth.wheel.y = -0.6f; /* direction flip resets remainder */
    CHECK_EQ(feed(h, smooth), 0);
    smooth.wheel.y = -0.6f;
    CHECK_EQ(feed(h, smooth), 1);
    CHECK_EQ(drain(h, m, 32), 1);
    CHECK_EQ((int16_t)(m[0].wParam >> 16), -120);

    /* Without a view the pointer passes through unmapped (still clamped
     * nowhere): events must not crash or be dropped. */
    d2r_u32_host *nv = d2r_u32_host_create(NULL, NULL);
    CHECK_EQ(d2r_u32_host_handle_sdl_event(nv, &(SDL_Event){ .type = SDL_EVENT_QUIT }), -1);
    d2r_u32_host_destroy(nv);
    d2r_u32_host_destroy(h);
}

/* ------------------------------------------------------------------ */
/* 5. Focus: held keys/buttons are released before deactivation          */
/* ------------------------------------------------------------------ */
static void test_focus(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[32];

    /* The window is assumed active at start (the shim announces activation
     * itself on ShowWindow), so a first "gained" is a duplicate. */
    CHECK_EQ(feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_GAINED)), 0);
    CHECK_EQ(drain(h, m, 32), 0);

    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, button_ev(1, SDL_BUTTON_LEFT, 260.0f, 270.0f));
    drain(h, m, 32);

    feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
    int n = drain(h, m, 32);
    CHECK_EQ(n, 5);
    /* non-Alt keys first (keeps their context bit), then Alt, then button */
    CHECK_EQ(m[0].message, D2R_WM_SYSKEYUP); CHECK_EQ(m[0].wParam, 'A');
    CHECK_EQ(m[0].lParam & 0x20000000u, 0x20000000u);
    CHECK_EQ(m[1].message, D2R_WM_SYSKEYUP); CHECK_EQ(m[1].wParam, D2R_VK_MENU);
    CHECK_EQ(m[2].message, D2R_WM_LBUTTONUP); CHECK_EQ(m[2].wParam, 0u);
    CHECK_EQ(m[3].message, D2R_WM_ACTIVATE); CHECK_EQ(m[3].wParam, D2R_WA_INACTIVE);
    CHECK_EQ(m[4].message, D2R_WM_KILLFOCUS);
    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.focus_releases, 3);

    /* SDL's own key-ups after focus loss are orphans now: dropped. */
    CHECK_EQ(feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0)), 0);
    CHECK_EQ(feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST)), 1);   /* no-op */
    CHECK_EQ(drain(h, m, 32), 0);

    CHECK_EQ(feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_GAINED)), 1);
    CHECK_EQ(drain(h, m, 32), 2);
    CHECK_EQ(m[0].message, D2R_WM_ACTIVATE); CHECK_EQ(m[0].wParam, D2R_WA_ACTIVE);
    CHECK_EQ(m[1].message, D2R_WM_SETFOCUS);

    /* Regained focus: the key can go down again with a fresh (non-repeat)
     * lParam, i.e. the prev-down bit did not leak across the release. */
    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    n = drain(h, m, 32);
    CHECK_EQ(n, 1);
    CHECK_EQ(m[0].lParam, 0x001E0001u);

    /* App lifecycle maps to the same transitions. */
    feed(h, simple_ev(SDL_EVENT_WILL_ENTER_BACKGROUND));
    n = drain(h, m, 32);
    CHECK_EQ(n, 3); /* KEYUP A, ACTIVATE(0), KILLFOCUS */
    CHECK_EQ(m[0].message, D2R_WM_KEYUP);
    feed(h, simple_ev(SDL_EVENT_DID_ENTER_FOREGROUND));
    CHECK_EQ(drain(h, m, 32), 2);
    d2r_u32_host_destroy(h);
}

/* ------------------------------------------------------------------ */
/* 6. Text: SYNTH ignores it; HOST bundles key-down + WM_CHAR atomically */
/* ------------------------------------------------------------------ */
static void test_text(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                           D2R_U32_HOST_TEXT_SYNTH, 1, 0);
    d2r_host_msg m[32];
    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK_EQ(feed(h, text_ev("a")), 0);
    CHECK_EQ(drain(h, m, 32), 1);   /* key-down went straight out, no WM_CHAR */
    d2r_u32_host_service(h);
    CHECK_EQ(r.text_input_calls, 0);
    d2r_u32_host_destroy(h);

    memset(&r, 0, sizeof r);
    h = make(&r, D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_HOST, 1, 0);
    d2r_u32_host_service(h);
    CHECK_EQ(r.text_input_calls, 1); CHECK_EQ(r.text_input_last, 1);
    d2r_u32_host_service(h);
    CHECK_EQ(r.text_input_calls, 1);      /* enabled once */

    /* A text key is held back until its text (or anything else) arrives. */
    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK_EQ(drain(h, m, 32), 0);
    feed(h, text_ev("a"));
    int n = drain(h, m, 32);
    CHECK_EQ(n, 2);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN);
    CHECK_EQ(m[1].message, D2R_WM_CHAR); CHECK_EQ(m[1].wParam, 'a');
    CHECK_EQ(m[1].lParam, m[0].lParam);               /* same scan/flags */

    /* Key-up flushes nothing extra; held key is up in order. */
    feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK_EQ(drain(h, m, 32), 1);

    /* A text key whose text never comes is flushed by the next event ... */
    feed(h, key_ev(1, SDL_SCANCODE_B, SDLK_B, 0));
    feed(h, motion_ev(260.0f, 270.0f));
    n = drain(h, m, 32);
    CHECK_EQ(n, 2);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN); CHECK_EQ(m[1].message, D2R_WM_MOUSEMOVE);
    /* ... and by service() when nothing follows. */
    feed(h, key_ev(0, SDL_SCANCODE_B, SDLK_B, 0));
    drain(h, m, 32);
    feed(h, key_ev(1, SDL_SCANCODE_C, SDLK_C, 0));
    CHECK_EQ(drain(h, m, 32), 0);
    d2r_u32_host_service(h);
    CHECK_EQ(drain(h, m, 32), 1);
    feed(h, key_ev(0, SDL_SCANCODE_C, SDLK_C, 0));
    drain(h, m, 32);

    /* Non-text keys (Enter, arrows) are never staged. */
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    CHECK_EQ(drain(h, m, 32), 1);
    feed(h, key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    drain(h, m, 32);
    /* Ctrl+letter is not staged either (no text expected). */
    feed(h, key_ev(1, SDL_SCANCODE_LCTRL, SDLK_LCTRL, 0));
    feed(h, key_ev(1, SDL_SCANCODE_S, SDLK_S, 0));
    CHECK_EQ(drain(h, m, 32), 2);
    feed(h, key_ev(0, SDL_SCANCODE_S, SDLK_S, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LCTRL, SDLK_LCTRL, 0));
    drain(h, m, 32);

    /* CP1252 text; unrepresentable codepoints are counted and dropped. */
    feed(h, text_ev("\xC3\xA9"));            /* U+00E9 */
    feed(h, text_ev("\xE2\x82\xAC"));        /* U+20AC */
    feed(h, text_ev("\xD0\x96"));            /* U+0416: not CP1252 */
    feed(h, text_ev("hi"));
    n = drain(h, m, 32);
    CHECK_EQ(n, 4);
    CHECK_EQ(m[0].wParam, 0xE9); CHECK_EQ(m[1].wParam, 0x80);
    CHECK_EQ(m[2].wParam, 'h');  CHECK_EQ(m[3].wParam, 'i');
    CHECK(m[0].lParam != 0u);                /* carries the last key's lParam */
    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.dropped_chars, 1);

    /* Left-Alt held: text becomes WM_SYSCHAR. */
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_X, SDLK_X, 0));
    feed(h, text_ev("x"));
    n = drain(h, m, 32);
    CHECK_EQ(n, 3);
    CHECK_EQ(m[1].message, D2R_WM_SYSKEYDOWN);
    CHECK_EQ(m[2].message, D2R_WM_SYSCHAR);
    feed(h, key_ev(0, SDL_SCANCODE_X, SDLK_X, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    (void)drain(h, m, 32);

    /* Right-Alt (AltGr) held: text remains WM_CHAR on European layouts. */
    feed(h, key_ev(1, SDL_SCANCODE_RALT, SDLK_RALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_2, SDLK_2, 0));
    feed(h, text_ev("@"));
    n = drain(h, m, 32);
    CHECK_EQ(n, 3);
    CHECK_EQ(m[2].message, D2R_WM_CHAR);
    CHECK_EQ(m[2].wParam, '@');
    d2r_u32_host_destroy(h);
    CHECK_EQ(r.text_input_last, 0);          /* disabled on destroy */
}

/* ------------------------------------------------------------------ */
/* 7. Ring overflow never loses a release                               */
/* ------------------------------------------------------------------ */
static void test_overflow(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make_pushed(&r);
    d2r_host_msg m[D2R_HOST_MSG_MAX + 8];

    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    feed(h, button_ev(1, SDL_BUTTON_LEFT, 260.0f, 270.0f));
    /* Fill the ring with unmergeable messages (alternating move/wheel). */
    for (int i = 0; i < 600; i++) {
        feed(h, wheel_ev(1, 260.0f, 270.0f));
    }
    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK(st.dropped > 0);

    /* Releases cannot be queued yet; the key/button stay logically held. */
    feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0));
    feed(h, button_ev(0, SDL_BUTTON_LEFT, 260.0f, 270.0f));

    /* Guest drains; the next service() retries both releases. */
    int n = drain(h, m, D2R_HOST_MSG_MAX + 8);
    CHECK_EQ(n, (int)D2R_HOST_MSG_MAX);
    d2r_u32_host_service(h);
    n = drain(h, m, 8);
    CHECK_EQ(n, 2);
    CHECK((m[0].message == D2R_WM_KEYUP && m[1].message == D2R_WM_LBUTTONUP) ||
          (m[1].message == D2R_WM_KEYUP && m[0].message == D2R_WM_LBUTTONUP));
    /* A second service posts nothing more. */
    d2r_u32_host_service(h);
    CHECK_EQ(drain(h, m, 8), 0);
    d2r_u32_host_destroy(h);
}

/* Independently reproduced round3 overflow: losing a repeat must not
 * erase the release obligation of the original delivered down. Exercise
 * direct SYNTH, HOST staged flush and HOST text-bundle rejection. */
static void test_repeat_overflow(void) {
    for (int route = 0; route < 3; route++) {
        for (int focus = 0; focus < 2; focus++) {
            rec r = {0};
            d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                route ? D2R_U32_HOST_TEXT_HOST : D2R_U32_HOST_TEXT_SYNTH, 1, 0);
            SDL_Scancode sc = route ? SDL_SCANCODE_A : SDL_SCANCODE_RETURN;
            SDL_Keycode kc = route ? SDLK_A : SDLK_RETURN;
            uint32_t vk = route ? 'A' : D2R_VK_RETURN;
            d2r_host_msg m[D2R_HOST_MSG_MAX + 8], filler = {0};
            feed(h, key_ev(1, sc, kc, 0));
            d2r_u32_host_service(h);
            CHECK_EQ(drain(h, m, 8), 1);
            CHECK_EQ(m[0].message, D2R_WM_KEYDOWN);
            CHECK_EQ(m[0].wParam, vk);
            for (unsigned i = 0; i < D2R_HOST_MSG_MAX; i++)
                CHECK(d2r_u32_host_post(h, &filler));
            feed(h, key_ev(1, sc, kc, 1));
            if (route == 2) feed(h, text_ev("a"));
            else d2r_u32_host_service(h);
            /* Release while STILL full, so service must retry it later. */
            if (focus) feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
            else feed(h, key_ev(0, sc, kc, 0));
            CHECK_EQ(drain(h, m, D2R_HOST_MSG_MAX + 8), D2R_HOST_MSG_MAX);
            d2r_u32_host_service(h);
            CHECK_EQ(drain(h, m, 8), 1);
            CHECK_EQ(m[0].message, D2R_WM_KEYUP);
            CHECK_EQ(m[0].wParam, vk);
            CHECK((m[0].lParam & 0xC0000000u) == 0xC0000000u);
            feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
            int n = drain(h, m, 8);
            CHECK_EQ(count_vk(m, n, vk), 0);
            d2r_u32_host_stats st;
            d2r_u32_host_get_stats(h, &st);
            CHECK_EQ(st.orphan_key_ups, 0);
            CHECK(st.dropped > 0);
            d2r_u32_host_destroy(h);
        }
    }
}

/* Guest SetCursorPos races with focus releases and queued-release retries.
 * TSan checks synchronization; lParam/pt checks enforce one snapshot. */
typedef struct cursor_job {
    d2r_user32_backend be;
    SDL_AtomicInt start;
} cursor_job;
static int cursor_writer(void *arg) {
    cursor_job *j = arg;
    while (!SDL_GetAtomicInt(&j->start)) SDL_Delay(0);
    for (int i = 0; i < 100000; i++)
        j->be.set_cursor_pos(j->be.user, i % 640, i % 480);
    return 0;
}
static void test_cursor_release_concurrency(void) {
    rec r = {0};
    d2r_u32_host *h = make_pushed(&r);
    cursor_job j = {0};
    d2r_u32_host_backend(h, &j.be);
    SDL_Thread *t = SDL_CreateThread(cursor_writer, "cursor-writer", &j);
    CHECK(t != NULL);
    if (!t) { d2r_u32_host_destroy(h); return; }
    SDL_SetAtomicInt(&j.start, 1);
    d2r_host_msg m[D2R_HOST_MSG_MAX + 8], filler = {0};
    int ups = 0, coherent = 1;
    for (int i = 0; i < 1000; i++) {
        feed(h, button_ev(1, SDL_BUTTON_LEFT, 260.0f, 270.0f));
        drain(h, m, 8);
        if (i % 2) {
            for (unsigned n = 0; n < D2R_HOST_MSG_MAX; n++)
                d2r_u32_host_post(h, &filler);
        }
        feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
        int n = drain(h, m, D2R_HOST_MSG_MAX + 8);
        for (int k = 0; k < n; k++) if (m[k].message == D2R_WM_LBUTTONUP) {
            ups++;
            coherent &= m[k].lParam == d2r_host_point_lparam(m[k].pt_x, m[k].pt_y);
        }
        d2r_u32_host_service(h);
        n = drain(h, m, 8);
        for (int k = 0; k < n; k++) if (m[k].message == D2R_WM_LBUTTONUP) {
            ups++;
            coherent &= m[k].lParam == d2r_host_point_lparam(m[k].pt_x, m[k].pt_y);
        }
    }
    SDL_WaitThread(t, NULL);
    CHECK_EQ(ups, 1000);
    CHECK(coherent);
    d2r_u32_host_destroy(h);
}

/* Text beyond one bundle (48 messages) is counted, never silently cut. */
static void test_long_text(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                           D2R_U32_HOST_TEXT_HOST, 1, 0);
    d2r_host_msg m[80];
    static char text[61];
    for (int i = 0; i < 60; i++) text[i] = (char)('a' + i % 26);
    text[60] = 0;
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = text;

    CHECK_EQ(feed(h, e), 1);                     /* IME-style commit      */
    int n = drain(h, m, 80);
    CHECK_EQ(n, 48);
    CHECK_EQ(m[0].wParam, 'a'); CHECK_EQ(m[47].wParam, (uint32_t)('a' + 47 % 26));
    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.dropped_chars, 12);

    /* with a held-back key-down in the same bundle: 1 + 47 chars, 13 lost */
    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK_EQ(feed(h, e), 1);
    n = drain(h, m, 80);
    CHECK_EQ(n, 48);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN);
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.dropped_chars, 12 + 13);
    feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK_EQ(drain(h, m, 80), 1);
    d2r_u32_host_destroy(h);
}

/* PUSHED: SDL may run SDL_AppEvent (here: an event thread) concurrently
 * with SDL_AppIterate (here: this thread's service()) while a guest thread
 * drains. Under TSan this is the race check for the event-side state; the
 * functional check is that every key/button the guest saw go down came
 * back up. */
typedef struct conc_job {
    d2r_u32_host *h;
    SDL_AtomicInt stop, events_done, consumed;
    d2r_host_msg *seen;
    int nseen, cap;
} conc_job;

static int conc_event_thread(void *p) {
    conc_job *j = p;
    for (int i = 0; i < 400; i++) {
        /* keep the 512-slot ring from overflowing under sanitizers */
        for (;;) {
            d2r_u32_host_stats st;
            d2r_u32_host_get_stats(j->h, &st);
            if (st.posted - (uint32_t)SDL_GetAtomicInt(&j->consumed) < 256u) break;
            SDL_Delay(0);
        }
        SDL_Scancode sc = (SDL_Scancode)(SDL_SCANCODE_A + i % 26);
        SDL_Keycode kc = (SDL_Keycode)(SDLK_A + i % 26);
        d2r_u32_host *h = j->h;
        SDL_Event e = key_ev(1, sc, kc, 0);
        d2r_u32_host_handle_sdl_event(h, &e);
        e = text_ev("x");
        d2r_u32_host_handle_sdl_event(h, &e);
        e = key_ev(1, sc, kc, 1);
        d2r_u32_host_handle_sdl_event(h, &e);
        e = button_ev(1, SDL_BUTTON_LEFT, 300.0f, 300.0f);
        d2r_u32_host_handle_sdl_event(h, &e);
        if (i % 7 == 0) { /* Alt+Enter mid-hold */
            e = key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0);
            d2r_u32_host_handle_sdl_event(h, &e);
            e = key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0);
            d2r_u32_host_handle_sdl_event(h, &e);
            e = key_ev(0, SDL_SCANCODE_RETURN, SDLK_RETURN, 0);
            d2r_u32_host_handle_sdl_event(h, &e);
            e = key_ev(0, SDL_SCANCODE_LALT, SDLK_LALT, 0);
            d2r_u32_host_handle_sdl_event(h, &e);
        }
        if (i % 11 == 0) {
            e = simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST);
            d2r_u32_host_handle_sdl_event(h, &e);
            e = simple_ev(SDL_EVENT_WINDOW_FOCUS_GAINED);
            d2r_u32_host_handle_sdl_event(h, &e);
        }
        e = key_ev(0, sc, kc, 0);
        d2r_u32_host_handle_sdl_event(h, &e);
        e = button_ev(0, SDL_BUTTON_LEFT, 300.0f, 300.0f);
        d2r_u32_host_handle_sdl_event(h, &e);
    }
    SDL_SetAtomicInt(&j->events_done, 1);
    return 0;
}
static int conc_guest_thread(void *p) {
    conc_job *j = p;
    d2r_host_msg msg;
    for (;;) {
        if (d2r_u32_host_peek(j->h, &msg, 1)) {
            if (j->nseen < j->cap) j->seen[j->nseen++] = msg;
            SDL_AddAtomicInt(&j->consumed, 1);
            continue;
        }
        if (SDL_GetAtomicInt(&j->stop)) break;
        SDL_Delay(0);
    }
    return 0;
}

/* Proves toggle_fullscreen runs with no host lock held: another thread's
 * event translation (ev_lock -> lock) must complete during the callback. */
typedef struct probe {
    d2r_u32_host *h;
    int calls, blocked;
    SDL_Thread *late;    /* still blocked when the callback gave up */
} probe;
static int probe_service(void *p) {
    SDL_Event e = simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST);
    d2r_u32_host_handle_sdl_event(((probe *)p)->h, &e);
    return 0;
}
static void probe_fullscreen(void *u) {
    probe *pr = u;
    pr->calls++;
    SDL_Thread *t = SDL_CreateThread(probe_service, "probe", pr);
    /* bounded: with a host lock held here the thread could not finish
     * until this callback returned */
    int done = 0;
    for (int i = 0; i < 1000 && !done; i++) {
        SDL_Delay(1);
        done = SDL_GetThreadState(t) == SDL_THREAD_COMPLETE;
    }
    if (done) {
        SDL_WaitThread(t, NULL);
    } else {        /* joined after the callback returns, so no hang */
        pr->blocked++;
        pr->late = t;
    }
}

static void test_pushed_concurrency(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                           D2R_U32_HOST_TEXT_HOST, 1, 0);
    static d2r_host_msg seen[20000];
    conc_job j;
    memset(&j, 0, sizeof j);
    j.h = h;
    j.seen = seen;
    j.cap = (int)(sizeof seen / sizeof seen[0]);
    SDL_Thread *g = SDL_CreateThread(conc_guest_thread, "guest", &j);
    SDL_Thread *ev = SDL_CreateThread(conc_event_thread, "sdl-event", &j);
    while (!SDL_GetAtomicInt(&j.events_done)) d2r_u32_host_service(h);
    SDL_WaitThread(ev, NULL);
    d2r_u32_host_service(h);               /* flush anything still staged */
    SDL_SetAtomicInt(&j.stop, 1);
    SDL_WaitThread(g, NULL);
    d2r_host_msg rest[64];
    int extra = drain(h, rest, 64);
    for (int i = 0; i < extra && j.nseen < j.cap; i++) j.seen[j.nseen++] = rest[i];

    d2r_u32_host_stats st;
    d2r_u32_host_get_stats(h, &st);
    CHECK_EQ(st.dropped, 0);               /* guest kept up: no ring loss */
    CHECK(j.nseen < j.cap);
    CHECK(keys_balanced(j.seen, j.nseen));
    int bdown = 0, bup = 0, chars = 0;
    for (int i = 0; i < j.nseen; i++) {
        if (j.seen[i].message == D2R_WM_LBUTTONDOWN) bdown++;
        if (j.seen[i].message == D2R_WM_LBUTTONUP) bup++;
        if (j.seen[i].message == D2R_WM_CHAR) chars++;
    }
    CHECK_EQ(bdown, 400); CHECK_EQ(bup, 400);
    CHECK_EQ(chars, 400);
    CHECK_EQ(count_vk(j.seen, j.nseen, D2R_VK_RETURN), 0);
    CHECK_EQ(r.fullscreen_thread, SDL_GetCurrentThreadID());
    CHECK_EQ(r.fullscreen, 58);             /* i % 7 == 0 for i < 400 */
    d2r_u32_host_destroy(h);

    /* No lock is held across toggle_fullscreen. */
    probe pr;
    memset(&pr, 0, sizeof pr);
    d2r_u32_host_config c;
    memset(&c, 0, sizeof c);
    c.events = D2R_U32_HOST_EVENTS_PUSHED;
    d2r_u32_host_services sv;
    memset(&sv, 0, sizeof sv);
    sv.user = &pr;
    sv.toggle_fullscreen = probe_fullscreen;
    h = d2r_u32_host_create(&c, &sv);
    pr.h = h;
    feed(h, key_ev(1, SDL_SCANCODE_LALT, SDLK_LALT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_RETURN, SDLK_RETURN, 0));
    CHECK_EQ(pr.calls, 0);
    d2r_u32_host_service(h);
    if (pr.late) SDL_WaitThread(pr.late, NULL);
    CHECK_EQ(pr.calls, 1);
    CHECK_EQ(pr.blocked, 0);
    d2r_u32_host_destroy(h);
}

/* ------------------------------------------------------------------ */
/* 8. Event ownership against the real SDL queue                        */
/* ------------------------------------------------------------------ */
static void test_event_ownership(void) {
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host_stats st;
    d2r_host_msg m[8];

    /* PUSHED: SDL's queue belongs to SDL; pump() must leave it alone. */
    d2r_u32_host *push = make_pushed(&r);
    SDL_Event e = key_ev(1, SDL_SCANCODE_A, SDLK_A, 0);
    CHECK(SDL_PushEvent(&e));
    d2r_u32_host_pump(push);
    CHECK(SDL_HasEvent(SDL_EVENT_KEY_DOWN));
    CHECK_EQ(drain(push, m, 8), 0);
    d2r_u32_host_get_stats(push, &st);
    CHECK_EQ(st.refused_polls, 1);
    /* ...but service() is the legal per-iteration hook there. */
    d2r_u32_host_service(push);
    d2r_u32_host_get_stats(push, &st);
    CHECK_EQ(st.refused_polls, 1);
    d2r_u32_host_destroy(push);

    /* POLLED: pump() drains SDL; a foreign SDL_AppEvent-style push is
     * refused instead of double-translating. */
    d2r_u32_host *poll = make(&r, D2R_U32_HOST_EVENTS_POLLED,
                              D2R_U32_HOST_TEXT_SYNTH, 1, 0);
    CHECK_EQ(d2r_u32_host_handle_sdl_event(poll, &e), -1);
    d2r_u32_host_pump(poll);
    CHECK(!SDL_HasEvent(SDL_EVENT_KEY_DOWN));
    CHECK_EQ(drain(poll, m, 8), 1);
    CHECK_EQ(m[0].message, D2R_WM_KEYDOWN); CHECK_EQ(m[0].wParam, 'A');
    d2r_u32_host_get_stats(poll, &st);
    CHECK_EQ(st.refused_events, 1);
    CHECK_EQ(st.refused_polls, 0);

    /* Held-back text key is flushed at the end of a polled drain. */
    d2r_u32_host_destroy(poll);
    rec r2; memset(&r2, 0, sizeof r2);
    poll = make(&r2, D2R_U32_HOST_EVENTS_POLLED, D2R_U32_HOST_TEXT_HOST, 1, 0);
    e = key_ev(1, SDL_SCANCODE_B, SDLK_B, 0);
    SDL_PushEvent(&e);
    d2r_u32_host_pump(poll);
    CHECK_EQ(drain(poll, m, 8), 1);
    d2r_u32_host_destroy(poll);
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
}

/* ------------------------------------------------------------------ */
/* 9. End to end through the real USER32 shim                           */
/* ------------------------------------------------------------------ */
#define GUEST_BASE 0x01000000u
#define GUEST_SPAN 0x00100000u
#define GS(x) (GUEST_BASE + (x))
static d2r_memory *g_mem;

static void guest_write_str(uint32_t addr, const char *s) {
    for (uint32_t i = 0;; i++) {
        d2r_store8(g_mem, addr + i, (uint8_t)s[i], 0);
        if (s[i] == 0) break;
    }
}
static uint32_t m32(uint32_t a) { return d2r_load32(g_mem, a, 0); }

static uint32_t make_window(void) {
    guest_write_str(GS(0x100), "D2WINDOW");
    d2r_store32(g_mem, GS(0x40) + 0, 3, 0);
    d2r_store32(g_mem, GS(0x40) + 4, FAKE_WNDPROC, 0);
    d2r_store32(g_mem, GS(0x40) + 36, GS(0x100), 0);
    d2r_ATOM atom = d2r_RegisterClassA(g_mem, GS(0x40));
    guest_write_str(GS(0x180), "Diablo II");
    return d2r_CreateWindowExA(g_mem, 0, atom, GS(0x180),
                               D2R_WS_OVERLAPPEDWINDOW | D2R_WS_VISIBLE,
                               0, 0, 648, 526, 0, 0, 0, 0);
}

static int guest_peek(uint32_t *msg, uint32_t *wp, uint32_t *lp) {
    if (!d2r_PeekMessageA(g_mem, GS(0x300), 0, 0, 0, D2R_PM_REMOVE)) return 0;
    *msg = m32(GS(0x300) + 4);
    *wp = m32(GS(0x300) + 8);
    *lp = m32(GS(0x300) + 12);
    return 1;
}

typedef struct push_job {
    d2r_u32_host *h;
    SDL_Event e;
    uint32_t delay_ms;
} push_job;
static int push_thread(void *p) {
    push_job *j = p;
    SDL_Delay(j->delay_ms);
    d2r_u32_host_handle_sdl_event(j->h, &j->e);
    return 0;
}

typedef struct svc_job {
    d2r_u32_host *h;
    SDL_AtomicInt stop;
} svc_job;
static int service_thread(void *p) {
    svc_job *j = p;
    while (!SDL_GetAtomicInt(&j->stop)) {
        d2r_u32_host_service(j->h);
        SDL_Delay(1);
    }
    return 0;
}

static void test_shim_end_to_end(void) {
    rec r; memset(&r, 0, sizeof r);
    d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                           D2R_U32_HOST_TEXT_SYNTH, 1, 0);
    d2r_user32_reset();
    d2r_u32_host_install(h);
    g_ncalls = 0;
    uint32_t hwnd = make_window();
    CHECK(hwnd != 0);

    /* Guest-thread calls queued their effect; the main thread applies it. */
    CHECK_EQ(r.title_calls, 0);
    d2r_u32_host_service(h);
    CHECK_EQ(r.title_calls, 1); CHECK(strcmp(r.title, "Diablo II") == 0);
    /* shim frame math: 648x526 overlapped window -> 640x500 client */
    CHECK_EQ(r.size_calls, 1); CHECK_EQ(r.size_w, 640); CHECK_EQ(r.size_h, 500);
    d2r_u32_host_service(h);
    CHECK_EQ(r.title_calls, 1);                     /* applied once */

    /* Client rect is what the guest asked for (or the view's game size when
     * it asked for nothing), never the host window size. */
    CHECK(d2r_GetClientRect(g_mem, hwnd, GS(0x340)));
    CHECK_EQ(m32(GS(0x340) + 8), 640u); CHECK_EQ(m32(GS(0x340) + 12), 500u);

    /* Pointer: motion -> WM_MOUSEMOVE with game coords, GetCursorPos agrees;
     * SetCursorPos is a main-thread warp in WINDOW pixels. */
    feed(h, motion_ev(260.0f, 270.0f));
    uint32_t msg, wp, lp;
    CHECK(guest_peek(&msg, &wp, &lp));
    CHECK_EQ(msg, D2R_WM_MOUSEMOVE);
    CHECK_EQ(lp, d2r_host_point_lparam(100, 100));
    CHECK_EQ(m32(GS(0x300)), hwnd);                 /* hwnd 0 -> main window */
    CHECK(d2r_GetCursorPos(g_mem, GS(0x360)));
    CHECK_EQ(m32(GS(0x360)), 100u); CHECK_EQ(m32(GS(0x360) + 4), 100u);
    CHECK(d2r_SetCursorPos(320, 240));
    CHECK_EQ(r.warp_calls, 0);                      /* guest thread: no SDL */
    d2r_u32_host_service(h);
    CHECK_EQ(r.warp_calls, 1);
    CHECK_EQ(r.warp_x, 60 + 641); CHECK_EQ(r.warp_y, 70 + 481);
    CHECK(d2r_GetCursorPos(g_mem, GS(0x360)));
    CHECK_EQ(m32(GS(0x360)), 320u); CHECK_EQ(m32(GS(0x360) + 4), 240u);
    CHECK_EQ(d2r_ShowCursor(0), -1);
    d2r_u32_host_service(h);
    CHECK_EQ(r.cursor_calls, 1); CHECK_EQ(r.cursor_visible, 0);
    CHECK_EQ(d2r_ShowCursor(1), 0);
    d2r_u32_host_service(h);
    CHECK_EQ(r.cursor_calls, 2); CHECK_EQ(r.cursor_visible, 1);
    CHECK_EQ(d2r_SetCursor(0), 0u);
    d2r_u32_host_service(h);
    CHECK_EQ(r.cursor_calls, 3); CHECK_EQ(r.cursor_visible, 0);
    CHECK_EQ(d2r_SetCursor(0x00040001u), 0u);
    d2r_u32_host_service(h);
    CHECK_EQ(r.cursor_calls, 4); CHECK_EQ(r.cursor_visible, 1);

    /* Held keys: shim key state follows, up clears it; dispatch reaches the
     * guest wndproc with the translator's exact wParam/lParam. */
    feed(h, key_ev(1, SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, 0));
    feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
    CHECK(guest_peek(&msg, &wp, &lp));
    CHECK_EQ(msg, D2R_WM_KEYDOWN); CHECK_EQ(wp, D2R_VK_SHIFT);
    CHECK((d2r_GetKeyState(D2R_VK_SHIFT) & 0x8000) != 0);
    CHECK(d2r_GetAsyncKeyState('A') < 0); /* accepted before dequeue */
    CHECK(d2r_GetMessageA(g_mem, GS(0x300), 0, 0, 0) == 1);
    CHECK((d2r_GetKeyState('A') & 0x8000) != 0);
    g_ncalls = 0;
    d2r_DispatchMessageA(g_mem, GS(0x300));
    CHECK_EQ(g_ncalls, 1);
    CHECK_EQ(g_calls[0].hwnd, hwnd); CHECK_EQ(g_calls[0].msg, D2R_WM_KEYDOWN);
    CHECK_EQ(g_calls[0].wparam, 'A'); CHECK_EQ(g_calls[0].lparam, 0x001E0001u);
    feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0));
    feed(h, key_ev(0, SDL_SCANCODE_LSHIFT, SDLK_LSHIFT, 0));
    CHECK(guest_peek(&msg, &wp, &lp));
    CHECK((d2r_GetKeyState('A') & 0x8000) == 0);
    CHECK(guest_peek(&msg, &wp, &lp));
    CHECK((d2r_GetKeyState(D2R_VK_SHIFT) & 0x8000) == 0);

    /* Focus loss mid-hold leaves nothing stuck in the shim's key table. */
    feed(h, key_ev(1, SDL_SCANCODE_D, SDLK_D, 0));
    CHECK(guest_peek(&msg, &wp, &lp));
    CHECK((d2r_GetKeyState('D') & 0x8000) != 0);
    feed(h, simple_ev(SDL_EVENT_WINDOW_FOCUS_LOST));
    CHECK(guest_peek(&msg, &wp, &lp)); CHECK_EQ(msg, D2R_WM_KEYUP);
    CHECK((d2r_GetKeyState('D') & 0x8000) == 0);
    CHECK(guest_peek(&msg, &wp, &lp)); CHECK_EQ(msg, D2R_WM_ACTIVATE);
    CHECK(guest_peek(&msg, &wp, &lp)); CHECK_EQ(msg, D2R_WM_KILLFOCUS);
    CHECK(!guest_peek(&msg, &wp, &lp));

    /* Blocking GetMessageA wakes when the event thread delivers. */
    push_job job = { h, key_ev(1, SDL_SCANCODE_F1, SDLK_F1, 0), 30 };
    SDL_Thread *t = SDL_CreateThread(push_thread, "pusher", &job);
    Uint64 t0 = SDL_GetTicks();
    CHECK(d2r_GetMessageA(g_mem, GS(0x300), 0, 0, 0) == 1);
    CHECK(SDL_GetTicks() - t0 >= 20);
    CHECK_EQ(m32(GS(0x300) + 8), D2R_VK_F1);
    SDL_WaitThread(t, NULL);

    /* Close: WM_CLOSE then WM_QUIT; GetMessageA returns 0 on the quit. */
    feed(h, key_ev(0, SDL_SCANCODE_F1, SDLK_F1, 0));
    feed(h, simple_ev(SDL_EVENT_QUIT));
    CHECK(guest_peek(&msg, &wp, &lp)); CHECK_EQ(msg, D2R_WM_KEYUP);
    CHECK(d2r_GetMessageA(g_mem, GS(0x300), 0, 0, 0) == 1);
    CHECK_EQ(m32(GS(0x300) + 4), D2R_WM_CLOSE);
    CHECK(d2r_GetMessageA(g_mem, GS(0x300), 0, 0, 0) == 0);
    CHECK_EQ(m32(GS(0x300) + 4), D2R_WM_QUIT);

    d2r_u32_host_uninstall(h);
    d2r_u32_host_destroy(h);
}

static void test_shim_text_paths(void) {
    uint32_t msg, wp, lp;
    for (int mode = 0; mode < 2; mode++) {
        rec r; memset(&r, 0, sizeof r);
        d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                               mode ? D2R_U32_HOST_TEXT_HOST
                                    : D2R_U32_HOST_TEXT_SYNTH, 1, 0);
        d2r_user32_reset();
        d2r_u32_host_install(h);
        make_window();

        feed(h, key_ev(1, SDL_SCANCODE_A, SDLK_A, 0));
        if (mode) feed(h, text_ev("a"));
        feed(h, key_ev(0, SDL_SCANCODE_A, SDLK_A, 0));
        d2r_u32_host_service(h);

        /* Standard loop: Get -> Translate -> Dispatch until empty. */
        int chars = 0, downs = 0;
        while (d2r_PeekMessageA(g_mem, GS(0x300), 0, 0, 0, D2R_PM_REMOVE)) {
            uint32_t mm = m32(GS(0x300) + 4);
            if (mm == D2R_WM_CHAR) chars++;
            if (mm == D2R_WM_KEYDOWN) downs++;
            d2r_TranslateMessage(g_mem, GS(0x300));
            d2r_DispatchMessageA(g_mem, GS(0x300));
        }
        /* Either path produces exactly one character: the host's or the
         * shim's synthesized one — never both. */
        CHECK_EQ(downs, 1);
        CHECK_EQ(chars, 1);
        (void)msg; (void)wp; (void)lp;
        d2r_u32_host_uninstall(h);
        d2r_u32_host_destroy(h);
    }
}

typedef struct box_job {
    SDL_AtomicInt entered, result, other_done, dc;
} box_job;
static int box_guest_thread(void *p) {
    box_job *j = p;
    SDL_SetAtomicInt(&j->entered, 1);
    SDL_SetAtomicInt(&j->result,
                     d2r_MessageBoxA(g_mem, 0, GS(0x400), GS(0x440), 0));
    return 0;
}
static int other_shim_thread(void *p) {
    box_job *j = p;
    uint32_t dc = d2r_GetDC(0);
    d2r_gdi_present_info pi;
    uint8_t pal[D2R_GDI_PALETTE_BYTES];
    int ok = d2r_gdi_present_snapshot(&pi, pal);
    SDL_SetAtomicInt(&j->dc, (int)dc);
    SDL_SetAtomicInt(&j->other_done, ok);
    return 0;
}

static void test_message_box(void) {
    /* Timeout while the main thread never services: cancelled, returns 0,
     * and a later service() must not run the cancelled box. */
    rec r; memset(&r, 0, sizeof r);
    r.box_result = D2R_IDCANCEL;
    d2r_u32_host *h = make(&r, D2R_U32_HOST_EVENTS_PUSHED,
                           D2R_U32_HOST_TEXT_SYNTH, 1, 40);
    d2r_user32_reset();
    d2r_u32_host_install(h);
    guest_write_str(GS(0x400), "Hello");
    guest_write_str(GS(0x440), "Cap");
    Uint64 t0 = SDL_GetTicks();
    CHECK_EQ(d2r_MessageBoxA(g_mem, 0, GS(0x400), GS(0x440), 0), 0);
    CHECK(SDL_GetTicks() - t0 >= 30);
    d2r_u32_host_service(h);
    CHECK_EQ(r.box_calls, 0);

    /* Serviced on the main thread while the guest thread waits. */
    d2r_u32_host_destroy(h);
    memset(&r, 0, sizeof r);
    r.box_result = D2R_IDCANCEL;
    h = make(&r, D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 1, 0);
    d2r_u32_host_install(h);
    svc_job sj = { h, { 0 } };
    SDL_Thread *t = SDL_CreateThread(service_thread, "main-ish", &sj);
    CHECK_EQ(d2r_MessageBoxA(g_mem, 0, GS(0x400), GS(0x440), 0), D2R_IDCANCEL);
    SDL_SetAtomicInt(&sj.stop, 1);
    SDL_WaitThread(t, NULL);
    CHECK_EQ(r.box_calls, 1);
    CHECK(strcmp(r.box_text, "Hello") == 0);
    CHECK(r.box_thread != SDL_GetCurrentThreadID()); /* not the guest thread */
    d2r_u32_host_uninstall(h);
    d2r_u32_host_destroy(h);

    /* A box waiting for the main thread holds no shim lock: another
     * thread's shim call and the GDI present snapshot complete before the
     * main thread services the box (the cross-lane deadlock hazard). */
    memset(&r, 0, sizeof r);
    r.box_result = D2R_IDRETRY;
    h = make(&r, D2R_U32_HOST_EVENTS_PUSHED, D2R_U32_HOST_TEXT_SYNTH, 1, 0);
    d2r_u32_host_install(h);
    box_job bj;
    memset(&bj, 0, sizeof bj);
    SDL_Thread *gt = SDL_CreateThread(box_guest_thread, "guest-box", &bj);
    /* wait (bounded) until the guest's box is pending */
    int pending = 0;
    for (int i = 0; i < 2000 && !pending; i++) {
        SDL_Delay(1);
        pending = SDL_GetAtomicInt(&bj.entered) &&
                  SDL_GetThreadState(gt) != SDL_THREAD_COMPLETE;
    }
    CHECK(pending);
    SDL_Delay(20);                     /* let the guest reach the wait   */
    SDL_Thread *ot = SDL_CreateThread(other_shim_thread, "other", &bj);
    int other_done = 0;
    for (int i = 0; i < 1000 && !other_done; i++) {
        SDL_Delay(1);
        other_done = SDL_GetAtomicInt(&bj.other_done);
    }
    CHECK(other_done);                 /* before any service() ran */
    CHECK_EQ(r.box_calls, 0);
    while (SDL_GetThreadState(gt) != SDL_THREAD_COMPLETE) {
        d2r_u32_host_service(h);
        SDL_Delay(1);
    }
    SDL_WaitThread(gt, NULL);
    SDL_WaitThread(ot, NULL);
    CHECK_EQ(SDL_GetAtomicInt(&bj.result), D2R_IDRETRY);
    CHECK_EQ(r.box_calls, 1);
    CHECK(SDL_GetAtomicInt(&bj.dc) != 0);
    CHECK(d2r_DeleteDC((uint32_t)SDL_GetAtomicInt(&bj.dc)));
    d2r_u32_host_uninstall(h);
    d2r_u32_host_destroy(h);

    /* No message_box service: the shim's own answer (IDOK) is used. */
    d2r_user32_reset();
    d2r_u32_host_config c;
    memset(&c, 0, sizeof c);
    h = d2r_u32_host_create(&c, NULL);
    d2r_u32_host_install(h);
    CHECK_EQ(d2r_MessageBoxA(g_mem, 0, GS(0x400), GS(0x440), 0), D2R_IDOK);
    d2r_u32_host_uninstall(h);
    d2r_u32_host_destroy(h);
}

static void test_virtual_input(void) {
    for (int mode = 0; mode < 2; mode++) {
        d2r_user32_reset();
        d2r_u32_host_config cfg = {0};
        cfg.events = (d2r_u32_host_event_mode)mode;
        d2r_u32_host *h = d2r_u32_host_create(&cfg, NULL);
        CHECK(h != NULL);
        d2r_u32_host_install(h);
        d2r_host_msg m[8];
        CHECK(!d2r_u32_host_virtual_key(h, 256, 1));
        CHECK(!d2r_u32_host_virtual_pointer(h, 32768, 0, 0));
        CHECK(d2r_u32_host_virtual_key(h, D2R_VK_SHIFT, 1));
        CHECK(d2r_GetAsyncKeyState(D2R_VK_SHIFT) < 0);
        CHECK_EQ(d2r_GetKeyState(D2R_VK_SHIFT), 0); /* not dequeued */
        CHECK(d2r_u32_host_virtual_key(h, D2R_VK_SHIFT, 1));
        CHECK_EQ(drain(h, m, 8), 1); /* idempotent */
        CHECK_EQ(m[0].message, D2R_WM_KEYDOWN);
        CHECK(d2r_u32_host_virtual_pointer(h, 400, 300, D2R_MK_LBUTTON));
        CHECK(d2r_GetAsyncKeyState(1) < 0);
        CHECK_EQ(drain(h, m, 8), 2);
        CHECK_EQ(m[0].message, D2R_WM_MOUSEMOVE);
        CHECK_EQ(m[1].message, D2R_WM_LBUTTONDOWN);
        CHECK_EQ(m[1].wParam, D2R_MK_LBUTTON | D2R_MK_SHIFT);
        CHECK_EQ(m[1].lParam, d2r_host_point_lparam(400, 300));
        CHECK_EQ(m[1].pt_x, 400);
        CHECK_EQ(m[1].pt_y, 300);
        CHECK(d2r_u32_host_virtual_pointer(h, 400, 300, D2R_MK_LBUTTON));
        CHECK_EQ(drain(h, m, 8), 0);

        /* Failed multi-message snapshot changes neither cursor nor held bits. */
        d2r_host_msg filler = {0}; filler.message = 0;
        for (unsigned j = 0; j < D2R_HOST_MSG_MAX - 1; j++)
            CHECK(d2r_u32_host_post(h, &filler));
        CHECK(!d2r_u32_host_virtual_pointer(h, 401, 301, D2R_MK_RBUTTON));
        CHECK(d2r_GetAsyncKeyState(1) < 0);
        CHECK_EQ(d2r_GetAsyncKeyState(2), 0);
        d2r_user32_backend be;
        d2r_u32_host_backend(h, &be);
        int x = 0, y = 0;
        CHECK(be.get_cursor_pos(be.user, &x, &y));
        CHECK_EQ(x, 400); CHECK_EQ(y, 300);
        CHECK(d2r_u32_host_post(h, &filler)); /* now full */
        CHECK(!d2r_u32_host_virtual_key(h, 'A', 1));
        CHECK_EQ(d2r_GetAsyncKeyState('A'), 0);
        CHECK(!d2r_u32_host_virtual_key(h, D2R_VK_SHIFT, 0));
        CHECK(d2r_GetAsyncKeyState(D2R_VK_SHIFT) < 0);
        d2r_u32_host_cancel_input(h); /* saturated releases survive */
        while (d2r_u32_host_peek(h, m, 1)) {}
        d2r_u32_host_service(h);
        CHECK_EQ(drain(h, m, 8), 2);
        CHECK_EQ(m[0].message, D2R_WM_KEYUP);
        CHECK_EQ(m[1].message, D2R_WM_LBUTTONUP);
        CHECK_EQ(m[1].wParam, 0);
        CHECK_EQ(d2r_GetAsyncKeyState(D2R_VK_SHIFT), 0);
        CHECK_EQ(d2r_GetAsyncKeyState(1), 0);
        d2r_u32_host_cancel_input(h);
        CHECK_EQ(drain(h, m, 8), 0);

        CHECK(d2r_u32_host_virtual_key(h, D2R_VK_MENU, 1));
        CHECK(d2r_u32_host_virtual_key(h, 'A', 1));
        CHECK_EQ(drain(h, m, 8), 2);
        CHECK_EQ(m[1].message, D2R_WM_SYSKEYDOWN);
        CHECK(m[1].lParam & (1u << 29));
        d2r_u32_host_cancel_input(h);
        CHECK_EQ(drain(h, m, 8), 2);
        CHECK_EQ(m[0].wParam, 'A'); /* Alt released last */
        CHECK_EQ(m[1].wParam, D2R_VK_MENU);
        CHECK(d2r_u32_host_virtual_pointer(h, -5, 32767, D2R_MK_RBUTTON));
        CHECK_EQ(drain(h, m, 8), 2);
        CHECK_EQ(m[1].lParam, d2r_host_point_lparam(-5, 32767));
        CHECK_EQ(m[1].wParam, D2R_MK_RBUTTON);
        CHECK(d2r_u32_host_virtual_pointer(h, -5, 32767, 0));
        CHECK_EQ(drain(h, m, 8), 1);
        CHECK_EQ(m[0].message, D2R_WM_RBUTTONUP);
        CHECK_EQ(m[0].wParam, 0);
        CHECK_EQ(d2r_GetAsyncKeyState(2), 0);
        /* Virtual key follows the ordinary shim dequeue/TranslateMessage path. */
        CHECK(d2r_u32_host_virtual_key(h, 'A', 1));
        CHECK(d2r_PeekMessageA(g_mem, GS(0x300), 0, 0, 0, D2R_PM_REMOVE));
        CHECK(d2r_GetKeyState('A') < 0);
        CHECK(d2r_u32_host_virtual_key(h, 'A', 0));
        CHECK_EQ(d2r_GetAsyncKeyState('A'), 0);
        CHECK(d2r_PeekMessageA(g_mem, GS(0x300), 0, 0, 0, D2R_PM_REMOVE));
        CHECK_EQ(d2r_GetKeyState('A'), 0);
        d2r_u32_host_uninstall(h);
        d2r_u32_host_destroy(h);
    }
}

int main(void) {
    g_mem = d2r_mem_reserve();
    if (!g_mem) {
        fprintf(stderr, "FAIL: d2r_mem_reserve unavailable\n");
        return 1;
    }
    d2r_user32_set_memory(g_mem);
    CHECK(d2r_mem_map(g_mem, GUEST_BASE, GUEST_SPAN,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    test_virtual_input();
    test_helpers();
    test_keys();
    test_host_combos_and_quit();
    test_combo_press_ownership();
    test_pointer();
    test_focus();
    test_text();
    test_overflow();
    test_repeat_overflow();
    test_cursor_release_concurrency();
    test_long_text();
    test_pushed_concurrency();
    test_event_ownership();
    test_shim_end_to_end();
    test_shim_text_paths();
    test_message_box();

    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "user32_host_input_test: %d of %d checks FAILED\n",
                failures, checks);
        return 1;
    }
    printf("user32_host_input_test: %d checks passed\n", checks);
    return 0;
}
