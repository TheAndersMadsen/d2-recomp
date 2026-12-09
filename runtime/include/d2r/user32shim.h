/* d2r/user32shim.h — USER32 + GDI32 + IMM32 shim surface for recompiled
 * Diablo II (1.14b Game.exe: USER32 62, GDI32 23, IMM32 11 imports).
 *
 * Conventions (docs/reversing/SHIMS.md + docs/reversing/USER32.md):
 *   * Every guest pointer is a 32-bit linear address in the d2r_memory
 *     arena, passed as uint32_t and accessed ONLY through d2r_load8/16/32,
 *     d2r_store8/16/32 and d2r_copy (marker PC 0xFFFFFFFC so trap logs
 *     identify shim faults).
 *     Unlike winshim (whose thunk marshals C-string inputs to host
 *     pointers), this module reads guest strings itself — the dispatcher
 *     must pass plain linear addresses.
 *   * The first argument of every guest-memory-touching entry point is the
 *     current d2r_memory* (a future import adapter must insert it).
 *   * No Win32 names are declared; the alias section at the bottom maps
 *     import names onto d2r_ symbols (disable with D2R_NO_WIN32_ALIASES).
 *   * The shim never links SDL or the platform: the host is reached through
 *     the d2r_user32_backend function-pointer table (platform/host
 *     implements it). Without a backend a built-in headless one answers,
 *     so the shim is usable in tests and bring-up.
 *   * Shim state is process-global; the message pump and mutations use
 *     one recursive lock. Backend callbacks other than wait_message and
 *     message_box run WITH the lock held — they must not call back
 *     into d2r_* shim entry points (platform/host posts input through its
 *     own thread-safe ring instead). The GDI present info additionally
 *     has its own leaf lock (d2r_gdi_present_snapshot).
 *
 * This is a headless bring-up subset, not proven game compatibility.
 * Deviations and missing integration are documented in USER32.md.
 */
#ifndef D2R_USER32SHIM_H
#define D2R_USER32SHIM_H

#include <stdint.h>
#include "d2r/address_space.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Win32 constants (real values, D2R_ prefix). Only what the shims or  */
/* recompiled game reference; host_input.h carries the input subset.   */
/* ------------------------------------------------------------------ */

/* Messages (overlaps host_input.h by design — both carry real values). */
#define D2R_WM_CREATE            0x0001u
#define D2R_WM_DESTROY           0x0002u
#define D2R_WM_SIZE              0x0005u
#define D2R_WM_ACTIVATE          0x0006u
#define D2R_WM_SETFOCUS          0x0007u
#define D2R_WM_KILLFOCUS         0x0008u
#define D2R_WM_PAINT             0x000Fu
#define D2R_WM_CLOSE             0x0010u
#define D2R_WM_QUIT              0x0012u
#define D2R_WM_ERASEBKGND        0x0014u
#define D2R_WM_SHOWWINDOW        0x0018u
#define D2R_WM_ACTIVATEAPP       0x001Cu
#define D2R_WM_SETCURSOR         0x0020u
#define D2R_WM_WINDOWPOSCHANGED  0x0047u
#define D2R_WM_NCCREATE          0x0081u
#define D2R_WM_NCDESTROY         0x0082u
#define D2R_WM_NCHITTEST         0x0084u
#define D2R_WM_KEYDOWN           0x0100u
#define D2R_WM_KEYUP             0x0101u
#define D2R_WM_CHAR              0x0102u
#define D2R_WM_SYSKEYDOWN        0x0104u
#define D2R_WM_SYSKEYUP          0x0105u
#define D2R_WM_SYSCHAR           0x0106u
#define D2R_WM_COMMAND           0x0111u
#define D2R_WM_SYSCOMMAND        0x0112u
#define D2R_WM_TIMER             0x0113u
#define D2R_WM_MOUSEMOVE         0x0200u
#define D2R_WM_LBUTTONDOWN       0x0201u
#define D2R_WM_LBUTTONUP         0x0202u
#define D2R_WM_RBUTTONDOWN       0x0204u
#define D2R_WM_RBUTTONUP         0x0205u
#define D2R_WM_MBUTTONDOWN       0x0207u
#define D2R_WM_MBUTTONUP         0x0208u
#define D2R_WM_MOUSEWHEEL        0x020Au

#define D2R_WA_INACTIVE          0u
#define D2R_WA_ACTIVE            1u
#define D2R_WA_CLICKACTIVE       2u
#define D2R_SIZE_RESTORED        0u
#define D2R_SC_CLOSE             0xF060u
#define D2R_HTCLIENT             1u

/* PeekMessage options. */
#define D2R_PM_NOREMOVE          0x0000u
#define D2R_PM_REMOVE            0x0001u
#define D2R_PM_NOYIELD           0x0002u

/* SetWindowLongA/GetWindowLongA offsets. */
#define D2R_GWL_WNDPROC          (-4)
#define D2R_GWL_HINSTANCE        (-6)
#define D2R_GWL_HWNDPARENT       (-8)
#define D2R_GWL_STYLE            (-16)
#define D2R_GWL_ID               (-12)
#define D2R_GWL_EXSTYLE          (-20)
#define D2R_GWL_USERDATA         (-21)

