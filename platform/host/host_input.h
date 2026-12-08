/* host_input.h — Win32-style message queue for the d2r desktop host.
 *
 * The recompiled game owns a classic Win32 message loop (PeekMessageA /
 * GetMessageA on its own thread). UI reality on macOS/iOS (and SDL reality
 * everywhere) is the opposite: only the main thread may touch the window and
 * pump OS events. So the host INVERTS the flow:
 *
 *   main thread   SDL event pump -> translate -> d2r_host_input_post()
 *                                        |   (ring buffer, mutex-guarded)
 *   game thread   d2r_host_peek_message() -> WM_* handling in game code
 *
 * The struct below mirrors the guest MSG layout 1:1 (32-bit WPARAM/LPARAM),
 * so the future PeekMessageA/GetMessageA shims are thin field copies.
 *
 * Coordinate model: mouse events arrive in WINDOW pixels; the pump maps them
 * through the letterbox view (see d2r_host_view) into GAME pixels before
 * posting, so wParam/lParam carry the values the game expects.
 *
 * This header is SDL-free: the pure translation helpers (view fit, pointer
 * mapping, VK codes, lParam/wParam packing, UTF-8 decode) are unit-tested in
 * host_input_test.c without opening a window. SDL3 types appear only in
 * sdl_input.c.
 */
#ifndef D2R_HOST_INPUT_H
#define D2R_HOST_INPUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Win32 constants (real values; D2R_ prefix per repo style).
 * ------------------------------------------------------------------ */
#define D2R_WM_SIZE          0x0005u
#define D2R_WM_ACTIVATE      0x0006u
#define D2R_WM_CLOSE         0x0010u
#define D2R_WM_PAINT         0x000Fu
#define D2R_WM_QUIT          0x0012u
#define D2R_WM_KEYDOWN       0x0100u
#define D2R_WM_KEYUP         0x0101u
#define D2R_WM_CHAR          0x0102u
#define D2R_WM_SYSKEYDOWN    0x0104u
#define D2R_WM_SYSKEYUP      0x0105u
#define D2R_WM_MOUSEMOVE     0x0200u
#define D2R_WM_LBUTTONDOWN   0x0201u
#define D2R_WM_LBUTTONUP     0x0202u
#define D2R_WM_RBUTTONDOWN   0x0204u
#define D2R_WM_RBUTTONUP     0x0205u
#define D2R_WM_MBUTTONDOWN   0x0207u
#define D2R_WM_MBUTTONUP     0x0208u
#define D2R_WM_MOUSEWHEEL    0x020Au

/* MK_ key-state flags carried in mouse-message wParam (real values). */
#define D2R_MK_LBUTTON 0x0001u
#define D2R_MK_RBUTTON 0x0002u
#define D2R_MK_SHIFT   0x0004u
#define D2R_MK_CONTROL 0x0008u
#define D2R_MK_MBUTTON 0x0010u

