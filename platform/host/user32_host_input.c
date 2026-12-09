/* user32_host_input.c — SDL3 events -> d2r_user32_backend (see the header and
 * docs/platform/USER32_INPUT.md for the ownership model).
 *
 * Event/main thread: translate + service requests. Guest thread: backend
 * callbacks only. Two mutexes:
 *   ev_lock  serializes the event-side state (held keys, staged key-down,
 *            buttons) between translate() and service(); in PUSHED mode
 *            SDL may run SDL_AppEvent concurrently with SDL_AppIterate.
 *   lock     guards the ring, cursor, view, stats and request slots.
 * Lock order: shim lock -> lock (guest thread) and ev_lock -> lock (event
 * side); the event side never takes the shim lock. No services callback,
 * guest callback or SDL call other than the condition waits runs with
 * either lock held. Fullscreen requests run in main-thread service().
 */
#include "user32_host_input.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(d2r_host_msg) == sizeof(d2r_user32_msg),
               "d2r_host_msg must mirror d2r_user32_msg");
_Static_assert(offsetof(d2r_host_msg, lParam) ==
               offsetof(d2r_user32_msg, lparam), "lParam offset");
_Static_assert(offsetof(d2r_host_msg, pt_y) ==
               offsetof(d2r_user32_msg, pt_y), "pt_y offset");

#define PHYSICAL_KEYS 512 /* SDL_SCANCODE_COUNT */
#define KEY_SLOTS (PHYSICAL_KEYS + 256) /* virtual VK slots */
#define TITLE_MAX 128
#define BOX_TEXT_MAX 512
#define BOX_CAP_MAX 128
#define BUNDLE_MAX 48

typedef struct key_slot {
    uint8_t down;       /* physical key currently held (as the guest sees) */
    uint8_t staged;     /* key-down held back awaiting text (not in ring)  */
    uint8_t staged_was_down; /* guest owned the press before this repeat */
    uint8_t up_pending; /* key-up could not be queued (ring full): retry   */
    uint8_t vk, scan, ext;
    uint8_t swallowed;  /* host-owned combo: no down/up reaches the guest  */
} key_slot;

enum { BOX_IDLE = 0, BOX_PENDING, BOX_RUNNING, BOX_DONE };

struct d2r_u32_host {
    d2r_u32_host_config config;
    d2r_u32_host_services svc;

    SDL_Mutex *ev_lock;       /* event-side state below ("ev_lock")       */
    SDL_Mutex *lock;
    SDL_Condition *ring_cond; /* ring became non-empty                    */
    SDL_Condition *box_cond;  /* message-box state changed                */

    /* ring (lock) */
    d2r_host_msg ring[D2R_HOST_MSG_MAX];
    uint32_t head, count;

    /* shared state (lock) */
    d2r_host_view view;
    int view_valid;
    int cur_x, cur_y, cur_known;
    int req_w, req_h;
    int quit;
    d2r_u32_host_stats stats;

    /* guest -> main requests (lock; latest value wins) */
    int title_dirty;
    char title[TITLE_MAX];
    int size_dirty;
    int cursor_dirty, cursor_visible;
    int warp_dirty, warp_x, warp_y;
    int box_state, box_result;
    char box_text[BOX_TEXT_MAX], box_caption[BOX_CAP_MAX];
    uint32_t box_flags;

    /* event side (ev_lock) */
    key_slot keys[KEY_SLOTS];
    int staged_sc;                 /* -1 none                              */
    d2r_host_msg staged_msg;
    uint32_t last_down_lparam;
    uint32_t btn_down;             /* D2R_MK_{L,R,M}BUTTON held            */
    uint32_t btn_ignored;          /* downs that landed on the letterbox   */
    uint32_t btn_up_pending;
    int active;                    /* focus gained and not yet lost        */
    unsigned fullscreen_toggles;   /* Alt+Enter requests for service()     */
    float wheel_accum;             /* sub-notch trackpad scroll remainder  */

    /* service()/destroy() only (one main thread) */
    int text_enabled;
};

/* ------------------------------------------------------------------ */
/* Pure helpers                                                         */
/* ------------------------------------------------------------------ */
int d2r_u32_host_game_to_window(const d2r_host_view *v, int game_x,
                                int game_y, int *win_x, int *win_y) {
    if (!v || v->game_w <= 0 || v->game_h <= 0 || v->dst_w <= 0 ||
        v->dst_h <= 0 || !win_x || !win_y)
        return 0;
    if (game_x < 0) game_x = 0;
    if (game_y < 0) game_y = 0;
    if (game_x > v->game_w - 1) game_x = v->game_w - 1;
    if (game_y > v->game_h - 1) game_y = v->game_h - 1;
    /* pixel centre: (2g+1)/(2*game) of the scaled image */
    *win_x = v->dst_x + (int)(((int64_t)(2 * game_x + 1) * v->dst_w) /
                              (2 * (int64_t)v->game_w));
    *win_y = v->dst_y + (int)(((int64_t)(2 * game_y + 1) * v->dst_h) /
                              (2 * (int64_t)v->game_h));
    return 1;
}

int d2r_u32_host_cp1252_from_codepoint(uint32_t cp) {
    static const uint16_t hi[32] = {
        0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
        0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
    };
    if (cp < 0x80u) return (int)cp;
    if (cp >= 0xA0u && cp <= 0xFFu) return (int)cp;
    for (int i = 0; i < 32; i++)
        if (hi[i] && hi[i] == cp) return 0x80 + i;
    return -1;
}