/* ShowWindow commands (subset the game uses). */
#define D2R_SW_HIDE              0u
#define D2R_SW_SHOWNORMAL        1u
#define D2R_SW_SHOWMINIMIZED     2u
#define D2R_SW_SHOWMAXIMIZED     3u
#define D2R_SW_SHOWNOACTIVATE    4u
#define D2R_SW_SHOW              5u
#define D2R_SW_MINIMIZE          6u
#define D2R_SW_SHOWMINNOACTIVE   7u
#define D2R_SW_SHOWNA            8u
#define D2R_SW_RESTORE           9u

/* GetSystemMetrics indices (subset). */
#define D2R_SM_CXSCREEN          0
#define D2R_SM_CYSCREEN          1
#define D2R_SM_CXVSCROLL         2
#define D2R_SM_CYHSCROLL         3
#define D2R_SM_CYCAPTION         4
#define D2R_SM_CXDLGFRAME        7
#define D2R_SM_CYDLGFRAME        8
#define D2R_SM_CXICON            11
#define D2R_SM_CYICON            12
#define D2R_SM_CXCURSOR          13
#define D2R_SM_CYCURSOR          14
#define D2R_SM_CXFULLSCREEN      16
#define D2R_SM_CYFULLSCREEN      17
#define D2R_SM_MOUSEPRESENT      19
#define D2R_SM_SWAPBUTTON        23
#define D2R_SM_CXFRAME           32
#define D2R_SM_CYFRAME           33
#define D2R_SM_CXEDGE            45
#define D2R_SM_CYEDGE            46
#define D2R_SM_CXSMICON          49
#define D2R_SM_CYSMICON          50

/* MessageBoxA. */
#define D2R_MB_OK                0x0u
#define D2R_MB_OKCANCEL          0x1u
#define D2R_MB_YESNO             0x4u
#define D2R_MB_ICONERROR         0x10u
#define D2R_MB_ICONQUESTION      0x20u
#define D2R_MB_ICONWARNING       0x30u
#define D2R_MB_ICONINFORMATION   0x40u
#define D2R_IDOK                 1
#define D2R_IDCANCEL             2
#define D2R_IDABORT              3
#define D2R_IDRETRY              4
#define D2R_IDIGNORE             5
#define D2R_IDYES                6
#define D2R_IDNO                 7

/* SetWindowPos flags. */
#define D2R_SWP_NOSIZE           0x0001u
#define D2R_SWP_NOMOVE           0x0002u
#define D2R_SWP_NOZORDER         0x0004u
#define D2R_SWP_NOACTIVATE       0x0010u
#define D2R_SWP_FRAMECHANGED     0x0020u

/* LoadImageA types. */
#define D2R_IMAGE_BITMAP         0u
#define D2R_IMAGE_ICON           1u
#define D2R_IMAGE_CURSOR         2u
#define D2R_LR_LOADFROMFILE      0x0010u

/* Clipboard formats. */
#define D2R_CF_TEXT              1u
#define D2R_CF_BITMAP            2u
#define D2R_CF_UNICODETEXT       13u

/* MonitorFromWindow. */
#define D2R_MONITOR_DEFAULTTONULL   0u
#define D2R_MONITOR_DEFAULTTOPRIMARY 1u
#define D2R_MONITOR_DEFAULTTONEAREST 2u

/* Window style bits used by frame math (GetSystemMetrics/AdjustWindowRectEx). */
#define D2R_WS_POPUP             0x80000000u
#define D2R_WS_CHILD             0x40000000u
#define D2R_WS_VISIBLE           0x10000000u
#define D2R_WS_CAPTION           0x00C00000u
#define D2R_WS_BORDER            0x00800000u
#define D2R_WS_DLGFRAME          0x00400000u
#define D2R_WS_THICKFRAME        0x00040000u
#define D2R_WS_OVERLAPPEDWINDOW  0x00CF0000u
#define D2R_WS_EX_DLGMODALFRAME  0x00000001u
#define D2R_WS_EX_CLIENTEDGE     0x00000200u

/* MK_ key-state flags carried in mouse-message wParam (real values,
 * same as host_input.h). */
#define D2R_MK_LBUTTON           0x0001u
#define D2R_MK_RBUTTON           0x0002u
#define D2R_MK_SHIFT             0x0004u
#define D2R_MK_CONTROL           0x0008u
#define D2R_MK_MBUTTON           0x0010u

/* VK codes the shim itself consumes (key state / WM_CHAR synthesis).
 * Full table lives in platform/host/host_input.h. */
#define D2R_VK_LBUTTON           0x01u
#define D2R_VK_RBUTTON           0x02u
#define D2R_VK_MBUTTON           0x04u
#define D2R_VK_BACK              0x08u
#define D2R_VK_TAB               0x09u
#define D2R_VK_RETURN            0x0Du
#define D2R_VK_SHIFT             0x10u
#define D2R_VK_CONTROL           0x11u
#define D2R_VK_MENU              0x12u
#define D2R_VK_CAPITAL           0x14u
#define D2R_VK_ESCAPE            0x1Bu
#define D2R_VK_SPACE             0x20u
#define D2R_VK_NUMLOCK           0x90u
#define D2R_VK_SCROLL            0x91u

