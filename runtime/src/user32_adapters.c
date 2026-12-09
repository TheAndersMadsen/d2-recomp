/* user32_adapters.c — USER32.dll import adapters + guest WndProc hook.
 *
 * See d2r/user32_adapters.h for the contract. Each adapter reads the raw
 * stack dwords the dispatcher marshaled, supplies the process arena where
 * the user32shim body wants a d2r_memory*, and returns the body's result
 * for EAX. Argument widths and conventions come from
 * metadata/win32-import-contracts.json; nothing here is inferred.
 */
#include "d2r/user32_adapters.h"

#include <stdatomic.h>
#include <stdio.h>

#define D2R_NO_WIN32_ALIASES
#include "d2r/user32shim.h"

#define M  (c->mem)
#define I(i) ((int32_t)a[i])

/* Adapter body generator: `expr` sees `c` (d2r_cpu*) and `a` (args). */
#define ADAPT(name, expr)                                                   \
    static uint32_t a_##name(d2r_cpu *c, const uint32_t *a) {               \
        (void)c;                                                            \
        (void)a;                                                            \
        if (d2r_guest_stopped(c)) return 0;                                  \
        return (uint32_t)(expr);                                            \
    }

/* ---- windows / classes -------------------------------------------------- */
ADAPT(RegisterClassA,      d2r_RegisterClassA(M, a[0]))
ADAPT(UnregisterClassA,    d2r_UnregisterClassA(M, a[0], a[1]))
ADAPT(CreateWindowExA,     d2r_CreateWindowExA(M, a[0], a[1], a[2], a[3],
                                               I(4), I(5), I(6), I(7),
                                               a[8], a[9], a[10], a[11]))
ADAPT(DestroyWindow,       d2r_DestroyWindow(a[0]))
ADAPT(ShowWindow,          d2r_ShowWindow(a[0], a[1]))
ADAPT(UpdateWindow,        d2r_UpdateWindow(a[0]))
ADAPT(SetWindowPos,        d2r_SetWindowPos(a[0], a[1], I(2), I(3), I(4),
                                            I(5), a[6]))
ADAPT(MoveWindow,          d2r_MoveWindow(a[0], I(1), I(2), I(3), I(4),
                                          (int)a[5]))
ADAPT(GetClientRect,       d2r_GetClientRect(M, a[0], a[1]))
ADAPT(GetWindowRect,       d2r_GetWindowRect(M, a[0], a[1]))
ADAPT(AdjustWindowRectEx,  d2r_AdjustWindowRectEx(M, a[0], a[1], (int)a[2],
                                                  a[3]))
ADAPT(DefWindowProcA,      d2r_DefWindowProcA(a[0], a[1], a[2], a[3]))
ADAPT(FindWindowA,         d2r_FindWindowA(M, a[0], a[1]))
ADAPT(GetDesktopWindow,    d2r_GetDesktopWindow())
ADAPT(IsWindow,            d2r_IsWindow(a[0]))
ADAPT(IsWindowVisible,     d2r_IsWindowVisible(a[0]))
ADAPT(IsIconic,            d2r_IsIconic(a[0]))
ADAPT(GetWindowPlacement,  d2r_GetWindowPlacement(M, a[0], a[1]))
ADAPT(MonitorFromWindow,   d2r_MonitorFromWindow(a[0], a[1]))
ADAPT(GetMonitorInfoA,     d2r_GetMonitorInfoA(M, a[0], a[1]))
ADAPT(SetForegroundWindow, d2r_SetForegroundWindow(a[0]))
ADAPT(SetFocus,            d2r_SetFocus(a[0]))

/* ---- message queue ------------------------------------------------------- */
ADAPT(PeekMessageA,        d2r_PeekMessageA(M, a[0], a[1], a[2], a[3], a[4]))
ADAPT(GetMessageA,         d2r_GetMessageA(M, a[0], a[1], a[2], a[3]))
ADAPT(TranslateMessage,    d2r_TranslateMessage(M, a[0]))
ADAPT(DispatchMessageA,    d2r_DispatchMessageA(M, a[0]))
ADAPT(SendMessageA,        d2r_SendMessageA(a[0], a[1], a[2], a[3]))
ADAPT(PostQuitMessage,     (d2r_PostQuitMessage(I(0)), 0u))
ADAPT(RegisterWindowMessageA, d2r_RegisterWindowMessageA(M, a[0]))
ADAPT(LoadAcceleratorsA,   d2r_LoadAcceleratorsA(M, a[0], a[1]))
ADAPT(TranslateAcceleratorA, d2r_TranslateAcceleratorA(a[0], a[1], a[2]))

