/* user32shim_test.c — self-test for the USER32/GDI32/IMM32 shim.
 * Standalone main, linked against user32shim.c + address_space.c by
 * `make runtime`. Provides:
 *   * a headless test backend (peek/wait/title/size/cursor/message box)
 *   * a native FAKE d2r_call_guest_wndproc (strong symbol overriding the
 *     shim's weak default) that records every guest call
 * and covers: the full message round-trip (backend WM_KEYDOWN ->
 * GetMessageA -> TranslateMessage synthesizes WM_CHAR -> DispatchMessage
 * with correct args), host WM_CHAR dedupe, PeekMessage filters, posted
 * messages + WM_QUIT, SetTimer/KillTimer (queued + callback timers),
 * GWL_WNDPROC subclassing + CallWindowProcA, window lifecycle and frame
 * math, key-state tracking (incl. Caps Lock toggle), wsprintfA/wvsprintfA
 * reading varargs FROM THE GUEST STACK, rect/cursor/clipboard helpers,
 * GDI stubs, and the IMM32 "no IME" surface. Passes clean under
 * -fsanitize=address,undefined.
 */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/user32shim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define SHIM_TEST_THREADS 1
#include <pthread.h>
#endif

static int failures;
static unsigned guest_traps;

static void record_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    guest_traps++;
    fprintf(stderr, "unexpected guest trap at %08x, PC %08x\n", info->addr, info->pc);
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* Guest arena + a committed scratch region for guest structures        */
/* ------------------------------------------------------------------ */
#define GUEST_BASE 0x01000000u
#define GUEST_SPAN 0x00100000u
#define GS(x) (GUEST_BASE + (x)) /* named guest slots */

static d2r_memory *g_mem;

static void guest_write_str(uint32_t addr, const char *s) {
    for (uint32_t i = 0; ; i++) {
        d2r_store8(g_mem, addr + i, (uint8_t)s[i], 0);
        if (s[i] == 0) break;
    }
}

static uint32_t m32(uint32_t addr) { return d2r_load32(g_mem, addr, 0); }

static void msleep(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

/* ------------------------------------------------------------------ */
/* Native FAKE guest wndproc (overrides the shim's weak default).      */
/* ------------------------------------------------------------------ */
#define FAKE_WNDPROC1 0x00401000u
#define FAKE_WNDPROC2 0x00402000u /* "timer proc" / subclass target     */

static struct { uint32_t fn, hwnd, msg, wparam, lparam; } g_calls[256];
static int g_ncalls;
static int g_wm_create_reply; /* 0 normally, -1 to fail window creation */
#ifdef SHIM_TEST_THREADS
static void mt_probe(uint32_t hwnd, uint32_t msg); /* test_wndproc_unlocked */
#endif

uint32_t d2r_call_guest_wndproc(uint32_t guest_fn, uint32_t hwnd, uint32_t msg,
                                uint32_t wparam, uint32_t lparam) {
    if (g_ncalls < 256) {
        g_calls[g_ncalls].fn = guest_fn;
        g_calls[g_ncalls].hwnd = hwnd;
        g_calls[g_ncalls].msg = msg;
        g_calls[g_ncalls].wparam = wparam;
        g_calls[g_ncalls].lparam = lparam;
        g_ncalls++;
    }
#ifdef SHIM_TEST_THREADS
    mt_probe(hwnd, msg);
#endif
    if (msg == D2R_WM_CREATE && g_wm_create_reply == -1) return 0xFFFFFFFFu;
    if (msg == 0x8123u) return 0x5A5A5A5Au; /* SendMessage return check */
    return 0;
}

static int last_call_is(uint32_t fn, uint32_t msg, uint32_t wp, uint32_t lp) {
    if (g_ncalls == 0) return 0;
    const void *c = &g_calls[g_ncalls - 1];
    const struct { uint32_t fn, hwnd, msg, wparam, lparam; } *x = c;
    return x->fn == fn && x->msg == msg && x->wparam == wp &&
           x->lparam == lp;
}

/* ------------------------------------------------------------------ */
/* Headless test backend: message ring + behavior counters              */
/* ------------------------------------------------------------------ */
static d2r_user32_msg g_bq[64];
static int g_bq_head, g_bq_count;
static int g_bq_title_calls, g_bq_size_calls, g_bq_cursor_calls;
static int g_bq_last_size_w, g_bq_last_size_h, g_bq_last_cursor_visible;
static char g_bq_title[64], g_bq_box_text[128];
static int g_bq_box_calls;

static int be_peek(void *user, d2r_user32_msg *out, int remove) {
    (void)user;
    if (g_bq_count == 0) return 0;
    *out = g_bq[g_bq_head];
    if (remove) {
        g_bq_head = (g_bq_head + 1) % 64;
        g_bq_count--;
    }
    return 1;
}
static int be_wait(void *user, uint32_t timeout_ms) {
    (void)user; (void)timeout_ms;
    msleep(1);
    return 0;
}
static void be_title(void *user, const char *title) {
    (void)user;
    g_bq_title_calls++;
    snprintf(g_bq_title, sizeof(g_bq_title), "%s", title);
}
static void be_size(void *user, int w, int h) {
    (void)user;
    g_bq_size_calls++;
    g_bq_last_size_w = w;
    g_bq_last_size_h = h;
}
static void be_show_cursor(void *user, int visible) {
    (void)user;
    g_bq_cursor_calls++;
    g_bq_last_cursor_visible = visible;
}
static int be_box(void *user, const char *text, const char *caption,
                  uint32_t flags) {
    (void)user; (void)caption; (void)flags;
    g_bq_box_calls++;
    snprintf(g_bq_box_text, sizeof(g_bq_box_text), "%s", text);
    return D2R_IDOK;
}

static const d2r_user32_backend g_test_backend = {
    NULL, be_peek, be_wait, be_title, be_size, NULL, be_show_cursor, NULL,
    NULL, be_box, NULL, NULL, NULL,
};

static void be_push(uint32_t msg, uint32_t wp, uint32_t lp) {
    d2r_user32_msg *m = &g_bq[(g_bq_head + g_bq_count) % 64];
    memset(m, 0, sizeof(*m));
    m->message = msg;
    m->wparam = wp;
    m->lparam = lp;
    m->time = 0x12345678u;
    g_bq_count++;
}

/* Fresh shim + backend + empty fake-call log. */
static void fresh(void) {
    d2r_user32_reset();
    d2r_user32_set_backend(&g_test_backend);
    g_bq_head = g_bq_count = 0;
    g_bq_title_calls = g_bq_size_calls = g_bq_cursor_calls = 0;
    g_bq_box_calls = 0;
    g_ncalls = 0;
    g_wm_create_reply = 0;
}

/* Register the shared test class, create + show the main window.
 * Layout matches the shim's frame model: 640x500 client inside a
 * 648x526 WS_OVERLAPPEDWINDOW window (frame 4 on each side, caption 18). */
#define MAIN_W 648
#define MAIN_H 526
#define CLIENT_W (MAIN_W - 8)
#define CLIENT_H (MAIN_H - 26)

static uint32_t make_main_window(void) {
    guest_write_str(GS(0x100), "D2WINDOW");
    d2r_store32(g_mem, GS(0x40) + 0, 3, 0);            /* CS_HREDRAW|VREDRAW */
    d2r_store32(g_mem, GS(0x40) + 4, FAKE_WNDPROC1, 0);
    d2r_store32(g_mem, GS(0x40) + 36, GS(0x100), 0);   /* lpszClassName    */
    d2r_ATOM atom = d2r_RegisterClassA(g_mem, GS(0x40));
    CHECK((atom & 0xC000u) == 0xC000u);
    guest_write_str(GS(0x180), "Diablo II");
    uint32_t hwnd = d2r_CreateWindowExA(
        g_mem, 0, atom, GS(0x180),
        D2R_WS_OVERLAPPEDWINDOW | D2R_WS_VISIBLE,
        0, 0, MAIN_W, MAIN_H, 0, 0, 0, 0);
    CHECK(hwnd != 0);
    return hwnd;
}

/* ================================================================== */
/* Window lifecycle, frames, FindWindow, DefWindowProc(WM_CLOSE)       */
/* ================================================================== */
static void test_window_lifecycle(void) {
    fresh();
    uint32_t hwnd = make_main_window();

    CHECK(g_bq_title_calls == 1);
    CHECK(strcmp(g_bq_title, "Diablo II") == 0);
    CHECK(g_ncalls == 1);
    CHECK(last_call_is(FAKE_WNDPROC1, D2R_WM_CREATE, 0, 0));
    CHECK(g_calls[0].hwnd == hwnd);
    CHECK(d2r_IsWindow(hwnd));
    CHECK(d2r_IsWindowVisible(hwnd));
    CHECK(!d2r_IsIconic(hwnd));

    int32_t r[4];
    CHECK(d2r_GetWindowRect(g_mem, hwnd, GS(0x200)));
    r[0] = (int32_t)m32(GS(0x200)); r[1] = (int32_t)m32(GS(0x204));
    r[2] = (int32_t)m32(GS(0x208)); r[3] = (int32_t)m32(GS(0x20C));
    CHECK(r[0] == 0 && r[1] == 0 && r[2] == MAIN_W && r[3] == MAIN_H);

    CHECK(d2r_GetClientRect(g_mem, hwnd, GS(0x210)));
    r[2] = (int32_t)m32(GS(0x210) + 8);
    r[3] = (int32_t)m32(GS(0x210) + 12);
    CHECK(r[2] == CLIENT_W && r[3] == CLIENT_H);

    /* AdjustWindowRectEx: 640x480 client -> window incl. frame. */
    d2r_SetRect(g_mem, GS(0x220), 0, 0, 640, 480);
    CHECK(d2r_AdjustWindowRectEx(g_mem, GS(0x220), D2R_WS_OVERLAPPEDWINDOW,
                                 0, 0));
    CHECK((int32_t)m32(GS(0x220)) == -4);
    CHECK((int32_t)m32(GS(0x220) + 4) == -22);
    CHECK((int32_t)m32(GS(0x220) + 8) == 644);
    CHECK((int32_t)m32(GS(0x220) + 12) == 484);

    /* FindWindow by class, by title, by both. */
    guest_write_str(GS(0x240), "D2WINDOW");
    CHECK(d2r_FindWindowA(g_mem, GS(0x240), 0) == hwnd);
    guest_write_str(GS(0x260), "DIABLO II"); /* case-insensitive */
    CHECK(d2r_FindWindowA(g_mem, 0, GS(0x260)) == hwnd);
    guest_write_str(GS(0x280), "nope");
    CHECK(d2r_FindWindowA(g_mem, GS(0x280), 0) == 0);

    /* Backend saw the client size at creation. */
    CHECK(g_bq_size_calls == 1);
    CHECK(g_bq_last_size_w == CLIENT_W && g_bq_last_size_h == CLIENT_H);

    /* Child control: no frame, own client rect. */
    uint32_t child = d2r_CreateWindowExA(
        g_mem, 0, GS(0x100) /* class by name */, 0, D2R_WS_CHILD | D2R_WS_VISIBLE,
        10, 20, 100, 24, hwnd, 7 /* control id in HMENU */, 0, 0);
    CHECK(d2r_IsWindow(child));
    CHECK(d2r_GetWindowLongA(g_mem, child, D2R_GWL_ID) == 7);
    CHECK(d2r_GetClientRect(g_mem, child, GS(0x230)));
    CHECK((int32_t)m32(GS(0x230) + 8) == 100 &&
          (int32_t)m32(GS(0x230) + 12) == 24);

    /* Failed creation (unknown class) and failed creation (-1 from
     * WM_CREATE) both yield 0 without WM_DESTROY. */
    CHECK(d2r_CreateWindowExA(g_mem, 0, GS(0x280), 0, 0, 0, 0, 10, 10, 0, 0,
                              0, 0) == 0);
    g_wm_create_reply = -1;
    int calls_before = g_ncalls;
    uint32_t bad = d2r_CreateWindowExA(g_mem, 0, GS(0x100), 0,
                                       D2R_WS_OVERLAPPEDWINDOW, 0, 0, 10, 10,
                                       0, 0, 0, 0);
    CHECK(bad == 0);
    CHECK(g_ncalls == calls_before + 1); /* WM_CREATE ran, nothing else */
    g_wm_create_reply = 0;

    /* SetWindowPos resizes + notifies; backend got the new client size. */
    g_ncalls = 0;
    CHECK(d2r_SetWindowPos(hwnd, 0, 0, 0, MAIN_W + 32, MAIN_H + 32,
                           D2R_SWP_NOMOVE | D2R_SWP_NOZORDER));
    CHECK(g_bq_last_size_w == CLIENT_W + 32 && g_bq_last_size_h == CLIENT_H + 32);
    CHECK(last_call_is(FAKE_WNDPROC1, D2R_WM_SIZE, D2R_SIZE_RESTORED,
                       (uint32_t)((uint16_t)(CLIENT_W + 32)) |
                           ((uint32_t)(uint16_t)(CLIENT_H + 32) << 16)));

    /* ShowWindow(SW_HIDE) hides; SW_SHOW shows again. */
    CHECK(d2r_ShowWindow(hwnd, D2R_SW_HIDE) == 1);
    CHECK(!d2r_IsWindowVisible(hwnd));

    /* DefWindowProcA(WM_SYSCOMMAND, SC_CLOSE) forwards WM_CLOSE to the
     * window proc (recorded by the fake guest); the WM_CLOSE default
     * destroys the window, exactly like Win32. */
    g_ncalls = 0;
    d2r_DefWindowProcA(hwnd, D2R_WM_SYSCOMMAND, D2R_SC_CLOSE, 0);
    CHECK(last_call_is(FAKE_WNDPROC1, D2R_WM_CLOSE, 0, 0));
    CHECK(d2r_IsWindow(hwnd));
    d2r_DefWindowProcA(hwnd, D2R_WM_CLOSE, 0, 0);
    CHECK(!d2r_IsWindow(hwnd));

    /* Following lines expect the trailing DestroyWindow checks to see
     * the windows destroyed below. */
    d2r_DestroyWindow(child);
    d2r_DestroyWindow(hwnd);
}

/* ================================================================== */
/* Message round-trip: backend keydown -> GetMessage -> Translate ->   */
/* Dispatch into the fake guest wndproc, with correct args.            */
/* ================================================================== */
static void test_message_roundtrip(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t msg = GS(0x300);

    /* Backend injects WM_KEYDOWN 'A' (hwnd 0 -> routed to main window). */
    be_push(D2R_WM_KEYDOWN, 0x41, 0x001E0001u);

    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 0) == hwnd);       /* substituted main window       */
    CHECK(m32(msg + 4) == D2R_WM_KEYDOWN);
    CHECK(m32(msg + 8) == 0x41);
    CHECK(m32(msg + 12) == 0x001E0001u);
    CHECK(m32(msg + 16) == 0x12345678u);
    CHECK((int32_t)m32(msg + 20) == 0 && (int32_t)m32(msg + 24) == 0);

    /* Key state updated from the message stream. */
    CHECK((d2r_GetKeyState('A') & 0x8000) != 0);
    CHECK((d2r_GetKeyState('B') & 0x8000) == 0);

    /* TranslateMessage synthesizes WM_CHAR (shift up -> lowercase). */
    CHECK(d2r_TranslateMessage(g_mem, msg) == 1);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    CHECK(last_call_is(FAKE_WNDPROC1, D2R_WM_KEYDOWN, 0x41, 0x001E0001u));

    /* The synthesized WM_CHAR is next in the queue. */
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_CHAR);
    CHECK(m32(msg + 8) == 'a');
    CHECK(m32(msg + 0) == hwnd);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    CHECK(last_call_is(FAKE_WNDPROC1, D2R_WM_CHAR, 'a', 0x001E0001u));

    /* Queue is empty now. */
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE) == 0);

    /* Shift+key -> uppercase character. */
    be_push(D2R_WM_KEYDOWN, D2R_VK_SHIFT, 0x002A0001u);
    be_push(D2R_WM_KEYDOWN, '1', 0x00020001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1); /* shift down   */
    CHECK(d2r_TranslateMessage(g_mem, msg) == 0);     /* no text key  */
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1); /* '1' down     */
    CHECK(d2r_TranslateMessage(g_mem, msg) == 1);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_CHAR);
    CHECK(m32(msg + 8) == '!');

    /* Host-supplied WM_CHAR right behind a keydown is NOT duplicated. */
    be_push(D2R_WM_KEYDOWN, 'B', 0x00300001u);
    be_push(D2R_WM_CHAR, 'B', 0x00300001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_KEYDOWN);
    CHECK(d2r_TranslateMessage(g_mem, msg) == 0); /* host char coming */
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_CHAR && m32(msg + 8) == 'B');
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE) == 0);

    /* Key-up clears the state. */
    be_push(D2R_WM_KEYUP, 0x41, 0xC01E0001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_KEYUP);
    CHECK((d2r_GetKeyState('A') & 0x8000) == 0);

    /* Sent message: straight through the guest hook, return value. */
    uint32_t ret = d2r_SendMessageA(hwnd, 0x8123u, 1, 2);
    CHECK(ret == 0x5A5A5A5Au);
    CHECK(last_call_is(FAKE_WNDPROC1, 0x8123u, 1, 2));

    d2r_DestroyWindow(hwnd);
}

