/* sdl_input.c — SDL3 events -> Win32-style message queue.
 *
 * Main thread: d2r_host_input_pump() polls SDL, translates to D2R_WM_*
 * messages (see host_input.h for the packing rules) and posts them into a
 * mutex-guarded ring. Game thread: d2r_host_peek_message() drains it — this
 * is what the future PeekMessageA/GetMessageA shims wrap.
 *
 * Host-owned input handling (never forwarded to the game):
 *   Alt+Enter   fullscreen toggle (callback, main thread)
 *   Alt+F4      WM_CLOSE, host quit flag
 *   window / close button   WM_CLOSE, host quit flag
 *
 * Deviations from Win32, both documented in docs/platform/HOST.md:
 *   - WM_MOUSEWHEEL lParam carries CLIENT (game) coordinates instead of
 *     screen coordinates — the game never has a screen to reason about.
 *   - WM_CHAR wParam is the Unicode codepoint, not an ANSI char; the guest
 *     shim truncates to CP1252 when the game reads it.
 */
#include "host_input.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ *
 * Pure helpers — view fit + pointer mapping
 * ------------------------------------------------------------------ */

int d2r_host_fit_view(int win_w, int win_h, int game_w, int game_h,
                      d2r_host_view *out) {
    if (!out || win_w <= 0 || win_h <= 0 || game_w <= 0 || game_h <= 0)
        return 0;

    /* Largest scale that fits both axes. Below 1x we keep the fractional
     * scale (better a small full image than a cropped one); at 1x and up we
     * floor to an integer for crisp pixels. */
    double sx = (double)win_w / (double)game_w;
    double sy = (double)win_h / (double)game_h;
    double scale = sx < sy ? sx : sy;
    if (scale >= 1.0) scale = (double)((int)scale);

    int dst_w = (int)((double)game_w * scale);
    int dst_h = (int)((double)game_h * scale);
    if (dst_w < 1) dst_w = 1;
    if (dst_h < 1) dst_h = 1;

    out->dst_x = (win_w - dst_w) / 2;
    out->dst_y = (win_h - dst_h) / 2;
    out->dst_w = dst_w;
    out->dst_h = dst_h;
    out->game_w = game_w;
    out->game_h = game_h;
    return 1;
}

int d2r_host_map_pointer(const d2r_host_view *v, int win_x, int win_y,
                         int *game_x, int *game_y) {
    if (!v || v->dst_w <= 0 || v->dst_h <= 0 || !game_x || !game_y) return 0;

    /* Test the original half-open view before division: signed truncation
     * would otherwise admit pixels just outside the top/left at >1x scale.
     * Widen before subtraction and retain wide scaled values until clamped.
     * Outside motion and matching button releases still need coordinates. */
    int64_t dx = (int64_t)win_x - v->dst_x;
    int64_t dy = (int64_t)win_y - v->dst_y;
    int inside = dx >= 0 && dx < v->dst_w && dy >= 0 && dy < v->dst_h;
    int64_t gx = dx * v->game_w / v->dst_w;
    int64_t gy = dy * v->game_h / v->dst_h;
    if (gx < 0)              { gx = 0; inside = 0; }
    if (gy < 0)              { gy = 0; inside = 0; }
    if (gx >= v->game_w)     { gx = v->game_w - 1; inside = 0; }
    if (gy >= v->game_h)     { gy = v->game_h - 1; inside = 0; }
    *game_x = (int)gx;
    *game_y = (int)gy;
    return inside;
}

/* ------------------------------------------------------------------ *
 * Pure helpers — key translation
 * ------------------------------------------------------------------ */