/* ---- input / cursor / metrics ------------------------------------------- */
ADAPT(GetCursorPos,        d2r_GetCursorPos(M, a[0]))
ADAPT(SetCursorPos,        d2r_SetCursorPos(I(0), I(1)))
ADAPT(ShowCursor,          d2r_ShowCursor((int)a[0]))
ADAPT(LoadCursorA,         d2r_LoadCursorA(M, a[0], a[1]))
ADAPT(GetKeyState,         d2r_GetKeyState(I(0)))
ADAPT(GetAsyncKeyState,    d2r_GetAsyncKeyState(I(0)))
ADAPT(GetKeyboardLayout,   d2r_GetKeyboardLayout(a[0]))
ADAPT(TrackMouseEvent,     d2r_TrackMouseEvent(M, a[0]))
ADAPT(GetSystemMetrics,    d2r_GetSystemMetrics((int)I(0)))
ADAPT(SystemParametersInfoA, d2r_SystemParametersInfoA(M, a[0], a[1], a[2],
                                                       a[3]))
ADAPT(ChangeDisplaySettingsA, d2r_ChangeDisplaySettingsA(M, a[0], a[1]))

/* ---- rectangles ---------------------------------------------------------- */
ADAPT(SetRect,             d2r_SetRect(M, a[0], I(1), I(2), I(3), I(4)))
ADAPT(CopyRect,            d2r_CopyRect(M, a[0], a[1]))
ADAPT(IntersectRect,       d2r_IntersectRect(M, a[0], a[1], a[2]))
/* PtInRect(const RECT *, POINT): the POINT is passed BY VALUE as two
 * stack dwords (x then y) — 12 bytes total per the contract. */
ADAPT(PtInRect,            d2r_PtInRect(M, a[0], I(1), I(2)))

/* ---- text / resources / dialogs ----------------------------------------- */
ADAPT(MessageBoxA,         d2r_MessageBoxA(M, a[0], a[1], a[2], a[3]))
static uint32_t a_MessageBoxW(d2r_cpu *c, const uint32_t *a) {
    if (d2r_guest_stopped(c)) return 0;
    return (a[3] & 0xFu) == 4u /* MB_YESNO */ ? 6u /* IDYES */ : 1u /* IDOK */;
}
ADAPT(DrawTextA,           d2r_DrawTextA(M, a[0], a[1], I(2), a[3], a[4]))
ADAPT(LoadStringA,         d2r_LoadStringA(M, a[0], a[1], a[2], I(3)))
ADAPT(LoadImageA,          d2r_LoadImageA(M, a[0], a[1], a[2], I(3), I(4),
                                          a[5]))
ADAPT(CharNextA,           d2r_CharNextA(M, a[0]))
ADAPT(CharLowerBuffA,      d2r_CharLowerBuffA(M, a[0], a[1]))
ADAPT(wvsprintfA,          d2r_wvsprintfA(M, a[0], a[1], a[2]))

/* wsprintfA(LPSTR, LPCSTR, ...) is cdecl variadic: two fixed dwords, the
 * variadic list starts at the guest stack slot right after them
 * ([ESP+12] with ESP at the return address). The caller pops. */
static uint32_t a_wsprintfA(d2r_cpu *c, const uint32_t *a) {
    if (d2r_guest_stopped(c)) return 0;
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    if (esp > UINT32_MAX - 12u) {
        d2r_trap("wsprintfA variadic arguments cross the guest address boundary", 0xFFFFFFFCu);
        return 0;
    }
    return (uint32_t)d2r_wsprintfA(c->mem, a[0], a[1], esp + 12u);
}

/* ---- DC / clipboard ------------------------------------------------------ */
ADAPT(GetDC,               d2r_GetDC(a[0]))
ADAPT(ReleaseDC,           d2r_ReleaseDC(a[0], a[1]))
ADAPT(OpenClipboard,       d2r_OpenClipboard(a[0]))
ADAPT(CloseClipboard,      d2r_CloseClipboard())
ADAPT(EmptyClipboard,      d2r_EmptyClipboard())
ADAPT(SetClipboardData,    d2r_SetClipboardData(M, a[0], a[1]))
ADAPT(GetClipboardData,    d2r_GetClipboardData(M, a[0]))
ADAPT(IsClipboardFormatAvailable, d2r_IsClipboardFormatAvailable(a[0]))