static int ifloor(float f) {
    if (f > 1.0e6f) f = 1.0e6f;
    if (f < -1.0e6f) f = -1.0e6f;
    int i = (int)f;
    if ((float)i > f) i--;
    return i;
}

/* ------------------------------------------------------------------ */
/* Ring (all callers hold h->lock unless noted)                         */
/* ------------------------------------------------------------------ */
static void fill_msg(d2r_host_msg *m, const d2r_u32_host *h, uint32_t message,
                     uint32_t wparam, uint32_t lparam) {
    memset(m, 0, sizeof *m);
    m->message = message;
    m->wParam = wparam;
    m->lParam = lparam;
    m->time = (uint32_t)SDL_GetTicks();
    m->pt_x = h->cur_x;
    m->pt_y = h->cur_y;
}

/* All-or-nothing push of n messages; WM_MOUSEMOVE merges into a queued
 * WM_MOUSEMOVE at the tail (Win32 generates it lazily too). */
static int ring_push_locked(d2r_u32_host *h, const d2r_host_msg *m, int n) {
    if (n == 1 && m[0].message == D2R_WM_MOUSEMOVE && h->count > 0) {
        d2r_host_msg *tail =
            &h->ring[(h->head + h->count - 1) % D2R_HOST_MSG_MAX];
        if (tail->message == D2R_WM_MOUSEMOVE) {
            *tail = m[0];
            h->stats.coalesced++;
            return 1;
        }
    }
    if (h->count + (uint32_t)n > D2R_HOST_MSG_MAX) {
        h->stats.dropped += (uint32_t)n;
        return 0;
    }
    for (int i = 0; i < n; i++)
        h->ring[(h->head + h->count + (uint32_t)i) % D2R_HOST_MSG_MAX] = m[i];
    h->count += (uint32_t)n;
    h->stats.posted += (uint32_t)n;
    SDL_SignalCondition(h->ring_cond);
    return 1;
}

static int ring_push(d2r_u32_host *h, const d2r_host_msg *m, int n) {
    SDL_LockMutex(h->lock);
    int ok = ring_push_locked(h, m, n);
    SDL_UnlockMutex(h->lock);
    return ok;
}

static int post1(d2r_u32_host *h, uint32_t message, uint32_t wparam,
                 uint32_t lparam) {
    d2r_host_msg m;
    SDL_LockMutex(h->lock);
    fill_msg(&m, h, message, wparam, lparam);
    int ok = ring_push_locked(h, &m, 1);
    SDL_UnlockMutex(h->lock);
    return ok;
}

/* Release coordinates and message pt must describe one cursor snapshot. */
static int post_cursor_up(d2r_u32_host *h, uint32_t message, uint32_t flags) {
    d2r_host_msg m;
    SDL_LockMutex(h->lock);
    fill_msg(&m, h, message, d2r_host_mouse_wparam(flags),
             d2r_host_point_lparam(h->cur_x, h->cur_y));
    int ok = ring_push_locked(h, &m, 1);
    SDL_UnlockMutex(h->lock);
    return ok;
}

int d2r_u32_host_post(d2r_u32_host *h, const d2r_host_msg *msg) {
    if (!h || !msg) return 0;
    return ring_push(h, msg, 1);
}

int d2r_u32_host_peek(d2r_u32_host *h, d2r_host_msg *out, int remove) {
    if (!h || !out) return 0;
    SDL_LockMutex(h->lock);
    int got = h->count > 0;
    if (got) {
        *out = h->ring[h->head];
        if (remove) {
            h->head = (h->head + 1) % D2R_HOST_MSG_MAX;
            h->count--;
        }
    }
    SDL_UnlockMutex(h->lock);
    return got;
}

void d2r_u32_host_get_stats(const d2r_u32_host *h, d2r_u32_host_stats *out) {
    if (!h || !out) return;
    SDL_LockMutex(h->lock);
    *out = h->stats;
    SDL_UnlockMutex(h->lock);
}

/* ------------------------------------------------------------------ */
/* Guest-thread backend callbacks (never touch SDL)                     */
/* ------------------------------------------------------------------ */
static int32_t be_async_key_state(void *user, uint32_t vk);

static int be_peek(void *user, d2r_user32_msg *out, int remove) {
    d2r_host_msg m;
    if (!d2r_u32_host_peek(user, &m, remove)) return 0;
    out->hwnd = m.hwnd;
    out->message = m.message;
    out->wparam = m.wParam;
    out->lparam = m.lParam;
    out->time = m.time;
    out->pt_x = m.pt_x;
    out->pt_y = m.pt_y;
    return 1;
}

static int be_wait(void *user, uint32_t timeout_ms) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    if (h->count == 0 && timeout_ms)
        SDL_WaitConditionTimeout(h->ring_cond, h->lock, (Sint32)timeout_ms);
    int ready = h->count > 0;
    SDL_UnlockMutex(h->lock);
    return ready;
}

static void be_set_title(void *user, const char *title) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    snprintf(h->title, sizeof h->title, "%s", title ? title : "");
    h->title_dirty = 1;
    SDL_UnlockMutex(h->lock);
}