/* VK_ codes the game consumes ('0'-'9'/'A'-'Z' are plain ASCII). */
#define D2R_VK_LBUTTON    0x01u
#define D2R_VK_RBUTTON    0x02u
#define D2R_VK_CANCEL     0x03u
#define D2R_VK_MBUTTON    0x04u
#define D2R_VK_BACK       0x08u
#define D2R_VK_TAB        0x09u
#define D2R_VK_RETURN     0x0Du
#define D2R_VK_SHIFT      0x10u
#define D2R_VK_CONTROL    0x11u
#define D2R_VK_MENU       0x12u  /* Alt                              */
#define D2R_VK_PAUSE      0x13u
#define D2R_VK_CAPITAL    0x14u  /* Caps Lock                        */
#define D2R_VK_ESCAPE     0x1Bu
#define D2R_VK_SPACE      0x20u
#define D2R_VK_PRIOR      0x21u  /* Page Up                          */
#define D2R_VK_NEXT       0x22u  /* Page Down                        */
#define D2R_VK_END        0x23u
#define D2R_VK_HOME       0x24u
#define D2R_VK_LEFT       0x25u
#define D2R_VK_UP         0x26u
#define D2R_VK_RIGHT      0x27u
#define D2R_VK_DOWN       0x28u
#define D2R_VK_SNAPSHOT   0x2Cu  /* Print Screen                     */
#define D2R_VK_INSERT     0x2Du
#define D2R_VK_DELETE     0x2Eu
#define D2R_VK_NUMPAD0    0x60u
#define D2R_VK_NUMPAD9    0x69u
#define D2R_VK_MULTIPLY   0x6Au
#define D2R_VK_ADD        0x6Bu
#define D2R_VK_SUBTRACT   0x6Du
#define D2R_VK_DECIMAL    0x6Eu
#define D2R_VK_DIVIDE     0x6Fu
#define D2R_VK_F1         0x70u
#define D2R_VK_F12        0x7Bu
#define D2R_VK_NUMLOCK    0x90u
#define D2R_VK_OEM_1      0xBAu  /* ;: on US                         */
#define D2R_VK_OEM_PLUS   0xBBu
#define D2R_VK_OEM_COMMA  0xBCu
#define D2R_VK_OEM_MINUS  0xBDu
#define D2R_VK_OEM_PERIOD 0xBEu
#define D2R_VK_OEM_2      0xBFu  /* /?                               */
#define D2R_VK_OEM_3      0xC0u  /* `~                               */
#define D2R_VK_OEM_4      0xDBu  /* [{                               */
#define D2R_VK_OEM_5      0xDCu  /* \|                               */
#define D2R_VK_OEM_6      0xDDu  /* ]}                               */
#define D2R_VK_OEM_7      0xDEu  /* '"                               */

/* ------------------------------------------------------------------ *
 * Message: guest-shape MSG (32-bit fields, like the winshim world).
 * ------------------------------------------------------------------ */
typedef struct d2r_host_msg {
    uint32_t hwnd;       /* single window: always 0                     */
    uint32_t message;    /* D2R_WM_*                                    */
    uint32_t wParam;     /* VK code / char / wheel+MK packing           */
    uint32_t lParam;     /* key/point packing, see helpers below        */
    uint32_t time;       /* post tick, ms (GetTickCount semantics)      */
    int32_t  pt_x;       /* cursor in GAME pixels at post time          */
    int32_t  pt_y;
} d2r_host_msg;

/* ------------------------------------------------------------------ *
 * View: where the game image sits inside the window (letterbox).
 * The video backend computes it; the input pump maps through it.
 * ------------------------------------------------------------------ */
typedef struct d2r_host_view {
    int32_t dst_x, dst_y;   /* top-left of game image in window pixels  */
    int32_t dst_w, dst_h;   /* scaled size (integer multiple when >=1x) */
    int32_t game_w, game_h; /* native game resolution                   */
} d2r_host_view;

/* ------------------------------------------------------------------ *
 * Pure translation helpers (unit-tested in host_input_test.c).
 * ------------------------------------------------------------------ */

/* Fit a game_w x game_h image inside a win_w x win_h window, centered:
 * integer multiple when the window is at least 1x, otherwise a fractional
 * downscale that still fits (aspect always preserved). Returns 0 on a
 * degenerate argument, 1 and fills *out on success. */
int d2r_host_fit_view(int win_w, int win_h, int game_w, int game_h,
                      d2r_host_view *out);

/* Map a window pixel into game pixels via the view. Values outside the
 * image clamp to [0, game-1] (the Win32 cursor sticks at window edges).
 * Returns 1 when the point is inside the image, 0 when it was clamped. */
int d2r_host_map_pointer(const d2r_host_view *v, int win_x, int win_y,
                         int *game_x, int *game_y);

/* SDL keycode ( SDLK_* ) -> VK_ code; 0 when unmapped. */
uint32_t d2r_host_vk_from_keycode(uint32_t keycode);