/* PeekMessage filters, posted messages, PostQuitMessage. */
static void test_peek_post_quit(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t second = d2r_CreateWindowExA(
        g_mem, 0, GS(0x100), 0, D2R_WS_OVERLAPPEDWINDOW, 40, 40, 200, 200,
        0, 0, 0, 0);
    CHECK(second != 0 && second != hwnd);
    uint32_t msg = GS(0x300);

    CHECK(d2r_PostMessageA(hwnd, 0x0400u + 7, 0xDEAD, 0xBEEF));
    CHECK(d2r_PostMessageA(second, 0x0400u + 8, 1, 2));

    /* PM_NOREMOVE does not consume. */
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE) == 1);
    CHECK(m32(msg + 4) == 0x0407u);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE) == 1);

    /* hwnd filter picks the right window's message. */
    CHECK(d2r_PeekMessageA(g_mem, msg, second, 0, 0, D2R_PM_REMOVE) == 1);
    CHECK(m32(msg + 0) == second && m32(msg + 8) == 1);

    /* Range filter (0x400..0x407). */
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0x0400u, 0x0406u, D2R_PM_NOREMOVE)
          == 0);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0x0400u, 0x0408u, D2R_PM_REMOVE)
          == 1);
    CHECK(m32(msg + 8) == 0xDEAD && m32(msg + 12) == 0xBEEF);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE) == 0);

    /* Backend input is still visible behind the posted queue. */
    be_push(D2R_WM_RBUTTONDOWN, D2R_MK_RBUTTON, 0x00080007u);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE) == 1);
    CHECK(m32(msg + 4) == D2R_WM_RBUTTONDOWN);

    /* WM_QUIT ends GetMessage with the exit code. */
    d2r_PostQuitMessage(42);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 0);
    CHECK(m32(msg + 4) == D2R_WM_QUIT);
    CHECK(m32(msg + 8) == 42);
    /* The quit flag is consumed; ordinary messages still flow. */
    be_push(D2R_WM_MOUSEMOVE, 0, 0x000A000Bu);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(m32(msg + 4) == D2R_WM_MOUSEMOVE);
    /* lParam = MAKELPARAM(x=11, y=10): LOWORD is x. */
    CHECK((int16_t)(m32(msg + 12) & 0xFFFFu) == 11);
    CHECK((int16_t)((m32(msg + 12) >> 16) & 0xFFFFu) == 10);

    d2r_DestroyWindow(hwnd);
    d2r_DestroyWindow(second);
}

/* ================================================================== */
/* Timers: queued WM_TIMER, callback timers, KillTimer.                */
/* ================================================================== */
static void wait_for_timer(int *got) {
    for (int i = 0; i < 3000 && !*got; i++) {
        uint32_t msg = GS(0x300);
        if (d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE)) {
            if (m32(msg + 4) == D2R_WM_TIMER) *got = 1;
        } else {
            msleep(1);
        }
    }
}