static void be_set_size(void *user, int w, int ht) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    h->req_w = w;
    h->req_h = ht;
    h->size_dirty = 1;
    SDL_UnlockMutex(h->lock);
}

static void be_get_client_size(void *user, int *w, int *ht) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    if (h->req_w > 0 && h->req_h > 0) {
        *w = h->req_w;
        *ht = h->req_h;
    } else if (h->view_valid) {
        *w = h->view.game_w;
        *ht = h->view.game_h;
    }
    SDL_UnlockMutex(h->lock);
}

static void be_show_cursor(void *user, int visible) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    h->cursor_visible = visible != 0;
    h->cursor_dirty = 1;
    SDL_UnlockMutex(h->lock);
}

static void be_set_cursor_pos(void *user, int x, int y) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    h->cur_x = x;
    h->cur_y = y;
    h->cur_known = 1;
    h->warp_x = x;
    h->warp_y = y;
    h->warp_dirty = 1;
    SDL_UnlockMutex(h->lock);
}

static int be_get_cursor_pos(void *user, int *x, int *y) {
    d2r_u32_host *h = user;
    SDL_LockMutex(h->lock);
    int known = h->cur_known;
    if (known) {
        *x = h->cur_x;
        *y = h->cur_y;
    }
    SDL_UnlockMutex(h->lock);
    return known;
}

/* Runs on the guest thread WITHOUT the shim lock (user32shim drops it for
 * message_box): hand the box to the main thread and wait. Other threads'
 * shim calls proceed meanwhile. */
static int be_message_box(void *user, const char *text, const char *caption,
                          uint32_t flags) {
    d2r_u32_host *h = user;
    int result = 0;
    SDL_LockMutex(h->lock);
    if (h->box_state != BOX_IDLE) {
        SDL_UnlockMutex(h->lock);
        return 0;
    }
    snprintf(h->box_text, sizeof h->box_text, "%s", text ? text : "");
    snprintf(h->box_caption, sizeof h->box_caption, "%s", caption ? caption : "");
    h->box_flags = flags;
    h->box_state = BOX_PENDING;
    Uint64 deadline = h->config.message_box_timeout_ms
        ? SDL_GetTicks() + h->config.message_box_timeout_ms : 0;
    while (h->box_state != BOX_DONE) {
        if (h->box_state == BOX_PENDING && deadline) {
            Uint64 now = SDL_GetTicks();
            if (now >= deadline) {
                h->box_state = BOX_IDLE; /* cancel: never started */
                SDL_UnlockMutex(h->lock);
                return 0;
            }
            SDL_WaitConditionTimeout(h->box_cond, h->lock,
                                     (Sint32)(deadline - now));
        } else {
            SDL_WaitConditionTimeout(h->box_cond, h->lock, 50);
        }
    }
    result = h->box_result;
    h->box_state = BOX_IDLE;
    SDL_UnlockMutex(h->lock);
    return result;
}

void d2r_u32_host_backend(d2r_u32_host *h, d2r_user32_backend *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!h) return;
    out->user = h;
    out->peek_message = be_peek;
    out->wait_message = be_wait;
    out->async_key_state = be_async_key_state;
    out->set_window_title = be_set_title;
    out->set_window_size = be_set_size;
    out->get_client_size = be_get_client_size;
    out->show_cursor = be_show_cursor;
    out->set_cursor_pos = be_set_cursor_pos;
    out->get_cursor_pos = be_get_cursor_pos;
    /* No services => the shim's own IDOK/stderr path answers. Clipboard is
     * intentionally left to the shim's internal buffer (see the doc). */
    out->message_box = h->svc.message_box ? be_message_box : NULL;
}

void d2r_u32_host_install(d2r_u32_host *h) {
    d2r_user32_backend be;
    if (!h) return;
    d2r_u32_host_backend(h, &be);
    d2r_user32_set_backend(&be);
}

void d2r_u32_host_uninstall(d2r_u32_host *h) {
    (void)h;
    d2r_user32_set_backend(NULL);
}

/* ------------------------------------------------------------------ */
/* Lifetime                                                             */
/* ------------------------------------------------------------------ */
d2r_u32_host *d2r_u32_host_create(const d2r_u32_host_config *config,
                                  const d2r_u32_host_services *services) {
    d2r_u32_host *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    if (config) {
        h->config = *config;
    } else {
        h->config.post_quit_after_close = 1;
    }
    if (services) h->svc = *services;
    h->ev_lock = SDL_CreateMutex();
    h->lock = SDL_CreateMutex();
    h->ring_cond = SDL_CreateCondition();
    h->box_cond = SDL_CreateCondition();
    if (!h->ev_lock || !h->lock || !h->ring_cond || !h->box_cond) {
        if (h->box_cond) SDL_DestroyCondition(h->box_cond);
        if (h->ring_cond) SDL_DestroyCondition(h->ring_cond);
        if (h->lock) SDL_DestroyMutex(h->lock);
        if (h->ev_lock) SDL_DestroyMutex(h->ev_lock);
        free(h);
        return NULL;
    }
    h->staged_sc = -1;
    h->cursor_visible = 1;
    h->active = 1; /* the shim announces activation itself on ShowWindow */
    return h;
}