/* SDL scancode ( SDL_SCANCODE_* ) -> IBM PC set-1 scan code for the
 * lParam 16-23 field, and the set of keys Win32 flags as "extended"
 * (bit 24: right Ctrl/Alt, arrows, Ins/Del/Home/End/PgUp/PgDn, KP / and
 * KP Enter). scan1 returns 0 for keys off the main block (F13+, media). */
uint8_t  d2r_host_scan1_from_scancode(int scancode);
int      d2r_host_scancode_is_extended(int scancode);

/* lParam packing, Win32 conventions:
 *   key messages   bits 0-15 repeat(1) | 16-23 scan | 24 extended |
 *                  29 context(Alt)    | 30 prev down | 31 transition(up)
 *   mouse messages LOWORD=x, HIWORD=y (each truncated to 16 bits, so
 *                  negative coordinates wrap like Win32 LOWORD/HIWORD). */
uint32_t d2r_host_key_lparam(uint8_t scan, int extended, int context,
                             int prev_down, int up);
uint32_t d2r_host_point_lparam(int32_t x, int32_t y);

/* wParam packing: mouse = MK_ flags; wheel = HIWORD delta | LOWORD MK_
 * (delta in Win32 units: +120/-120 per notch, positive = away from user). */
uint32_t d2r_host_mouse_wparam(uint32_t mk_flags);
uint32_t d2r_host_wheel_wparam(int32_t delta, uint32_t mk_flags);

/* Minimal UTF-8 decoder for SDL_EVENT_TEXT_INPUT -> WM_CHAR. Decodes one
 * codepoint; returns bytes consumed (>=1), or 0 at end of string. Malformed
 * sequences consume 1 byte and yield 0xFFFD (U+REPLACEMENT CHARACTER). */
int d2r_host_utf8_next(const char *s, uint32_t *cp);

/* ------------------------------------------------------------------ *
 * Queue: main thread posts, game thread peeks. One host, one window.
 * ------------------------------------------------------------------ */
#define D2R_HOST_MSG_MAX 512u

typedef struct d2r_host_input d2r_host_input;

/* Fullscreen toggle fired on the main thread when the player hits
 * Alt+Enter (the host owns mode switches; the event is NOT forwarded). */
typedef void (*d2r_host_fullscreen_fn)(void *user);

d2r_host_input *d2r_host_input_create(void);
void d2r_host_input_destroy(d2r_host_input *in);

/* Register the Alt+Enter hook (main thread, before pumping). */
void d2r_host_input_set_fullscreen_cb(d2r_host_input *in,
                                      d2r_host_fullscreen_fn fn, void *user);

/* Publish the current letterbox view; the pump maps through it. Call from
 * the main thread after the video backend reports a new view. */
void d2r_host_input_set_view(d2r_host_input *in, const d2r_host_view *view);

/* Drain OS events and post translated messages. MAIN THREAD ONLY
 * (SDL event queues are main-thread). */
void d2r_host_input_pump(d2r_host_input *in);

/* PeekMessage semantics for the game thread: returns 1 and fills *out when
 * a message is available. remove=0 leaves it queued (PM_NOREMOVE). */
int  d2r_host_peek_message(d2r_host_input *in, d2r_host_msg *out, int remove);

/* Post an arbitrary message (also the test seam; host_main posts WM_QUIT
 * through it). Returns 1 posted, 0 if the queue is full (msg is dropped,
 * counter bumped). */
int  d2r_host_input_post(d2r_host_input *in, const d2r_host_msg *msg);

/* Host-initiated shutdown requested (window close / Alt+F4). The game still
 * receives WM_CLOSE first and decides what to do; WM_QUIT is posted by the
 * host_main after it, matching the Win32 PostQuitMessage flow. */
int  d2r_host_input_quit(const d2r_host_input *in);

#ifdef __cplusplus
}
#endif
#endif /* D2R_HOST_INPUT_H */