/* ------------------------------------------------------------------ */
/* Handle spaces (process-global, opaque to the guest):                */
/*   windows    0x00010000 + 4n   (0x00010000 = desktop window)        */
/*   DCs        0x00020000 + 4n                                        */
/*   GDI objs   0x00030000 + 4n                                        */
/*   cursor/icon images 0x00040000 + id                                */
/*   stock GDI  0x80000000 | index                                     */
/* ------------------------------------------------------------------ */
#define D2R_HWND_DESKTOP         0x00010000u
#define D2R_HMONITOR_FAKE        0x00010001u

typedef uint32_t d2r_LRESULT;
typedef uint32_t d2r_ATOM;

/* Guest-shape MSG (28 bytes x86 layout); identical to d2r_host_msg so the
 * backend hands these over with a field copy. */
typedef struct d2r_user32_msg {
    uint32_t hwnd;
    uint32_t message;
    uint32_t wparam;
    uint32_t lparam;
    uint32_t time;   /* post tick, ms (GetTickCount semantics) */
    int32_t  pt_x;
    int32_t  pt_y;
} d2r_user32_msg;

/* ------------------------------------------------------------------ */
/* Host backend: the platform (platform/host) implements this table    */
/* and installs it with d2r_user32_set_backend(). wait_message and    */
/* message_box run unlocked (they may wait on another thread); other  */
/* callbacks hold the lock and must not re-enter.                     */
/* Install/reset the backend only while the message pump is idle.     */
/* ------------------------------------------------------------------ */
typedef struct d2r_user32_backend {
    void *user;
    /* Pull one host input message; 1 + *out filled, 0 = none. remove=0
     * leaves it queued (PM_NOREMOVE). Optional wait: block up to
     * timeout_ms for input, return when it may be ready (NULL = the shim
     * polls on a 1 ms sleep). */
    int  (*peek_message)(void *user, d2r_user32_msg *out, int remove);
    int  (*wait_message)(void *user, uint32_t timeout_ms);
    /* Window services (main window). */
    void (*set_window_title)(void *user, const char *title);
    void (*set_window_size)(void *user, int w, int h);
    void (*get_client_size)(void *user, int *w, int *h);
    /* Cursor. */
    void (*show_cursor)(void *user, int visible);
    void (*set_cursor_pos)(void *user, int x, int y);
    int  (*get_cursor_pos)(void *user, int *x, int *y); /* 1 when known  */
    /* Modal message box; returns a D2R_ID* code (NULL = stderr log only). */
    int  (*message_box)(void *user, const char *text, const char *caption,
                        uint32_t flags);
    /* Optional clipboard (CF_TEXT, UTF-8/ASCII). clipboard_get with
     * out == NULL returns the required byte count, 0 when empty. */
    int  (*clipboard_set)(void *user, const char *text, uint32_t len);
    uint32_t (*clipboard_get)(void *user, char *out, uint32_t cap);
    /* Optional accepted host held state; high bit only, no pressed latch.
     * Runs under shim lock; must not re-enter shim or wait for main thread. */
    int32_t (*async_key_state)(void *user, uint32_t vk);
} d2r_user32_backend;

void d2r_user32_set_backend(const d2r_user32_backend *backend);

/* Register the emulated address space for entry points that touch guest
 * memory without taking it as a parameter (StretchBlt bit blits). The
 * shell/test calls this once after arena creation (single-space model). */
void d2r_user32_set_memory(d2r_memory *mem);

/* Game video mode for GetSystemMetrics/monitor geometry (default 640x480;
 * the video layer calls this when the game changes resolution). */
void d2r_user32_set_mode(int32_t width, int32_t height);

/* Test/bring-up hygiene: wipe every table, reset counters/key state and
 * reinstall the headless default backend. */
void d2r_user32_reset(void);

/* ------------------------------------------------------------------ */
/* Guest WndProc invocation hook                                       */
/*                                                                     */
/* DispatchMessageA / SendMessageA / timers with a proc must call the  */
/* LIFTED guest code. The shim calls d2r_call_guest_wndproc(); the     */
/* dispatcher implements it (strong symbol: runs the lifted function   */
/* with the guest ABI and current address space). A weak default here  */
/* logs once and returns 0 so the shim links standalone; tests provide */
/* a native fake. Signature (Win32 x86 stdcall order):                 */
/*   LRESULT proc(HWND, UINT, WPARAM, LPARAM)                          */
/* TIMERPROCs share the argument layout and go through the same hook.  */
/* ------------------------------------------------------------------ */
d2r_LRESULT d2r_call_guest_wndproc(uint32_t guest_fn, uint32_t hwnd,
                                   uint32_t msg, uint32_t wparam,
                                   uint32_t lparam);

/* ================================================================== */
/* USER32                                                              */
/* ================================================================== */