void d2r_u32_host_destroy(d2r_u32_host *h) {
    if (!h) return;
    if (h->text_enabled && h->svc.text_input) h->svc.text_input(h->svc.user, 0);
    SDL_DestroyCondition(h->box_cond);
    SDL_DestroyCondition(h->ring_cond);
    SDL_DestroyMutex(h->lock);
    SDL_DestroyMutex(h->ev_lock);
    free(h);
}

void d2r_u32_host_set_view(d2r_u32_host *h, const d2r_host_view *view) {
    if (!h || !view) return;
    SDL_LockMutex(h->lock);
    h->view = *view;
    h->view_valid = view->game_w > 0 && view->game_h > 0 &&
                    view->dst_w > 0 && view->dst_h > 0;
    SDL_UnlockMutex(h->lock);
}

int d2r_u32_host_quit_requested(const d2r_u32_host *h) {
    if (!h) return 0;
    SDL_LockMutex(h->lock);
    int q = h->quit;
    SDL_UnlockMutex(h->lock);
    return q;
}

/* ------------------------------------------------------------------ */
/* Keyboard                                                             */
/* ------------------------------------------------------------------ */
static int phys_held(const d2r_u32_host *h, int a, int b) {
    return h->keys[a].down || h->keys[b].down;
}
static int alt_held(const d2r_u32_host *h) {
    return phys_held(h, SDL_SCANCODE_LALT, SDL_SCANCODE_RALT) ||
           h->keys[PHYSICAL_KEYS + D2R_VK_MENU].down;
}
static int ctrl_held(const d2r_u32_host *h) {
    return phys_held(h, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL) ||
           h->keys[PHYSICAL_KEYS + D2R_VK_CONTROL].down;
}
static int shift_held(const d2r_u32_host *h) {
    return phys_held(h, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT) ||
           h->keys[PHYSICAL_KEYS + D2R_VK_SHIFT].down;
}

static uint32_t mk_flags(const d2r_u32_host *h) {
    return h->btn_down | (shift_held(h) ? D2R_MK_SHIFT : 0u) |
           (ctrl_held(h) ? D2R_MK_CONTROL : 0u);
}

/* Win32 sends the SYS variants while Alt is down, for the Alt key itself,
 * and for F10. */
static int key_is_sys(const d2r_u32_host *h, uint32_t vk) {
    return alt_held(h) || vk == D2R_VK_MENU || vk == 0x79u /* VK_F10 */;
}

