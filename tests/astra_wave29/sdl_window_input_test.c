/* Synthetic Linux SDL window/poll integration, not physical-device evidence.
 * SDL_PushEvent -> public POLLED bridge -> USER32 -> guest-memory MSG.
 * The owner publishes the resized window view; the bridge ignores resize.
 */
#include "user32_host_input.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BASE 0x01000000u
#define MSG (BASE + 0x300u)
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "FAIL %d: %s (%s)\n", __LINE__, #x, SDL_GetError()); \
} } while (0)
static unsigned checks, failures;
static d2r_memory *mem;
static uint32_t hwnd;
static SDL_Window *window;
static d2r_u32_host *host;

/* Constructor WndProc seam only; input is checked at MSG, not dispatched. */
uint32_t d2r_call_guest_wndproc(uint32_t fn, uint32_t win, uint32_t msg,
                              uint32_t wp, uint32_t lp) {
    (void)fn; (void)win; (void)msg; (void)wp; (void)lp;
    return 1;
}
static uint32_t word(unsigned off) { return d2r_load32(mem, MSG + off, 0); }
static int peek(unsigned mode) {
    return d2r_PeekMessageA(mem, MSG, 0, 0, 0, mode);
}
static void empty(void) { CHECK(!peek(D2R_PM_REMOVE)); }
static void expect(uint32_t msg, uint32_t wp, int x, int y, int pointer) {
    CHECK(peek(D2R_PM_REMOVE));
    CHECK(word(0) == hwnd);
    CHECK(word(4) == msg);
    CHECK(word(8) == wp);
    if (pointer) {
        CHECK((int16_t)word(12) == x);
        CHECK((int16_t)(word(12) >> 16) == y);
        CHECK((int32_t)word(20) == x);
        CHECK((int32_t)word(24) == y);
    }
}
static void push_button(int down, int x, int y) {
    SDL_Event e = {0};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = SDL_GetWindowID(window);
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = down != 0;
    e.button.x = (float)x; e.button.y = (float)y;
    CHECK(SDL_PushEvent(&e));
}
static void push_window(Uint32 type, int w, int h) {
    SDL_Event e = {0};
    e.type = type; e.window.windowID = SDL_GetWindowID(window);
    e.window.data1 = w; e.window.data2 = h;
    CHECK(SDL_PushEvent(&e));
}
static void pump(void) {
    d2r_u32_host_pump(host);
    CHECK(!SDL_HasEvent(SDL_EVENT_MOUSE_BUTTON_DOWN));
    CHECK(!SDL_HasEvent(SDL_EVENT_MOUSE_BUTTON_UP));
    CHECK(!SDL_HasEvent(SDL_EVENT_WINDOW_RESIZED));
    CHECK(!SDL_HasEvent(SDL_EVENT_WINDOW_FOCUS_LOST));
}
static void publish_view(int w, int h, int dx, int dy, int dw, int dh) {
    int actual_w = 0, actual_h = 0;
    CHECK(SDL_GetWindowSize(window, &actual_w, &actual_h));
    CHECK(actual_w == w && actual_h == h);
    d2r_host_view v;
    CHECK(d2r_host_fit_view(actual_w, actual_h, 800, 600, &v));
    CHECK(v.dst_x == dx && v.dst_y == dy && v.dst_w == dw && v.dst_h == dh);
    d2r_u32_host_set_view(host, &v);
}
static void click(int x, int y, int gx, int gy) {
    push_button(1, x, y); push_button(0, x, y);
    empty(); /* SDL events cannot reach USER32 before the public pump runs. */
    pump();
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, gx, gy, 1);
    expect(D2R_WM_LBUTTONUP, 0, gx, gy, 1);
    empty();
}
int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "dummy") && strcmp(argv[1], "offscreen"))) {
        fprintf(stderr, "usage: %s dummy|offscreen\n", argv[0]); return 2;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, argv[1]);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "SDL unavailable: %s\n", SDL_GetError()); return 2;
    }
    CHECK(!strcmp(SDL_GetCurrentVideoDriver(), argv[1]));
    window = SDL_CreateWindow("Authored input fixture", 800, 600,
                              SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    if (!window) { fprintf(stderr, "%s\n", SDL_GetError()); SDL_Quit(); return 2; }
    CHECK(SDL_GetWindowID(window) != 0);
    /* Discard platform startup noise before installing the guest backend. */
    SDL_PumpEvents(); SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    mem = d2r_mem_reserve();
    if (!mem || d2r_mem_map(mem, BASE, 4096, D2R_PROT_READ | D2R_PROT_WRITE)) return 2;
    d2r_user32_reset(); d2r_user32_set_memory(mem); d2r_user32_set_mode(800, 600);
    host = d2r_u32_host_create(NULL, NULL); /* public POLLED default */
    if (!host) return 2;
    publish_view(800, 600, 0, 0, 800, 600);
    d2r_u32_host_install(host);
    const char name[] = "SDLWindowFixture";
    for (unsigned i = 0; i < sizeof name; ++i)
        d2r_store8(mem, BASE + 0x100 + i, (uint8_t)name[i], 0);
    d2r_store32(mem, BASE + 4, 0x00401000u, 0); /* constructor callback token */
    d2r_store32(mem, BASE + 36, BASE + 0x100, 0);
    uint32_t atom = d2r_RegisterClassA(mem, BASE);
    CHECK(atom != 0);
    hwnd = d2r_CreateWindowExA(mem, 0, atom, BASE + 0x100,
                              D2R_WS_POPUP, 0, 0, 800, 600, 0, 0, 0, 0);
    CHECK(hwnd != 0);
    while (peek(D2R_PM_REMOVE)) {}
    click(400, 300, 400, 300);

    CHECK(SDL_SetWindowSize(window, 1800, 1400));
    push_window(SDL_EVENT_WINDOW_RESIZED, 1800, 1400);
    CHECK(SDL_HasEvent(SDL_EVENT_WINDOW_RESIZED));
    pump(); empty();
    /* Resize is ignored by this bridge: old view still admits (99,300). */
    click(99, 300, 99, 300);
    publish_view(1800, 1400, 100, 100, 1600, 1200);
    static const int outside[][2] = {{99,700}, {900,99}, {1700,700}, {900,1300}};
    for (unsigned i = 0; i < sizeof outside / sizeof outside[0]; ++i) {
        push_button(1, outside[i][0], outside[i][1]);
        push_button(0, 900, 700); /* rejected down cannot create an orphan up */
        pump(); empty();
        CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    }
    click(100, 100, 0, 0);
    click(1699, 1299, 799, 599);
    push_button(1, 901, 701); pump();
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) < 0);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 400, 300, 1);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) < 0);
    push_button(0, 99, 700); pump();
    expect(D2R_WM_LBUTTONUP, 0, 0, 300, 1); empty();
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);

    push_button(1, 900, 700); pump();
    expect(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 400, 300, 1);
    push_window(SDL_EVENT_WINDOW_FOCUS_LOST, 0, 0); pump();
    expect(D2R_WM_LBUTTONUP, 0, 400, 300, 1);
    expect(D2R_WM_ACTIVATE, D2R_WA_INACTIVE, 0, 0, 0);
    expect(D2R_WM_KILLFOCUS, 0, 0, 0, 0); empty();
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    CHECK(d2r_GetKeyState(D2R_VK_LBUTTON) == 0);
    push_button(0, 900, 700); pump(); empty();
    push_window(SDL_EVENT_WINDOW_FOCUS_GAINED, 0, 0); pump();
    expect(D2R_WM_ACTIVATE, D2R_WA_ACTIVE, 0, 0, 0);
    expect(D2R_WM_SETFOCUS, 0, 0, 0, 0); empty();

    CHECK(SDL_SetWindowSize(window, 400, 300));
    push_window(SDL_EVENT_WINDOW_RESIZED, 400, 300); pump(); empty();
    publish_view(400, 300, 0, 0, 400, 300);
    click(200, 150, 400, 300);
    d2r_u32_host_stats stats;
    d2r_u32_host_get_stats(host, &stats);
    CHECK(stats.outside_clicks == 4);
    CHECK(stats.focus_releases == 1);
    CHECK(stats.refused_polls == 0 && stats.refused_events == 0);
    CHECK(stats.dropped == 0);
    d2r_u32_host_uninstall(host); d2r_u32_host_destroy(host);
    d2r_user32_reset(); d2r_mem_destroy(mem);
    SDL_DestroyWindow(window); SDL_Quit();
    printf("sdl_window_input_test: %s: %u checks, %u failures\n", argv[1], checks, failures);
    return failures ? 1 : 0;
}