/* ---- uncatalogued extras (SDK WINAPI, not imported by 1.14b Game.exe) --- */
ADAPT(RegisterClassExA,    d2r_RegisterClassExA(M, a[0]))
ADAPT(AdjustWindowRect,    d2r_AdjustWindowRect(M, a[0], a[1], (int)a[2]))
ADAPT(SetWindowLongA,      d2r_SetWindowLongA(M, a[0], I(1), I(2)))
ADAPT(GetWindowLongA,      d2r_GetWindowLongA(M, a[0], I(1)))
ADAPT(CallWindowProcA,     d2r_CallWindowProcA(a[0], a[1], a[2], a[3], a[4]))
ADAPT(PostMessageA,        d2r_PostMessageA(a[0], a[1], a[2], a[3]))
ADAPT(SetTimer,            d2r_SetTimer(a[0], a[1], a[2], a[3]))
ADAPT(KillTimer,           d2r_KillTimer(a[0], a[1]))
ADAPT(ScreenToClient,      d2r_ScreenToClient(M, a[0], a[1]))
ADAPT(ClientToScreen,      d2r_ClientToScreen(M, a[0], a[1]))
ADAPT(SetCursor,           d2r_SetCursor(a[0]))
ADAPT(ClipCursor,          d2r_ClipCursor(M, a[0]))
ADAPT(GetFocus,            d2r_GetFocus())
ADAPT(GetActiveWindow,     d2r_GetActiveWindow())
ADAPT(LoadIconA,           d2r_LoadIconA(M, a[0], a[1]))

#define S(name, n) {#name, a_##name, n, D2R_CONV_STDCALL}

/* nargs = contract stack_bytes / 4 (metadata/win32-import-contracts.json). */
static const d2r_user32_adapter k_table[] = {
    S(AdjustWindowRectEx, 4),   S(ChangeDisplaySettingsA, 2),
    S(CharLowerBuffA, 2),       S(CharNextA, 1),
    S(CloseClipboard, 0),       S(CopyRect, 2),
    S(CreateWindowExA, 12),     S(DefWindowProcA, 4),
    S(DestroyWindow, 1),        S(DispatchMessageA, 1),
    S(DrawTextA, 5),            S(EmptyClipboard, 0),
    S(FindWindowA, 2),          S(GetActiveWindow, 0),
    S(GetAsyncKeyState, 1),     S(GetClientRect, 2),
    S(GetClipboardData, 1),     S(GetCursorPos, 1),
    S(GetDC, 1),                S(GetDesktopWindow, 0),
    S(GetKeyState, 1),          S(GetKeyboardLayout, 1),
    S(GetMessageA, 4),          S(GetMonitorInfoA, 2),
    S(GetSystemMetrics, 1),     S(GetWindowPlacement, 2),
    S(GetWindowRect, 2),        S(IntersectRect, 3),
    S(IsClipboardFormatAvailable, 1), S(IsIconic, 1),
    S(IsWindow, 1),             S(IsWindowVisible, 1),
    S(LoadAcceleratorsA, 2),    S(LoadCursorA, 2),
    S(LoadImageA, 6),           S(LoadStringA, 4),
    S(MessageBoxA, 4),          S(MessageBoxW, 4),
    S(MonitorFromWindow, 2),    S(MoveWindow, 6),
    S(OpenClipboard, 1),        S(PeekMessageA, 5),
    S(PostQuitMessage, 1),      S(PtInRect, 3),
    S(RegisterClassA, 1),       S(RegisterWindowMessageA, 1),
    S(ReleaseDC, 2),            S(SendMessageA, 4),
    S(SetClipboardData, 2),     S(SetCursorPos, 2),
    S(SetFocus, 1),             S(SetForegroundWindow, 1),
    S(SetRect, 5),              S(SetWindowPos, 7),
    S(ShowCursor, 1),           S(ShowWindow, 2),
    S(SystemParametersInfoA, 4), S(TrackMouseEvent, 1),
    S(TranslateAcceleratorA, 3), S(TranslateMessage, 1),
    S(UnregisterClassA, 2),     S(UpdateWindow, 1),
    {"wsprintfA", a_wsprintfA, 2, D2R_CONV_CDECL},
    S(wvsprintfA, 3),
};