/* WM_CHAR-capable: letters, digits, space, numpad, OEM punctuation. */
static int vk_text_capable(uint32_t vk) {
    return (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') ||
           vk == D2R_VK_SPACE || (vk >= D2R_VK_NUMPAD0 && vk <= D2R_VK_DIVIDE) ||
           (vk >= D2R_VK_OEM_1 && vk <= D2R_VK_OEM_3) ||
           (vk >= D2R_VK_OEM_4 && vk <= D2R_VK_OEM_7);
}

/* Try to queue the key-up for a held slot; keep the slot held on failure. */
static void key_release(d2r_u32_host *h, int sc) {
    key_slot *k = &h->keys[sc];
    if (!k->down || k->staged) return;
    k->down = 0; /* modifier queries below see the post-release state */
    uint32_t sys = key_is_sys(h, k->vk);
    uint32_t lp = d2r_host_key_lparam(k->scan, k->ext, alt_held(h) ? 1 : 0, 1, 1);
    if (post1(h, sys ? D2R_WM_SYSKEYUP : D2R_WM_KEYUP, k->vk, lp)) {
        k->up_pending = 0;
    } else {
        k->down = 1;
        k->up_pending = 1;
    }
}

static void flush_staged(d2r_u32_host *h) {
    if (h->staged_sc < 0) return;
    int sc = h->staged_sc;
    h->staged_sc = -1;
    key_slot *k = &h->keys[sc];
    int ok = ring_push(h, &h->staged_msg, 1);
    k->staged = 0;
    if (!ok && !k->staged_was_down)
        memset(k, 0, sizeof *k); /* only an undelivered first down */
}

static void flush_pending(d2r_u32_host *h) {
    for (int sc = 0; sc < KEY_SLOTS; sc++)
        if (h->keys[sc].up_pending) key_release(h, sc);
    static const uint32_t up_msg[3][2] = {
        { D2R_MK_LBUTTON, D2R_WM_LBUTTONUP },
        { D2R_MK_RBUTTON, D2R_WM_RBUTTONUP },
        { D2R_MK_MBUTTON, D2R_WM_MBUTTONUP }
    };
    for (int i = 0; i < 3; i++) {
        uint32_t bit = up_msg[i][0];
        if (!(h->btn_up_pending & bit)) continue;
        h->btn_down &= ~bit;
        if (post_cursor_up(h, up_msg[i][1], mk_flags(h))) {
            h->btn_up_pending &= ~bit;
        } else {
            h->btn_down |= bit;
        }
    }
}

static void handle_close(d2r_u32_host *h) {
    d2r_host_msg b[2];
    int n = 0;
    SDL_LockMutex(h->lock);
    if (h->quit) {
        SDL_UnlockMutex(h->lock);
        return;
    }
    h->quit = 1;
    fill_msg(&b[n++], h, D2R_WM_CLOSE, 0, 0);
    if (h->config.post_quit_after_close) fill_msg(&b[n++], h, D2R_WM_QUIT, 0, 0);
    ring_push_locked(h, b, n);
    SDL_UnlockMutex(h->lock);
}

static int handle_key(d2r_u32_host *h, const SDL_KeyboardEvent *e) {
    int sc = (int)e->scancode;
    if (sc <= 0 || sc >= PHYSICAL_KEYS) return 0;
    key_slot *k = &h->keys[sc];

    if (!e->down) {
        if (k->swallowed) {
            k->swallowed = 0;
            k->down = 0;
            return 1;
        }
        if (!k->down) {
            SDL_LockMutex(h->lock);
            h->stats.orphan_key_ups++;
            SDL_UnlockMutex(h->lock);
            return 0;
        }
        key_release(h, sc);
        return 1;
    }

    /* A press belongs wholly to the host or wholly to the guest: repeats of
     * a swallowed combo stay swallowed even after Alt is released, and a
     * key whose down already reached the guest is never swallowed (its
     * repeats and its up must reach the guest, or it sticks down). */
    if (k->swallowed) return 1;

    uint32_t vk = d2r_host_vk_from_keycode(e->key);
    int is_alt_key = sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT;

    /* Host-owned combos (same set as sdl_input.c). Modifier state comes from
     * the tracked held keys, not SDL's mod word. */
    if ((alt_held(h) || is_alt_key) && !k->down) {
        int enter = sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER;
        int close = sc == SDL_SCANCODE_F4 ||
                    (ctrl_held(h) && sc == SDL_SCANCODE_Q);
        if (enter || close) {
            if (enter) h->fullscreen_toggles++; /* main-thread service */
            if (close) handle_close(h);
            k->swallowed = 1;
            return 1;
        }
    }

    if (vk == 0) {
        SDL_LockMutex(h->lock);
        h->stats.unmapped_keys++;
        SDL_UnlockMutex(h->lock);
        return 0;
    }

    uint8_t scan = d2r_host_scan1_from_scancode(sc);
    int ext = d2r_host_scancode_is_extended(sc);
    int prev_down = k->down != 0;
    k->vk = (uint8_t)vk;
    k->scan = scan;
    k->ext = (uint8_t)(ext != 0);
    k->down = 1; /* alt itself counts for its own context bit */
    int ctx = alt_held(h);
    uint32_t lp = d2r_host_key_lparam(scan, ext, ctx, prev_down, 0);
    uint32_t msg = key_is_sys(h, vk) ? D2R_WM_SYSKEYDOWN : D2R_WM_KEYDOWN;
    h->last_down_lparam = lp;

    d2r_host_msg m;
    SDL_LockMutex(h->lock);
    fill_msg(&m, h, msg, vk, lp);
    SDL_UnlockMutex(h->lock);

    if (h->config.text == D2R_U32_HOST_TEXT_HOST && msg == D2R_WM_KEYDOWN &&
        !ctrl_held(h) && vk_text_capable(vk)) {
        k->staged = 1;
        k->staged_was_down = (uint8_t)prev_down;
        h->staged_sc = sc;
        h->staged_msg = m;
        return 1;
    }
    if (!ring_push(h, &m, 1) && !prev_down) memset(k, 0, sizeof *k);
    return 1;
}

static int handle_text(d2r_u32_host *h, const SDL_TextInputEvent *e) {
    if (h->config.text != D2R_U32_HOST_TEXT_HOST || !e->text) return 0;
    d2r_host_msg b[BUNDLE_MAX];
    int n = 0, staged = h->staged_sc >= 0;
    uint32_t lp = staged ? h->staged_msg.lParam : h->last_down_lparam;
    if (!lp) lp = 1;
    uint32_t dropped = 0;
    /* Only Left-Alt produces WM_SYSCHAR; Right-Alt (AltGr on European layouts) produces WM_CHAR. */
    int sys = (h->keys[SDL_SCANCODE_LALT].down ||
               h->keys[PHYSICAL_KEYS + D2R_VK_MENU].down) && !ctrl_held(h);

    SDL_LockMutex(h->lock);
    if (staged) b[n++] = h->staged_msg;
    for (const char *t = e->text; *t;) {
        uint32_t cp = 0;
        int used = d2r_host_utf8_next(t, &cp);
        if (used <= 0) break;
        t += used;
        int ch = d2r_u32_host_cp1252_from_codepoint(cp);
        if (ch < 0x20 || ch == 0x7F) { /* controls come from key messages */
            if (ch < 0) dropped++;
            continue;
        }
        if (n >= BUNDLE_MAX) { dropped++; continue; } /* bundle full */
        fill_msg(&b[n++], h, sys ? D2R_WM_SYSCHAR : D2R_WM_CHAR, (uint32_t)ch, lp);
    }
    h->stats.dropped_chars += dropped;
    int ok = n == 0 ? 1 : ring_push_locked(h, b, n);
    SDL_UnlockMutex(h->lock);

    if (staged) {
        int sc = h->staged_sc;
        h->staged_sc = -1;
        key_slot *k = &h->keys[sc];
        k->staged = 0;
        if (!ok && !k->staged_was_down) memset(k, 0, sizeof *k);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Pointer                                                              */
/* ------------------------------------------------------------------ */
/* Map a window-space point through the current view; updates the tracked
 * cursor. Returns 1 when inside the game image. */
static int map_point(d2r_u32_host *h, float wx, float wy, int *gx, int *gy) {
    d2r_host_view v;
    SDL_LockMutex(h->lock);
    v = h->view;
    int valid = h->view_valid;
    SDL_UnlockMutex(h->lock);
    int inside = 1;
    *gx = ifloor(wx);
    *gy = ifloor(wy);
    if (valid) inside = d2r_host_map_pointer(&v, *gx, *gy, gx, gy);
    SDL_LockMutex(h->lock);
    h->cur_x = *gx;
    h->cur_y = *gy;
    h->cur_known = 1;
    SDL_UnlockMutex(h->lock);
    return inside;
}

static int handle_motion(d2r_u32_host *h, const SDL_MouseMotionEvent *e) {
    int gx, gy;
    map_point(h, e->x, e->y, &gx, &gy);
    post1(h, D2R_WM_MOUSEMOVE, d2r_host_mouse_wparam(mk_flags(h)),
          d2r_host_point_lparam(gx, gy));
    return 1;
}

static int handle_button(d2r_u32_host *h, const SDL_MouseButtonEvent *e) {
    uint32_t bit, down_msg, up_msg;
    switch (e->button) {
    case SDL_BUTTON_LEFT:
        bit = D2R_MK_LBUTTON; down_msg = D2R_WM_LBUTTONDOWN; up_msg = D2R_WM_LBUTTONUP;
        break;
    case SDL_BUTTON_RIGHT:
        bit = D2R_MK_RBUTTON; down_msg = D2R_WM_RBUTTONDOWN; up_msg = D2R_WM_RBUTTONUP;
        break;
    case SDL_BUTTON_MIDDLE:
        bit = D2R_MK_MBUTTON; down_msg = D2R_WM_MBUTTONDOWN; up_msg = D2R_WM_MBUTTONUP;
        break;
    default:
        return 0; /* X1/X2 are not forwarded */
    }
    int gx, gy;
    int inside = map_point(h, e->x, e->y, &gx, &gy);
    uint32_t lp = d2r_host_point_lparam(gx, gy);

    if (e->down) {
        if (!inside) { /* click on the letterbox bars is host chrome */
            h->btn_ignored |= bit;
            SDL_LockMutex(h->lock);
            h->stats.outside_clicks++;
            SDL_UnlockMutex(h->lock);
            return 0;
        }
        h->btn_ignored &= ~bit;
        h->btn_down |= bit; /* the down message already carries its bit */
        if (!post1(h, down_msg, d2r_host_mouse_wparam(mk_flags(h)), lp))
            h->btn_down &= ~bit;
        return 1;
    }
    if (h->btn_ignored & bit) {
        h->btn_ignored &= ~bit;
        return 0;
    }
    if (!(h->btn_down & bit)) {
        SDL_LockMutex(h->lock);
        h->stats.orphan_key_ups++;
        SDL_UnlockMutex(h->lock);
        return 0;
    }
    h->btn_down &= ~bit;
    if (!post1(h, up_msg, d2r_host_mouse_wparam(mk_flags(h)), lp)) {
        h->btn_down |= bit;
        h->btn_up_pending |= bit;
    }
    return 1;
}

static int handle_wheel(d2r_u32_host *h, const SDL_MouseWheelEvent *e) {
    int32_t steps = e->integer_y;
    if (steps != 0) {
        h->wheel_accum = 0.0f;
    } else if (e->y != 0.0f && isfinite(e->y)) {
        if ((e->y > 0.0f && h->wheel_accum < 0.0f) ||
            (e->y < 0.0f && h->wheel_accum > 0.0f))
            h->wheel_accum = 0.0f;
        h->wheel_accum += e->y;
        steps = (int32_t)h->wheel_accum;
        h->wheel_accum -= (float)steps;
    }
    int32_t delta = steps * 120;
    if (delta == 0) return 0;
    int gx, gy;
    map_point(h, e->mouse_x, e->mouse_y, &gx, &gy);
    post1(h, D2R_WM_MOUSEWHEEL, d2r_host_wheel_wparam(delta, mk_flags(h)),
          d2r_host_point_lparam(gx, gy));
    return 1;
}

/* ------------------------------------------------------------------ */
/* Focus                                                                */
/* ------------------------------------------------------------------ */
static void release_everything(d2r_u32_host *h) {
    uint32_t released = 0;
    flush_staged(h);
    /* non-Alt keys first so their context bit still reflects Alt */
    for (int pass = 0; pass < 2; pass++) {
        for (int sc = 1; sc < KEY_SLOTS; sc++) {
            int is_alt = sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT ||
                         sc == PHYSICAL_KEYS + D2R_VK_MENU;
            if ((pass == 0) == is_alt) continue;
            if (h->keys[sc].swallowed) {
                h->keys[sc].swallowed = 0;
                h->keys[sc].down = 0;
            } else if (h->keys[sc].down) {
                key_release(h, sc);
                released++;
            }
        }
    }
    static const uint32_t ups[3][2] = {
        { D2R_MK_LBUTTON, D2R_WM_LBUTTONUP },
        { D2R_MK_RBUTTON, D2R_WM_RBUTTONUP },
        { D2R_MK_MBUTTON, D2R_WM_MBUTTONUP }
    };
    for (int i = 0; i < 3; i++) {
        uint32_t bit = ups[i][0];
        if (!(h->btn_down & bit)) continue;
        h->btn_down &= ~bit;
        if (!post_cursor_up(h, ups[i][1], mk_flags(h))) {
            h->btn_up_pending |= bit;
            h->btn_down |= bit;
        }
        released++;
    }
    h->btn_ignored = 0;
    SDL_LockMutex(h->lock);
    h->stats.focus_releases += released;
    SDL_UnlockMutex(h->lock);
}

/* ev_lock is a leaf with respect to the shim: event paths never call it. */
static int32_t be_async_key_state(void *user, uint32_t vk) {
    d2r_u32_host *h = user;
    int down = 0;
    SDL_LockMutex(h->ev_lock);
    uint32_t bit = vk == 1 ? D2R_MK_LBUTTON :
                   vk == 2 ? D2R_MK_RBUTTON :
                   vk == 4 ? D2R_MK_MBUTTON : 0;
    if (bit) down = (h->btn_down & bit) != 0;
    else for (int i = 0; i < KEY_SLOTS; i++) {
        const key_slot *k = &h->keys[i];
        if (k->vk == vk && k->down && !k->swallowed &&
            (!k->staged || k->staged_was_down)) down = 1;
    }
    SDL_UnlockMutex(h->ev_lock);
    return down ? (int32_t)(int16_t)0x8000 : 0;
}

int d2r_u32_host_virtual_key(d2r_u32_host *h, uint32_t vk, int down) {
    if (!h || vk == 0 || vk > 255 || vk == 1 || vk == 2 ||
        vk == 4 || vk == 5 || vk == 6) return 0;
    SDL_LockMutex(h->ev_lock);
    flush_staged(h);
    key_slot *k = &h->keys[PHYSICAL_KEYS + vk];
    down = down != 0;
    int ok = 1;
    if (k->down != down) {
        key_slot old = *k;
        k->vk = (uint8_t)vk;
        k->down = (uint8_t)down;
        uint32_t msg = key_is_sys(h, vk)
            ? (down ? D2R_WM_SYSKEYDOWN : D2R_WM_SYSKEYUP)
            : (down ? D2R_WM_KEYDOWN : D2R_WM_KEYUP);
        ok = post1(h, msg, vk,
            d2r_host_key_lparam(0, 0, alt_held(h), !down, !down));
        if (!ok) *k = old;
        else k->up_pending = 0;
    } else if (down) {
        /* A new held snapshot supersedes a pending cancellation. */
        k->up_pending = 0;
    }
    SDL_UnlockMutex(h->ev_lock);
    return ok;
}

int d2r_u32_host_virtual_pointer(d2r_u32_host *h, int x, int y,
                                 uint32_t buttons) {
    const uint32_t mask = D2R_MK_LBUTTON | D2R_MK_RBUTTON | D2R_MK_MBUTTON;
    if (!h || x < -32768 || x > 32767 || y < -32768 || y > 32767 ||
        (buttons & ~mask)) return 0;
    static const uint32_t bits[3] = { D2R_MK_LBUTTON, D2R_MK_RBUTTON,
                                    D2R_MK_MBUTTON };
    static const uint32_t downs[3] = { D2R_WM_LBUTTONDOWN, D2R_WM_RBUTTONDOWN,
                                     D2R_WM_MBUTTONDOWN };
    static const uint32_t ups[3] = { D2R_WM_LBUTTONUP, D2R_WM_RBUTTONUP,
                                   D2R_WM_MBUTTONUP };
    SDL_LockMutex(h->ev_lock);
    flush_staged(h);
    SDL_LockMutex(h->lock);
    d2r_host_msg batch[4];
    int n = 0;
    uint32_t state = h->btn_down;
    uint32_t mods = mk_flags(h) & ~mask;
    uint32_t lp = d2r_host_point_lparam(x, y);
    if (!h->cur_known || x != h->cur_x || y != h->cur_y) {
        fill_msg(&batch[n++], h, D2R_WM_MOUSEMOVE, mods | state, lp);
    }
    for (int i = 0; i < 3; i++) {
        if (!((state ^ buttons) & bits[i])) continue;
        state ^= bits[i];
        fill_msg(&batch[n++], h, (state & bits[i]) ? downs[i] : ups[i],
                 mods | state, lp);
    }
    for (int i = 0; i < n; i++) { batch[i].pt_x = x; batch[i].pt_y = y; }
    int ok = n == 0 || ring_push_locked(h, batch, n);
    if (ok) {
        h->cur_x = x; h->cur_y = y; h->cur_known = 1;
        h->btn_down = buttons;
        h->btn_up_pending = h->btn_ignored = 0;
    }
    SDL_UnlockMutex(h->lock);
    SDL_UnlockMutex(h->ev_lock);
    return ok;
}

void d2r_u32_host_cancel_input(d2r_u32_host *h) {
    if (!h) return;
    SDL_LockMutex(h->ev_lock);
    release_everything(h);
    SDL_UnlockMutex(h->ev_lock);
}

static int handle_focus(d2r_u32_host *h, int gained) {
    if (gained) {
        if (h->active) return 0;
        h->active = 1;
        post1(h, D2R_WM_ACTIVATE, D2R_WA_ACTIVE, 0);
        post1(h, D2R_WM_SETFOCUS, 0, 0);
        return 1;
    }
    release_everything(h); /* never leave a key or button stuck down */
    h->wheel_accum = 0.0f;
    if (!h->active) return 1;
    h->active = 0;
    post1(h, D2R_WM_ACTIVATE, D2R_WA_INACTIVE, 0);
    post1(h, D2R_WM_KILLFOCUS, 0, 0);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Event entry points                                                   */
/* ------------------------------------------------------------------ */
static int translate(d2r_u32_host *h, const SDL_Event *ev) {
    /* A held-back key-down is only waiting for an immediately following text
     * event; anything else releases it first. */
    if (ev->type != SDL_EVENT_TEXT_INPUT) flush_staged(h);
    flush_pending(h);

    switch (ev->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        handle_close(h);
        return 1;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return handle_key(h, &ev->key);
    case SDL_EVENT_TEXT_INPUT:
        return handle_text(h, &ev->text);
    case SDL_EVENT_MOUSE_MOTION:
        return handle_motion(h, &ev->motion);
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return handle_button(h, &ev->button);
    case SDL_EVENT_MOUSE_WHEEL:
        return handle_wheel(h, &ev->wheel);
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        return handle_focus(h, 1);
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        return handle_focus(h, 0);
    default:
        return 0;
    }
}

/* Translation queues requests; only service() invokes host callbacks. */
static int translate_serialized(d2r_u32_host *h, const SDL_Event *ev) {
    SDL_LockMutex(h->ev_lock);
    int r = translate(h, ev);
    SDL_UnlockMutex(h->ev_lock);
    return r;
}

int d2r_u32_host_handle_sdl_event(d2r_u32_host *h, const union SDL_Event *ev) {
    if (!h || !ev) return 0;
    if (h->config.events != D2R_U32_HOST_EVENTS_PUSHED) {
        SDL_LockMutex(h->lock);
        h->stats.refused_events++;
        SDL_UnlockMutex(h->lock);
        return -1;
    }
    return translate_serialized(h, ev);
}

/* ------------------------------------------------------------------ */
/* Main-thread servicing                                                */
/* ------------------------------------------------------------------ */
void d2r_u32_host_service(d2r_u32_host *h) {
    if (!h) return;
    SDL_LockMutex(h->ev_lock);
    flush_staged(h);
    flush_pending(h);
    unsigned toggles = h->fullscreen_toggles;
    h->fullscreen_toggles = 0;
    SDL_UnlockMutex(h->ev_lock);
    for (; toggles > 0; toggles--)
        if (h->svc.toggle_fullscreen) h->svc.toggle_fullscreen(h->svc.user);

    if (h->config.text == D2R_U32_HOST_TEXT_HOST && !h->text_enabled) {
        h->text_enabled = 1;
        if (h->svc.text_input) h->svc.text_input(h->svc.user, 1);
    }

    char title[TITLE_MAX], text[BOX_TEXT_MAX], caption[BOX_CAP_MAX];
    int title_dirty, size_dirty, cursor_dirty, cursor_visible, warp_dirty;
    int req_w, req_h, warp_x, warp_y, box = 0;
    uint32_t box_flags = 0;
    d2r_host_view view;
    int view_valid;

    SDL_LockMutex(h->lock);
    title_dirty = h->title_dirty;
    memcpy(title, h->title, sizeof title);
    size_dirty = h->size_dirty;
    req_w = h->req_w;
    req_h = h->req_h;
    cursor_dirty = h->cursor_dirty;
    cursor_visible = h->cursor_visible;
    warp_dirty = h->warp_dirty;
    warp_x = h->warp_x;
    warp_y = h->warp_y;
    view = h->view;
    view_valid = h->view_valid;
    h->title_dirty = h->size_dirty = h->cursor_dirty = h->warp_dirty = 0;
    if (h->box_state == BOX_PENDING) {
        h->box_state = BOX_RUNNING;
        memcpy(text, h->box_text, sizeof text);
        memcpy(caption, h->box_caption, sizeof caption);
        box_flags = h->box_flags;
        box = 1;
    }
    SDL_UnlockMutex(h->lock);

    if (title_dirty && h->svc.set_title) h->svc.set_title(h->svc.user, title);
    if (size_dirty && h->svc.set_game_size)
        h->svc.set_game_size(h->svc.user, req_w, req_h);
    if (cursor_dirty && h->svc.show_cursor)
        h->svc.show_cursor(h->svc.user, cursor_visible);
    if (warp_dirty && h->svc.warp_pointer && view_valid) {
        int wx, wy;
        if (d2r_u32_host_game_to_window(&view, warp_x, warp_y, &wx, &wy))
            h->svc.warp_pointer(h->svc.user, wx, wy);
    }
    if (box) {
        int r = h->svc.message_box
            ? h->svc.message_box(h->svc.user, text, caption, box_flags) : 0;
        SDL_LockMutex(h->lock);
        h->box_result = r;
        h->box_state = BOX_DONE;
        SDL_BroadcastCondition(h->box_cond);
        SDL_UnlockMutex(h->lock);
    }
}

void d2r_u32_host_pump(d2r_u32_host *h) {
    if (!h) return;
    d2r_u32_host_service(h);
    if (h->config.events != D2R_U32_HOST_EVENTS_POLLED) {
        SDL_LockMutex(h->lock);
        h->stats.refused_polls++;
        SDL_UnlockMutex(h->lock);
        return;
    }
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) translate_serialized(h, &ev);
    SDL_LockMutex(h->ev_lock);
    flush_staged(h);
    SDL_UnlockMutex(h->ev_lock);
}