uint32_t d2r_host_vk_from_keycode(uint32_t keycode) {
    /* SDL letter/number keycodes are the ASCII values; VK matches. */
    if (keycode >= '0' && keycode <= '9') return keycode;
    if (keycode >= 'a' && keycode <= 'z') return keycode - 'a' + 'A';

    switch (keycode) {
    case SDLK_BACKSPACE:   return D2R_VK_BACK;
    case SDLK_TAB:         return D2R_VK_TAB;
    case SDLK_RETURN:      return D2R_VK_RETURN;
    case SDLK_ESCAPE:      return D2R_VK_ESCAPE;
    case SDLK_SPACE:       return D2R_VK_SPACE;
    case SDLK_LSHIFT:      return D2R_VK_SHIFT;
    case SDLK_RSHIFT:      return D2R_VK_SHIFT;
    case SDLK_LCTRL:       return D2R_VK_CONTROL;
    case SDLK_RCTRL:       return D2R_VK_CONTROL;
    case SDLK_LALT:        return D2R_VK_MENU;
    case SDLK_RALT:        return D2R_VK_MENU;
    case SDLK_PAUSE:       return D2R_VK_PAUSE;
    case SDLK_CAPSLOCK:    return D2R_VK_CAPITAL;
    case SDLK_PAGEUP:      return D2R_VK_PRIOR;
    case SDLK_PAGEDOWN:    return D2R_VK_NEXT;
    case SDLK_END:         return D2R_VK_END;
    case SDLK_HOME:        return D2R_VK_HOME;
    case SDLK_LEFT:        return D2R_VK_LEFT;
    case SDLK_UP:          return D2R_VK_UP;
    case SDLK_RIGHT:       return D2R_VK_RIGHT;
    case SDLK_DOWN:        return D2R_VK_DOWN;
    case SDLK_PRINTSCREEN: return D2R_VK_SNAPSHOT;
    case SDLK_INSERT:      return D2R_VK_INSERT;
    case SDLK_DELETE:      return D2R_VK_DELETE;
    case SDLK_KP_0:        return D2R_VK_NUMPAD0;
    case SDLK_KP_1:        return D2R_VK_NUMPAD0 + 1;
    case SDLK_KP_2:        return D2R_VK_NUMPAD0 + 2;
    case SDLK_KP_3:        return D2R_VK_NUMPAD0 + 3;
    case SDLK_KP_4:        return D2R_VK_NUMPAD0 + 4;
    case SDLK_KP_5:        return D2R_VK_NUMPAD0 + 5;
    case SDLK_KP_6:        return D2R_VK_NUMPAD0 + 6;
    case SDLK_KP_7:        return D2R_VK_NUMPAD0 + 7;
    case SDLK_KP_8:        return D2R_VK_NUMPAD0 + 8;
    case SDLK_KP_9:        return D2R_VK_NUMPAD0 + 9;
    case SDLK_KP_MULTIPLY: return D2R_VK_MULTIPLY;
    case SDLK_KP_PLUS:     return D2R_VK_ADD;
    case SDLK_KP_MINUS:    return D2R_VK_SUBTRACT;
    case SDLK_KP_PERIOD:   return D2R_VK_DECIMAL;
    case SDLK_KP_DIVIDE:   return D2R_VK_DIVIDE;
    case SDLK_KP_ENTER:    return D2R_VK_RETURN;
    case SDLK_F1:          return D2R_VK_F1;
    case SDLK_F2:          return D2R_VK_F1 + 1;
    case SDLK_F3:          return D2R_VK_F1 + 2;
    case SDLK_F4:          return D2R_VK_F1 + 3;
    case SDLK_F5:          return D2R_VK_F1 + 4;
    case SDLK_F6:          return D2R_VK_F1 + 5;
    case SDLK_F7:          return D2R_VK_F1 + 6;
    case SDLK_F8:          return D2R_VK_F1 + 7;
    case SDLK_F9:          return D2R_VK_F1 + 8;
    case SDLK_F10:         return D2R_VK_F1 + 9;
    case SDLK_F11:         return D2R_VK_F1 + 10;
    case SDLK_F12:         return D2R_VK_F12;
    case SDLK_NUMLOCKCLEAR:return D2R_VK_NUMLOCK;
    case SDLK_SEMICOLON:   return D2R_VK_OEM_1;
    case SDLK_EQUALS:      return D2R_VK_OEM_PLUS;
    case SDLK_COMMA:       return D2R_VK_OEM_COMMA;
    case SDLK_MINUS:       return D2R_VK_OEM_MINUS;
    case SDLK_PERIOD:      return D2R_VK_OEM_PERIOD;
    case SDLK_SLASH:       return D2R_VK_OEM_2;
    case SDLK_GRAVE:       return D2R_VK_OEM_3;
    case SDLK_LEFTBRACKET: return D2R_VK_OEM_4;
    case SDLK_BACKSLASH:   return D2R_VK_OEM_5;
    case SDLK_RIGHTBRACKET:return D2R_VK_OEM_6;
    case SDLK_APOSTROPHE:  return D2R_VK_OEM_7;
    default:               return 0;
    }
}

