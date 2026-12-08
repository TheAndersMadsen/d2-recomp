/* Authored SDL -> real USER32 queue/guest-memory integration fixture.
 * No game bytes, display, sleeps, or mirrored queue/coordinate implementation.
 * Default includes the letterbox-edge regression; --core isolates
 * the original core scenarios. See docs/fleet/GAME_INPUT_PATH.md for reproduction.
 */
#include "user32_host_input.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>

static unsigned checks, failures, calls;
static d2r_memory *mem;
static uint32_t hwnd, last_msg, last_wp, last_lp;
#define BASE 0x01000000u
#define MSG (BASE + 0x300u)
#define POINT (BASE + 0x400u)
#define PROC 0x00401000u
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); } } while (0)

/* Only the terminal guest callback is a recorder; all preceding layers real. */
uint32_t d2r_call_guest_wndproc(uint32_t fn, uint32_t win, uint32_t msg,
                              uint32_t wp, uint32_t lp) {
    CHECK(fn == PROC);
    (void)win;
    ++calls; last_msg = msg; last_wp = wp; last_lp = lp;
    return 1;
}
static uint32_t word(uint32_t a) { return d2r_load32(mem, a, 0); }
static void cursor(int x, int y) {
    CHECK(d2r_GetCursorPos(mem, POINT));
    CHECK((int32_t)word(POINT) == x);
    CHECK((int32_t)word(POINT + 4) == y);
}
static int peek(unsigned remove) {
    return d2r_PeekMessageA(mem, MSG, 0, 0, 0, remove);
}
static void empty(void) { CHECK(!peek(D2R_PM_REMOVE)); }
static void expect(uint32_t msg, uint32_t wp, int x, int y, int pointer) {
    CHECK(peek(D2R_PM_REMOVE));
    CHECK(word(MSG) == hwnd);
    CHECK(word(MSG + 4) == msg);
    CHECK(word(MSG + 8) == wp);
    if (pointer) {
        CHECK((int16_t)word(MSG + 12) == x);
        CHECK((int16_t)(word(MSG + 12) >> 16) == y);
        CHECK((int32_t)word(MSG + 20) == x);
        CHECK((int32_t)word(MSG + 24) == y);
    }
    unsigned before = calls;
    d2r_DispatchMessageA(mem, MSG);
    CHECK(calls == before + 1);
    CHECK(last_msg == msg && last_wp == wp && last_lp == word(MSG + 12));
}
static d2r_u32_host *setup(int w, int h) {
    d2r_user32_reset();
    d2r_user32_set_memory(mem);
    d2r_user32_set_mode(800, 600);
    d2r_u32_host_config cfg = {0};
    cfg.events = D2R_U32_HOST_EVENTS_PUSHED;
    d2r_u32_host *host = d2r_u32_host_create(&cfg, NULL);
    CHECK(host != NULL);
    d2r_host_view v;
    CHECK(d2r_host_fit_view(w, h, 800, 600, &v));
    d2r_u32_host_set_view(host, &v);
    d2r_u32_host_install(host);
    const char name[] = "InputFixture";
    for (unsigned i = 0; i < sizeof name; ++i)
        d2r_store8(mem, BASE + 0x100 + i, (uint8_t)name[i], 0);
    d2r_store32(mem, BASE + 4, PROC, 0);
    d2r_store32(mem, BASE + 36, BASE + 0x100, 0);
    uint32_t atom = d2r_RegisterClassA(mem, BASE);
    CHECK(atom != 0);
    hwnd = d2r_CreateWindowExA(mem, 0, atom, BASE + 0x100,
                              D2R_WS_POPUP, 0, 0, 800, 600, 0, 0, 0, 0);
    CHECK(hwnd != 0);
    while (peek(D2R_PM_REMOVE)) {} /* constructor messages are not input */
    CHECK(d2r_GetClientRect(mem, hwnd, POINT));
    CHECK(word(POINT + 8) == 800 && word(POINT + 12) == 600);
    return host;
}
static void cleanup(d2r_u32_host *host) {
    d2r_u32_host_uninstall(host);
    d2r_u32_host_destroy(host);
    d2r_user32_reset();
}
static void button(d2r_u32_host *h, int down, uint8_t which, float x, float y) {
    SDL_Event e = {0};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.down = down != 0;
    e.button.button = which;
    e.button.x = x; e.button.y = y;
    (void)d2r_u32_host_handle_sdl_event(h, &e);
}
static void simple(d2r_u32_host *h, uint32_t type) {
    SDL_Event e = {0}; e.type = type;
    (void)d2r_u32_host_handle_sdl_event(h, &e);
}
static void scaling(void) {
    /* Independent expected coordinates: native, 2x letterboxed, fractional. */
    static const int cases[][6] = {
        {800, 600, 400, 300, 400, 300},
        {1800, 1400, 901, 701, 400, 300},
        {400, 300, 200, 150, 400, 300},
        {1800, 1400, 1699, 1299, 799, 599}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const int *c = cases[i];
        d2r_u32_host *h = setup(c[0], c[1]);
        button(h, 1, SDL_BUTTON_LEFT, (float)c[2], (float)c[3]);
        cursor(c[4], c[5]);
        CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) < 0);
        CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
        CHECK(peek(D2R_PM_NOREMOVE));
        CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
        expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, c[4], c[5], 1);
        CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) < 0);
        button(h, 0, SDL_BUTTON_LEFT, (float)c[2], (float)c[3]);
        CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
        expect(D2R_WM_LBUTTONUP, 0, c[4], c[5], 1);
        CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
        empty(); cleanup(h);
    }
}
static void pairing_and_focus(void) {
    d2r_u32_host *h = setup(1800, 1400);
    button(h, 1, SDL_BUTTON_LEFT, 900, 700);
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 400, 300, 1);
    /* Delivered drag release outside the view must balance accepted down. */
    button(h, 0, SDL_BUTTON_LEFT, 1750, 1350);
    expect(D2R_WM_LBUTTONUP, 0, 799, 599, 1);
    cursor(799, 599); empty();
    /* A bar press followed by an in-view release is entirely host-owned. */
    button(h, 1, SDL_BUTTON_LEFT, 20, 20);
    button(h, 0, SDL_BUTTON_LEFT, 900, 700);
    empty();
    button(h, 1, SDL_BUTTON_LEFT, 900, 700);
    button(h, 1, SDL_BUTTON_RIGHT, 900, 700);
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 400, 300, 1);
    expect(D2R_WM_RBUTTONDOWN, D2R_MK_LBUTTON | D2R_MK_RBUTTON, 400, 300, 1);
    simple(h, SDL_EVENT_WINDOW_FOCUS_LOST);
    expect(D2R_WM_LBUTTONUP, D2R_MK_RBUTTON, 400, 300, 1);
    expect(D2R_WM_RBUTTONUP, 0, 400, 300, 1);
    expect(D2R_WM_ACTIVATE, D2R_WA_INACTIVE, 0, 0, 0);
    expect(D2R_WM_KILLFOCUS, 0, 0, 0, 0);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
    CHECK(d2r_GetKeyState(D2R_VK_RBUTTON) == 0);
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    button(h, 0, SDL_BUTTON_LEFT, 900, 700);
    button(h, 0, SDL_BUTTON_RIGHT, 900, 700);
    empty();
    simple(h, SDL_EVENT_WINDOW_FOCUS_GAINED);
    expect(D2R_WM_ACTIVATE, D2R_WA_ACTIVE, 0, 0, 0);
    expect(D2R_WM_SETFOCUS, 0, 0, 0, 0);
    empty(); cleanup(h);
}
static void saturated_cancel(void) {
    d2r_u32_host *h = setup(800, 600);
    button(h, 1, SDL_BUTTON_LEFT, 400, 300);
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 400, 300, 1);
    d2r_host_msg filler = {0};
    filler.message = 0x0400u;
    for (unsigned i = 0; i < D2R_HOST_MSG_MAX; ++i)
        CHECK(d2r_u32_host_post(h, &filler));
    d2r_u32_host_cancel_input(h);
    unsigned n = 0;
    while (peek(D2R_PM_REMOVE)) {
        CHECK(word(MSG + 4) == 0x0400u);
        CHECK(++n <= D2R_HOST_MSG_MAX);
    }
    CHECK(n == D2R_HOST_MSG_MAX);
    d2r_u32_host_service(h);
    expect(D2R_WM_LBUTTONUP, 0, 400, 300, 1);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    d2r_u32_host_cancel_input(h);
    d2r_u32_host_service(h);
    empty(); cleanup(h);
}
static void boundary_regression(void) {
    /* 2x view occupies [100,1700) x [100,1300). Both points are OUTSIDE.
     * The contract is rejection, not acceptance of today's truncation bug. */
    static const int points[][2] = {{99, 700}, {900, 99}};
    for (unsigned i = 0; i < 2; ++i) {
        d2r_u32_host *h = setup(1800, 1400);
        button(h, 1, SDL_BUTTON_LEFT, (float)points[i][0], (float)points[i][1]);
        button(h, 0, SDL_BUTTON_LEFT, 900, 700);
        CHECK(!peek(D2R_PM_REMOVE));
        d2r_u32_host_stats stats;
        d2r_u32_host_get_stats(h, &stats);
        CHECK(stats.outside_clicks == 1);
        while (peek(D2R_PM_REMOVE)) {}
        cleanup(h);
    }
}
static void extended_boundaries(void) {
    /* Expected values are authored independently of the mapping formula. */
    static const int points[][5] = {
        {99, 700, 0, 0, 300}, {900, 99, 0, 400, 0},
        {100, 100, 1, 0, 0}, {101, 101, 1, 0, 0},
        {1699, 1299, 1, 799, 599}, {1700, 700, 0, 799, 300},
        {900, 1300, 0, 400, 599}, {-1, -1, 0, 0, 0},
        {INT_MIN, INT_MIN, 0, 0, 0}, {INT_MAX, INT_MAX, 0, 799, 599}
    };
    d2r_host_view v;
    CHECK(d2r_host_fit_view(1800, 1400, 800, 600, &v));
    for (unsigned i = 0; i < sizeof points / sizeof points[0]; ++i) {
        int x = -1, y = -1;
        CHECK(d2r_host_map_pointer(&v, points[i][0], points[i][1], &x, &y)
              == points[i][2]);
        CHECK(x == points[i][3] && y == points[i][4]);
    }
    /* Negative window coordinates can be inside a view with negative origin. */
    v.dst_x = -100; v.dst_y = -100;
    int x, y;
    CHECK(d2r_host_map_pointer(&v, -99, -99, &x, &y));
    CHECK(x == 0 && y == 0);
    CHECK(!d2r_host_map_pointer(&v, -101, -101, &x, &y));
    CHECK(x == 0 && y == 0);
    v.dst_x = INT_MIN; v.dst_y = INT_MIN;
    CHECK(!d2r_host_map_pointer(&v, INT_MAX, INT_MAX, &x, &y));
    CHECK(x == 799 && y == 599);

    /* Accepted downs must retain releases at each rejected edge. */
    static const int releases[][4] = {
        {99, 700, 0, 300}, {900, 99, 400, 0},
        {1700, 700, 799, 300}, {900, 1300, 400, 599}, {-1, -1, 0, 0}
    };
    for (unsigned i = 0; i < sizeof releases / sizeof releases[0]; ++i) {
        d2r_u32_host *h = setup(1800, 1400);
        button(h, 1, SDL_BUTTON_LEFT, 100, 100);
        expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 0, 0, 1);
        button(h, 0, SDL_BUTTON_LEFT, (float)releases[i][0], (float)releases[i][1]);
        expect(D2R_WM_LBUTTONUP, 0, releases[i][2], releases[i][3], 1);
        CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
        CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
        empty(); cleanup(h);
    }
    /* Virtual snapshots already use guest pixels; signed coordinates remain. */
    d2r_u32_host *h = setup(1800, 1400);
    CHECK(d2r_u32_host_virtual_pointer(h, -10, -20, D2R_MK_LBUTTON));
    expect(D2R_WM_MOUSEMOVE, 0, -10, -20, 1);
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, -10, -20, 1);
    cursor(-10, -20);
    CHECK(d2r_u32_host_virtual_pointer(h, -10, -20, 0));
    expect(D2R_WM_LBUTTONUP, 0, -10, -20, 1);
    empty(); cleanup(h);
}
int main(int argc, char **argv) {
    int core = argc == 2 && !strcmp(argv[1], "--core");
    if (argc != 1 && !core) { fprintf(stderr, "usage: %s [--core]\n", argv[0]); return 2; }
    mem = d2r_mem_reserve();
    if (!mem || d2r_mem_map(mem, BASE, 4096, D2R_PROT_READ | D2R_PROT_WRITE))
        return 2;
    scaling(); pairing_and_focus(); saturated_cancel();
    if (!core) { boundary_regression(); extended_boundaries(); }
    d2r_mem_destroy(mem);
    printf("game_input_path_test: %u checks, %u failures (%s)\n",
           checks, failures, core ? "core" : "all contracts");
    return failures ? 1 : 0;
}