static void test_timers(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t msg = GS(0x300);

    /* No timer yet: nothing arrives within a short bounded wait. */
    int got = 0;
    for (int i = 0; i < 40 && !got; i++) {
        if (d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE)) {
            if (m32(msg + 4) == D2R_WM_TIMER) got = 1;
        } else {
            msleep(1);
        }
    }
    CHECK(!got);

    /* Queued timer: WM_TIMER with wParam = id, hwnd = owner. */
    CHECK(d2r_SetTimer(hwnd, 77, 25, 0) == 77);
    got = 0;
    wait_for_timer(&got);
    CHECK(got);
    CHECK(m32(msg + 0) == hwnd && m32(msg + 8) == 77 && m32(msg + 12) == 0);
    CHECK(d2r_KillTimer(hwnd, 77) == 1);

    /* Callback timers remain WM_TIMER messages until DispatchMessageA. */
    g_ncalls = 0;
    CHECK(d2r_SetTimer(hwnd, 88, 20, FAKE_WNDPROC2) == 88);
    got = 0;
    wait_for_timer(&got);
    CHECK(got);
    CHECK(g_ncalls == 0);
    CHECK(m32(msg + 4) == D2R_WM_TIMER);
    CHECK(m32(msg + 8) == 88 && m32(msg + 12) == FAKE_WNDPROC2);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    CHECK(g_ncalls == 1);
    CHECK(g_calls[0].fn == FAKE_WNDPROC2);
    CHECK(g_calls[0].msg == D2R_WM_TIMER);
    CHECK(g_calls[0].wparam == 88);

    /* KillTimer stops both. */
    CHECK(d2r_KillTimer(hwnd, 88) == 1);
    CHECK(d2r_KillTimer(hwnd, 77) == 0); /* already gone */
    got = 0;
    for (int i = 0; i < 120 && !got; i++) {
        if (d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE)) {
            if (m32(msg + 4) == D2R_WM_TIMER) got = 1;
        } else {
            msleep(1);
        }
    }
    CHECK(!got);

    d2r_DestroyWindow(hwnd);
}

/* ================================================================== */
/* Subclassing: SetWindowLongA(GWL_WNDPROC) + CallWindowProcA.         */
/* ================================================================== */
static void test_subclass(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t msg = GS(0x300);

    int32_t old = d2r_SetWindowLongA(g_mem, hwnd, D2R_GWL_WNDPROC,
                                     (int32_t)FAKE_WNDPROC2);
    CHECK(old == (int32_t)FAKE_WNDPROC1);
    CHECK((uint32_t)d2r_GetWindowLongA(g_mem, hwnd, D2R_GWL_WNDPROC) ==
          FAKE_WNDPROC2);

    /* New proc receives posted + sent messages... */
    CHECK(d2r_PostMessageA(hwnd, 0x0410u, 5, 6));
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    CHECK(last_call_is(FAKE_WNDPROC2, 0x0410u, 5, 6));

    /* ...and CallWindowProcA routes to the original. */
    d2r_CallWindowProcA((uint32_t)old, hwnd, 0x0411u, 7, 8);
    CHECK(last_call_is(FAKE_WNDPROC1, 0x0411u, 7, 8));

    /* GWL_USERDATA round-trip. */
    CHECK(d2r_GetWindowLongA(g_mem, hwnd, D2R_GWL_USERDATA) == 0);
    CHECK(d2r_SetWindowLongA(g_mem, hwnd, D2R_GWL_USERDATA, 0x1234) == 0);
    CHECK(d2r_GetWindowLongA(g_mem, hwnd, D2R_GWL_USERDATA) == 0x1234);
    /* Style round-trip; wnd-extra slots. */
    int32_t prev_style = d2r_SetWindowLongA(g_mem, hwnd, D2R_GWL_STYLE,
                                            0x6CF0000);
    CHECK(prev_style ==
          (int32_t)(D2R_WS_OVERLAPPEDWINDOW | D2R_WS_VISIBLE));
    CHECK(d2r_SetWindowLongA(g_mem, hwnd, 32, 0x77) == 0);
    CHECK(d2r_GetWindowLongA(g_mem, hwnd, 32) == 0x77);
    CHECK(d2r_GetWindowLongA(g_mem, hwnd, 999) == 0); /* out of range */

    /* WM_USER+... through SendMessage also hits the subclass. */
    d2r_SendMessageA(hwnd, 0x0412u, 9, 10);
    CHECK(last_call_is(FAKE_WNDPROC2, 0x0412u, 9, 10));

    d2r_DestroyWindow(hwnd);
}