/* --- Window classes ------------------------------------------------ */
/* RegisterClassA(lpWndClassA at `wc`): 40-byte x86 struct. Returns an
 * ATOM (0xC000 | idx) or 0. */
d2r_ATOM d2r_RegisterClassA(d2r_memory *mem, uint32_t wc);
/* RegisterClassExA(lpWndClassExA at `wcx`): 48-byte x86 struct. */
d2r_ATOM d2r_RegisterClassExA(d2r_memory *mem, uint32_t wcx);
/* UnregisterClassA(lpClassName (name or atom), hInstance). */
int      d2r_UnregisterClassA(d2r_memory *mem, uint32_t name,
                              uint32_t instance);

/* --- Windows ------------------------------------------------------- */
/* CreateWindowExA. `cls`/`title` are guest string addresses (cls may be
 * an atom: HIWORD == 0). Sends WM_CREATE (lParam = supplied lpParam,
 * deviation: no CREATESTRUCT block); a wndproc returning -1 fails the
 * creation. The first top-level window becomes the "main" window whose
 * size/title drive the backend. */
uint32_t d2r_CreateWindowExA(d2r_memory *mem, uint32_t exstyle,
                             uint32_t cls, uint32_t title, uint32_t style,
                             int32_t x, int32_t y, int32_t w, int32_t h,
                             uint32_t parent, uint32_t menu,
                             uint32_t instance, uint32_t lparam);
int      d2r_DestroyWindow(uint32_t hwnd);
int      d2r_ShowWindow(uint32_t hwnd, uint32_t cmd);
int      d2r_UpdateWindow(uint32_t hwnd);
int      d2r_SetWindowPos(uint32_t hwnd, uint32_t after, int32_t x,
                          int32_t y, int32_t cx, int32_t cy, uint32_t flags);
int      d2r_MoveWindow(uint32_t hwnd, int32_t x, int32_t y, int32_t w,
                        int32_t h, int repaint);
int      d2r_GetClientRect(d2r_memory *mem, uint32_t hwnd, uint32_t rect);
int      d2r_GetWindowRect(d2r_memory *mem, uint32_t hwnd, uint32_t rect);
int      d2r_AdjustWindowRect(d2r_memory *mem, uint32_t rect,
                              uint32_t style, int menu);
int      d2r_AdjustWindowRectEx(d2r_memory *mem, uint32_t rect,
                                uint32_t style, int menu, uint32_t exstyle);
int32_t  d2r_SetWindowLongA(d2r_memory *mem, uint32_t hwnd, int32_t index,
                            int32_t value);
int32_t  d2r_GetWindowLongA(d2r_memory *mem, uint32_t hwnd, int32_t index);
d2r_LRESULT d2r_DefWindowProcA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                               uint32_t lparam);
/* Forwards to d2r_call_guest_wndproc(prev, ...) — subclass chains. */
d2r_LRESULT d2r_CallWindowProcA(uint32_t prev_proc, uint32_t hwnd,
                                uint32_t msg, uint32_t wparam,
                                uint32_t lparam);
uint32_t d2r_FindWindowA(d2r_memory *mem, uint32_t class_name,
                         uint32_t window_name);
uint32_t d2r_GetDesktopWindow(void);
int      d2r_IsWindow(uint32_t hwnd);
int      d2r_IsWindowVisible(uint32_t hwnd);
int      d2r_IsIconic(uint32_t hwnd);
int      d2r_GetWindowPlacement(d2r_memory *mem, uint32_t hwnd,
                                uint32_t placement);
uint32_t d2r_MonitorFromWindow(uint32_t hwnd, uint32_t flags);
int      d2r_GetMonitorInfoA(d2r_memory *mem, uint32_t monitor,
                             uint32_t info);
int      d2r_SetForegroundWindow(uint32_t hwnd);
uint32_t d2r_SetFocus(uint32_t hwnd);
uint32_t d2r_GetFocus(void);
uint32_t d2r_GetActiveWindow(void);

/* --- Message queue -------------------------------------------------- */
/* PeekMessageA: 1 when a message matched (written to guest `msg`), 0
 * otherwise. hwnd/min/max filter as in Win32 (min=max=0 = no range
 * filter; hwnd=0 = any). PM_REMOVE consumes. */
int      d2r_PeekMessageA(d2r_memory *mem, uint32_t msg, uint32_t hwnd,
                          uint32_t min, uint32_t max, uint32_t remove);
/* GetMessageA: 1 normally, 0 on WM_QUIT, -1 on a bad `msg` address.
 * Blocks (backend wait_message, else a 1 ms poll) until one arrives. */
int      d2r_GetMessageA(d2r_memory *mem, uint32_t msg, uint32_t hwnd,
                         uint32_t min, uint32_t max);
/* TranslateMessage: synthesizes WM_CHAR/WM_SYSCHAR into the posted queue
 * for the keydown just retrieved, UNLESS the backend already delivered a
 * matching WM_CHAR right after it (no double characters). */
int      d2r_TranslateMessage(d2r_memory *mem, uint32_t msg);
/* DispatchMessageA: calls the window's (possibly subclassed) guest
 * wndproc through d2r_call_guest_wndproc; returns its LRESULT. Thread
 * messages (hwnd == 0) return 0 like Win32. */