uint8_t d2r_host_scan1_from_scancode(int scancode) {
    /* IBM PC set-1 make codes for the main block (the keys D2 reads out of
     * lParam 16-23). Keys outside the classic 0x01-0x58 range -> 0. */
    switch (scancode) {
    case SDL_SCANCODE_ESCAPE:     return 0x01;
    case SDL_SCANCODE_1:          return 0x02;
    case SDL_SCANCODE_2:          return 0x03;
    case SDL_SCANCODE_3:          return 0x04;
    case SDL_SCANCODE_4:          return 0x05;
    case SDL_SCANCODE_5:          return 0x06;
    case SDL_SCANCODE_6:          return 0x07;
    case SDL_SCANCODE_7:          return 0x08;
    case SDL_SCANCODE_8:          return 0x09;
    case SDL_SCANCODE_9:          return 0x0A;
    case SDL_SCANCODE_0:          return 0x0B;
    case SDL_SCANCODE_MINUS:      return 0x0C;
    case SDL_SCANCODE_EQUALS:     return 0x0D;
    case SDL_SCANCODE_BACKSPACE:  return 0x0E;
    case SDL_SCANCODE_TAB:        return 0x0F;
    case SDL_SCANCODE_Q:          return 0x10;
    case SDL_SCANCODE_W:          return 0x11;
    case SDL_SCANCODE_E:          return 0x12;
    case SDL_SCANCODE_R:          return 0x13;
    case SDL_SCANCODE_T:          return 0x14;
    case SDL_SCANCODE_Y:          return 0x15;
    case SDL_SCANCODE_U:          return 0x16;
    case SDL_SCANCODE_I:          return 0x17;
    case SDL_SCANCODE_O:          return 0x18;
    case SDL_SCANCODE_P:          return 0x19;
    case SDL_SCANCODE_LEFTBRACKET:  return 0x1A;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
    case SDL_SCANCODE_RETURN:     return 0x1C;
    case SDL_SCANCODE_LCTRL:      return 0x1D;
    case SDL_SCANCODE_A:          return 0x1E;
    case SDL_SCANCODE_S:          return 0x1F;
    case SDL_SCANCODE_D:          return 0x20;
    case SDL_SCANCODE_F:          return 0x21;
    case SDL_SCANCODE_G:          return 0x22;
    case SDL_SCANCODE_H:          return 0x23;
    case SDL_SCANCODE_J:          return 0x24;
    case SDL_SCANCODE_K:          return 0x25;
    case SDL_SCANCODE_L:          return 0x26;
    case SDL_SCANCODE_SEMICOLON:  return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE:      return 0x29;
    case SDL_SCANCODE_LSHIFT:     return 0x2A;
    case SDL_SCANCODE_BACKSLASH:  return 0x2B;
    case SDL_SCANCODE_Z:          return 0x2C;
    case SDL_SCANCODE_X:          return 0x2D;
    case SDL_SCANCODE_C:          return 0x2E;
    case SDL_SCANCODE_V:          return 0x2F;
    case SDL_SCANCODE_B:          return 0x30;
    case SDL_SCANCODE_N:          return 0x31;
    case SDL_SCANCODE_M:          return 0x32;
    case SDL_SCANCODE_COMMA:      return 0x33;
    case SDL_SCANCODE_PERIOD:     return 0x34;
    case SDL_SCANCODE_SLASH:      return 0x35;
    case SDL_SCANCODE_RSHIFT:     return 0x36;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_LALT:       return 0x38;
    case SDL_SCANCODE_SPACE:      return 0x39;
    case SDL_SCANCODE_CAPSLOCK:   return 0x3A;
    case SDL_SCANCODE_F1:         return 0x3B;
    case SDL_SCANCODE_F2:         return 0x3C;
    case SDL_SCANCODE_F3:         return 0x3D;
    case SDL_SCANCODE_F4:         return 0x3E;
    case SDL_SCANCODE_F5:         return 0x3F;
    case SDL_SCANCODE_F6:         return 0x40;
    case SDL_SCANCODE_F7:         return 0x41;
    case SDL_SCANCODE_F8:         return 0x42;
    case SDL_SCANCODE_F9:         return 0x43;
    case SDL_SCANCODE_F10:        return 0x44;
    case SDL_SCANCODE_NUMLOCKCLEAR: return 0x45;
    case SDL_SCANCODE_SCROLLLOCK: return 0x46;
    case SDL_SCANCODE_KP_7:       return 0x47;
    case SDL_SCANCODE_KP_8:       return 0x48;
    case SDL_SCANCODE_KP_9:       return 0x49;
    case SDL_SCANCODE_KP_MINUS:   return 0x4A;
    case SDL_SCANCODE_KP_4:       return 0x4B;
    case SDL_SCANCODE_KP_5:       return 0x4C;
    case SDL_SCANCODE_KP_6:       return 0x4D;
    case SDL_SCANCODE_KP_PLUS:    return 0x4E;
    case SDL_SCANCODE_KP_1:       return 0x4F;
    case SDL_SCANCODE_KP_2:       return 0x50;
    case SDL_SCANCODE_KP_3:       return 0x51;
    case SDL_SCANCODE_KP_0:       return 0x52;
    case SDL_SCANCODE_KP_PERIOD:  return 0x53;
    case SDL_SCANCODE_F11:        return 0x57;
    case SDL_SCANCODE_F12:        return 0x58;
    default:                      return 0;
    }
}