static const d2r_user32_adapter k_extra[] = {
    S(RegisterClassExA, 1),     S(AdjustWindowRect, 3),
    S(SetWindowLongA, 3),       S(GetWindowLongA, 2),
    S(CallWindowProcA, 5),      S(PostMessageA, 4),
    S(SetTimer, 4),             S(KillTimer, 2),
    S(ScreenToClient, 2),       S(ClientToScreen, 2),
    S(SetCursor, 1),            S(ClipCursor, 1),
    S(GetFocus, 0),             S(LoadIconA, 2),
};

#undef S

const d2r_user32_adapter *d2r_user32_adapter_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof k_table / sizeof k_table[0]);
    return k_table;
}

const d2r_user32_adapter *d2r_user32_adapter_extra_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof k_extra / sizeof k_extra[0]);
    return k_extra;
}

static int register_rows(const d2r_user32_adapter *t, uint32_t n) {
    int ok = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (d2r_register_shim_ex("USER32.dll", t[i].name, t[i].fn, t[i].nargs,
                                 (d2r_conv)t[i].conv, "user32",
                                 "USER32 seams onto user32shim; guest "
                                 "wndprocs and TIMERPROCs run lifted via "
                                 "d2r_call_guest_wndproc",
                                 D2R_SHIM_FULL) != 0) {
            fprintf(stderr, "d2r-user32-adapters: registering USER32.dll!%s "
                    "failed\n", t[i].name);
            return -1;
        }
        ok++;
    }
    return ok;
}

int d2r_register_user32(void) {
    uint32_t n;
    const d2r_user32_adapter *t = d2r_user32_adapter_table(&n);
    return register_rows(t, n);
}

int d2r_register_user32_extras(void) {
    uint32_t n;
    const d2r_user32_adapter *t = d2r_user32_adapter_extra_table(&n);
    return register_rows(t, n);
}

/* ---- guest WndProc / TIMERPROC hook -------------------------------------- */

static atomic_uint_fast64_t g_callbacks, g_refused;
static atomic_uint g_max_depth;
static _Thread_local uint32_t t_depth;

/* Internal companion to the weak standalone shim hook. A zero callback
 * result is never used as a stop signal; callers query the bound CPU. */
int d2r_user32_guest_stopped(void);
int d2r_user32_guest_stopped(void) {
    return d2r_guest_stopped(d2r_current_cpu());
}

/* Strong definition of the hook user32shim.c declares weak. */
d2r_LRESULT d2r_call_guest_wndproc(uint32_t guest_fn, uint32_t hwnd,
                                   uint32_t msg, uint32_t wparam,
                                   uint32_t lparam) {
    d2r_cpu *c = d2r_current_cpu();
    if (!c) {
        atomic_fetch_add(&g_refused, 1);
        char what[160];
        snprintf(what, sizeof what,
                 "guest WndProc 0x%08x (msg 0x%04x) invoked outside guest "
                 "context: no current cpu", guest_fn, msg);
        d2r_trap(what, guest_fn);
        return 0;
    }
    if (d2r_guest_stopped(c)) {
        atomic_fetch_add(&g_refused, 1);
        return 0;
    }
    const uint32_t args[4] = {hwnd, msg, wparam, lparam};
    uint32_t depth = ++t_depth;
    unsigned prev = atomic_load(&g_max_depth);
    while (depth > prev &&
           !atomic_compare_exchange_weak(&g_max_depth, &prev, depth)) {
    }
    atomic_fetch_add(&g_callbacks, 1);
    uint32_t r = 0;
    d2r_guest_outcome outcome = d2r_call_guest_ex(c, guest_fn, args, 4, &r);
    t_depth--;
    if (outcome == D2R_GUEST_STOPPED) return 0;
    return r;
}

d2r_user32_adapter_stats d2r_user32_adapter_get_stats(void) {
    d2r_user32_adapter_stats s;
    s.callbacks = atomic_load(&g_callbacks);
    s.refused = atomic_load(&g_refused);
    s.max_depth = atomic_load(&g_max_depth);
    return s;
}

void d2r_user32_adapter_reset_stats(void) {
    atomic_store(&g_callbacks, 0);
    atomic_store(&g_refused, 0);
    atomic_store(&g_max_depth, 0);
}