d2r_LRESULT d2r_DispatchMessageA(d2r_memory *mem, uint32_t msg);
int      d2r_PostMessageA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                          uint32_t lparam);
/* Same-thread synchronous dispatch through the guest hook. */
d2r_LRESULT d2r_SendMessageA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                             uint32_t lparam);
void     d2r_PostQuitMessage(int32_t exit_code);
uint32_t d2r_SetTimer(uint32_t hwnd, uint32_t id, uint32_t elapse_ms,
                      uint32_t timerproc);
int      d2r_KillTimer(uint32_t hwnd, uint32_t id);

/* --- Input / cursor ------------------------------------------------- */
int      d2r_GetCursorPos(d2r_memory *mem, uint32_t point);
int      d2r_SetCursorPos(int32_t x, int32_t y);
/* Classic display counter: >=0 visible, <0 hidden (starts at 0). Calls
 * the backend show_cursor whenever the visibility flips. */
int      d2r_ShowCursor(int show);
uint32_t d2r_SetCursor(uint32_t cursor);
uint32_t d2r_LoadCursorA(d2r_memory *mem, uint32_t instance,
                         uint32_t name);
int      d2r_ClipCursor(d2r_memory *mem, uint32_t rect);
/* SHORT semantics: 0x8000 when down (+0x0001 toggle for
 * Caps/Num/Scroll). State is tracked from the message stream. */
int32_t  d2r_GetKeyState(int32_t vk);
int32_t  d2r_GetAsyncKeyState(int32_t vk);
int      d2r_ScreenToClient(d2r_memory *mem, uint32_t hwnd, uint32_t point);
int      d2r_ClientToScreen(d2r_memory *mem, uint32_t hwnd, uint32_t point);

/* --- System / resources / strings ----------------------------------- */
int      d2r_GetSystemMetrics(int index);
int      d2r_MessageBoxA(d2r_memory *mem, uint32_t hwnd, uint32_t text,
                         uint32_t caption, uint32_t type);
/* DrawTextA: nothing is rendered (D2 draws text with its own fonts).
 * Counts '\n'-separated lines and returns lines * 16 as the height, so
 * layout math sees a stable answer; the guest rect is left untouched. */
int      d2r_DrawTextA(d2r_memory *mem, uint32_t hdc, uint32_t text,
                       int32_t count, uint32_t rect, uint32_t flags);
/* wsprintfA/wvsprintfA: variadic args are read FROM THE GUEST STACK —
 * `args` is the linear address of the first variadic argument (the
 * dispatcher passes guest ESP+12 at a wsprintfA callee entry, including
 * the return-address slot; wsprintfA is cdecl). Max 1024 bytes
 * (Win32 wsprintf limit). Returns chars written. */
int      d2r_wsprintfA(d2r_memory *mem, uint32_t out, uint32_t fmt,
                       uint32_t args);
int      d2r_wvsprintfA(d2r_memory *mem, uint32_t out, uint32_t fmt,
                        uint32_t args);
/* Resources: no resource parsing — LoadStringA returns 0 (not found),
 * icon/cursor/accelerator loaders return opaque pseudo handles. */
int      d2r_LoadStringA(d2r_memory *mem, uint32_t instance, uint32_t id,
                         uint32_t buffer, int32_t cap);
uint32_t d2r_LoadIconA(d2r_memory *mem, uint32_t instance, uint32_t name);
uint32_t d2r_LoadImageA(d2r_memory *mem, uint32_t instance, uint32_t name,
                        uint32_t type, int32_t cx, int32_t cy,
                        uint32_t flags);
uint32_t d2r_LoadAcceleratorsA(d2r_memory *mem, uint32_t instance,
                               uint32_t name);
int      d2r_TranslateAcceleratorA(uint32_t hwnd, uint32_t accel,
                                   uint32_t msg);
uint32_t d2r_RegisterWindowMessageA(d2r_memory *mem, uint32_t name);
uint32_t d2r_CharNextA(d2r_memory *mem, uint32_t ptr);
uint32_t d2r_CharLowerBuffA(d2r_memory *mem, uint32_t str, uint32_t len);
uint32_t d2r_GetKeyboardLayout(uint32_t thread);
int      d2r_ChangeDisplaySettingsA(d2r_memory *mem, uint32_t devmode,
                                    uint32_t flags);
int      d2r_SystemParametersInfoA(d2r_memory *mem, uint32_t action,
                                   uint32_t param, uint32_t ini,
                                   uint32_t winini);
int      d2r_TrackMouseEvent(d2r_memory *mem, uint32_t event);
int      d2r_SetRect(d2r_memory *mem, uint32_t rect, int32_t left,
                     int32_t top, int32_t right, int32_t bottom);
int      d2r_CopyRect(d2r_memory *mem, uint32_t dst, uint32_t src);
/* pt passed unpacked (64-bit POINT by value = two stack slots). */
int      d2r_PtInRect(d2r_memory *mem, uint32_t rect, int32_t x, int32_t y);
int      d2r_IntersectRect(d2r_memory *mem, uint32_t dst, uint32_t a,
                           uint32_t b);