int d2r_host_scancode_is_extended(int scancode) {
    switch (scancode) {
    case SDL_SCANCODE_RCTRL:
    case SDL_SCANCODE_RALT:
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_INSERT:
    case SDL_SCANCODE_DELETE:
    case SDL_SCANCODE_HOME:
    case SDL_SCANCODE_END:
    case SDL_SCANCODE_PAGEUP:
    case SDL_SCANCODE_PAGEDOWN:
    case SDL_SCANCODE_KP_DIVIDE:
    case SDL_SCANCODE_KP_ENTER:
        return 1;
    default:
        return 0;
    }
}

uint32_t d2r_host_key_lparam(uint8_t scan, int extended, int context,
                             int prev_down, int up) {
    return (up        ? 0x80000000u : 0u) |  /* 31: transition          */
           (prev_down ? 0x40000000u : 0u) |  /* 30: previous state      */
           (context   ? 0x20000000u : 0u) |  /* 29: context (Alt)       */
           (extended  ? 0x01000000u : 0u) |  /* 24: extended key        */
           (((uint32_t)scan & 0xFFu) << 16) |
           1u;                               /* 0-15: repeat count      */
}

uint32_t d2r_host_point_lparam(int32_t x, int32_t y) {
    /* LOWORD/HIWORD truncation, negative values wrap exactly like Win32. */
    return ((uint32_t)(uint16_t)(uint32_t)y << 16) |
            (uint32_t)(uint16_t)(uint32_t)x;
}

uint32_t d2r_host_mouse_wparam(uint32_t mk_flags) {
    return mk_flags & 0xFFFFu;
}

uint32_t d2r_host_wheel_wparam(int32_t delta, uint32_t mk_flags) {
    /* HIWORD(wParam) is the signed delta in Win32 WHEEL_DELTA units — pack
     * the 16-bit wrap of delta so -120 reads back correctly. */
    return ((uint32_t)(uint16_t)(uint32_t)delta << 16) | (mk_flags & 0xFFFFu);
}

int d2r_host_utf8_next(const char *s, uint32_t *cp) {
    if (!s || !*s || !cp) return 0;

    const uint8_t *p = (const uint8_t *)s;
    uint8_t c = p[0];
    uint32_t v = 0;
    int n = 0;                 /* total bytes of the sequence            */

    if (c < 0x80u) {           /* ASCII                                  */
        *cp = c;
        return 1;
    } else if ((c & 0xE0u) == 0xC0u) { v = c & 0x1Fu; n = 2; }
    else if ((c & 0xF0u) == 0xE0u) { v = c & 0x0Fu; n = 3; }
    else if ((c & 0xF8u) == 0xF0u) { v = c & 0x07u; n = 4; }
    else { *cp = 0xFFFDu; return 1; }  /* stray continuation / invalid   */

    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xC0u) != 0x80u) { *cp = 0xFFFDu; return 1; }
        v = (v << 6) | (p[i] & 0x3Fu);
    }
    /* Reject overlongs, surrogates, > U+10FFFF. */
    if ((n == 2 && v < 0x80u) || (n == 3 && v < 0x800u) ||
        (n == 4 && v < 0x10000u) || (v >= 0xD800u && v <= 0xDFFFu) ||
        v > 0x10FFFFu) {
        *cp = 0xFFFDu;
        return 1;
    }
    *cp = v;
    return n;
}

/* ------------------------------------------------------------------ *
 * Queue + SDL pump
 * ------------------------------------------------------------------ */