/* ================================================================== */
/* Key state: modifiers, toggle keys, GetAsyncKeyState.                */
/* ================================================================== */
static void test_key_state(void) {
    fresh();
    make_main_window();
    uint32_t msg = GS(0x300);

    /* Caps Lock fresh press: down bit + toggle bit (SHORT semantics:
     * high bit set reads negative as int16_t). */
    be_push(D2R_WM_KEYDOWN, D2R_VK_CAPITAL, 0x003A0001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK((uint16_t)d2r_GetKeyState(D2R_VK_CAPITAL) == 0x8001u);
    be_push(D2R_WM_KEYUP, D2R_VK_CAPITAL, 0xC03A0001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK((uint16_t)d2r_GetKeyState(D2R_VK_CAPITAL) == 0x0001u);

    /* Second press: the lamp turns OFF while the key is physically
     * down — down bit set, toggle bit clear. */
    be_push(D2R_WM_KEYDOWN, D2R_VK_CAPITAL, 0x003A0001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK((uint16_t)d2r_GetKeyState(D2R_VK_CAPITAL) == 0x8000u);
    be_push(D2R_WM_KEYUP, D2R_VK_CAPITAL, 0xC03A0001u);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK((uint16_t)d2r_GetKeyState(D2R_VK_CAPITAL) == 0x0000u);

    /* Mouse button state + async variant (no toggle bit). */
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    be_push(D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, 0x000A000Bu);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK((uint16_t)d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0x8000u);
    be_push(D2R_WM_LBUTTONUP, 0, 0x800A000Bu);
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(d2r_GetAsyncKeyState(D2R_VK_LBUTTON) == 0);
    CHECK(d2r_GetKeyState(9999) == 0);
}

/* ================================================================== */
/* wsprintfA / wvsprintfA with varargs read from the guest stack.      */
/* ================================================================== */
static void test_wsprintf(void) {
    fresh();
    uint32_t out = GS(0x500), fmt = GS(0x400), args = GS(0x440);

    /* "%d %s %x %u %c %%" — one 32-bit arg each, read via d2r_load32. */
    guest_write_str(fmt, "%d %s %x %u %c %%");
    d2r_store32(g_mem, args + 0, (uint32_t)-42, 0);
    guest_write_str(GS(0x480), "hi");
    d2r_store32(g_mem, args + 4, GS(0x480), 0);
    d2r_store32(g_mem, args + 8, 0xBEEF, 0);
    d2r_store32(g_mem, args + 12, 4000000000u, 0);
    d2r_store32(g_mem, args + 16, 'Z', 0);
    int n = d2r_wsprintfA(g_mem, out, fmt, args);
    CHECK(n == 26);
    const char *want = "-42 hi beef 4000000000 Z %";
    for (int i = 0; i <= n; i++)
        CHECK((char)d2r_load8(g_mem, out + (uint32_t)i, 0) == want[i]);

    /* Width / flags / precision / %X / %p. */
    guest_write_str(fmt, "[%5d][%-5d][%05d][%.3s][%8.2x][%04X]");
    d2r_store32(g_mem, args + 0, 42, 0);
    d2r_store32(g_mem, args + 4, 42, 0);
    d2r_store32(g_mem, args + 8, 42, 0);
    d2r_store32(g_mem, args + 12, GS(0x480), 0);
    d2r_store32(g_mem, args + 16, 0xAB, 0);
    d2r_store32(g_mem, args + 20, 0xAB, 0);
    n = d2r_wvsprintfA(g_mem, out, fmt, args);
    const char *want2 = "[   42][42   ][00042][hi][      ab][00AB]";
    CHECK(n == (int)strlen(want2));
    for (int i = 0; i <= n; i++)
        CHECK((char)d2r_load8(g_mem, out + (uint32_t)i, 0) == want2[i]);

    /* Star width, %c padding, long modifier, %i. */
    guest_write_str(fmt, "%*d|%lc|%li");
    d2r_store32(g_mem, args + 0, 6, 0);
    d2r_store32(g_mem, args + 4, 7, 0);
    d2r_store32(g_mem, args + 8, 'Q', 0);
    d2r_store32(g_mem, args + 12, (uint32_t)-1, 0);
    n = d2r_wsprintfA(g_mem, out, fmt, args);
    const char *want3 = "     7|Q|-1";
    CHECK(n == (int)strlen(want3));
    for (int i = 0; i <= n; i++)
        CHECK((char)d2r_load8(g_mem, out + (uint32_t)i, 0) == want3[i]);

    /* Result always NUL-terminated and capped at 1024. */
    guest_write_str(fmt, "%s");
    d2r_store32(g_mem, args, GS(0x480), 0);
    CHECK(d2r_wsprintfA(g_mem, out, fmt, args) == 2);
    CHECK(d2r_load8(g_mem, out + 2, 0) == 0);
}

/* ================================================================== */
/* Rect/point/string helpers, cursor, metrics, monitors, misc.         */
/* ================================================================== */
static void test_misc_user32(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t msg = GS(0x300);

    /* Rect helpers. */
    CHECK(d2r_SetRect(g_mem, GS(0x600), 1, 2, 10, 20));
    d2r_SetRect(g_mem, GS(0x610), 5, 6, 15, 25);
    CHECK(d2r_CopyRect(g_mem, GS(0x620), GS(0x600)));
    CHECK(m32(GS(0x620)) == 1 && m32(GS(0x620) + 12) == 20);
    CHECK(d2r_PtInRect(g_mem, GS(0x600), 1, 2));
    CHECK(d2r_PtInRect(g_mem, GS(0x600), 9, 19));
    CHECK(!d2r_PtInRect(g_mem, GS(0x600), 10, 20)); /* right/bottom out */
    CHECK(!d2r_PtInRect(g_mem, GS(0x600), 0, 5));
    CHECK(d2r_IntersectRect(g_mem, GS(0x630), GS(0x600), GS(0x610)));
    CHECK(m32(GS(0x630)) == 5 && m32(GS(0x630) + 4) == 6 &&
          m32(GS(0x630) + 8) == 10 && m32(GS(0x630) + 12) == 20);
    d2r_SetRect(g_mem, GS(0x610), 50, 50, 60, 60);
    CHECK(d2r_IntersectRect(g_mem, GS(0x630), GS(0x600), GS(0x610)) == 0);
    CHECK(m32(GS(0x630)) == 0 && m32(GS(0x630) + 12) == 0);

    /* Cursor: mouse move updates the tracked position. */
    be_push(D2R_WM_MOUSEMOVE, 0, 0x00070005u); /* (5,7) */
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    CHECK(d2r_GetCursorPos(g_mem, GS(0x640)));
    CHECK((int32_t)m32(GS(0x640)) == 5 && (int32_t)m32(GS(0x640) + 4) == 7);

    /* Screen <-> client: client origin is (frame, caption+frame). */
    CHECK(d2r_ClientToScreen(g_mem, hwnd, GS(0x640)));
    CHECK((int32_t)m32(GS(0x640)) == 5 + 4 &&
          (int32_t)m32(GS(0x640) + 4) == 7 + 22);
    CHECK(d2r_ScreenToClient(g_mem, hwnd, GS(0x640)));
    CHECK((int32_t)m32(GS(0x640)) == 5 && (int32_t)m32(GS(0x640) + 4) == 7);

    /* ShowCursor counter drives the backend. */
    CHECK(d2r_ShowCursor(1) == 1);
    CHECK(g_bq_last_cursor_visible == 1);
    CHECK(d2r_ShowCursor(0) == 0);
    CHECK(d2r_ShowCursor(0) == -1);
    CHECK(g_bq_last_cursor_visible == 0);
    CHECK(d2r_ShowCursor(1) == 0);

    /* SetCursorPos echoes through the backend. */
    CHECK(d2r_SetCursorPos(11, 13) == 1);
    CHECK(d2r_GetCursorPos(g_mem, GS(0x640)));
    CHECK((int32_t)m32(GS(0x640)) == 11);

    /* LoadCursor returns an opaque stable handle. */
    uint32_t cur = d2r_LoadCursorA(g_mem, 0, 0x7F00u /* IDC_ARROW */);
    CHECK(cur == 0x00047F00u);
    CHECK(d2r_SetCursor(cur) == 0);
    CHECK(d2r_SetCursor(cur) == cur);

    /* ClipCursor accepted. */
    d2r_SetRect(g_mem, GS(0x650), 0, 0, 100, 100);
    CHECK(d2r_ClipCursor(g_mem, GS(0x650)) == 1);
    CHECK(d2r_ClipCursor(g_mem, 0) == 1);

    /* Strings. */
    guest_write_str(GS(0x660), "AbC");
    CHECK(d2r_CharLowerBuffA(g_mem, GS(0x660), 3) == 3);
    CHECK(d2r_load8(g_mem, GS(0x660), 0) == 'a' &&
          d2r_load8(g_mem, GS(0x660) + 2, 0) == 'c');
    CHECK(d2r_CharNextA(g_mem, GS(0x660)) == GS(0x660) + 1);
    CHECK(d2r_RegisterWindowMessageA(g_mem, GS(0x240)) >= 0xC000u);
    CHECK(d2r_RegisterWindowMessageA(g_mem, GS(0x240)) ==
          d2r_RegisterWindowMessageA(g_mem, GS(0x240)));

    /* Metrics + mode switch. */
    CHECK(d2r_GetSystemMetrics(D2R_SM_CXSCREEN) == 640);
    CHECK(d2r_GetSystemMetrics(D2R_SM_CYSCREEN) == 480);
    CHECK(d2r_GetSystemMetrics(D2R_SM_CYCAPTION) == 18);
    d2r_user32_set_mode(800, 600);
    CHECK(d2r_GetSystemMetrics(D2R_SM_CXSCREEN) == 800);
    CHECK(d2r_GetSystemMetrics(D2R_SM_CYFULLSCREEN) == 600 - 22);
    CHECK(d2r_GetSystemMetrics(9999) == 0);

    /* Monitor + work area + placement. */
    CHECK(d2r_MonitorFromWindow(hwnd, 2) == D2R_HMONITOR_FAKE);
    d2r_store32(g_mem, GS(0x670), 40, 0); /* cbSize: MONITORINFO     */
    CHECK(d2r_GetMonitorInfoA(g_mem, D2R_HMONITOR_FAKE, GS(0x670)) == 1);
    CHECK(m32(GS(0x670) + 12) == 800u && m32(GS(0x670) + 16) == 600u);
    CHECK(d2r_SystemParametersInfoA(g_mem, 0x0030u, 0, GS(0x680), 0) == 1);
    CHECK(m32(GS(0x680) + 8) == 800u);
    d2r_store32(g_mem, GS(0x690), 44, 0);
    CHECK(d2r_GetWindowPlacement(g_mem, hwnd, GS(0x690)) == 1);
    CHECK(m32(GS(0x690) + 0) == 44u);
    CHECK(m32(GS(0x690) + 8) == D2R_SW_SHOWNORMAL);
    CHECK((int32_t)m32(GS(0x690) + 28 + 8) == MAIN_W);
    d2r_user32_set_mode(640, 480); /* restore for later tests */

    /* Focus/activation. */
    CHECK(d2r_SetFocus(hwnd) == 0);
    CHECK(d2r_GetFocus() == hwnd);
    CHECK(d2r_SetForegroundWindow(hwnd) == 1);
    CHECK(d2r_GetActiveWindow() == hwnd);

    /* Icons/accelerators: opaque handles or "not found". */
    CHECK(d2r_LoadIconA(g_mem, 0, 0x7F00u) != 0);
    CHECK(d2r_LoadImageA(g_mem, 0, 0x7F00u, D2R_IMAGE_CURSOR, 0, 0, 0) != 0);
    CHECK(d2r_LoadStringA(g_mem, 0, 1, GS(0x6A0), 64) == 0);
    CHECK(d2r_LoadAcceleratorsA(g_mem, 0, 0x7F00u) != 0);
    CHECK(d2r_TranslateAcceleratorA(hwnd, 1, GS(0x300)) == 0);
    CHECK(d2r_GetKeyboardLayout(0) == 0x04090409u);
    CHECK(d2r_ChangeDisplaySettingsA(g_mem, 0, 0) == 0);
    CHECK(d2r_TrackMouseEvent(g_mem, GS(0x6B0)) == 1);
    CHECK(d2r_GetDesktopWindow() == D2R_HWND_DESKTOP);

    /* MessageBoxA: logged and routed to the backend. */
    guest_write_str(GS(0x6C0), "boom");
    guest_write_str(GS(0x6E0), "Error");
    CHECK(d2r_MessageBoxA(g_mem, hwnd, GS(0x6C0), GS(0x6E0),
                          D2R_MB_OK | D2R_MB_ICONERROR) == D2R_IDOK);
    CHECK(g_bq_box_calls == 1);
    CHECK(strcmp(g_bq_box_text, "boom") == 0);

    /* DrawTextA stub: stable line-height estimate, nothing rendered. */
    CHECK(d2r_DrawTextA(g_mem, 0, GS(0x6C0), -1, GS(0x700), 0) == 16);
    guest_write_str(GS(0x700), "one\ntwo\nthree");
    CHECK(d2r_DrawTextA(g_mem, 0, GS(0x700), -1, GS(0x700), 0) == 48);
    CHECK(d2r_DrawTextA(g_mem, 0, GS(0x700), 3, GS(0x700), 0) == 16);
    CHECK(d2r_DrawTextA(g_mem, 0, 0, -1, GS(0x700), 0) == 0);

    d2r_DestroyWindow(hwnd);
}

static int strcmp_guest(uint32_t addr, const char *s) {
    for (uint32_t i = 0; ; i++) {
        uint8_t c = d2r_load8(g_mem, addr + i, 0);
        if (c != (uint8_t)s[i]) return 0;
        if (c == 0) return 1;
    }
}

/* Clipboard round trip (shim-internal; no backend clipboard). */
static void test_clipboard(void) {
    fresh();
    CHECK(d2r_OpenClipboard(0) == 1);
    CHECK(d2r_IsClipboardFormatAvailable(D2R_CF_TEXT) == 0);
    CHECK(d2r_GetClipboardData(g_mem, D2R_CF_TEXT) == 0);
    guest_write_str(GS(0x700), "soulstone");
    CHECK(d2r_SetClipboardData(g_mem, D2R_CF_TEXT, GS(0x700)) == GS(0x700));
    CHECK(d2r_IsClipboardFormatAvailable(D2R_CF_TEXT) == 1);
    CHECK(d2r_IsClipboardFormatAvailable(D2R_CF_UNICODETEXT) == 0);
    uint32_t got = d2r_GetClipboardData(g_mem, D2R_CF_TEXT);
    CHECK(got != 0 && got != GS(0x700));
    CHECK(strcmp_guest(got, "soulstone"));
    CHECK(d2r_EmptyClipboard() == 1);
    CHECK(d2r_IsClipboardFormatAvailable(D2R_CF_TEXT) == 0);
    CHECK(d2r_CloseClipboard() == 1);
}

/* ================================================================== */
/* GDI stubs                                                           */
/* ================================================================== */
static void test_gdi(void) {
    fresh();
    uint32_t hwnd = make_main_window();

    uint32_t hdc = d2r_GetDC(hwnd);
    CHECK(hdc != 0);
    CHECK(d2r_ReleaseDC(hwnd, hdc) == 1);
    CHECK(d2r_ReleaseDC(hwnd, hdc) == 0); /* already gone */

    hdc = d2r_GetDC(0); /* screen DC */
    CHECK(hdc != 0);

    uint32_t font = d2r_CreateFontA(g_mem, 16, 0, 0, 0, 400, 0, 0, 0, 0, 0,
                                    0, 0, 0, GS(0x720));
    CHECK(font != 0);
    CHECK(d2r_SelectObject(hdc, font) == d2r_GetStockObject(13));
    CHECK(d2r_SelectObject(hdc, font) == font); /* previous selection  */

    CHECK(d2r_SetTextColor(hdc, 0x00FF00u) == 0u /* black */);
    CHECK(d2r_SetTextColor(hdc, 0x0000FFu) == 0x00FF00u);
    CHECK(d2r_SetBkColor(hdc, 0x123456u) == 0xFFFFFFu);
    CHECK(d2r_SetBkMode(hdc, 1) == 2); /* default OPAQUE               */
    CHECK(d2r_GetPixel(hdc, 1, 2) == 0);

    uint32_t memdc = d2r_CreateCompatibleDC(hdc);
    CHECK(memdc != 0);
    uint32_t bmp = d2r_CreateCompatibleBitmap(hdc, 16, 16);
    CHECK(bmp != 0);
    CHECK(d2r_SelectObject(hdc, bmp) == 0); /* bitmaps only into memDCs */
    CHECK(d2r_SelectObject(memdc, bmp) == 0x80000100u);
    CHECK(d2r_DeleteObject(bmp) == 0); /* selected: refused            */
    CHECK(d2r_SelectObject(memdc, 0) == 0);

    uint32_t bmp2 = d2r_CreateBitmap(4, 4, 1, 8, 0);
    CHECK(bmp2 != 0);
    CHECK(d2r_DeleteObject(bmp2) == 1);
    CHECK(d2r_DeleteObject(font) == 0); /* still selected into hdc     */

    /* DIB section: bits allocated in shim scratch (real arena).
     * Header at GS(0x740) (40 bytes); bits_out at GS(0x780) — clear of
     * the header (biCompression is at +16, do not overlap bits_out). */
    d2r_store32(g_mem, GS(0x740) + 0, 40, 0);          /* biSize       */
    d2r_store32(g_mem, GS(0x740) + 4, 8, 0);           /* biWidth      */
    d2r_store32(g_mem, GS(0x740) + 8, 8, 0);           /* biHeight     */
    d2r_store16(g_mem, GS(0x740) + 12, 1, 0);          /* biPlanes     */
    d2r_store16(g_mem, GS(0x740) + 14, 32, 0);         /* biBitCount   */
    d2r_store32(g_mem, GS(0x740) + 16, 0, 0);          /* BI_RGB       */
    d2r_store32(g_mem, GS(0x780), 0, 0);               /* bits out     */
    uint32_t dib = d2r_CreateDIBSection(g_mem, hdc, GS(0x740), 0, GS(0x780),
                                        0, 0);
    CHECK(dib != 0);
    uint32_t bits = m32(GS(0x780));
    CHECK(bits >= 0x7C000000u && bits < 0x7D000000u);
    d2r_store8(g_mem, bits + 3, 0xAA, 0);
    CHECK(d2r_load8(g_mem, bits + 3, 0) == 0xAA);

    /* Palette: LOGPALETTE {palVersion, palNumEntries, PALETTEENTRY[]}. */
    d2r_store16(g_mem, GS(0x730) + 0, 0x0300, 0);
    d2r_store16(g_mem, GS(0x730) + 2, 2, 0);
    uint32_t pal = d2r_CreatePalette(g_mem, GS(0x730));
    CHECK(pal != 0);
    CHECK(d2r_SelectPalette(hdc, pal, 0) == d2r_GetStockObject(15));
    CHECK(d2r_RealizePalette(hdc) == 0);
    CHECK(d2r_SetPaletteEntries(g_mem, pal, 0, 4, GS(0x760)) == 2);

    CHECK(d2r_GetCharWidthA(g_mem, hdc, 'A', 'C', GS(0x770)) == 1);
    CHECK(m32(GS(0x770)) == 8);
    CHECK(m32(GS(0x770) + 4) == 8);
    CHECK(m32(GS(0x770) + 8) == 8);
    CHECK(d2r_StretchBlt(hdc, 0, 0, 8, 8, hdc, 0, 0, 8, 8, 0x00CC0020u) == 1);
    CHECK(d2r_GdiFlush() == 1);
    CHECK(d2r_GdiSetBatchLimit(20) == 10);
    CHECK(d2r_GetStockObject(5) == 0x80000005u);
    CHECK(d2r_GetStockObject(999) == 0);
    CHECK(d2r_DeleteObject(0x80000005u) == 0); /* stock is immortal    */

    CHECK(d2r_DeleteDC(memdc) == 1);
    d2r_DeleteObject(dib);
    d2r_DestroyWindow(hwnd);
}

/* ================================================================== */
/* GDI present path: 8-bit top-down DIB + SetDIBColorTable + StretchBlt*/
/* (BOOT.md §3/B10: video buffer bits in shim scratch, palette flows   */
/* into the present info the video backend polls).                     */
/* ================================================================== */
static void test_gdi_dib_present(void) {
    fresh();
    d2r_user32_set_memory(g_mem);
    make_main_window();

    uint32_t screen = d2r_GetDC(0);
    CHECK(screen != 0);

    /* Source: 4x4 8-bit TOP-DOWN DIB (biHeight negative). */
    d2r_store32(g_mem, GS(0x800) + 0, 40, 0);
    d2r_store32(g_mem, GS(0x800) + 4, 4, 0);
    d2r_store32(g_mem, GS(0x800) + 8, (uint32_t)-4, 0); /* top-down     */
    d2r_store16(g_mem, GS(0x800) + 12, 1, 0);
    d2r_store16(g_mem, GS(0x800) + 14, 8, 0);
    d2r_store32(g_mem, GS(0x800) + 16, 0, 0); /* BI_RGB                */
    d2r_store32(g_mem, GS(0x830), 0, 0); /* bits out (clear of header) */
    uint32_t dib = d2r_CreateDIBSection(g_mem, screen, GS(0x800), 0,
                                        GS(0x830), 0, 0);
    CHECK(dib != 0);
    uint32_t bits = m32(GS(0x830));
    CHECK(bits >= 0x7C000000u && bits < 0x7D000000u);

    uint32_t src_dc = d2r_CreateCompatibleDC(screen);
    CHECK(src_dc != 0);
    CHECK(d2r_SelectObject(src_dc, dib) == 0x80000100u);

    /* Palette: RGBQUAD[i] = (B=i, G=2i, R=3i) for the 16 used entries. */
    for (uint32_t i = 0; i < 16; i++) {
        d2r_store8(g_mem, GS(0x900) + i * 4 + 0, (uint8_t)i, 0);
        d2r_store8(g_mem, GS(0x900) + i * 4 + 1, (uint8_t)(2 * i), 0);
        d2r_store8(g_mem, GS(0x900) + i * 4 + 2, (uint8_t)(3 * i), 0);
        d2r_store8(g_mem, GS(0x900) + i * 4 + 3, 0, 0);
    }
    CHECK(d2r_SetDIBColorTable(g_mem, src_dc, 0, 16, GS(0x900)) == 16);
    CHECK(d2r_SetDIBColorTable(g_mem, src_dc, 250, 16, GS(0x900)) == 6);
    CHECK(d2r_SetDIBColorTable(g_mem, screen, 0, 16, GS(0x900)) == 0);

    const d2r_gdi_present_info *pi = d2r_gdi_last_present();
    CHECK(pi->dib == dib);
    CHECK(pi->bits_addr == bits);
    CHECK(pi->width == 4 && pi->height == 4);
    CHECK(pi->stride == 4);
    CHECK(pi->palette != NULL);
    CHECK(pi->palette_version == 2);
    CHECK(pi->palette[0] == 0 && pi->palette[1] == 0 && pi->palette[2] == 0);
    CHECK(pi->palette[4 + 0] == 1 && pi->palette[4 + 1] == 2 &&
          pi->palette[4 + 2] == 3);
    CHECK(pi->palette[15 * 4 + 0] == 15 && pi->palette[15 * 4 + 2] == 45);

    /* Update one entry: preserved + version bumped. */
    d2r_store8(g_mem, GS(0x900) + 0, 0xC8, 0);
    CHECK(d2r_SetDIBColorTable(g_mem, src_dc, 0, 1, GS(0x900)) == 1);
    CHECK(pi->palette_version == 3);
    CHECK(pi->palette[0] == 0xC8);

    /* Destination: 4x4 32bpp top-down DIB in a second memdc. */
    d2r_store32(g_mem, GS(0x800) + 8, (uint32_t)-4, 0);
    d2r_store16(g_mem, GS(0x800) + 14, 32, 0);
    d2r_store32(g_mem, GS(0x834), 0, 0);
    uint32_t dib32 = d2r_CreateDIBSection(g_mem, screen, GS(0x800), 0,
                                          GS(0x834), 0, 0);
    CHECK(dib32 != 0);
    uint32_t dst_bits = m32(GS(0x834));
    uint32_t dst_dc = d2r_CreateCompatibleDC(screen);
    CHECK(dst_dc != 0);
    CHECK(d2r_SelectObject(dst_dc, dib32) == 0x80000100u);

    /* Video buffer content: index = y*4 + x (row 0 first: top-down). */
    for (uint32_t i = 0; i < 16; i++)
        d2r_store8(g_mem, bits + i, (uint8_t)i, 0);

    /* Off-screen copy into a memory DC: drawn, but NOT a present. */
    uint32_t seq_before = pi->present_seq;
    uint32_t cnt_before = pi->present_count;
    CHECK(d2r_StretchBlt(dst_dc, 0, 0, 4, 4, src_dc, 0, 0, 4, 4,
                         0x00CC0020u) == 1);
    CHECK(pi->present_seq == seq_before);
    CHECK(pi->present_count == cnt_before);
    CHECK(pi->bits_addr == bits);
    CHECK(pi->bpp == 8);

    /* Every pixel is the palette entry as a 0x00RRGGBB dword. */
    for (uint32_t y = 0; y < 4; y++) {
        for (uint32_t x = 0; x < 4; x++) {
            uint8_t i = (uint8_t)(y * 4 + x);
            uint32_t want = (uint32_t)(3 * i) << 16 | (uint32_t)(2 * i) << 8 |
                            (uint32_t)i;
            if (i == 0) want = 0xC8u; /* entry 0 was overwritten above */
            CHECK(d2r_load32(g_mem, dst_bits + (y * 4u + x) * 4u, 0) == want);
        }
    }

    /* Screen-dc present (no dst bitmap): accepted, info published. */
    CHECK(d2r_StretchBlt(screen, 0, 0, 4, 4, src_dc, 0, 0, 4, 4,
                         0x00CC0020u) == 1);
    CHECK(pi->present_seq == seq_before + 1);
    CHECK(pi->present_count == cnt_before + 1);

    /* Window-dc present (the game's slot-8 shape). */
    uint32_t main_hwnd = d2r_FindWindowA(g_mem, GS(0x100), 0);
    uint32_t win_dc = d2r_GetDC(main_hwnd);
    CHECK(win_dc != 0);
    CHECK(d2r_StretchBlt(win_dc, 0, 0, 8, 8, src_dc, 0, 0, 4, 4,
                         0x00CC0020u) == 1);
    CHECK(pi->present_seq == seq_before + 2);
    CHECK(pi->dib == dib && pi->bpp == 8);

    /* A 32bpp DIB blitted to the window is not a palette present: the
     * published record (still the 8bpp DIB) is untouched. */
    CHECK(d2r_StretchBlt(win_dc, 0, 0, 4, 4, dst_dc, 0, 0, 4, 4,
                         0x00CC0020u) == 1);
    CHECK(pi->present_seq == seq_before + 2);
    CHECK(pi->dib == dib && pi->bpp == 8 && pi->bits_addr == bits);

    /* The locked snapshot matches and owns its palette copy. */
    d2r_gdi_present_info snap;
    uint8_t snap_pal[D2R_GDI_PALETTE_BYTES];
    CHECK(d2r_gdi_present_snapshot(NULL, snap_pal) == 0);
    CHECK(d2r_gdi_present_snapshot(&snap, NULL) == 0);
    CHECK(d2r_gdi_present_snapshot(&snap, snap_pal) == 1);
    CHECK(snap.palette == snap_pal);
    CHECK(snap.present_seq == pi->present_seq && snap.dib == dib);
    CHECK(memcmp(snap_pal, pi->palette, D2R_GDI_PALETTE_BYTES) == 0);
    CHECK(d2r_ReleaseDC(main_hwnd, win_dc) == 1);

    /* Deleting the tracked DIB invalidates the present info (must be
     * deselected first, like Win32). */
    d2r_DeleteDC(src_dc);
    CHECK(d2r_DeleteObject(dib) == 1);
    CHECK(pi->dib == 0);

    d2r_DeleteDC(dst_dc);
    d2r_DeleteObject(dib32);
    d2r_DestroyWindow(d2r_FindWindowA(g_mem, GS(0x100), 0));
}

#ifdef SHIM_TEST_THREADS
/* ------------------------------------------------------------------ */
/* Cross-thread contracts: a message box that waits on another thread  */
/* holds no shim lock, and the present snapshot is consistent while a  */
/* GDI thread keeps presenting.                                        */
/* ------------------------------------------------------------------ */
static pthread_mutex_t g_mt_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_mt_cond = PTHREAD_COND_INITIALIZER;
static int g_mt_box_entered, g_mt_box_release, g_mt_getdc_done;
static uint32_t g_mt_getdc_result;

static int mt_wait_flag(int *flag, int ms) { /* 1 when *flag became set */
    struct timespec dl;
    clock_gettime(CLOCK_REALTIME, &dl);
    dl.tv_sec += ms / 1000;
    dl.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
    pthread_mutex_lock(&g_mt_lock);
    while (!*flag &&
           pthread_cond_timedwait(&g_mt_cond, &g_mt_lock, &dl) == 0) {}
    int r = *flag;
    pthread_mutex_unlock(&g_mt_lock);
    return r;
}
static void mt_set_flag(int *flag) {
    pthread_mutex_lock(&g_mt_lock);
    *flag = 1;
    pthread_cond_broadcast(&g_mt_cond);
    pthread_mutex_unlock(&g_mt_lock);
}

static int mt_blocking_box(void *user, const char *text, const char *caption,
                           uint32_t flags) {
    (void)user; (void)text; (void)caption; (void)flags;
    mt_set_flag(&g_mt_box_entered);
    pthread_mutex_lock(&g_mt_lock);
    while (!g_mt_box_release) pthread_cond_wait(&g_mt_cond, &g_mt_lock);
    pthread_mutex_unlock(&g_mt_lock);
    return D2R_IDCANCEL;
}

static void *mt_box_thread(void *arg) {
    (void)arg;
    return (void *)(intptr_t)d2r_MessageBoxA(g_mem, 0, 0, 0, D2R_MB_OK);
}
static void *mt_getdc_thread(void *arg) {
    (void)arg;
    uint32_t dc = d2r_GetDC(0);
    pthread_mutex_lock(&g_mt_lock);
    g_mt_getdc_result = dc;
    pthread_mutex_unlock(&g_mt_lock);
    mt_set_flag(&g_mt_getdc_done);
    return NULL;
}

static void test_message_box_unlocked(void) {
    fresh();
    d2r_user32_backend be = g_test_backend;
    be.message_box = mt_blocking_box;
    d2r_user32_set_backend(&be);
    g_mt_box_entered = g_mt_box_release = g_mt_getdc_done = 0;
    g_mt_getdc_result = 0;

    pthread_t box_t, dc_t;
    CHECK(pthread_create(&box_t, NULL, mt_box_thread, NULL) == 0);
    CHECK(mt_wait_flag(&g_mt_box_entered, 2000));
    /* While the box waits: another thread's shim call and the present
     * snapshot must both complete (bounded: a regression fails, then the
     * box is released so the test still terminates). */
    CHECK(pthread_create(&dc_t, NULL, mt_getdc_thread, NULL) == 0);
    CHECK(mt_wait_flag(&g_mt_getdc_done, 2000));
    d2r_gdi_present_info snap;
    uint8_t pal[D2R_GDI_PALETTE_BYTES];
    CHECK(d2r_gdi_present_snapshot(&snap, pal) == 1);
    mt_set_flag(&g_mt_box_release);
    void *ret = NULL;
    CHECK(pthread_join(box_t, &ret) == 0);
    CHECK((int)(intptr_t)ret == D2R_IDCANCEL);
    CHECK(pthread_join(dc_t, NULL) == 0);
    pthread_mutex_lock(&g_mt_lock);
    uint32_t dc = g_mt_getdc_result;
    pthread_mutex_unlock(&g_mt_lock);
    CHECK(dc != 0);
    CHECK(d2r_DeleteDC(dc) == 1);
}

/* A WndProc runs with no shim lock held. The game's window thread enters
 * one of its own critical sections inside a WndProc while another of its
 * threads holds that section across a USER32 call (1.14d when it exits:
 * IsIconic), so a shim lock kept across the WndProc deadlocks the two.
 * The probe is that WndProc; mt_game_thread is the other thread. */
static pthread_mutex_t g_mt_game_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_mt_probe_hwnd, g_mt_probe_msg; /* armed while msg != 0 */
static uint32_t g_mt_query_hwnd;
static int g_mt_probe_hits, g_mt_probe_passed;
static int g_mt_worker_ready, g_mt_proc_entered, g_mt_worker_done;
static pthread_t g_mt_worker;

static void *mt_game_thread(void *arg) {
    (void)arg;
    pthread_mutex_lock(&g_mt_game_lock);
    mt_set_flag(&g_mt_worker_ready);
    /* Bounded so a WndProc that never arrives cannot hang the test. */
    if (mt_wait_flag(&g_mt_proc_entered, 5000)) (void)d2r_IsIconic(g_mt_query_hwnd);
    pthread_mutex_unlock(&g_mt_game_lock);
    mt_set_flag(&g_mt_worker_done);
    return NULL;
}

static void mt_probe(uint32_t hwnd, uint32_t msg) {
    if (!g_mt_probe_msg || msg != g_mt_probe_msg) return;
    if (g_mt_probe_hwnd && hwnd != g_mt_probe_hwnd) return;
    g_mt_probe_msg = 0; /* one shot */
    g_mt_probe_hits++;
    mt_set_flag(&g_mt_proc_entered);
    /* The other thread has to get through its shim call while this WndProc
     * is still running. Bounded: a regression fails here, then the WndProc
     * returns and the shim lets the other thread go. */
    if (!mt_wait_flag(&g_mt_worker_done, 2000)) return;
    pthread_mutex_lock(&g_mt_game_lock);
    pthread_mutex_unlock(&g_mt_game_lock);
    g_mt_probe_passed++;
}

/* hwnd 0 matches any window (WM_CREATE: the handle is not known yet). */
static void mt_probe_arm(uint32_t hwnd, uint32_t msg) {
    g_mt_worker_ready = g_mt_proc_entered = g_mt_worker_done = 0;
    g_mt_probe_hits = g_mt_probe_passed = 0;
    CHECK(pthread_create(&g_mt_worker, NULL, mt_game_thread, NULL) == 0);
    CHECK(mt_wait_flag(&g_mt_worker_ready, 2000));
    g_mt_probe_hwnd = hwnd;
    g_mt_probe_msg = msg;
}
static void mt_probe_check(void) {
    g_mt_probe_msg = 0;
    mt_set_flag(&g_mt_proc_entered); /* a probe that never fired: release the thread */
    CHECK(pthread_join(g_mt_worker, NULL) == 0);
    CHECK(g_mt_probe_hits == 1);
    CHECK(g_mt_probe_passed == 1);
}

static void test_wndproc_unlocked(void) {
    fresh();
    uint32_t hwnd = make_main_window();
    uint32_t msg = GS(0x300);
    g_mt_query_hwnd = hwnd;

    mt_probe_arm(hwnd, 0x8456u);
    CHECK(d2r_SendMessageA(hwnd, 0x8456u, 0, 0) == 0);
    mt_probe_check();

    CHECK(d2r_PostMessageA(hwnd, 0x8457u, 1, 2));
    CHECK(d2r_GetMessageA(g_mem, msg, 0, 0, 0) == 1);
    mt_probe_arm(hwnd, 0x8457u);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    mt_probe_check();

    /* A TIMERPROC through DispatchMessageA. */
    d2r_store32(g_mem, msg + 0, hwnd, 0);
    d2r_store32(g_mem, msg + 4, D2R_WM_TIMER, 0);
    d2r_store32(g_mem, msg + 8, 88, 0);
    d2r_store32(g_mem, msg + 12, FAKE_WNDPROC2, 0);
    mt_probe_arm(hwnd, D2R_WM_TIMER);
    CHECK(d2r_DispatchMessageA(g_mem, msg) == 0);
    mt_probe_check();

    mt_probe_arm(hwnd, 0x8458u);
    d2r_CallWindowProcA(FAKE_WNDPROC1, hwnd, 0x8458u, 0, 0);
    mt_probe_check();

    /* Messages the shim sends from inside one of its own calls. */
    mt_probe_arm(hwnd, D2R_WM_SETFOCUS);
    d2r_SetFocus(hwnd);
    mt_probe_check();

    mt_probe_arm(0, D2R_WM_CREATE);
    uint32_t child = d2r_CreateWindowExA(
        g_mem, 0, GS(0x100), 0, D2R_WS_CHILD | D2R_WS_VISIBLE,
        10, 20, 100, 24, hwnd, 7, 0, 0);
    mt_probe_check();
    CHECK(d2r_IsWindow(child));

    /* The child's WM_DESTROY comes from a nested DestroyWindow, where the
     * calling thread holds the shim lock twice. */
    mt_probe_arm(child, D2R_WM_DESTROY);
    CHECK(d2r_DestroyWindow(hwnd) == 1);
    mt_probe_check();
    CHECK(!d2r_IsWindow(hwnd) && !d2r_IsWindow(child));
}

#define MT_FRAMES 400
static uint32_t g_mt_src_dc, g_mt_win_dc;

/* GDI thread: generation g sets every RGBQUAD to (g, g, g, 0) then
 * presents. A torn snapshot would mix two generations. */
static void *mt_present_thread(void *arg) {
    (void)arg;
    uint32_t entries = GS(0xC000);
    for (uint32_t g = 1; g <= MT_FRAMES; g++) {
        for (uint32_t i = 0; i < 256; i++)
            d2r_store32(g_mem, entries + i * 4, (g & 0xFFu) * 0x010101u, 0);
        d2r_SetDIBColorTable(g_mem, g_mt_src_dc, 0, 256, entries);
        d2r_StretchBlt(g_mt_win_dc, 0, 0, 2, 2, g_mt_src_dc, 0, 0, 2, 2,
                       0x00CC0020u);
    }
    return NULL;
}

static void test_present_snapshot_threads(void) {
    fresh();
    d2r_user32_set_memory(g_mem);
    uint32_t hwnd = make_main_window();
    uint32_t bmi = GS(0xB000), out = GS(0xB100);
    for (uint32_t i = 0; i < 44; i++) d2r_store8(g_mem, bmi + i, 0, 0);
    d2r_store32(g_mem, bmi, 40, 0);
    d2r_store32(g_mem, bmi + 4, 2, 0);
    d2r_store32(g_mem, bmi + 8, (uint32_t)-2, 0);
    d2r_store16(g_mem, bmi + 12, 1, 0);
    d2r_store16(g_mem, bmi + 14, 8, 0);
    d2r_store32(g_mem, bmi + 32, 1, 0);
    uint32_t dib = d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0);
    CHECK(dib != 0);
    g_mt_src_dc = d2r_CreateCompatibleDC(0);
    g_mt_win_dc = d2r_GetDC(hwnd);
    CHECK(g_mt_src_dc && g_mt_win_dc);
    CHECK(d2r_SelectObject(g_mt_src_dc, dib) == 0x80000100u);

    pthread_t t;
    CHECK(pthread_create(&t, NULL, mt_present_thread, NULL) == 0);
    uint32_t last_seq = 0, torn = 0, seen = 0, regress = 0;
    for (;;) {
        d2r_gdi_present_info snap;
        uint8_t pal[D2R_GDI_PALETTE_BYTES];
        d2r_gdi_present_snapshot(&snap, pal);
        if (snap.present_seq < last_seq) regress++;
        if (snap.present_seq != last_seq && snap.palette) {
            seen++;
            for (uint32_t i = 1; i < 256; i++)
                if (memcmp(pal, pal + i * 4, 4) != 0) { torn++; break; }
        }
        last_seq = snap.present_seq;
        if (last_seq >= MT_FRAMES) break;
    }
    CHECK(pthread_join(t, NULL) == 0);
    CHECK(torn == 0);
    CHECK(regress == 0);
    CHECK(seen >= 1);
    CHECK(d2r_gdi_last_present()->present_seq == MT_FRAMES);
    CHECK(d2r_gdi_last_present()->palette[0] == (MT_FRAMES & 0xFFu));

    CHECK(d2r_ReleaseDC(hwnd, g_mt_win_dc) == 1);
    CHECK(d2r_SelectObject(g_mt_src_dc, 0x80000100u) == dib);
    CHECK(d2r_DeleteDC(g_mt_src_dc) == 1);
    CHECK(d2r_DeleteObject(dib) == 1);
    d2r_DestroyWindow(hwnd);
}
#endif

/* IMM32: no IME anywhere. */
static void test_imm32(void) {
    fresh();
    CHECK(d2r_ImmGetContext(0x10004u) == 0);
    CHECK(d2r_ImmIsIME(0x04090409u) == 0);
    CHECK(d2r_ImmGetOpenStatus(0) == 0);
    CHECK(d2r_ImmSetOpenStatus(0, 1) == 0);
    CHECK(d2r_ImmGetConversionStatus(0, 0, 0) == 0);
    CHECK(d2r_ImmSetConversionStatus(0, 0, 0) == 0);
    CHECK(d2r_ImmGetCompositionStringA(0, 0x0008u, 0, 0) == -1);
    CHECK(d2r_ImmSimulateHotKey(0, 0) == 0);
    CHECK(d2r_ImmGetCandidateListCountA(0, 0) == 0);
    CHECK(d2r_ImmGetCandidateListA(0, 0, 0, 0) == 0);
    CHECK(d2r_ImmReleaseContext(0x10004u, 0) == 1);
}

/* Contract regressions use ordinary API calls, null arguments, supported
 * DIBs and bounded resource exhaustion; there is no guest game code. */
static void test_review_contracts(void) {
    fresh();
    uint32_t hwnd = make_main_window(), msg = GS(0xA00), rect = GS(0xA40);
    CHECK(sizeof(d2r_user32_msg) == 28);
    CHECK(d2r_RegisterClassA(g_mem, 0) == 0);
    CHECK(d2r_RegisterClassExA(NULL, 0) == 0);
    CHECK(d2r_AdjustWindowRect(NULL, 0, 0, 0) == 0);
    CHECK(d2r_AdjustWindowRectEx(g_mem, 0, 0, 0, 0) == 0);
    CHECK(d2r_GetClientRect(g_mem, hwnd, 0) == 0);
    CHECK(d2r_GetWindowRect(g_mem, hwnd, 0) == 0);
    CHECK(d2r_GetWindowPlacement(g_mem, hwnd, 0) == 0);
    CHECK(d2r_GetCursorPos(g_mem, 0) == 0);
    CHECK(d2r_GetMonitorInfoA(g_mem, D2R_HMONITOR_FAKE, 0) == 0);
    d2r_store32(g_mem, GS(0xD00), 64, 0);
    CHECK(d2r_GetMonitorInfoA(g_mem, D2R_HMONITOR_FAKE, GS(0xD00)) == 0);
    d2r_store32(g_mem, GS(0xD00), 72, 0);
    d2r_store32(g_mem, GS(0xD48), 0x12345678u, 0);
    CHECK(d2r_GetMonitorInfoA(g_mem, D2R_HMONITOR_FAKE, GS(0xD00)) == 1);
    CHECK(m32(GS(0xD00)) == 72 && m32(GS(0xD48)) == 0x12345678u);
    for (uint32_t i = 0; i < 48; i++) d2r_store8(g_mem, GS(0xD80) + i, 0, 0);
    guest_write_str(GS(0xDC0), "EXCLASS");
    d2r_store32(g_mem, GS(0xD80), 40, 0);
    CHECK(d2r_RegisterClassExA(g_mem, GS(0xD80)) == 0);
    d2r_store32(g_mem, GS(0xD80), 48, 0);
    d2r_store32(g_mem, GS(0xD88), FAKE_WNDPROC2, 0);
    d2r_store32(g_mem, GS(0xD94), 0x1234, 0);
    d2r_store32(g_mem, GS(0xDA8), GS(0xDC0), 0);
    CHECK(d2r_RegisterClassExA(g_mem, GS(0xD80)) == 0xC002u);
    uint32_t exwin = d2r_CreateWindowExA(g_mem, 0, 0xC002u, 0, 0,
        0, 0, 20, 20, 0, 0, 0x1234, 0);
    CHECK(exwin != 0 && g_calls[g_ncalls - 1].fn == FAKE_WNDPROC2);
    CHECK(d2r_DestroyWindow(exwin));
    CHECK(d2r_UnregisterClassA(g_mem, 0xC002u, 0x1234));
    CHECK(d2r_CharLowerBuffA(g_mem, 0, 1) == 0);
    CHECK(d2r_GetMessageA(g_mem, 0, 0, 0, 0) == -1);
    CHECK(d2r_GetMessageA(g_mem, msg, 0xDEADu, 0, 0) == -1);
    CHECK(d2r_PeekMessageA(g_mem, 0, 0, 0, 0, 0) == 0);
    CHECK(d2r_IsWindow(d2r_GetDesktopWindow()));
    CHECK(d2r_SetForegroundWindow(0xDEADu) == 0);
    CHECK(d2r_MonitorFromWindow(0xDEADu, D2R_MONITOR_DEFAULTTONULL) == 0);
    CHECK(d2r_FindWindowA(g_mem, 0xC001u, 0) == hwnd);
    CHECK(d2r_SetFocus(hwnd) == 0);
    CHECK(d2r_SetFocus(0) == hwnd && d2r_GetFocus() == 0);

    d2r_SetRect(g_mem, rect, 0, 0, 640, 480);
    CHECK(d2r_AdjustWindowRectEx(g_mem, rect, D2R_WS_OVERLAPPEDWINDOW, 0, 0));
    int32_t width = (int32_t)m32(rect + 8) - (int32_t)m32(rect);
    int32_t height = (int32_t)m32(rect + 12) - (int32_t)m32(rect + 4);
    uint32_t other = d2r_CreateWindowExA(g_mem, 0, GS(0x100), 0,
        D2R_WS_OVERLAPPEDWINDOW, 50, 70, width, height, 0, 0, 0, 0);
    CHECK(d2r_GetClientRect(g_mem, other, rect));
    CHECK(m32(rect + 8) == 640 && m32(rect + 12) == 480);
    uint32_t child = d2r_CreateWindowExA(g_mem, 0, GS(0x100), 0,
        D2R_WS_CHILD, 10, 20, 100, 24, other, 7, 0, 0);
    d2r_store32(g_mem, rect, 0, 0); d2r_store32(g_mem, rect + 4, 0, 0);
    CHECK(d2r_ClientToScreen(g_mem, child, rect));
    CHECK(m32(rect) == 64 && m32(rect + 4) == 112);
    CHECK(d2r_ScreenToClient(g_mem, child, rect));
    CHECK(m32(rect) == 0 && m32(rect + 4) == 0);
    CHECK(d2r_GetWindowLongA(g_mem, child, D2R_GWL_HWNDPARENT) == (int32_t)other);
    CHECK(d2r_SetWindowLongA(g_mem, child, 1, 123) == 0);
    CHECK(d2r_GetWindowLongA(g_mem, child, 1) == 123);
    CHECK(d2r_PostMessageA(child, 0x400, 0, 0));
    CHECK(d2r_PeekMessageA(g_mem, msg, other, 0, 0, D2R_PM_REMOVE));
    CHECK(m32(msg) == child);
    CHECK(d2r_DestroyWindow(other));
    CHECK(!d2r_IsWindow(child));

    be_push(D2R_WM_MOUSEMOVE, 0, 0);
    be_push(D2R_WM_KEYDOWN, 'A', 0);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, D2R_WM_KEYDOWN, D2R_WM_KEYDOWN,
                          D2R_PM_NOREMOVE));
    CHECK(m32(msg + 4) == D2R_WM_KEYDOWN);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, D2R_WM_KEYDOWN, D2R_WM_KEYDOWN,
                          D2R_PM_REMOVE));
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE));
    CHECK(m32(msg + 4) == D2R_WM_MOUSEMOVE);
    be_push(D2R_WM_KEYDOWN, D2R_VK_CAPITAL, 0);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE));
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_NOREMOVE));
    CHECK(d2r_GetKeyState(D2R_VK_CAPITAL) == 0);
    CHECK(d2r_PeekMessageA(g_mem, msg, 0, 0, 0, D2R_PM_REMOVE));
    CHECK((d2r_GetKeyState(D2R_VK_CAPITAL) & 1) == 1);
    CHECK(d2r_PostMessageA(0, 0x401, 55, 0));
    CHECK(d2r_PeekMessageA(g_mem, msg, UINT32_MAX, 0, 0, D2R_PM_REMOVE));
    CHECK(m32(msg) == 0 && m32(msg + 8) == 55);
    d2r_PostQuitMessage(9);
    CHECK(d2r_PeekMessageA(g_mem, msg, hwnd, 0x400, 0x400, D2R_PM_NOREMOVE) == 1);
    CHECK(m32(msg + 4) == D2R_WM_QUIT);
    CHECK(d2r_GetMessageA(g_mem, msg, hwnd, 0x400, 0x400) == 0);

    uint32_t timer1 = d2r_SetTimer(0, 0, 10, 0), timer2 = d2r_SetTimer(0, 0, 10, 0);
    CHECK(timer1 && timer2 && timer1 != timer2);
    CHECK(d2r_KillTimer(0, timer1) && d2r_KillTimer(0, timer2));
    CHECK(d2r_SetTimer(hwnd, 91, 10, FAKE_WNDPROC2) == 91);
    msleep(25);
    int calls = g_ncalls;
    CHECK(!d2r_PeekMessageA(g_mem, msg, 0, D2R_WM_KEYDOWN, D2R_WM_KEYUP, D2R_PM_REMOVE));
    CHECK(d2r_PeekMessageA(g_mem, msg, hwnd, D2R_WM_TIMER, D2R_WM_TIMER, D2R_PM_NOREMOVE));
    CHECK(g_ncalls == calls && m32(msg + 12) == FAKE_WNDPROC2);
    CHECK(d2r_PeekMessageA(g_mem, msg, hwnd, D2R_WM_TIMER, D2R_WM_TIMER, D2R_PM_REMOVE));
    d2r_DispatchMessageA(g_mem, msg);
    CHECK(g_ncalls == calls + 1 && g_calls[g_ncalls - 1].fn == FAKE_WNDPROC2);
    CHECK(d2r_KillTimer(hwnd, 91));
    uint32_t thread_timer = d2r_SetTimer(0, 0, 10, FAKE_WNDPROC2);
    CHECK(thread_timer != 0);
    msleep(25);
    calls = g_ncalls;
    CHECK(d2r_PeekMessageA(g_mem, msg, UINT32_MAX, 0, 0, D2R_PM_REMOVE));
    CHECK(m32(msg) == 0 && m32(msg + 12) == FAKE_WNDPROC2 && g_ncalls == calls);
    d2r_DispatchMessageA(g_mem, msg);
    CHECK(g_ncalls == calls + 1 && g_calls[g_ncalls - 1].hwnd == 0);
    CHECK(d2r_KillTimer(0, thread_timer));

    guest_write_str(GS(0xB00), "first\nsecond");
    CHECK(d2r_DrawTextA(g_mem, 0, GS(0xB00), -1, rect, 0) == 32);
    CHECK(d2r_DrawTextA(g_mem, 0, GS(0xB00), 5, rect, 0) == 16);
    CHECK(d2r_DrawTextA(g_mem, 0, 0, -1, rect, 0) == 0);
    CHECK(d2r_CharNextA(g_mem, GS(0xB00) + 12) == GS(0xB00) + 12);
    guest_write_str(GS(0xB40), "%p|%*d");
    d2r_store32(g_mem, GS(0xB80), 0x12AB, 0);
    d2r_store32(g_mem, GS(0xB84), (uint32_t)-4, 0);
    d2r_store32(g_mem, GS(0xB88), 7, 0);
    CHECK(d2r_wsprintfA(g_mem, GS(0xC00), GS(0xB40), GS(0xB80)) == 13);
    CHECK(strcmp_guest(GS(0xC00), "000012AB|7   "));
    d2r_DestroyWindow(hwnd);
}