/* --- Clipboard (CF_TEXT) -------------------------------------------- */
int      d2r_OpenClipboard(uint32_t hwnd);
int      d2r_CloseClipboard(void);
int      d2r_EmptyClipboard(void);
/* Handle is a guest linear address of a NUL-terminated string (GMEM_
 * FIXED semantics); the bytes are copied into the shim clipboard. */
uint32_t d2r_SetClipboardData(d2r_memory *mem, uint32_t format,
                              uint32_t handle);
/* Returns a guest linear address holding a copy of the text (shim
 * scratch allocation), 0 when empty/unsupported format. */
uint32_t d2r_GetClipboardData(d2r_memory *mem, uint32_t format);
int      d2r_IsClipboardFormatAvailable(uint32_t format);

/* ================================================================== */
/* GDI32 (minimal: D2 renders text/graphics itself; GDI is only used   */
/* for splash/compat paths. Every behavior is documented in USER32.md) */
/* ================================================================== */
uint32_t d2r_GetDC(uint32_t hwnd);
int      d2r_ReleaseDC(uint32_t hwnd, uint32_t hdc);
uint32_t d2r_CreateDCA(d2r_memory *mem, uint32_t driver, uint32_t device,
                       uint32_t output, uint32_t init);
uint32_t d2r_CreateCompatibleDC(uint32_t hdc);
int      d2r_DeleteDC(uint32_t hdc);
uint32_t d2r_CreateCompatibleBitmap(uint32_t hdc, int32_t w, int32_t h);
uint32_t d2r_CreateBitmap(int32_t w, int32_t h, uint32_t planes,
                          uint32_t bits_per_pixel, uint32_t bits);
/* Allocates the pixel buffer in shim scratch space (arena pages committed
 * on demand) and stores its linear address into the guest dword at
 * `bits_out`. Fails (0) without an mmap-backed arena. */
uint32_t d2r_CreateDIBSection(d2r_memory *mem, uint32_t hdc, uint32_t bmi,
                              uint32_t usage, uint32_t bits_out,
                              uint32_t section, uint32_t offset);
/* SetDIBColorTable(hdc, iStart, cEntries, pacolors guest): copies
 * RGBQUADs (4 B each, B/G/R/rsv) into the color table of the DIB
 * selected in `hdc` and returns cEntries (0 on failure). The table is
 * preserved and applied by StretchBlt present (see BOOT.md §3/B10). */
uint32_t d2r_SetDIBColorTable(d2r_memory *mem, uint32_t hdc, uint32_t start,
                              uint32_t count, uint32_t entries);
/* GDI present facts for the platform video backend (the lifted GDI
 * backend StretchBlts its 8-bit DIB to a window DC; the host presents it).
 * Only StretchBlt from an 8bpp DIB (with its colour table) into a
 * non-memory DC (GetDC/CreateDCA: screen or window) publishes a present;
 * a blit into a memory DC is an off-screen copy and changes nothing here.
 * `palette` is 256 RGBQUADs (host memory, B/G/R/rsv). version bumps on
 * SetDIBColorTable, present_count/present_seq on every such present. */
#define D2R_GDI_PALETTE_BYTES 1024u
typedef struct d2r_gdi_present_info {
    uint32_t        dib;        /* source DIB object handle              */
    uint32_t        bits_addr;  /* guest linear address of indices       */
    int32_t         width, height; /* normalized (height positive)       */
    uint32_t        stride;     /* bytes per source row                  */
    const uint8_t  *palette;    /* 256 * 4 bytes, host memory            */
    uint32_t        palette_version;
    uint32_t        present_count;
    uint32_t        present_seq; /* monotonically increasing             */
    int             top_down;   /* 1: first storage row is top, 0: bottom */
    uint32_t        bpp;        /* source bits per pixel (8 when published) */
} d2r_gdi_present_info;

/* The live record, read WITHOUT any lock: only for the thread that issues
 * the GDI calls (or while it is quiesced). */
const d2r_gdi_present_info *d2r_gdi_last_present(void);
/* Consistent copy for any thread: fills *out and copies the 256 RGBQUADs
 * into `palette` (out->palette points there, or is NULL if none was ever
 * published), under a leaf lock that is never held while waiting on the
 * shim lock or a backend. The guest pixels at bits_addr are NOT
 * synchronized: a reader on another thread can see a partly drawn frame.
 * Returns 1, or 0 on NULL arguments. */
int d2r_gdi_present_snapshot(d2r_gdi_present_info *out,
                             uint8_t palette[D2R_GDI_PALETTE_BYTES]);
/* Lock-free atomic check: 1 if present_seq or palette_version changed since
 * last_seq / last_pal_ver (and present_seq != 0), 0 otherwise. */
int d2r_gdi_present_changed(uint32_t last_seq, uint32_t last_pal_ver);
uint32_t d2r_CreateFontA(d2r_memory *mem, int32_t height, int32_t width,
                         int32_t escapement, int32_t orientation,
                         int32_t weight, uint32_t italic, uint32_t underline,
                         uint32_t strikeout, uint32_t charset,
                         uint32_t out_precision, uint32_t clip_precision,
                         uint32_t quality, uint32_t pitch_family,
                         uint32_t face);