struct d2r_host_input {
    SDL_Mutex *lock;
    d2r_host_msg queue[D2R_HOST_MSG_MAX];
    uint32_t head, count, dropped;

    d2r_host_view view;         /* main thread writes, pump reads         */
    uint32_t buttons;           /* SDL button bitmask, pump-owned         */
    int quit;

    d2r_host_fullscreen_fn on_fullscreen;
    void *fullscreen_user;
};

d2r_host_input *d2r_host_input_create(void) {
    d2r_host_input *in = calloc(1, sizeof *in);
    if (!in) return NULL;
    in->lock = SDL_CreateMutex();
    if (!in->lock) {
        free(in);
        return NULL;
    }
    return in;
}

void d2r_host_input_destroy(d2r_host_input *in) {
    if (!in) return;
    SDL_DestroyMutex(in->lock);
    free(in);
}

void d2r_host_input_set_fullscreen_cb(d2r_host_input *in,
                                      d2r_host_fullscreen_fn fn, void *user) {
    if (!in) return;
    in->on_fullscreen = fn;
    in->fullscreen_user = user;
}

void d2r_host_input_set_view(d2r_host_input *in, const d2r_host_view *view) {
    if (!in || !view) return;
    SDL_LockMutex(in->lock);
    in->view = *view;
    SDL_UnlockMutex(in->lock);
}

int d2r_host_input_quit(const d2r_host_input *in) {
    return in ? in->quit : 0;
}

static uint32_t now_ms(void) {
    return (uint32_t)SDL_GetTicks();
}

static void post(d2r_host_input *in, uint32_t message, uint32_t wParam,
                 uint32_t lParam, int gx, int gy) {
    d2r_host_msg m;
    memset(&m, 0, sizeof m);
    m.hwnd = 0;
    m.message = message;
    m.wParam = wParam;
    m.lParam = lParam;
    m.time = now_ms();
    m.pt_x = gx;
    m.pt_y = gy;
    (void)d2r_host_input_post(in, &m);
}

int d2r_host_input_post(d2r_host_input *in, const d2r_host_msg *msg) {
    if (!in || !msg) return 0;
    SDL_LockMutex(in->lock);
    if (in->count >= D2R_HOST_MSG_MAX) {
        in->dropped++;
        SDL_UnlockMutex(in->lock);
        return 0;
    }
    uint32_t tail = (in->head + in->count) % D2R_HOST_MSG_MAX;
    in->queue[tail] = *msg;
    in->count++;
    SDL_UnlockMutex(in->lock);
    return 1;
}

int d2r_host_peek_message(d2r_host_input *in, d2r_host_msg *out, int remove) {
    if (!in || !out) return 0;
    SDL_LockMutex(in->lock);
    int got = in->count > 0;
    if (got) {
        *out = in->queue[in->head];
        if (remove) {
            in->head = (in->head + 1) % D2R_HOST_MSG_MAX;
            in->count--;
        }
    }
    SDL_UnlockMutex(in->lock);
    return got;
}

/* Keyboard modifiers + translated button state -> the MK_ word that rides
 * along on mouse wParam (Win32: the current state at message time). */
static uint32_t current_mk(const d2r_host_input *in) {
    SDL_Keymod mod = SDL_GetModState();
    return in->buttons |
           ((mod & SDL_KMOD_SHIFT) ? D2R_MK_SHIFT : 0u) |
           ((mod & SDL_KMOD_CTRL) ? D2R_MK_CONTROL : 0u);
}

/* SDL motion-state bitmask (L=1, M=2, R=4) -> MK_ flags (L, R, M=0x10). */
static uint32_t sdl_button_mask_to_mk(uint8_t state) {
    return ((state & 0x01u) ? D2R_MK_LBUTTON : 0u) |
           ((state & 0x04u) ? D2R_MK_RBUTTON : 0u) |
           ((state & 0x02u) ? D2R_MK_MBUTTON : 0u);
}

/* Map an SDL window-space point to game space using the current view. */
static void map_and_post_point(d2r_host_input *in, uint32_t message,
                               uint32_t wParam, float wx, float wy) {
    d2r_host_view view;
    int gx = 0, gy = 0;
    SDL_LockMutex(in->lock);
    view = in->view;
    SDL_UnlockMutex(in->lock);
    d2r_host_map_pointer(&view, (int)wx, (int)wy, &gx, &gy);
    post(in, message, wParam, d2r_host_point_lparam(gx, gy), gx, gy);
}