static void test_dib_contracts(void) {
    fresh();
    uint32_t bmi = GS(0x1000), out = GS(0x1100);
    for (uint32_t i = 0; i < 48; i++) d2r_store8(g_mem, bmi + i, 0, 0);
    d2r_store32(g_mem, bmi, 40, 0);
    d2r_store32(g_mem, bmi + 4, 2, 0);
    d2r_store32(g_mem, bmi + 8, 2, 0); /* bottom-up */
    d2r_store16(g_mem, bmi + 12, 1, 0);
    d2r_store16(g_mem, bmi + 14, 8, 0);
    d2r_store32(g_mem, bmi + 32, 2, 0);
    d2r_store32(g_mem, bmi + 44, 0x00332211, 0);
    uint32_t src = d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0);
    CHECK(src != 0);
    uint32_t sbits = m32(out);
    d2r_store8(g_mem, sbits, 1, 0); /* bottom row */
    d2r_store8(g_mem, sbits + 1, 1, 0);
    d2r_store8(g_mem, sbits + 4, 0, 0); /* top row */
    d2r_store8(g_mem, sbits + 5, 1, 0);
    d2r_store32(g_mem, bmi + 8, (uint32_t)-2, 0);
    d2r_store16(g_mem, bmi + 14, 32, 0);
    uint32_t dst = d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0);
    CHECK(dst != 0);
    uint32_t dbits = m32(out);
    uint32_t sdc = d2r_CreateCompatibleDC(0), ddc = d2r_CreateCompatibleDC(0);
    CHECK(sdc != 0 && ddc != 0);
    uint32_t old_src = d2r_SelectObject(sdc, src), old_dst = d2r_SelectObject(ddc, dst);
    CHECK(old_src != 0 && old_dst != 0);
    CHECK(d2r_StretchBlt(ddc, 0, 0, 2, 2, sdc, 0, 0, 2, 2, 0x00CC0020u));
    CHECK(m32(dbits) == 0 && m32(dbits + 4) == 0x00332211);
    CHECK(m32(dbits + 8) == 0x00332211 && m32(dbits + 12) == 0x00332211);
    CHECK(d2r_gdi_last_present()->top_down == 0);
    CHECK(d2r_StretchBlt(ddc, -1, -1, 2, 2, sdc, 0, 0, 2, 2, 0x00CC0020u));
    CHECK(m32(dbits) == 0x00332211);
    CHECK(!d2r_StretchBlt(0, 0, 0, 2, 2, sdc, 0, 0, 2, 2, 0x00CC0020u));
    CHECK(!d2r_StretchBlt(ddc, 0, 0, 2, 2, sdc, 0, 0, 2, 2, 0));
    CHECK(d2r_SelectPalette(ddc, src, 0) == 0);
    CHECK(d2r_DeleteObject(src) == 0);
    CHECK(d2r_SelectObject(sdc, old_src) == src);
    CHECK(d2r_SelectObject(ddc, old_dst) == dst);
    CHECK(d2r_DeleteObject(src) && d2r_DeleteObject(dst));
    CHECK(d2r_DeleteDC(sdc) && d2r_DeleteDC(ddc));
    CHECK(d2r_CreateDIBSection(NULL, 0, bmi, 0, out, 0, 0) == 0);
    CHECK(d2r_CreateDIBSection(g_mem, 0, bmi, 0, 0, 0, 0) == 0);
    CHECK(d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 1, 0) == 0 && m32(out) == 0);
    d2r_store32(g_mem, bmi + 4, (uint32_t)-1, 0);
    CHECK(d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0) == 0);

    /* The bounded scratch allocator fails cleanly when its 16 MiB fills. */
    fresh();
    d2r_store32(g_mem, bmi + 4, 1024, 0);
    d2r_store32(g_mem, bmi + 8, (uint32_t)-2048, 0);
    uint32_t big1 = d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0);
    uint32_t big2 = d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0);
    CHECK(big1 != 0 && big2 != 0);
    CHECK(d2r_CreateDIBSection(g_mem, 0, bmi, 0, out, 0, 0) == 0 && m32(out) == 0);
    CHECK(d2r_DeleteObject(big1) && d2r_DeleteObject(big2));
}

/* ================================================================== */
int main(void) {
    /* Real production arena (4 GiB reservation). */
    g_mem = d2r_mem_reserve();
    if (!g_mem) {
        fprintf(stderr, "FAIL: d2r_mem_reserve unavailable\n");
        return 1;
    }
    d2r_user32_set_memory(g_mem);
    d2r_mem_set_trap(g_mem, record_trap, NULL);
    CHECK(d2r_mem_map(g_mem, GUEST_BASE, GUEST_SPAN,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    test_window_lifecycle();
    test_message_roundtrip();
    test_peek_post_quit();
    test_timers();
    test_subclass();
    test_key_state();
    test_wsprintf();
    test_misc_user32();
    test_clipboard();
    test_gdi();
    test_gdi_dib_present();
#ifdef SHIM_TEST_THREADS
    test_message_box_unlocked();
    test_wndproc_unlocked();
    test_present_snapshot_threads();
#endif
    test_imm32();
    test_review_contracts();
    test_dib_contracts();
    CHECK(guest_traps == 0);

    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    d2r_mem_destroy(g_mem);

    if (failures == 0) {
        printf("user32shim_test: all checks passed\n");
        return 0;
    }
    printf("user32shim_test: %d FAILURES\n", failures);
    return 1;
}