int      d2r_DeleteObject(uint32_t obj);
uint32_t d2r_SelectObject(uint32_t hdc, uint32_t obj);
uint32_t d2r_SelectPalette(uint32_t hdc, uint32_t palette, int force_bg);
uint32_t d2r_RealizePalette(uint32_t hdc);
uint32_t d2r_CreatePalette(d2r_memory *mem, uint32_t log_palette);
uint32_t d2r_SetPaletteEntries(d2r_memory *mem, uint32_t palette,
                               uint32_t start, uint32_t count,
                               uint32_t entries);
uint32_t d2r_SetTextColor(uint32_t hdc, uint32_t color);
uint32_t d2r_SetBkColor(uint32_t hdc, uint32_t color);
int      d2r_SetBkMode(uint32_t hdc, int mode);
uint32_t d2r_GetPixel(uint32_t hdc, int32_t x, int32_t y);
/* Fills x86 32-bit INT advances (fixed 8 px monospace) for [first,last]. */
int      d2r_GetCharWidthA(d2r_memory *mem, uint32_t hdc, uint32_t first,
                           uint32_t last, uint32_t buffer);
/* Positive-scale SRCCOPY: nearest-neighbor 8/32-bit source to 32-bit
 * destination DIB; ordinary screen DCs publish present info only. */
int      d2r_StretchBlt(uint32_t dst_dc, int32_t x, int32_t y, int32_t w,
                        int32_t h, uint32_t src_dc, int32_t sx, int32_t sy,
                        int32_t sw, int32_t sh, uint32_t rop);
int      d2r_GdiFlush(void);
uint32_t d2r_GdiSetBatchLimit(uint32_t limit);
uint32_t d2r_GetStockObject(int32_t index);

/* ================================================================== */
/* IMM32 — "no IME" behavior: ImmGetContext returns 0 and everything   */
/* else fails-or-no-ops so guest IME paths disable themselves.         */
/* ================================================================== */
uint32_t d2r_ImmGetContext(uint32_t hwnd);
int      d2r_ImmReleaseContext(uint32_t hwnd, uint32_t context);
int      d2r_ImmGetOpenStatus(uint32_t context);
int      d2r_ImmSetOpenStatus(uint32_t context, int open);
int      d2r_ImmGetConversionStatus(uint32_t context, uint32_t conversion,
                                    uint32_t sentence);
int      d2r_ImmSetConversionStatus(uint32_t context, uint32_t conversion,
                                    uint32_t sentence);
int32_t  d2r_ImmGetCompositionStringA(uint32_t context, uint32_t index,
                                      uint32_t buffer, int32_t len);
uint32_t d2r_ImmIsIME(uint32_t keyboard_layout);
int      d2r_ImmSimulateHotKey(uint32_t hwnd, uint32_t hotkey);
uint32_t d2r_ImmGetCandidateListCountA(uint32_t context,
                                       uint32_t list_count);
uint32_t d2r_ImmGetCandidateListA(uint32_t context, uint32_t index,
                                  uint32_t list, int32_t len);

/* ================================================================== */
/* WIN32 IMPORT-BINDING ALIASES (thin #defines, like winshim.h;        */
/* disabled with D2R_NO_WIN32_ALIASES).                                */
/* ================================================================== */
#ifndef D2R_NO_WIN32_ALIASES

#define RegisterClassA            d2r_RegisterClassA
#define RegisterClassExA          d2r_RegisterClassExA
#define UnregisterClassA          d2r_UnregisterClassA
#define CreateWindowExA           d2r_CreateWindowExA
#define DestroyWindow             d2r_DestroyWindow
#define ShowWindow                d2r_ShowWindow
#define UpdateWindow              d2r_UpdateWindow
#define SetWindowPos              d2r_SetWindowPos
#define MoveWindow                d2r_MoveWindow
#define GetClientRect             d2r_GetClientRect
#define GetWindowRect             d2r_GetWindowRect
#define AdjustWindowRect          d2r_AdjustWindowRect
#define AdjustWindowRectEx        d2r_AdjustWindowRectEx
#define SetWindowLongA            d2r_SetWindowLongA
#define GetWindowLongA            d2r_GetWindowLongA
#define DefWindowProcA            d2r_DefWindowProcA
#define CallWindowProcA           d2r_CallWindowProcA
#define FindWindowA               d2r_FindWindowA
#define GetDesktopWindow          d2r_GetDesktopWindow
#define IsWindow                  d2r_IsWindow
#define IsWindowVisible           d2r_IsWindowVisible
#define IsIconic                  d2r_IsIconic
#define GetWindowPlacement        d2r_GetWindowPlacement
#define MonitorFromWindow         d2r_MonitorFromWindow
#define GetMonitorInfoA           d2r_GetMonitorInfoA
#define SetForegroundWindow       d2r_SetForegroundWindow
#define SetFocus                  d2r_SetFocus
#define GetFocus                  d2r_GetFocus
#define GetActiveWindow           d2r_GetActiveWindow