static void handle_close(d2r_host_input *in) {
    if (!in->quit) {
        in->quit = 1;
        post(in, D2R_WM_CLOSE, 0, 0, 0, 0);
    }
}

void d2r_host_input_pump(d2r_host_input *in) {
    if (!in) return;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            handle_close(in);
            break;

        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            int down = ev.type == SDL_EVENT_KEY_DOWN;
            int alt = (ev.key.mod & SDL_KMOD_ALT) != 0;
            int ctrl = (ev.key.mod & SDL_KMOD_CTRL) != 0;

            /* Host-owned combos: Alt+Enter toggles fullscreen (swallowed),
             * Alt+F4 closes (WM_CLOSE path). */
            if (down && alt &&
                (ev.key.scancode == SDL_SCANCODE_RETURN ||
                 ev.key.scancode == SDL_SCANCODE_KP_ENTER)) {
                if (in->on_fullscreen) in->on_fullscreen(in->fullscreen_user);
                break;
            }
            if (down && alt && ctrl && ev.key.scancode == SDL_SCANCODE_Q) {
                handle_close(in);
                break;
            }
            if (down && alt && ev.key.scancode == SDL_SCANCODE_F4) {
                handle_close(in);
                break;
            }

            uint32_t vk = d2r_host_vk_from_keycode(ev.key.key);
            uint8_t scan = d2r_host_scan1_from_scancode(ev.key.scancode);
            int ext = d2r_host_scancode_is_extended(ev.key.scancode);
            uint32_t lp = d2r_host_key_lparam(
                scan, ext, alt, down ? ev.key.repeat != 0 : 1, down ? 0 : 1);
            uint32_t msg = down ? (alt ? D2R_WM_SYSKEYDOWN : D2R_WM_KEYDOWN)
                                : (alt ? D2R_WM_SYSKEYUP : D2R_WM_KEYUP);
            post(in, msg, vk, lp, -1, -1);
            break;
        }

        case SDL_EVENT_TEXT_INPUT: {
            const char *t = ev.text.text;
            while (t && *t) {
                uint32_t cp = 0;
                int n = d2r_host_utf8_next(t, &cp);
                if (n <= 0) break;
                post(in, D2R_WM_CHAR, cp, 0, -1, -1);
                t += n;
            }
            break;
        }

        case SDL_EVENT_MOUSE_MOTION:
            in->buttons = sdl_button_mask_to_mk(ev.motion.state);
            map_and_post_point(in, D2R_WM_MOUSEMOVE,
                               d2r_host_mouse_wparam(current_mk(in)),
                               ev.motion.x, ev.motion.y);
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            uint32_t bit;
            switch (ev.button.button) {
            case SDL_BUTTON_LEFT:   bit = D2R_MK_LBUTTON; break;
            case SDL_BUTTON_RIGHT:  bit = D2R_MK_RBUTTON; break;
            case SDL_BUTTON_MIDDLE: bit = D2R_MK_MBUTTON; break;
            default:                bit = 0; break;
            }
            if (ev.button.down) in->buttons |= bit;
            else                in->buttons &= ~bit;
            uint32_t msg = 0;
            switch (ev.button.button) {
            case SDL_BUTTON_LEFT:
                msg = ev.button.down ? D2R_WM_LBUTTONDOWN : D2R_WM_LBUTTONUP;
                break;
            case SDL_BUTTON_RIGHT:
                msg = ev.button.down ? D2R_WM_RBUTTONDOWN : D2R_WM_RBUTTONUP;
                break;
            case SDL_BUTTON_MIDDLE:
                msg = ev.button.down ? D2R_WM_MBUTTONDOWN : D2R_WM_MBUTTONUP;
                break;
            default:
                msg = 0;
                break;
            }
            if (msg)
                map_and_post_point(in, msg, d2r_host_mouse_wparam(current_mk(in)),
                                   ev.button.x, ev.button.y);
            break;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            /* SDL: positive y = scrolled away from user = Win32 positive
             * wheel delta. 120 per whole notch, per Win32 WHEEL_DELTA. */
            int32_t delta = (int32_t)ev.wheel.integer_y * 120;
            if (delta != 0)
                map_and_post_point(in, D2R_WM_MOUSEWHEEL,
                                   d2r_host_wheel_wparam(delta, current_mk(in)),
                                   ev.wheel.mouse_x, ev.wheel.mouse_y);
            break;
        }

        default:
            break;
        }
    }
}