#define PeekMessageA              d2r_PeekMessageA
#define GetMessageA               d2r_GetMessageA
#define TranslateMessage          d2r_TranslateMessage
#define DispatchMessageA          d2r_DispatchMessageA
#define PostMessageA              d2r_PostMessageA
#define SendMessageA              d2r_SendMessageA
#define PostQuitMessage           d2r_PostQuitMessage
#define SetTimer                  d2r_SetTimer
#define KillTimer                 d2r_KillTimer

#define GetCursorPos              d2r_GetCursorPos
#define SetCursorPos              d2r_SetCursorPos
#define ShowCursor                d2r_ShowCursor
#define SetCursor                 d2r_SetCursor
#define LoadCursorA               d2r_LoadCursorA
#define ClipCursor                d2r_ClipCursor
#define GetKeyState               d2r_GetKeyState
#define GetAsyncKeyState          d2r_GetAsyncKeyState
#define ScreenToClient            d2r_ScreenToClient
#define ClientToScreen            d2r_ClientToScreen

#define GetSystemMetrics          d2r_GetSystemMetrics
#define MessageBoxA               d2r_MessageBoxA
#define DrawTextA                 d2r_DrawTextA
#define wsprintfA                 d2r_wsprintfA
#define wvsprintfA                d2r_wvsprintfA
#define LoadStringA               d2r_LoadStringA
#define LoadIconA                 d2r_LoadIconA
#define LoadImageA                d2r_LoadImageA
#define LoadAcceleratorsA         d2r_LoadAcceleratorsA
#define TranslateAcceleratorA     d2r_TranslateAcceleratorA
#define RegisterWindowMessageA    d2r_RegisterWindowMessageA
#define CharNextA                 d2r_CharNextA
#define CharLowerBuffA            d2r_CharLowerBuffA
#define GetKeyboardLayout         d2r_GetKeyboardLayout
#define ChangeDisplaySettingsA    d2r_ChangeDisplaySettingsA
#define SystemParametersInfoA     d2r_SystemParametersInfoA
#define TrackMouseEvent           d2r_TrackMouseEvent
#define SetRect                   d2r_SetRect
#define CopyRect                  d2r_CopyRect
#define PtInRect                  d2r_PtInRect
#define IntersectRect             d2r_IntersectRect

#define OpenClipboard             d2r_OpenClipboard
#define CloseClipboard            d2r_CloseClipboard
#define EmptyClipboard            d2r_EmptyClipboard
#define SetClipboardData          d2r_SetClipboardData
#define GetClipboardData          d2r_GetClipboardData
#define IsClipboardFormatAvailable d2r_IsClipboardFormatAvailable

#define GetDC                     d2r_GetDC
#define ReleaseDC                 d2r_ReleaseDC
#define CreateDCA                 d2r_CreateDCA
#define CreateCompatibleDC        d2r_CreateCompatibleDC
#define DeleteDC                  d2r_DeleteDC
#define CreateCompatibleBitmap    d2r_CreateCompatibleBitmap
#define CreateBitmap              d2r_CreateBitmap
#define CreateDIBSection          d2r_CreateDIBSection
#define SetDIBColorTable          d2r_SetDIBColorTable
#define CreateFontA               d2r_CreateFontA
#define DeleteObject              d2r_DeleteObject
#define SelectObject              d2r_SelectObject
#define SelectPalette             d2r_SelectPalette
#define RealizePalette            d2r_RealizePalette
#define CreatePalette             d2r_CreatePalette
#define SetPaletteEntries         d2r_SetPaletteEntries
#define SetTextColor              d2r_SetTextColor
#define SetBkColor                d2r_SetBkColor
#define SetBkMode                 d2r_SetBkMode
#define GetPixel                  d2r_GetPixel
#define GetCharWidthA             d2r_GetCharWidthA
#define StretchBlt                d2r_StretchBlt
#define GdiFlush                  d2r_GdiFlush
#define GdiSetBatchLimit          d2r_GdiSetBatchLimit
#define GetStockObject            d2r_GetStockObject

#define ImmGetContext             d2r_ImmGetContext
#define ImmReleaseContext         d2r_ImmReleaseContext
#define ImmGetOpenStatus          d2r_ImmGetOpenStatus
#define ImmSetOpenStatus          d2r_ImmSetOpenStatus
#define ImmGetConversionStatus    d2r_ImmGetConversionStatus
#define ImmSetConversionStatus    d2r_ImmSetConversionStatus
#define ImmGetCompositionStringA  d2r_ImmGetCompositionStringA
#define ImmIsIME                  d2r_ImmIsIME
#define ImmSimulateHotKey         d2r_ImmSimulateHotKey
#define ImmGetCandidateListCountA d2r_ImmGetCandidateListCountA
#define ImmGetCandidateListA      d2r_ImmGetCandidateListA

#endif /* D2R_NO_WIN32_ALIASES */

#ifdef __cplusplus
}
#endif
#endif /* D2R_USER32SHIM_H */
