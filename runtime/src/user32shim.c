/* user32shim.c — USER32 + GDI32 + IMM32 shim implementation for
 * recompiled Diablo II (see docs/reversing/USER32.md for the per-function
 * decision table and docs/reversing/SHIMS.md for the marshaling model).
 *
 * Shape of the module:
 *   * One process-global recursive shim lock (same pattern as winshim.c).
 *     Guest code never runs under it: every WndProc/TIMERPROC call drops
 *     the calling thread's hold first (guest_wndproc), because the game
 *     takes its own locks inside a WndProc while another of its threads
 *     holds one of them across a USER32 call. State a caller keeps across
 *     such a call can therefore change under it, exactly as on Windows.
 *     Backend wait_message and message_box run unlocked; other backend
 *     callbacks must not re-enter shims. Backend replacement requires an
 *     idle pump. The GDI present info has its own leaf lock (taken after
 *     the shim lock, never before) so a host can snapshot it without
 *     waiting on the shim lock.
 *   * Guest pointers are 32-bit linear addresses, touched only through
 *     d2r_load8/16/32, d2r_store8/16/32 and d2r_copy with the shim
 *     marker PC.
 *   * The host (SDL window, OS cursor, clipboard) is reached through the
 *     d2r_user32_backend table; a built-in headless backend answers when
 *     nothing is installed. No SDL headers are included here.
 *   * Guest WndProcs run through d2r_call_guest_wndproc() — implemented by
 *     the dispatcher (weak default here logs once and returns 0).
 *   * Shim-owned guest memory (clipboard copies, DIB section bits) comes
 *     from a bump allocator in the free arena at D2R_USER32_SCRATCH_BASE;
 *     pages are committed on demand and never freed until reset.
 */
/* Feature defines must precede every include (stdint.h pulls features.h). */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/user32shim.h"

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define U32_PTHREADS 1
#include <pthread.h>
#include <time.h>
#endif

#include <stdio.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Trap marker PC so address-space trap logs identify shim faults. */
#define SHIM_PC 0xFFFFFFFCu

/* ================================================================== */
/* Lock                                                                */
/* ================================================================== */
#ifdef U32_PTHREADS
static pthread_mutex_t g_lock;
static pthread_once_t  g_lock_once = PTHREAD_ONCE_INIT;

static void lock_init(void) {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_lock, &a);
    pthread_mutexattr_destroy(&a);
}
/* How often this thread holds g_lock (it is recursive). */
static _Thread_local unsigned t_lock_depth;
static void u32_lock(void) {
    pthread_once(&g_lock_once, lock_init);
    pthread_mutex_lock(&g_lock);
    ++t_lock_depth;
}
static void u32_unlock(void) { --t_lock_depth; pthread_mutex_unlock(&g_lock); }
/* Drop every hold this thread has; u32_reenter takes them back. */
static unsigned u32_leave(void) {
    unsigned held = t_lock_depth;
    for (unsigned i = 0; i < held; ++i) u32_unlock();
    return held;
}
static void u32_reenter(unsigned held) { while (held--) u32_lock(); }

/* Leaf lock for g_present/g_present_palette only: nothing else is called
 * while it is held. */
static pthread_mutex_t g_present_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint g_present_seq_atomic;
static atomic_uint g_present_pal_atomic;
static void present_lock(void)   { pthread_mutex_lock(&g_present_lock); }
static void present_unlock(void) { pthread_mutex_unlock(&g_present_lock); }
#else
static atomic_uint g_present_seq_atomic;
static atomic_uint g_present_pal_atomic;
static void u32_lock(void)   {}
static void u32_unlock(void) {}
static unsigned u32_leave(void) { return 0; }
static void u32_reenter(unsigned held) { (void)held; }
static void present_lock(void)   {}
static void present_unlock(void) {}
#endif

/* ================================================================== */
/* Monotonic 32-bit ms tick (GetTickCount semantics, like winshim)     */
/* ================================================================== */
static uint32_t tick32(void) {
#ifdef U32_PTHREADS
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint32_t)ts.tv_nsec / 1000000u);
#else
    return (uint32_t)((uint64_t)clock() * 1000u / CLOCKS_PER_SEC);
#endif
}

static void sleep_ms(uint32_t ms) {
#ifdef U32_PTHREADS
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)(ms % 1000u) * 1000000L;
    nanosleep(&ts, NULL);
#else
    (void)ms;
#endif
}

/* ================================================================== */
/* Guest scratch allocator (free arena, top-down region per LOADER.md) */
/* ================================================================== */
#define U32_SCRATCH_BASE  0x7C000000u
#define U32_SCRATCH_LIMIT 0x7D000000u /* 16 MiB                      */
#define U32_PAGE          4096u

static uint32_t g_scratch_top = U32_SCRATCH_BASE;

#define U32_MAX_FREE_SCRATCH 32
typedef struct {
    uint32_t addr;
    uint32_t step;
} u32_free_span;
static u32_free_span g_free_scratch[U32_MAX_FREE_SCRATCH];
static uint32_t g_free_scratch_count;

static void guest_zero(d2r_memory *mem, uint32_t addr, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(mem, addr + i, 0, SHIM_PC);
}

static void scratch_coalesce_tail(void) {
    int shrunk = 1;
    while (shrunk) {
        shrunk = 0;
        for (uint32_t i = 0; i < g_free_scratch_count; ) {
            if (g_free_scratch[i].addr + g_free_scratch[i].step == g_scratch_top) {
                g_scratch_top = g_free_scratch[i].addr;
                g_free_scratch[i] = g_free_scratch[--g_free_scratch_count];
                shrunk = 1;
            } else {
                i++;
            }
        }
    }
}

static void scratch_free(uint32_t addr, uint32_t size) {
    if (!addr || !size) return;
    uint32_t step = (size + 15u) & ~15u;
    if (addr < U32_SCRATCH_BASE || addr + step > g_scratch_top) return;
    if (addr + step == g_scratch_top) {
        g_scratch_top = addr;
        scratch_coalesce_tail();
        return;
    }
    for (uint32_t i = 0; i < g_free_scratch_count; i++) {
        if (g_free_scratch[i].addr + g_free_scratch[i].step == addr) {
            g_free_scratch[i].step += step;
            scratch_coalesce_tail();
            return;
        }
        if (addr + step == g_free_scratch[i].addr) {
            g_free_scratch[i].addr = addr;
            g_free_scratch[i].step += step;
            scratch_coalesce_tail();
            return;
        }
    }
    if (g_free_scratch_count < U32_MAX_FREE_SCRATCH) {
        g_free_scratch[g_free_scratch_count++] = (u32_free_span){addr, step};
    }
}

static uint32_t scratch_alloc(d2r_memory *mem, uint32_t size) {
    if (!mem || size == 0 || size > U32_SCRATCH_LIMIT - U32_SCRATCH_BASE)
        return 0;
    uint32_t step = (size + 15u) & ~15u;
    if (step == 0) return 0;

    int best = -1;
    for (uint32_t i = 0; i < g_free_scratch_count; i++) {
        if (g_free_scratch[i].step >= step &&
            (best < 0 || g_free_scratch[i].step < g_free_scratch[best].step)) {
            best = (int)i;
        }
    }
    if (best >= 0) {
        uint32_t addr = g_free_scratch[best].addr;
        uint32_t rem = g_free_scratch[best].step - step;
        if (rem > 0u) {
            g_free_scratch[best].addr += step;
            g_free_scratch[best].step = rem;
        } else {
            g_free_scratch[best] = g_free_scratch[--g_free_scratch_count];
        }
        guest_zero(mem, addr, step);
        return addr;
    }

    uint32_t addr = g_scratch_top;
    if (addr > U32_SCRATCH_LIMIT || step > U32_SCRATCH_LIMIT - addr)
        return 0;
    if (d2r_mem_is_arena(mem)) {
        uint32_t s = addr & ~(U32_PAGE - 1u);
        uint32_t e = (addr + step + U32_PAGE - 1u) & ~(U32_PAGE - 1u);
        if (d2r_mem_map(mem, s, e - s, D2R_PROT_READ | D2R_PROT_WRITE) != 0)
            return 0;
    } else if (!d2r_mem_is_mapped(mem, addr, step)) {
        /* calloc-fallback arena: only usable where the legacy constructor
         * already committed the range. */
        return 0;
    }
    g_scratch_top = addr + step;
    guest_zero(mem, addr, step);
    return addr;
}

/* ================================================================== */
/* State tables                                                        */
/* ================================================================== */
#define U32_MAX_CLASSES 32
#define U32_MAX_WINDOWS 256
#define U32_MAX_TIMERS  32
#define U32_MAX_QUEUE   512
#define U32_MAX_DCS     32
#define U32_MAX_OBJECTS 128
#define U32_WNDEXTRA    64
#define U32_TITLE_MAX   128
#define U32_NAME_MAX    64

typedef struct {
    uint32_t used;
    uint32_t style;
    uint32_t wndproc;      /* guest function address                  */
    uint32_t instance;
    uint32_t cursor, icon, icon_sm, background;
    char     name[U32_NAME_MAX];
} u32_class;

typedef struct {
    uint32_t used;
    int destroying;
    int terminal;         /* quarantined until quiescent user32_reset */
    uint32_t hwnd;
    uint32_t parent;
    uint32_t cls;          /* owning class index + 1                  */
    uint32_t style, exstyle;
    uint32_t wndproc;      /* current proc (subclassable)             */
    uint32_t userdata, id, instance, menu;
    int32_t  x, y, w, h;   /* window rect                             */
    int      visible, iconic;
    uint8_t  wndextra[U32_WNDEXTRA];
    char     title[U32_TITLE_MAX];
} u32_window;

typedef struct {
    uint32_t used, hwnd, id, elapse, next_tick, proc;
} u32_timer;

typedef struct {
    uint32_t used;
    uint32_t owner;        /* hwnd, 0 = screen/memory DC              */
    uint32_t font, bitmap, palette; /* selected objects, 0 = default  */
    int32_t  bk_color, text_color;
    int32_t  bk_mode;
    int      is_memory;
} u32_dc;

enum { U32_OBJ_FONT = 1, U32_OBJ_BITMAP, U32_OBJ_PALETTE, U32_OBJ_DIB };

typedef struct {
    uint32_t used, type;
    int32_t  a, b;         /* font/bitmap metrics                     */
    uint32_t aux;          /* DIB bits linear address / entry count   */
    uint32_t size;         /* DIB byte size                           */
    uint32_t bpp, stride;  /* DIB format                              */
    int bottom_up;
    uint8_t *ctab;         /* DIB color table: 256 host RGBQUADs      */
} u32_object;

static u32_class  g_classes[U32_MAX_CLASSES];
static u32_window g_windows[U32_MAX_WINDOWS];
static u32_timer  g_timers[U32_MAX_TIMERS];
static u32_dc     g_dcs[U32_MAX_DCS];
static u32_object g_objects[U32_MAX_OBJECTS];

/* GDI present: the lifted GDI backend StretchBlts an 8-bit top-down DIB
 * to a window DC (BOOT.md §3/B10); the platform video backend polls this.
 * Written under the shim lock AND present_lock; read under present_lock
 * (d2r_gdi_present_snapshot) or unlocked on the guest thread
 * (d2r_gdi_last_present). */
static uint8_t g_present_palette[256 * 4]; /* RGBQUAD copy, host memory */
static d2r_gdi_present_info g_present;

static d2r_user32_msg g_queue[U32_MAX_QUEUE];
static uint32_t g_q_head, g_q_count;

static uint32_t g_main_hwnd;
static uint32_t g_focus_hwnd, g_active_hwnd;
static int      g_quit_pending, g_quit_code;
static int      g_cursor_count;          /* ShowCursor counter          */
static int      g_cursor_hidden_by_set;  /* SetCursor(0) hides cursor   */
static uint32_t g_cursor_handle;
static int32_t  g_cursor_x, g_cursor_y;  /* last known (game px)        */
static int32_t  g_mode_w = 640, g_mode_h = 480;
static uint32_t g_gdi_batch_limit = 10u;

static uint8_t g_key_down[256];
static uint8_t g_key_toggle[256];

/* TranslateMessage dedupe: the keydown most recently returned to the
 * guest, and whether a host WM_CHAR is still expected for it. */
static d2r_user32_msg g_last_down;
static int g_last_down_valid, g_last_down_char_pending;

static char    *g_clip_text;             /* shim clipboard (host copy)  */
static uint32_t g_clip_len;

static d2r_user32_backend g_backend;

/* Registered address space for entry points that have no guest-pointer
 * parameters but touch guest memory (StretchBlt bit blits). Set once by
 * the shell/test via d2r_user32_set_memory(); the single-space model
 * (LOADER.md) makes one global current arena safe. */
static d2r_memory *g_arena;

static const d2r_user32_backend g_headless_backend; /* all-zero table  */

/* ------------------------------------------------------------------ */
static void backend_call_set_title(const char *title) {
    if (g_backend.set_window_title) g_backend.set_window_title(g_backend.user, title);
}
static void backend_call_set_size(int w, int h) {
    if (g_backend.set_window_size) g_backend.set_window_size(g_backend.user, w, h);
}
static void backend_call_show_cursor(int visible) {
    if (g_backend.show_cursor) g_backend.show_cursor(g_backend.user, visible);
}
static int backend_call_clipboard_set(const char *text, uint32_t len) {
    return g_backend.clipboard_set ? g_backend.clipboard_set(g_backend.user, text, len) : 0;
}
static uint32_t backend_call_clipboard_get(char *out, uint32_t cap) {
    return g_backend.clipboard_get ? g_backend.clipboard_get(g_backend.user, out, cap) : 0;
}

/* ================================================================== */
/* Small guest-memory helpers                                          */
/* ================================================================== */
static uint32_t load_u32(d2r_memory *mem, uint32_t addr) {
    return d2r_load32(mem, addr, SHIM_PC);
}
static int32_t load_i32(d2r_memory *mem, uint32_t addr) {
    return (int32_t)d2r_load32(mem, addr, SHIM_PC);
}
static void store_u32(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, SHIM_PC);
}
static void store_i32(d2r_memory *mem, uint32_t addr, int32_t v) {
    d2r_store32(mem, addr, (uint32_t)v, SHIM_PC);
}

/* Read a guest NUL-terminated string (capped). Returns length. */
static uint32_t guest_str(d2r_memory *mem, uint32_t addr, char *out,
                          uint32_t cap) {
    uint32_t i = 0;
    if (cap == 0) return 0;
    out[0] = '\0';
    if (!mem || addr == 0) return 0;
    while (i + 1 < cap) {
        uint8_t c = d2r_load8(mem, addr + i, SHIM_PC);
        out[i++] = (char)c;
        if (c == 0) return i - 1;
    }
    out[i] = '\0';
    return i;
}

static uint32_t guest_strlen(d2r_memory *mem, uint32_t addr) {
    uint32_t n = 0;
    if (addr == 0) return 0;
    while (n < 0x100000u && d2r_load8(mem, addr + n, SHIM_PC) != 0) n++;
    return n;
}

static void store_msg(d2r_memory *mem, uint32_t addr, const d2r_user32_msg *m) {
    store_u32(mem, addr + 0,  m->hwnd);
    store_u32(mem, addr + 4,  m->message);
    store_u32(mem, addr + 8,  m->wparam);
    store_u32(mem, addr + 12, m->lparam);
    store_u32(mem, addr + 16, m->time);
    store_i32(mem, addr + 20, m->pt_x);
    store_i32(mem, addr + 24, m->pt_y);
}

/* RECT (16 B) / POINT (8 B) IO. */
static void rect_store(d2r_memory *mem, uint32_t addr, int32_t l, int32_t t,
                       int32_t r, int32_t b) {
    store_i32(mem, addr + 0, l); store_i32(mem, addr + 4, t);
    store_i32(mem, addr + 8, r); store_i32(mem, addr + 12, b);
}
static void rect_load(d2r_memory *mem, uint32_t addr, int32_t *l, int32_t *t,
                      int32_t *r, int32_t *b) {
    *l = load_i32(mem, addr);      *t = load_i32(mem, addr + 4);
    *r = load_i32(mem, addr + 8);  *b = load_i32(mem, addr + 12);
}

static int rect_empty(int32_t l, int32_t t, int32_t r, int32_t b) {
    return l >= r || t >= b;
}

/* ================================================================== */
/* Frame geometry (classic Win32 metrics; see USER32.md)               */
/* ================================================================== */
#define U32_FRAME_X 4   /* SM_CXFRAME (WS_THICKFRAME)  */
#define U32_FRAME_FIXED 3
#define U32_CAPTION 18  /* SM_CYCAPTION                */
#define U32_MENU_H  19
#define U32_EDGE    2   /* WS_EX_CLIENTEDGE            */

static void frame_for_style(uint32_t style, uint32_t exstyle,
                            int32_t *fx, int32_t *fy) {
    int32_t x = 0, y = 0;
    if (style & D2R_WS_CHILD) { *fx = 0; *fy = 0; return; }
    if (exstyle & D2R_WS_EX_CLIENTEDGE) { x += U32_EDGE; y += U32_EDGE; }
    if (style & D2R_WS_THICKFRAME) { x += U32_FRAME_X; y += U32_FRAME_X; }
    else if (style & (D2R_WS_DLGFRAME | D2R_WS_BORDER)) {
        x += U32_FRAME_FIXED; y += U32_FRAME_FIXED;
    }
    if ((style & D2R_WS_CAPTION) == D2R_WS_CAPTION) y += U32_CAPTION;
    *fx = x; *fy = y;
}

/* ================================================================== */
/* Guest wndproc hook (weak default; dispatcher overrides)             */
/* ================================================================== */
#if defined(__GNUC__)
__attribute__((weak))
#endif
d2r_LRESULT d2r_call_guest_wndproc(uint32_t guest_fn, uint32_t hwnd,
                                   uint32_t msg, uint32_t wparam,
                                   uint32_t lparam) {
    static int warned;
    if (!warned) {
        warned = 1;
        fprintf(stderr,
                "d2r-user32: d2r_call_guest_wndproc not installed; "
                "wndproc 0x%08x msg 0x%04x swallowed\n", guest_fn, msg);
    }
    (void)hwnd; (void)wparam; (void)lparam;
    return 0;
}

/* Standalone USER32 has no dispatcher/session. The adapter supplies the
 * strong definition when present; preserve standalone legacy linkage. */
int d2r_user32_guest_stopped(void);
#if defined(__GNUC__)
__attribute__((weak))
#endif
int d2r_user32_guest_stopped(void) { return 0; }

/* ================================================================== */
/* Window / class table helpers                                        */
/* ================================================================== */
static u32_window *win_get(uint32_t hwnd) {
    if (hwnd <= D2R_HWND_DESKTOP ||
        ((hwnd - D2R_HWND_DESKTOP) & 3u) != 0)
        return NULL;
    uint32_t idx = (hwnd - D2R_HWND_DESKTOP) >> 2;
    if (hwnd == D2R_HWND_DESKTOP || idx == 0 || idx > U32_MAX_WINDOWS)
        return NULL;
    u32_window *w = &g_windows[idx - 1];
    return (w->used && !w->terminal && w->hwnd == hwnd) ? w : NULL;
}

/* Called under g_lock only. Keep slots/class ownership reserved until reset,
 * but make the entire interrupted subtree inaccessible. No guest/backend
 * callbacks, allocation or guest memory accesses are permitted here. */
static void quarantine_window(uint32_t hwnd) {
    for (uint32_t i = 0; i < U32_MAX_WINDOWS; i++) {
        u32_window *w = &g_windows[i];
        if (!w->used || w->hwnd != hwnd || w->terminal) continue;
        w->terminal = 1;
        w->destroying = 1;
        if (g_focus_hwnd == hwnd) g_focus_hwnd = 0;
        if (g_active_hwnd == hwnd) g_active_hwnd = 0;
        if (g_main_hwnd == hwnd) g_main_hwnd = 0;
        for (uint32_t j = 0; j < U32_MAX_TIMERS; j++)
            if (g_timers[j].used && g_timers[j].hwnd == hwnd)
                g_timers[j].used = 0;
        for (uint32_t j = 0; j < U32_MAX_WINDOWS; j++)
            if (g_windows[j].used && g_windows[j].parent == hwnd)
                quarantine_window(g_windows[j].hwnd);
        return;
    }
}

static uint32_t win_alloc(void) {
    for (uint32_t i = 0; i < U32_MAX_WINDOWS; i++) {
        if (!g_windows[i].used) {
            uint32_t hwnd = D2R_HWND_DESKTOP + 4u * (i + 1u);
            memset(&g_windows[i], 0, sizeof(g_windows[i]));
            g_windows[i].used = 1;
            g_windows[i].hwnd = hwnd;
            return hwnd;
        }
    }
    return 0;
}

static u32_class *class_by_index(uint32_t idx_plus1) {
    if (idx_plus1 == 0 || idx_plus1 > U32_MAX_CLASSES) return NULL;
    u32_class *c = &g_classes[idx_plus1 - 1];
    return c->used ? c : NULL;
}

static int str_case_eq(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

static u32_class *class_lookup_guest(d2r_memory *mem, uint32_t name,
                                     char *name_out) {
    char host[U32_NAME_MAX];
    if (name == 0) return NULL;
    if ((name & 0xFFFF0000u) == 0) {
        /* ATOM (0xC000 | idx) */
        uint32_t atom = name;
        if ((atom & 0xC000u) != 0xC000u) return NULL;
        u32_class *c = class_by_index(atom & 0x3FFFu);
        if (c && name_out) snprintf(name_out, U32_NAME_MAX, "%s", c->name);
        return c;
    }
    guest_str(mem, name, host, U32_NAME_MAX);
    if (name_out) snprintf(name_out, U32_NAME_MAX, "%s", host);
    for (uint32_t i = 0; i < U32_MAX_CLASSES; i++) {
        if (g_classes[i].used && str_case_eq(g_classes[i].name, host))
            return &g_classes[i];
    }
    return NULL;
}

static uint32_t class_index_of(const u32_class *c) {
    return (uint32_t)(c - g_classes) + 1u;
}

/* Client size of a window (frame math; main window prefers the backend
 * truth when it reports one). */
static void client_size(const u32_window *w, int32_t *cw, int32_t *ch) {
    int32_t fx, fy;
    frame_for_style(w->style, w->exstyle, &fx, &fy);
    *cw = w->w > 2 * fx ? w->w - 2 * fx : 0;
    *ch = w->h > fy + fx ? w->h - fy - fx : 0;
}

/* WM_SIZE lParam: client size packed MAKELPARAM(cx, cy). */
static uint32_t size_lparam(const u32_window *win) {
    int32_t cw, ch;
    client_size(win, &cw, &ch);
    return (uint32_t)(uint16_t)cw | ((uint32_t)(uint16_t)ch << 16);
}

/* ================================================================== */
/* Key state + pointer tracking from the message stream                */
/* ================================================================== */
static void ingest(const d2r_user32_msg *m) {
    uint32_t vk;
    switch (m->message) {
    case D2R_WM_KEYDOWN:
    case D2R_WM_SYSKEYDOWN:
        vk = m->wparam & 0xFFu;
        if (vk < 256) {
            g_key_down[vk] = 1;
            if ((vk == D2R_VK_CAPITAL || vk == D2R_VK_NUMLOCK ||
                 vk == D2R_VK_SCROLL) &&
                !(m->lparam & (1u << 30)))
                g_key_toggle[vk] ^= 1;
        }
        break;
    case D2R_WM_KEYUP:
    case D2R_WM_SYSKEYUP:
        vk = m->wparam & 0xFFu;
        if (vk < 256) g_key_down[vk] = 0;
        break;
    case D2R_WM_LBUTTONDOWN: g_key_down[D2R_VK_LBUTTON] = 1; break;
    case D2R_WM_LBUTTONUP:   g_key_down[D2R_VK_LBUTTON] = 0; break;
    case D2R_WM_RBUTTONDOWN: g_key_down[D2R_VK_RBUTTON] = 1; break;
    case D2R_WM_RBUTTONUP:   g_key_down[D2R_VK_RBUTTON] = 0; break;
    case D2R_WM_MBUTTONDOWN: g_key_down[D2R_VK_MBUTTON] = 1; break;
    case D2R_WM_MBUTTONUP:   g_key_down[D2R_VK_MBUTTON] = 0; break;
    case D2R_WM_MOUSEMOVE:
        g_cursor_x = (int16_t)(m->lparam & 0xFFFFu);
        g_cursor_y = (int16_t)((m->lparam >> 16) & 0xFFFFu);
        break;
    default:
        break;
    }
}

static int is_key_msg(uint32_t message) {
    return message == D2R_WM_KEYDOWN || message == D2R_WM_SYSKEYDOWN ||
           message == D2R_WM_KEYUP || message == D2R_WM_SYSKEYUP;
}

/* US-layout approximation for WM_CHAR synthesis (USER32.md). */
static int32_t char_from_vk(uint32_t vk) {
    int shift = g_key_down[D2R_VK_SHIFT] != 0;
    if (vk >= '0' && vk <= '9') {
        static const char shifted[10] = {')', '!', '@', '#', '$',
                                         '%', '^', '&', '*', '('};
        return shift ? shifted[vk - '0'] : (int32_t)vk;
    }
    if (vk >= 'A' && vk <= 'Z') {
        int caps = g_key_toggle[D2R_VK_CAPITAL] != 0;
        int upper = shift ^ caps;
        return upper ? (int32_t)vk : (int32_t)(vk + 32);
    }
    switch (vk) {
    case D2R_VK_SPACE:  return ' ';
    case D2R_VK_RETURN: return '\r';
    case D2R_VK_BACK:   return '\b';
    case D2R_VK_TAB:    return '\t';
    case D2R_VK_ESCAPE: return 0x1B;
    case 0xBA: return shift ? ':' : ';';
    case 0xBB: return shift ? '+' : '=';
    case 0xBC: return shift ? '<' : ',';
    case 0xBD: return shift ? '_' : '-';
    case 0xBE: return shift ? '>' : '.';
    case 0xBF: return shift ? '?' : '/';
    case 0xC0: return shift ? '~' : '`';
    case 0xDB: return shift ? '{' : '[';
    case 0xDC: return shift ? '|' : '\\';
    case 0xDD: return shift ? '}' : ']';
    case 0xDE: return shift ? '"' : '\'';
    default:   return 0; /* no text for this key */
    }
}

/* ================================================================== */
/* Message queue core                                                  */
/* ================================================================== */
static int queue_push(const d2r_user32_msg *m) {
    if (g_q_count >= U32_MAX_QUEUE) return 0; /* full: Win32 returns 0 */
    g_queue[(g_q_head + g_q_count) % U32_MAX_QUEUE] = *m;
    g_q_count++;
    return 1;
}

static int range_match(uint32_t message, uint32_t min, uint32_t max) {
    if (min == 0 && max == 0) return 1;
    if (max == 0) max = 0xFFFFFFFFu;
    return message >= min && message <= max;
}

static int filter_match(const d2r_user32_msg *m, uint32_t hwnd,
                        uint32_t min, uint32_t max) {
    if (m->message == D2R_WM_QUIT) return 1;
    if (!range_match(m->message, min, max)) return 0;
    if (hwnd == UINT32_MAX) return m->hwnd == 0;
    if (hwnd != 0 && m->hwnd != hwnd) {
        u32_window *w = win_get(m->hwnd);
        for (uint32_t depth = 0; w && depth < U32_MAX_WINDOWS; depth++) {
            if (w->parent == hwnd) return 1;
            w = win_get(w->parent);
        }
        return 0;
    }
    return 1;
}

static int posted_pop(uint32_t hwnd, uint32_t min, uint32_t max, int remove,
                      d2r_user32_msg *out) {
    for (uint32_t i = 0; i < g_q_count; i++) {
        uint32_t at = (g_q_head + i) % U32_MAX_QUEUE;
        if (filter_match(&g_queue[at], hwnd, min, max)) {
            *out = g_queue[at];
            if (remove) {
                for (uint32_t j = i; j > 0; j--) {
                    uint32_t cur = (g_q_head + j) % U32_MAX_QUEUE;
                    uint32_t prev = (g_q_head + j - 1) % U32_MAX_QUEUE;
                    g_queue[cur] = g_queue[prev];
                }
                g_q_head = (g_q_head + 1) % U32_MAX_QUEUE;
                g_q_count--;
            }
            return 1;
        }
    }
    return 0;
}

static int backend_pop(uint32_t hwnd, uint32_t min, uint32_t max, int remove,
                       d2r_user32_msg *out) {
    d2r_user32_msg m;
    if (!g_backend.peek_message) return 0;
    /* Stage input so a filter can find messages beyond the ring's head
     * without losing unmatched messages, including PM_NOREMOVE peeks. */
    while (g_q_count < U32_MAX_QUEUE &&
           g_backend.peek_message(g_backend.user, &m, 1)) {
        if (m.hwnd == 0 && g_main_hwnd != 0 && m.message != D2R_WM_QUIT)
            m.hwnd = g_main_hwnd;
        queue_push(&m);
    }
    return posted_pop(hwnd, min, max, remove, out);
}

static int timer_scan(uint32_t hwnd_filter, uint32_t min, uint32_t max,
                      int remove, d2r_user32_msg *out) {
    uint32_t now = tick32();
    for (uint32_t i = 0; i < U32_MAX_TIMERS; i++) {
        u32_timer *t = &g_timers[i];
        if (!t->used) continue;
        if ((int32_t)(now - t->next_tick) < 0) continue;
        out->hwnd = t->hwnd;
        out->message = D2R_WM_TIMER;
        out->wparam = t->id;
        out->lparam = t->proc;
        out->time = now;
        out->pt_x = g_cursor_x;
        out->pt_y = g_cursor_y;
        if (!filter_match(out, hwnd_filter, min, max)) continue;
        if (remove) {
            t->next_tick += t->elapse;
            if ((int32_t)(now - t->next_tick) >= 0)
                t->next_tick = now + t->elapse;
        }
        return 1;
    }
    return 0;
}

/* Pull the next message (Win32 priority: posted, input, WM_TIMER). */
static int msg_next(uint32_t hwnd, uint32_t min, uint32_t max, int remove,
                    int block, d2r_user32_msg *out) {
    for (;;) {
        if (posted_pop(hwnd, min, max, remove, out)) return 1;
        if (backend_pop(hwnd, min, max, remove, out)) return 1;
        if (timer_scan(hwnd, min, max, remove, out)) return 1;
        if (g_quit_pending) {
            memset(out, 0, sizeof(*out));
            out->message = D2R_WM_QUIT;
            out->wparam = (uint32_t)g_quit_code;
            out->time = tick32();
            out->pt_x = g_cursor_x;
            out->pt_y = g_cursor_y;
            if (remove) g_quit_pending = 0;
            return 2; /* WM_QUIT */
        }
        if (!block) return 0;
        /* Let another thread post messages while this pump waits. */
        int (*wait_message)(void *, uint32_t) = g_backend.wait_message;
        void *backend_user = g_backend.user;
        u32_unlock();
        if (wait_message)
            wait_message(backend_user, 1);
        else
            sleep_ms(1);
        u32_lock();
    }
}

/* ================================================================== */
/* Internal message send (WM_CREATE/WM_DESTROY/WM_SIZE/...)            */
/* ================================================================== */
/* Every guest WndProc/TIMERPROC call goes through here: the shim lock is
 * released for its duration (see the module comment). */
static d2r_LRESULT guest_wndproc(uint32_t guest_fn, uint32_t hwnd, uint32_t msg,
                                 uint32_t wparam, uint32_t lparam) {
    unsigned held = u32_leave();
    d2r_LRESULT r = d2r_call_guest_wndproc(guest_fn, hwnd, msg, wparam, lparam);
    u32_reenter(held);
    return r;
}

static d2r_LRESULT send_internal(u32_window *w, uint32_t msg,
                                 uint32_t wparam, uint32_t lparam) {
    d2r_LRESULT r = 0;
    if (!d2r_user32_guest_stopped() && !w->terminal && w->wndproc)
        r = guest_wndproc(w->wndproc, w->hwnd, msg, wparam, lparam);
    return r;
}

/* ================================================================== */
/* USER32 — window classes                                             */
/* ================================================================== */
static d2r_ATOM register_class_common(d2r_memory *mem, uint32_t style,
                                      uint32_t wndproc, uint32_t instance,
                                      uint32_t cursor, uint32_t icon,
                                      uint32_t icon_sm, uint32_t background,
                                      uint32_t class_name) {
    char name[U32_NAME_MAX];
    if (wndproc == 0 || class_name == 0) return 0;
    if ((class_name & 0xFFFF0000u) == 0) return 0; /* name required here */
    guest_str(mem, class_name, name, U32_NAME_MAX);
    if (name[0] == '\0') return 0;
    /* Re-registration replaces (Win32 fails with CS_ error; replacing is
     * friendlier for the hot-reload-style recomp dev loop). */
    for (uint32_t i = 0; i < U32_MAX_CLASSES; i++) {
        if (g_classes[i].used && str_case_eq(g_classes[i].name, name)) {
            g_classes[i].style = style;
            g_classes[i].wndproc = wndproc;
            g_classes[i].instance = instance;
            g_classes[i].cursor = cursor;
            g_classes[i].icon = icon;
            g_classes[i].icon_sm = icon_sm;
            g_classes[i].background = background;
            return (d2r_ATOM)(0xC000u | (i + 1u));
        }
    }
    for (uint32_t i = 0; i < U32_MAX_CLASSES; i++) {
        if (!g_classes[i].used) {
            u32_class *c = &g_classes[i];
            memset(c, 0, sizeof(*c));
            c->used = 1;
            c->style = style;
            c->wndproc = wndproc;
            c->instance = instance;
            c->cursor = cursor;
            c->icon = icon;
            c->icon_sm = icon_sm;
            c->background = background;
            snprintf(c->name, U32_NAME_MAX, "%s", name);
            return (d2r_ATOM)(0xC000u | (i + 1u));
        }
    }
    return 0;
}

d2r_ATOM d2r_RegisterClassA(d2r_memory *mem, uint32_t wc) {
    if (!mem || !wc || !d2r_mem_host_ptr(mem, wc, 40)) return 0;
    u32_lock();
    d2r_ATOM r = register_class_common(
        mem, load_u32(mem, wc + 0),  load_u32(mem, wc + 4),
        load_u32(mem, wc + 16), load_u32(mem, wc + 24),
        load_u32(mem, wc + 20), 0, load_u32(mem, wc + 28),
        load_u32(mem, wc + 36));
    u32_unlock();
    return r;
}

d2r_ATOM d2r_RegisterClassExA(d2r_memory *mem, uint32_t wcx) {
    if (!mem || !wcx || !d2r_mem_host_ptr(mem, wcx, 48) ||
        load_u32(mem, wcx) != 48) return 0;
    u32_lock();
    d2r_ATOM r = register_class_common(
        mem, load_u32(mem, wcx + 4), load_u32(mem, wcx + 8),
        load_u32(mem, wcx + 20), load_u32(mem, wcx + 28),
        load_u32(mem, wcx + 24), load_u32(mem, wcx + 44),
        load_u32(mem, wcx + 32), load_u32(mem, wcx + 40));
    u32_unlock();
    return r;
}

int d2r_UnregisterClassA(d2r_memory *mem, uint32_t name, uint32_t instance) {
    if (!mem) return 0;
    u32_lock();
    u32_class *c = class_lookup_guest(mem, name, NULL);
    int ok = 0;
    if (c && (c->instance == 0 || instance == 0 || c->instance == instance)) {
        /* Refuse while windows of the class exist (Win32 behavior). */
        for (uint32_t i = 0; i < U32_MAX_WINDOWS; i++) {
            if (g_windows[i].used && g_windows[i].cls == class_index_of(c)) {
                u32_unlock();
                return 0;
            }
        }
        memset(c, 0, sizeof(*c));
        ok = 1;
    }
    u32_unlock();
    return ok;
}

/* ================================================================== */
/* USER32 — windows                                                    */
/* ================================================================== */
uint32_t d2r_CreateWindowExA(d2r_memory *mem, uint32_t exstyle, uint32_t cls,
                             uint32_t title, uint32_t style, int32_t x,
                             int32_t y, int32_t w, int32_t h, uint32_t parent,
                             uint32_t menu, uint32_t instance,
                             uint32_t lparam) {
    if (d2r_user32_guest_stopped()) return 0;
    if (!mem) return 0;
    u32_lock();
    if ((style & D2R_WS_CHILD) && !win_get(parent)) {
        u32_unlock(); return 0;
    }
    u32_class *c = class_lookup_guest(mem, cls, NULL);
    if (!c) {
        fprintf(stderr, "d2r-user32: CreateWindowExA: unknown class 0x%08x\n",
                cls);
        u32_unlock();
        return 0;
    }
    uint32_t hwnd = win_alloc();
    if (hwnd == 0) { u32_unlock(); return 0; }
    u32_window *win = win_get(hwnd);
    win->parent = parent;
    win->cls = class_index_of(c);
    win->style = style;
    win->exstyle = exstyle;
    win->wndproc = c->wndproc;
    win->instance = instance;
    win->menu = menu;
    win->id = menu; /* child control id == HMENU low word, Win32-style */
    win->x = x; win->y = y; win->w = w; win->h = h;
    if ((style & D2R_WS_VISIBLE) != 0) win->visible = 1;
    if (title) guest_str(mem, title, win->title, U32_TITLE_MAX);

    int32_t cw, ch;
    client_size(win, &cw, &ch);

    int is_main = (g_main_hwnd == 0 && parent == 0 &&
                   (style & D2R_WS_CHILD) == 0);
    if (is_main) {
        g_main_hwnd = hwnd;
        backend_call_set_title(win->title);
        backend_call_set_size(cw, ch);
    }

    /* Headless bring-up omits WM_NCCREATE/WM_NCCALCSIZE and CREATESTRUCT.
     * The caller's lpParam is forwarded directly; no boot equivalence
     * has been established for this deliberate deviation. */
    d2r_LRESULT created = send_internal(win, D2R_WM_CREATE, 0, lparam);
    if (d2r_user32_guest_stopped()) {
        quarantine_window(hwnd);
        u32_unlock();
        return 0;
    }
    if (win->wndproc && created == 0xFFFFFFFFu) {
        /* wndproc returned -1: creation fails, no WM_DESTROY. */
        win->used = 0;
        if (is_main) g_main_hwnd = 0;
        u32_unlock();
        return 0;
    }
    u32_unlock();
    return hwnd;
}

int d2r_DestroyWindow(uint32_t hwnd) {
    if (d2r_user32_guest_stopped()) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w || w->destroying) { u32_unlock(); return 0; }
    w->destroying = 1;
    for (uint32_t i = 0; i < U32_MAX_TIMERS; i++) {
        if (g_timers[i].used && g_timers[i].hwnd == hwnd)
            g_timers[i].used = 0;
    }
    send_internal(w, D2R_WM_DESTROY, 0, 0);
    if (d2r_user32_guest_stopped()) goto stopped;
    for (uint32_t i = 0; i < U32_MAX_WINDOWS; i++)
        if (g_windows[i].used && g_windows[i].parent == hwnd) {
            d2r_DestroyWindow(g_windows[i].hwnd);
            if (d2r_user32_guest_stopped()) goto stopped;
        }
    send_internal(w, D2R_WM_NCDESTROY, 0, 0);
    if (d2r_user32_guest_stopped()) goto stopped;
    if (g_focus_hwnd == hwnd) g_focus_hwnd = 0;
    if (g_active_hwnd == hwnd) g_active_hwnd = 0;
    if (g_main_hwnd == hwnd) g_main_hwnd = 0;
    w->used = 0;
    u32_unlock();
    return 1;
stopped:
    quarantine_window(hwnd);
    u32_unlock();
    return 0;
}

int d2r_ShowWindow(uint32_t hwnd, uint32_t cmd) {
    if (d2r_user32_guest_stopped()) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    int was_visible = w->visible;
    int show;
    switch (cmd) {
    case D2R_SW_HIDE:          show = 0; break;
    case D2R_SW_SHOWMINIMIZED:
    case D2R_SW_MINIMIZE:      w->iconic = 1; show = 1; break;
    case D2R_SW_SHOWMAXIMIZED:
    case D2R_SW_RESTORE:       w->iconic = 0; show = 1; break;
    default:                   show = 1; break; /* SW_SHOW/SHOWNORMAL/...  */
    }
    w->visible = show;
    if (show) w->style |= D2R_WS_VISIBLE;
    else w->style &= ~D2R_WS_VISIBLE;
    if (show && !was_visible) {
        if (w->parent == 0 && (w->style & D2R_WS_CHILD) == 0) {
            if (g_active_hwnd == 0) g_active_hwnd = hwnd;
            if (g_focus_hwnd == 0) g_focus_hwnd = hwnd;
        }
        send_internal(w, D2R_WM_ACTIVATE, D2R_WA_ACTIVE, 0);
        if (d2r_user32_guest_stopped()) { u32_unlock(); return 0; }
        if (w->hwnd == g_main_hwnd) {
            int32_t cw, ch;
            client_size(w, &cw, &ch);
            backend_call_set_size(cw, ch);
        }
        send_internal(w, D2R_WM_SIZE, D2R_SIZE_RESTORED, size_lparam(w));
    }
    u32_unlock();
    return was_visible;
}

int d2r_UpdateWindow(uint32_t hwnd) {
    (void)hwnd; /* no invalid-region model; D2 paints through DDRAW */
    return 1;
}

static int apply_window_rect(uint32_t hwnd, int32_t x, int32_t y, int32_t w,
                             int32_t h, uint32_t flags) {
    if (d2r_user32_guest_stopped()) return 0;
    u32_lock();
    u32_window *win = win_get(hwnd);
    if (!win) { u32_unlock(); return 0; }
    int moved = !(flags & D2R_SWP_NOMOVE) &&
                (x != win->x || y != win->y);
    int resized = !(flags & D2R_SWP_NOSIZE) &&
                  (w != win->w || h != win->h);
    if (!(flags & D2R_SWP_NOMOVE)) { win->x = x; win->y = y; }
    if (!(flags & D2R_SWP_NOSIZE)) { win->w = w; win->h = h; }
    if (win->hwnd == g_main_hwnd && resized && win->visible) {
        int32_t cw, ch;
        client_size(win, &cw, &ch);
        backend_call_set_size(cw, ch);
    }
    if ((resized || moved) && win->visible) {
        send_internal(win, D2R_WM_WINDOWPOSCHANGED, 0, 0);
        if (d2r_user32_guest_stopped()) { u32_unlock(); return 0; }
        if (resized)
            send_internal(win, D2R_WM_SIZE, D2R_SIZE_RESTORED, size_lparam(win));
    }
    u32_unlock();
    return 1;
}

int d2r_SetWindowPos(uint32_t hwnd, uint32_t after, int32_t x, int32_t y,
                     int32_t cx, int32_t cy, uint32_t flags) {
    (void)after; /* no z-order model (single main window + children)   */
    return apply_window_rect(hwnd, x, y, cx, cy, flags);
}

int d2r_MoveWindow(uint32_t hwnd, int32_t x, int32_t y, int32_t w, int32_t h,
                   int repaint) {
    (void)repaint;
    return apply_window_rect(hwnd, x, y, w, h, D2R_SWP_NOZORDER);
}

int d2r_GetClientRect(d2r_memory *mem, uint32_t hwnd, uint32_t rect) {
    if (!mem || !rect || !d2r_mem_host_ptr(mem, rect, 16)) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    int32_t cw, ch;
    if (hwnd == g_main_hwnd && g_backend.get_client_size) {
        int bw = 0, bh = 0;
        g_backend.get_client_size(g_backend.user, &bw, &bh);
        if (bw > 0 && bh > 0) { cw = bw; ch = bh; }
        else client_size(w, &cw, &ch);
    } else {
        client_size(w, &cw, &ch);
    }
    rect_store(mem, rect, 0, 0, cw, ch);
    u32_unlock();
    return 1;
}

int d2r_GetWindowRect(d2r_memory *mem, uint32_t hwnd, uint32_t rect) {
    if (!mem || !rect || !d2r_mem_host_ptr(mem, rect, 16)) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    rect_store(mem, rect, w->x, w->y, w->x + w->w, w->y + w->h);
    u32_unlock();
    return 1;
}

static int adjust_rect(d2r_memory *mem, uint32_t rect, uint32_t style,
                       int menu, uint32_t exstyle) {
    if (!mem || !rect || !d2r_mem_host_ptr(mem, rect, 16)) return 0;
    int32_t l, t, r, b, fx, fy;
    rect_load(mem, rect, &l, &t, &r, &b);
    frame_for_style(style, exstyle, &fx, &fy);
    l -= fx;
    t -= fy + ((menu && !(style & D2R_WS_CHILD)) ? U32_MENU_H : 0);
    r += fx;
    b += fx;
    rect_store(mem, rect, l, t, r, b);
    return 1;
}

int d2r_AdjustWindowRect(d2r_memory *mem, uint32_t rect, uint32_t style,
                         int menu) {
    return adjust_rect(mem, rect, style, menu, 0);
}

int d2r_AdjustWindowRectEx(d2r_memory *mem, uint32_t rect, uint32_t style,
                           int menu, uint32_t exstyle) {
    return adjust_rect(mem, rect, style, menu, exstyle);
}

static int32_t *wndlong_slot(u32_window *w, int32_t index) {
    switch (index) {
    case D2R_GWL_STYLE:     return (int32_t *)&w->style;
    case D2R_GWL_EXSTYLE:   return (int32_t *)&w->exstyle;
    case D2R_GWL_WNDPROC:   return (int32_t *)&w->wndproc;
    case D2R_GWL_HINSTANCE: return (int32_t *)&w->instance;
    case D2R_GWL_ID:        return (int32_t *)&w->id;
    case D2R_GWL_USERDATA:  return (int32_t *)&w->userdata;
    case D2R_GWL_HWNDPARENT: return (int32_t *)&w->parent;
    default:
        return NULL;
    }
}

int32_t d2r_SetWindowLongA(d2r_memory *mem, uint32_t hwnd, int32_t index,
                           int32_t value) {
    (void)mem;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    if (index >= 0 && index <= U32_WNDEXTRA - 4) {
        int32_t prev;
        memcpy(&prev, w->wndextra + index, 4);
        memcpy(w->wndextra + index, &value, 4);
        u32_unlock();
        return prev;
    }
    int32_t *slot = wndlong_slot(w, index);
    if (!slot) { u32_unlock(); return 0; }
    int32_t prev = *slot;
    *slot = value;
    u32_unlock();
    return prev;
}

int32_t d2r_GetWindowLongA(d2r_memory *mem, uint32_t hwnd, int32_t index) {
    (void)mem;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    if (index >= 0 && index <= U32_WNDEXTRA - 4) {
        int32_t value;
        memcpy(&value, w->wndextra + index, 4);
        u32_unlock();
        return value;
    }
    int32_t *slot = wndlong_slot(w, index);
    int32_t v = slot ? *slot : 0;
    u32_unlock();
    return v;
}

d2r_LRESULT d2r_DefWindowProcA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                               uint32_t lparam) {
    if (d2r_user32_guest_stopped()) return 0;
    switch (msg) {
    case D2R_WM_NCCREATE:
    case D2R_WM_NCDESTROY:
    case D2R_WM_ERASEBKGND:
        return 1;
    case D2R_WM_NCHITTEST:
        return D2R_HTCLIENT;
    case D2R_WM_SETCURSOR:
        return 1; /* "handled": ShowCursor governs visibility */
    case D2R_WM_SYSCOMMAND:
        if ((wparam & 0xFFF0u) == D2R_SC_CLOSE) {
            d2r_SendMessageA(hwnd, D2R_WM_CLOSE, 0, 0);
            return 0;
        }
        return 0;
    case D2R_WM_CLOSE:
        d2r_DestroyWindow(hwnd);
        return 0;
    default:
        (void)lparam;
        return 0;
    }
}

d2r_LRESULT d2r_CallWindowProcA(uint32_t prev_proc, uint32_t hwnd,
                                uint32_t msg, uint32_t wparam,
                                uint32_t lparam) {
    if (d2r_user32_guest_stopped()) return 0;
    if (prev_proc == 0) return d2r_DefWindowProcA(hwnd, msg, wparam, lparam);
    return guest_wndproc(prev_proc, hwnd, msg, wparam, lparam);
}

uint32_t d2r_FindWindowA(d2r_memory *mem, uint32_t class_name,
                         uint32_t window_name) {
    if (!mem) return 0;
    u32_lock();
    char cname[U32_NAME_MAX] = "";
    char wname[U32_TITLE_MAX] = "";
    int have_c = 0, have_w = 0;
    if (class_name) {
        have_c = 1;
        if ((class_name & 0xFFFF0000u) != 0)
            guest_str(mem, class_name, cname, U32_NAME_MAX);
    }
    if (window_name) { have_w = 1; guest_str(mem, window_name, wname, U32_TITLE_MAX); }
    uint32_t found = 0;
    for (uint32_t i = 0; i < U32_MAX_WINDOWS && !found; i++) {
        u32_window *w = &g_windows[i];
        if (!w->used || w->terminal) continue;
        u32_class *c = class_by_index(w->cls);
        if (have_c) {
            if ((class_name & 0xFFFF0000u) == 0) {
                if (class_lookup_guest(mem, class_name, NULL) != c) continue;
            } else if (!(c && str_case_eq(c->name, cname))) continue;
        }
        if (have_w && !str_case_eq(w->title, wname)) continue;
        found = w->hwnd;
    }
    u32_unlock();
    return found;
}

uint32_t d2r_GetDesktopWindow(void) { return D2R_HWND_DESKTOP; }

int d2r_IsWindow(uint32_t hwnd) {
    u32_lock();
    int ok = hwnd == D2R_HWND_DESKTOP || win_get(hwnd) != NULL;
    u32_unlock();
    return ok;
}

int d2r_IsWindowVisible(uint32_t hwnd) {
    u32_lock();
    u32_window *w = win_get(hwnd);
    int v = w ? w->visible : 0;
    u32_unlock();
    return v;
}

int d2r_IsIconic(uint32_t hwnd) {
    u32_lock();
    u32_window *w = win_get(hwnd);
    int i = w ? w->iconic : 0;
    u32_unlock();
    return i;
}

int d2r_GetWindowPlacement(d2r_memory *mem, uint32_t hwnd,
                           uint32_t placement) {
    if (!mem || !placement || !d2r_mem_host_ptr(mem, placement, 44) ||
        load_u32(mem, placement) != 44) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    if (!w) { u32_unlock(); return 0; }
    store_u32(mem, placement + 0, 44);
    store_u32(mem, placement + 4, 0);
    store_u32(mem, placement + 8, w->iconic ? D2R_SW_SHOWMINIMIZED
                                            : D2R_SW_SHOWNORMAL);
    store_i32(mem, placement + 12, 0);
    store_i32(mem, placement + 16, 0);
    store_i32(mem, placement + 20, -1);
    store_i32(mem, placement + 24, -1);
    rect_store(mem, placement + 28, w->x, w->y, w->x + w->w, w->y + w->h);
    u32_unlock();
    return 1;
}

uint32_t d2r_MonitorFromWindow(uint32_t hwnd, uint32_t flags) {
    if (flags > D2R_MONITOR_DEFAULTTONEAREST) return 0;
    return d2r_IsWindow(hwnd) || flags != D2R_MONITOR_DEFAULTTONULL
           ? D2R_HMONITOR_FAKE : 0;
}

int d2r_GetMonitorInfoA(d2r_memory *mem, uint32_t monitor, uint32_t info) {
    if (!mem || !info || monitor != D2R_HMONITOR_FAKE ||
        !d2r_mem_host_ptr(mem, info, 40)) return 0;
    uint32_t cb = load_u32(mem, info);
    if ((cb != 40 && cb != 72) || !d2r_mem_host_ptr(mem, info, cb)) return 0;
    rect_store(mem, info + 4, 0, 0, g_mode_w, g_mode_h);
    rect_store(mem, info + 20, 0, 0, g_mode_w, g_mode_h);
    store_u32(mem, info + 36, 1 /* MONITORINFOF_PRIMARY */);
    if (cb == 72) guest_zero(mem, info + 40, 32); /* szDevice */
    return 1;
}

int d2r_SetForegroundWindow(uint32_t hwnd) {
    u32_lock();
    int ok = win_get(hwnd) != NULL;
    if (ok) g_active_hwnd = hwnd;
    u32_unlock();
    return ok;
}

uint32_t d2r_SetFocus(uint32_t hwnd) {
    if (d2r_user32_guest_stopped()) return 0;
    u32_lock();
    uint32_t prev = g_focus_hwnd;
    u32_window *w = win_get(hwnd);
    if (w || hwnd == 0) {
        if (prev == hwnd) { u32_unlock(); return prev; }
        if (prev && win_get(prev)) send_internal(win_get(prev), D2R_WM_KILLFOCUS, hwnd, 0);
        if (d2r_user32_guest_stopped()) { u32_unlock(); return 0; }
        g_focus_hwnd = hwnd;
        if (w) send_internal(w, D2R_WM_SETFOCUS, prev, 0);
    }
    u32_unlock();
    return prev;
}

uint32_t d2r_GetFocus(void) { return g_focus_hwnd; }
uint32_t d2r_GetActiveWindow(void) { return g_active_hwnd; }

/* ================================================================== */
/* USER32 — message queue entry points                                 */
/* ================================================================== */
static int32_t msg_to_guest(d2r_memory *mem, uint32_t msg_addr,
                            uint32_t hwnd, uint32_t min, uint32_t max,
                            int remove, int block) {
    if (!mem || !msg_addr || !d2r_mem_host_ptr(mem, msg_addr, 28))
        return block ? -1 : 0;
    u32_lock();
    if (hwnd != 0 && hwnd != UINT32_MAX && !win_get(hwnd)) {
        u32_unlock();
        return block ? -1 : 0;
    }
    d2r_user32_msg m;
    int got = msg_next(hwnd, min, max, remove, block, &m);
    if (!got) { u32_unlock(); return 0; }
    if (m.message != D2R_WM_QUIT) {
        if (remove) ingest(&m);
        if (is_key_msg(m.message)) {
            if (m.message == D2R_WM_KEYDOWN || m.message == D2R_WM_SYSKEYDOWN) {
                g_last_down = m;
                g_last_down_valid = 1;
                d2r_user32_msg next;
                /* A host WM_CHAR right behind this keydown means the host
                 * already supplies text: TranslateMessage must not add a
                 * second character. */
                g_last_down_char_pending =
                    !(posted_pop(0, 0, 0, 0, &next) &&
                      next.hwnd == m.hwnd &&
                      (next.message == D2R_WM_CHAR ||
                       next.message == D2R_WM_SYSCHAR));
            } else {
                g_last_down_valid = 0; /* keyup: nothing to translate */
            }
        } else if (m.message == D2R_WM_CHAR || m.message == D2R_WM_SYSCHAR) {
            g_last_down_char_pending = 0;
        }
    }
    store_msg(mem, msg_addr, &m);
    u32_unlock();
    return block && m.message == D2R_WM_QUIT ? 0 : 1;
}

int d2r_PeekMessageA(d2r_memory *mem, uint32_t msg, uint32_t hwnd,
                     uint32_t min, uint32_t max, uint32_t remove) {
    return msg_to_guest(mem, msg, hwnd, min, max,
                        (remove & D2R_PM_REMOVE) != 0, 0);
}

int d2r_GetMessageA(d2r_memory *mem, uint32_t msg, uint32_t hwnd,
                    uint32_t min, uint32_t max) {
    return msg_to_guest(mem, msg, hwnd, min, max, 1, 1);
}

int d2r_TranslateMessage(d2r_memory *mem, uint32_t msg) {
    if (!mem || !msg) return 0;
    u32_lock();
    int posted = 0;
    if (g_last_down_valid && g_last_down_char_pending) {
        uint32_t hwnd = load_u32(mem, msg + 0);
        uint32_t message = load_u32(mem, msg + 4);
        uint32_t wparam = load_u32(mem, msg + 8);
        uint32_t lparam = load_u32(mem, msg + 12);
        uint32_t time = load_u32(mem, msg + 16);
        if ((message == D2R_WM_KEYDOWN || message == D2R_WM_SYSKEYDOWN) &&
            hwnd == g_last_down.hwnd && wparam == g_last_down.wparam &&
            lparam == g_last_down.lparam && time == g_last_down.time) {
            int32_t ch = char_from_vk(wparam & 0xFFu);
            if (ch != 0) {
                d2r_user32_msg m;
                memset(&m, 0, sizeof(m));
                m.hwnd = hwnd;
                m.message = (message == D2R_WM_SYSKEYDOWN) ? D2R_WM_SYSCHAR
                                                           : D2R_WM_CHAR;
                m.wparam = (uint32_t)ch;
                m.lparam = lparam; /* same repeat/scan packing */
                m.time = tick32();
                m.pt_x = g_cursor_x;
                m.pt_y = g_cursor_y;
                posted = queue_push(&m);
            }
            g_last_down_char_pending = 0;
        }
    }
    u32_unlock();
    return posted;
}

static d2r_LRESULT dispatch_fields(uint32_t hwnd, uint32_t message,
                                   uint32_t wparam, uint32_t lparam) {
    if (d2r_user32_guest_stopped()) return 0;
    u32_lock();
    u32_window *w = win_get(hwnd);
    uint32_t wndproc = w ? w->wndproc : 0;
    u32_unlock();
    return wndproc ? guest_wndproc(wndproc, hwnd, message, wparam, lparam) : 0;
}

d2r_LRESULT d2r_DispatchMessageA(d2r_memory *mem, uint32_t msg) {
    if (d2r_user32_guest_stopped()) return 0;
    if (!mem || !msg || !d2r_mem_host_ptr(mem, msg, 28)) return 0;
    uint32_t hwnd = load_u32(mem, msg + 0);
    uint32_t message = load_u32(mem, msg + 4);
    uint32_t wparam = load_u32(mem, msg + 8);
    uint32_t lparam = load_u32(mem, msg + 12);
    if (message == D2R_WM_TIMER && lparam != 0) {
        guest_wndproc(lparam, hwnd, message, wparam, tick32());
        return 0;
    }
    return dispatch_fields(hwnd, message, wparam, lparam);
}

int d2r_PostMessageA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                     uint32_t lparam) {
    d2r_user32_msg m;
    memset(&m, 0, sizeof(m));
    m.hwnd = hwnd;
    m.message = msg;
    m.wparam = wparam;
    m.lparam = lparam;
    m.time = tick32();
    m.pt_x = g_cursor_x;
    m.pt_y = g_cursor_y;
    u32_lock();
    int ok = queue_push(&m);
    u32_unlock();
    return ok;
}

d2r_LRESULT d2r_SendMessageA(uint32_t hwnd, uint32_t msg, uint32_t wparam,
                             uint32_t lparam) {
    if (msg == D2R_WM_QUIT) return 0;
    return dispatch_fields(hwnd, msg, wparam, lparam);
}

void d2r_PostQuitMessage(int32_t exit_code) {
    u32_lock();
    g_quit_pending = 1;
    g_quit_code = exit_code;
    u32_unlock();
}

uint32_t d2r_SetTimer(uint32_t hwnd, uint32_t id, uint32_t elapse_ms,
                      uint32_t timerproc) {
    u32_lock();
    if (hwnd != 0 && !win_get(hwnd)) { u32_unlock(); return 0; }
    u32_timer *t = NULL;
    for (uint32_t i = 0; i < U32_MAX_TIMERS; i++) {
        if (g_timers[i].used && g_timers[i].hwnd == hwnd &&
            g_timers[i].id == id) {
            t = &g_timers[i];
            break;
        }
    }
    if (!t) {
        for (uint32_t i = 0; i < U32_MAX_TIMERS; i++) {
            if (!g_timers[i].used) { t = &g_timers[i]; break; }
        }
    }
    if (!t) { u32_unlock(); return 0; }
    if (elapse_ms < 10) elapse_ms = 10;
    if (elapse_ms > INT32_MAX) elapse_ms = INT32_MAX;
    if (hwnd == 0 && (!t->used || t->hwnd != 0 || t->id != id)) {
        /* Thread timers receive a unique nonzero ID. */
        id = 1;
        for (;;) {
            int used = 0;
            for (uint32_t i = 0; i < U32_MAX_TIMERS; i++)
                if (g_timers[i].used && g_timers[i].hwnd == 0 &&
                    g_timers[i].id == id) used = 1;
            if (!used) break;
            id++;
        }
    }
    t->used = 1;
    t->hwnd = hwnd;
    t->id = id;
    t->elapse = elapse_ms;
    t->next_tick = tick32() + elapse_ms;
    t->proc = timerproc;
    u32_unlock();
    return id ? id : 1;
}

int d2r_KillTimer(uint32_t hwnd, uint32_t id) {
    u32_lock();
    for (uint32_t i = 0; i < U32_MAX_TIMERS; i++) {
        if (g_timers[i].used && g_timers[i].hwnd == hwnd &&
            g_timers[i].id == id) {
            g_timers[i].used = 0;
            u32_unlock();
            return 1;
        }
    }
    u32_unlock();
    return 0;
}

/* ================================================================== */
/* USER32 — input / cursor                                             */
/* ================================================================== */
int d2r_GetCursorPos(d2r_memory *mem, uint32_t point) {
    if (!mem || !point || !d2r_mem_host_ptr(mem, point, 8)) return 0;
    u32_lock();
    int x = g_cursor_x, y = g_cursor_y;
    if (g_backend.get_cursor_pos) {
        int bx = 0, by = 0;
        if (g_backend.get_cursor_pos(g_backend.user, &bx, &by)) {
            x = bx; y = by;
        }
    }
    store_i32(mem, point + 0, x);
    store_i32(mem, point + 4, y);
    u32_unlock();
    return 1;
}

int d2r_SetCursorPos(int32_t x, int32_t y) {
    u32_lock();
    g_cursor_x = x;
    g_cursor_y = y;
    if (g_backend.set_cursor_pos) g_backend.set_cursor_pos(g_backend.user, x, y);
    u32_unlock();
    return 1;
}

int d2r_ShowCursor(int show) {
    u32_lock();
    g_cursor_count += show ? 1 : -1;
    backend_call_show_cursor(g_cursor_count >= 0 && !g_cursor_hidden_by_set);
    int c = g_cursor_count;
    u32_unlock();
    return c;
}

uint32_t d2r_SetCursor(uint32_t cursor) {
    u32_lock();
    uint32_t prev = g_cursor_handle;
    g_cursor_handle = cursor;
    g_cursor_hidden_by_set = (cursor == 0);
    backend_call_show_cursor(g_cursor_count >= 0 && !g_cursor_hidden_by_set);
    u32_unlock();
    return prev;
}

uint32_t d2r_LoadCursorA(d2r_memory *mem, uint32_t instance, uint32_t name) {
    (void)mem; (void)instance;
    /* Opaque cursor handle; numeric resource ids (IDC_*) pass through. */
    if (name == 0) return 0;
    if ((name & 0xFFFF0000u) == 0) return 0x00040000u | (name & 0xFFFFu);
    return 0x00040000u | (d2r_RegisterWindowMessageA(mem, name) & 0xFFFFu);
}

int d2r_ClipCursor(d2r_memory *mem, uint32_t rect) {
    if (!mem) return 0;
    u32_lock();
    if (rect != 0) {
        int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        rect_load(mem, rect, &x0, &y0, &x1, &y1);
        (void)x0; (void)y0; (void)x1; (void)y1;
    }
    u32_unlock();
    return 1; /* accepted; the backend may enforce it later */
}

static int32_t key_state_short(int32_t vk) {
    if (vk < 0 || vk > 255) return 0;
    uint32_t v = g_key_down[vk] ? 0x8000u : 0u;
    if (vk == (int32_t)D2R_VK_CAPITAL || vk == (int32_t)D2R_VK_NUMLOCK ||
        vk == (int32_t)D2R_VK_SCROLL)
        v |= g_key_toggle[vk] ? 0x0001u : 0u;
    return (int32_t)(int16_t)(uint16_t)v;
}

int32_t d2r_GetKeyState(int32_t vk) { return key_state_short(vk); }

/* Host state is independent of message dequeue. Headless fallback retains
 * the existing message-driven behavior. Low-bit pressed latch is unsupported. */
int32_t d2r_GetAsyncKeyState(int32_t vk) {
    if (vk < 0 || vk > 255) return 0;
    u32_lock();
    int32_t state = g_backend.async_key_state
        ? g_backend.async_key_state(g_backend.user, (uint32_t)vk)
        : (g_key_down[vk] ? (int32_t)(int16_t)0x8000 : 0);
    u32_unlock();
    return state;
}

static int point_map(d2r_memory *mem, uint32_t hwnd, uint32_t point,
                      int to_client) {
    int32_t px = load_i32(mem, point);
    int32_t py = load_i32(mem, point + 4);
    u32_window *w = win_get(hwnd);
    if (!w && hwnd != D2R_HWND_DESKTOP) return 0;
    int32_t ox = 0, oy = 0;
    if (w) {
        int32_t fx, fy;
        frame_for_style(w->style, w->exstyle, &fx, &fy);
        ox = w->x + fx;
        oy = w->y + fy;
        for (uint32_t depth = 0; w->parent && depth < U32_MAX_WINDOWS; depth++) {
            w = win_get(w->parent);
            if (!w) return 0;
            frame_for_style(w->style, w->exstyle, &fx, &fy);
            ox += w->x + fx;
            oy += w->y + fy;
        }
    }
    store_i32(mem, point + 0, to_client ? px - ox : px + ox);
    store_i32(mem, point + 4, to_client ? py - oy : py + oy);
    return 1;
}

int d2r_ScreenToClient(d2r_memory *mem, uint32_t hwnd, uint32_t point) {
    if (!mem || !point || !d2r_mem_host_ptr(mem, point, 8)) return 0;
    u32_lock();
    int ok = point_map(mem, hwnd, point, 1);
    u32_unlock();
    return ok;
}

int d2r_ClientToScreen(d2r_memory *mem, uint32_t hwnd, uint32_t point) {
    if (!mem || !point || !d2r_mem_host_ptr(mem, point, 8)) return 0;
    u32_lock();
    int ok = point_map(mem, hwnd, point, 0);
    u32_unlock();
    return ok;
}

/* ================================================================== */
/* USER32 — system / resources / strings                               */
/* ================================================================== */
int d2r_GetSystemMetrics(int index) {
    switch (index) {
    case D2R_SM_CXSCREEN:     return g_mode_w;
    case D2R_SM_CYSCREEN:     return g_mode_h;
    case D2R_SM_CXFULLSCREEN: return g_mode_w;
    case D2R_SM_CYFULLSCREEN: return g_mode_h - (U32_CAPTION + U32_FRAME_X);
    case D2R_SM_CXVSCROLL:
    case D2R_SM_CYHSCROLL:    return 17;
    case D2R_SM_CYCAPTION:    return U32_CAPTION;
    case D2R_SM_CXDLGFRAME:
    case D2R_SM_CYDLGFRAME:   return U32_FRAME_FIXED;
    case D2R_SM_CXICON:
    case D2R_SM_CYICON:
    case D2R_SM_CXCURSOR:
    case D2R_SM_CYCURSOR:     return 32;
    case D2R_SM_CXSMICON:
    case D2R_SM_CYSMICON:     return 16;
    case D2R_SM_CXEDGE:
    case D2R_SM_CYEDGE:       return U32_EDGE;
    case D2R_SM_CXFRAME:
    case D2R_SM_CYFRAME:      return U32_FRAME_X;
    case D2R_SM_MOUSEPRESENT: return 1;
    case D2R_SM_SWAPBUTTON:   return 0;
    default:                  return 0;
    }
}

void d2r_user32_set_mode(int32_t width, int32_t height) {
    if (width > 0 && height > 0) {
        u32_lock();
        g_mode_w = width;
        g_mode_h = height;
        u32_unlock();
    }
}

int d2r_MessageBoxA(d2r_memory *mem, uint32_t hwnd, uint32_t text,
                    uint32_t caption, uint32_t type) {
    (void)hwnd; (void)type;
    char t[512] = "", c[128] = "";
    if (mem) {
        if (text) guest_str(mem, text, t, sizeof(t));
        if (caption) guest_str(mem, caption, c, sizeof(c));
    }
    fprintf(stderr, "[d2r-user32] MessageBox (%s): %s\n",
            c[0] ? c : "Message", t);
    /* The box may wait for another thread (a host main loop), so it runs
     * without the shim lock, like wait_message. */
    u32_lock();
    int (*box)(void *, const char *, const char *, uint32_t) =
        g_backend.message_box;
    void *box_user = g_backend.user;
    u32_unlock();
    return box ? box(box_user, t, c, type) : D2R_IDOK;
}

int d2r_DrawTextA(d2r_memory *mem, uint32_t hdc, uint32_t text,
                   int32_t count, uint32_t rect, uint32_t flags) {
    (void)hdc; (void)flags;
    if (!mem || !text || !rect || count < -1 ||
        !d2r_mem_host_ptr(mem, rect, 16)) return 0;
    uint32_t n = count == -1 ? guest_strlen(mem, text) : (uint32_t)count;
    if (n == 0 || !d2r_mem_host_ptr(mem, text, n)) return 0;
    uint32_t lines = 1;
    for (uint32_t i = 0; i < n; i++)
        if (d2r_load8(mem, text + i, SHIM_PC) == '\n') lines++;
    return lines > INT32_MAX / 16u ? 0 : (int)(lines * 16u);
}

/* ---------------- wsprintfA / wvsprintfA (guest-stack varargs) ------ */
#define U32_FMT_MAX 1024

typedef struct {
    d2r_memory *mem;
    char   buf[U32_FMT_MAX];
    uint32_t len;
    uint32_t args; /* guest address of next variadic arg */
} fmt_state;

static uint32_t fmt_arg(fmt_state *f) {
    uint32_t v = d2r_load32(f->mem, f->args, SHIM_PC);
    f->args += 4;
    return v;
}

static void fmt_putc(fmt_state *f, char c) {
    if (f->len + 1 >= U32_FMT_MAX) return;
    f->buf[f->len++] = c;
}

static void fmt_puts(fmt_state *f, const char *s, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) fmt_putc(f, s[i]);
}

static void fmt_pad(fmt_state *f, char pad, int32_t count) {
    while (count-- > 0 && f->len + 1 < U32_FMT_MAX) fmt_putc(f, pad);
}

/* Unsigned to decimal/hex; returns chars in out. */
static uint32_t fmt_utoa(char *out, uint32_t v, uint32_t base, int upper) {
    char tmp[12];
    uint32_t n = 0;
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do {
        tmp[n++] = digits[v % base];
        v /= base;
    } while (v);
    for (uint32_t i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    return n;
}

static void fmt_signed(fmt_state *f, int32_t width, int32_t prec,
                       char padchar, int left, int plus, int blank) {
    char num[12];
    int32_t v = (int32_t)fmt_arg(f);
    uint32_t mag = (v < 0) ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    char sign = 0;
    if (v < 0) sign = '-';
    else if (plus) sign = '+';
    else if (blank) sign = ' ';
    uint32_t n = fmt_utoa(num, mag, 10, 0);
    if (prec > 0 && (int32_t)n < prec) {
        /* zero-extend to precision */
        char tmp[12];
        memcpy(tmp, num, n);
        uint32_t zeros = (uint32_t)prec - n;
        if (zeros + n <= sizeof(num)) {
            memmove(num + zeros, tmp, n);
            memset(num, '0', zeros);
            n += zeros;
        }
    }
    uint32_t total = n + (sign ? 1 : 0);
    int32_t pad = (int32_t)total > width ? 0 : width - (int32_t)total;
    if (!left && padchar == ' ') fmt_pad(f, ' ', pad);
    if (sign) fmt_putc(f, sign);
    if (!left && padchar == '0') fmt_pad(f, '0', pad);
    fmt_puts(f, num, n);
    if (left) fmt_pad(f, ' ', pad);
}

static void fmt_unsigned(fmt_state *f, uint32_t base, int upper, int32_t width,
                         int32_t prec, char padchar, int left, int alt) {
    char num[12];
    uint32_t v = fmt_arg(f);
    uint32_t n = fmt_utoa(num, v, base, upper);
    uint32_t prefix = (alt && base == 16 && v != 0) ? 2u : 0u;
    if (prec > 0 && (int32_t)n < prec) {
        uint32_t zeros = (uint32_t)prec - n;
        if (zeros + n + prefix <= sizeof(num)) {
            memmove(num + zeros, num, n);
            memset(num, '0', zeros);
            n += zeros;
        }
    }
    uint32_t total = n + prefix;
    int32_t pad = (int32_t)total > width ? 0 : width - (int32_t)total;
    if (!left && padchar == ' ') fmt_pad(f, ' ', pad);
    if (prefix) fmt_puts(f, upper ? "0X" : "0x", 2);
    if (!left && padchar == '0') fmt_pad(f, '0', pad);
    fmt_puts(f, num, n);
    if (left) fmt_pad(f, ' ', pad);
}

static int fmt_one(fmt_state *f, const char **pfmt) {
    const char *p = *pfmt;
    int left = 0, plus = 0, blank = 0, alt = 0, upper = 0;
    int32_t width = 0, prec = -1;
    char padchar = ' ';

    if (*p != '%') { fmt_putc(f, *p); *pfmt = p + 1; return 1; }
    p++; /* skip % */
    for (;; p++) {
        if (*p == '-') left = 1;
        else if (*p == '+') plus = 1;
        else if (*p == ' ') blank = 1;
        else if (*p == '#') alt = 1;
        else if (*p == '0') padchar = '0';
        else break;
    }
    if (*p == '*') { width = (int32_t)fmt_arg(f); p++; }
    else while (*p >= '0' && *p <= '9') {
        if (width < U32_FMT_MAX) width = width * 10 + (*p - '0');
        if (width > U32_FMT_MAX) width = U32_FMT_MAX;
        p++;
    }
    if (width < 0) { left = 1; width = width == INT32_MIN ? U32_FMT_MAX : -width; }
    if (width > U32_FMT_MAX) width = U32_FMT_MAX;
    if (left) padchar = ' ';
    if (*p == '.') {
        p++;
        prec = 0;
        if (*p == '*') { prec = (int32_t)fmt_arg(f); p++; }
        else while (*p >= '0' && *p <= '9') {
            if (prec < U32_FMT_MAX) prec = prec * 10 + (*p - '0');
            if (prec > U32_FMT_MAX) prec = U32_FMT_MAX;
            p++;
        }
    }
    while (*p == 'l' || *p == 'h' || *p == 'I') p++;

    switch (*p) {
    case 'd':
    case 'i': {
        fmt_signed(f, width, prec, padchar, left, plus, blank);
        break;
    }
    case 'u':
        fmt_unsigned(f, 10, 0, width, prec, padchar, left, 0);
        break;
    case 'x':
    case 'X':
        upper = (*p == 'X');
        fmt_unsigned(f, 16, upper, width, prec, padchar, left, alt);
        break;
    case 'c': {
        uint32_t v = fmt_arg(f) & 0xFFu;
        char ch = (char)v;
        int32_t pad = width > 1 ? width - 1 : 0;
        if (!left) fmt_pad(f, ' ', pad);
        fmt_putc(f, ch);
        if (left) fmt_pad(f, ' ', pad);
        break;
    }
    case 's': {
        uint32_t addr = fmt_arg(f);
        char tmp[U32_FMT_MAX];
        uint32_t n = (addr && f->mem) ? guest_str(f->mem, addr, tmp, sizeof(tmp)) : 0;
        if (prec >= 0 && (uint32_t)prec < n) n = (uint32_t)prec;
        int32_t pad = (int32_t)n > width ? 0 : width - (int32_t)n;
        if (!left) fmt_pad(f, ' ', pad);
        fmt_puts(f, tmp, n);
        if (left) fmt_pad(f, ' ', pad);
        break;
    }
    case 'p': {
        /* wsprintf %p: 8 hex digits, uppercase, zero-padded to width. */
        char num[9];
        uint32_t n = fmt_utoa(num, fmt_arg(f), 16, 1);
        int32_t target = width > 8 ? width : 8;
        int32_t pad = target - (int32_t)n;
        if (pad < 0) pad = 0;
        if (!left) fmt_pad(f, '0', pad);
        fmt_puts(f, num, n);
        if (left) fmt_pad(f, ' ', pad);
        break;
    }
    case '%':
        fmt_putc(f, '%');
        break;
    case '\0':
        *pfmt = p;
        return 1;
    default: /* unknown conversion: emit verbatim */
        fmt_putc(f, '%');
        fmt_putc(f, *p);
        break;
    }
    *pfmt = p + 1;
    return 1;
}

static int wsprintf_core(d2r_memory *mem, uint32_t out, uint32_t fmt,
                         uint32_t args) {
    if (!mem || out == 0 || fmt == 0) return 0;
    fmt_state f;
    memset(&f, 0, sizeof(f));
    f.mem = mem;
    f.args = args;
    char host_fmt[U32_FMT_MAX];
    uint32_t flen = guest_str(mem, fmt, host_fmt, sizeof(host_fmt));
    const char *p = host_fmt;
    const char *end = host_fmt + flen;
    u32_lock();
    while (p < end && f.len + 1 < U32_FMT_MAX) fmt_one(&f, &p);
    f.buf[f.len] = '\0';
    for (uint32_t i = 0; i <= f.len; i++)
        d2r_store8(mem, out + i, (uint8_t)f.buf[i], SHIM_PC);
    u32_unlock();
    return (int)f.len;
}

int d2r_wsprintfA(d2r_memory *mem, uint32_t out, uint32_t fmt, uint32_t args) {
    return wsprintf_core(mem, out, fmt, args);
}

int d2r_wvsprintfA(d2r_memory *mem, uint32_t out, uint32_t fmt, uint32_t args) {
    return wsprintf_core(mem, out, fmt, args);
}

/* ---------------- resources ---------------------------------------- */
int d2r_LoadStringA(d2r_memory *mem, uint32_t instance, uint32_t id,
                    uint32_t buffer, int32_t cap) {
    (void)mem; (void)instance; (void)id; (void)buffer; (void)cap;
    return 0; /* no resource parsing; strings come from the MPQ data */
}

static uint32_t resource_handle(d2r_memory *mem, uint32_t name) {
    if (name == 0) return 0;
    if ((name & 0xFFFF0000u) == 0) return 0x00040000u | (name & 0xFFFFu);
    return 0x00040000u | (d2r_RegisterWindowMessageA(mem, name) & 0xFFFFu);
}

uint32_t d2r_LoadIconA(d2r_memory *mem, uint32_t instance, uint32_t name) {
    (void)instance;
    return resource_handle(mem, name);
}

uint32_t d2r_LoadImageA(d2r_memory *mem, uint32_t instance, uint32_t name,
                        uint32_t type, int32_t cx, int32_t cy,
                        uint32_t flags) {
    (void)instance; (void)type; (void)cx; (void)cy; (void)flags;
    return resource_handle(mem, name);
}

uint32_t d2r_LoadAcceleratorsA(d2r_memory *mem, uint32_t instance,
                               uint32_t name) {
    (void)instance;
    return resource_handle(mem, name);
}

int d2r_TranslateAcceleratorA(uint32_t hwnd, uint32_t accel, uint32_t msg) {
    (void)hwnd; (void)accel; (void)msg;
    return 0; /* never translates */
}

uint32_t d2r_RegisterWindowMessageA(d2r_memory *mem, uint32_t name) {
    if (!mem || name == 0) return 0;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t c = d2r_load8(mem, name + i, SHIM_PC);
        if (c == 0) break;
        h = (h ^ c) * 16777619u;
    }
    return 0xC000u | (h & 0x3FFFu);
}

uint32_t d2r_CharNextA(d2r_memory *mem, uint32_t ptr) {
    if (!mem || ptr == 0) return 0;
    return d2r_load8(mem, ptr, SHIM_PC) ? ptr + 1 : ptr;
}

uint32_t d2r_CharLowerBuffA(d2r_memory *mem, uint32_t str, uint32_t len) {
    if (!mem || (!str && len)) return 0;
    u32_lock();
    for (uint32_t i = 0; i < len; i++) {
        uint8_t c = d2r_load8(mem, str + i, SHIM_PC);
        if (c >= 'A' && c <= 'Z') c = (uint8_t)(c + 32);
        d2r_store8(mem, str + i, c, SHIM_PC);
    }
    u32_unlock();
    return len;
}

uint32_t d2r_GetKeyboardLayout(uint32_t thread) {
    (void)thread;
    return 0x04090409u; /* en-US */
}

int d2r_ChangeDisplaySettingsA(d2r_memory *mem, uint32_t devmode,
                               uint32_t flags) {
    (void)mem; (void)devmode; (void)flags;
    return 0; /* DISP_CHANGE_SUCCESSFUL — the host owns real modes */
}

int d2r_SystemParametersInfoA(d2r_memory *mem, uint32_t action,
                              uint32_t param, uint32_t ini, uint32_t winini) {
    (void)param; (void)winini;
    if (!mem) return 0;
    if (action == 0x0030u /* SPI_GETWORKAREA */ && ini) {
        rect_store(mem, ini, 0, 0, g_mode_w, g_mode_h);
    }
    return 1; /* every other GET answers zeros; SETs are ignored */
}

int d2r_TrackMouseEvent(d2r_memory *mem, uint32_t event) {
    if (!mem || event == 0) return 0;
    return 1; /* accepted; WM_MOUSELEAVE is never generated */
}

int d2r_SetRect(d2r_memory *mem, uint32_t rect, int32_t l, int32_t t,
                int32_t r, int32_t b) {
    if (!mem || rect == 0) return 0;
    rect_store(mem, rect, l, t, r, b);
    return 1;
}

int d2r_CopyRect(d2r_memory *mem, uint32_t dst, uint32_t src) {
    if (!mem || dst == 0 || src == 0) return 0;
    d2r_copy(mem, dst, src, 16, SHIM_PC);
    return 1;
}

int d2r_PtInRect(d2r_memory *mem, uint32_t rect, int32_t x, int32_t y) {
    if (!mem || rect == 0) return 0;
    int32_t l, t, r, b;
    rect_load(mem, rect, &l, &t, &r, &b);
    return (x >= l && x < r && y >= t && y < b) ? 1 : 0;
}

int d2r_IntersectRect(d2r_memory *mem, uint32_t dst, uint32_t a, uint32_t b) {
    if (!mem || dst == 0 || a == 0 || b == 0) return 0;
    int32_t al, at, ar, ab, bl, bt, br, bb;
    rect_load(mem, a, &al, &at, &ar, &ab);
    rect_load(mem, b, &bl, &bt, &br, &bb);
    int32_t l = al > bl ? al : bl, t = at > bt ? at : bt;
    int32_t r = ar < br ? ar : br, bo = ab < bb ? ab : bb;
    if (rect_empty(l, t, r, bo)) {
        rect_store(mem, dst, 0, 0, 0, 0);
        return 0;
    }
    rect_store(mem, dst, l, t, r, bo);
    return 1;
}

/* ================================================================== */
/* Clipboard                                                           */
/* ================================================================== */
int d2r_OpenClipboard(uint32_t hwnd) {
    (void)hwnd;
    return 1;
}

int d2r_CloseClipboard(void) {
    return 1;
}

int d2r_EmptyClipboard(void) {
    u32_lock();
    free(g_clip_text);
    g_clip_text = NULL;
    g_clip_len = 0;
    backend_call_clipboard_set(NULL, 0);
    u32_unlock();
    return 1;
}

uint32_t d2r_SetClipboardData(d2r_memory *mem, uint32_t format,
                              uint32_t handle) {
    if (!mem || format != D2R_CF_TEXT || handle == 0) return 0;
    u32_lock();
    uint32_t n = guest_strlen(mem, handle);
    char *copy = (char *)malloc(n + 1);
    if (!copy) { u32_unlock(); return 0; }
    for (uint32_t i = 0; i < n; i++)
        copy[i] = (char)d2r_load8(mem, handle + i, SHIM_PC);
    copy[n] = '\0';
    free(g_clip_text);
    g_clip_text = copy;
    g_clip_len = n;
    backend_call_clipboard_set(copy, n);
    u32_unlock();
    return handle; /* GMEM_FIXED: the handle is the address */
}

uint32_t d2r_GetClipboardData(d2r_memory *mem, uint32_t format) {
    if (!mem || format != D2R_CF_TEXT) return 0;
    u32_lock();
    uint32_t n = backend_call_clipboard_get(NULL, 0);
    const char *src = NULL;
    if (n == 0 && g_clip_text) {
        src = g_clip_text;
        n = g_clip_len;
    }
    if (n == 0) { u32_unlock(); return 0; }
    uint32_t addr = scratch_alloc(mem, n + 1);
    if (addr == 0) { u32_unlock(); return 0; }
    if (src) {
        for (uint32_t i = 0; i < n; i++)
            d2r_store8(mem, addr + i, (uint8_t)src[i], SHIM_PC);
        d2r_store8(mem, addr + n, 0, SHIM_PC);
    } else {
        char *buf = (char *)malloc(n);
        if (!buf || backend_call_clipboard_get(buf, n) != n) {
            free(buf);
            u32_unlock();
            return 0;
        }
        for (uint32_t i = 0; i < n; i++)
            d2r_store8(mem, addr + i, (uint8_t)buf[i], SHIM_PC);
        d2r_store8(mem, addr + n, 0, SHIM_PC);
        free(buf);
    }
    u32_unlock();
    return addr;
}

int d2r_IsClipboardFormatAvailable(uint32_t format) {
    if (format != D2R_CF_TEXT) return 0;
    u32_lock();
    int ok = g_clip_text != NULL || backend_call_clipboard_get(NULL, 0) > 0;
    u32_unlock();
    return ok;
}

/* ================================================================== */
/* GDI32                                                               */
/* ================================================================== */
static u32_dc *dc_get(uint32_t hdc) {
    if (hdc < 0x00020004u || ((hdc - 0x00020000u) & 3u) != 0) return NULL;
    uint32_t idx = ((hdc - 0x00020000u) >> 2) - 1u;
    if (idx >= U32_MAX_DCS) return NULL;
    return g_dcs[idx].used ? &g_dcs[idx] : NULL;
}

static uint32_t dc_alloc(uint32_t owner, int memory) {
    for (uint32_t i = 0; i < U32_MAX_DCS; i++) {
        if (!g_dcs[i].used) {
            memset(&g_dcs[i], 0, sizeof(g_dcs[i]));
            g_dcs[i].used = 1;
            g_dcs[i].owner = owner;
            g_dcs[i].bk_mode = 2; /* OPAQUE, Win32 default */
            g_dcs[i].bk_color = 0x00FFFFFF; /* white */
            g_dcs[i].text_color = 0;        /* black */
            g_dcs[i].is_memory = memory;
            g_dcs[i].font = 0x8000000Du; /* SYSTEM_FONT */
            g_dcs[i].palette = 0x8000000Fu; /* DEFAULT_PALETTE */
            g_dcs[i].bitmap = 0x80000100u; /* default memory bitmap */
            return 0x00020000u + 4u * (i + 1u);
        }
    }
    return 0;
}

static u32_object *obj_get(uint32_t hobj) {
    if (hobj < 0x00030004u || ((hobj - 0x00030000u) & 3u) != 0) return NULL;
    uint32_t idx = ((hobj - 0x00030000u) >> 2) - 1u;
    if (idx >= U32_MAX_OBJECTS) return NULL;
    return g_objects[idx].used ? &g_objects[idx] : NULL;
}

static uint32_t obj_alloc(uint32_t type, int32_t a, int32_t b, uint32_t aux,
                          uint32_t size) {
    for (uint32_t i = 0; i < U32_MAX_OBJECTS; i++) {
        if (!g_objects[i].used) {
            memset(&g_objects[i], 0, sizeof(g_objects[i]));
            g_objects[i].used = 1;
            g_objects[i].type = type;
            g_objects[i].a = a;
            g_objects[i].b = b;
            g_objects[i].aux = aux;
            g_objects[i].size = size;
            return 0x00030000u + 4u * (i + 1u);
        }
    }
    return 0;
}

uint32_t d2r_GetDC(uint32_t hwnd) {
    u32_lock();
    uint32_t hdc = 0;
    if (hwnd == 0 || win_get(hwnd) || hwnd == D2R_HWND_DESKTOP)
        hdc = dc_alloc(hwnd, 0);
    u32_unlock();
    return hdc;
}

int d2r_ReleaseDC(uint32_t hwnd, uint32_t hdc) {
    (void)hwnd;
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    if (!dc || dc->is_memory || dc->owner != hwnd) { u32_unlock(); return 0; }
    memset(dc, 0, sizeof(*dc));
    u32_unlock();
    return 1;
}

uint32_t d2r_CreateDCA(d2r_memory *mem, uint32_t driver, uint32_t device,
                       uint32_t output, uint32_t init) {
    (void)mem; (void)driver; (void)device; (void)output; (void)init;
    u32_lock();
    uint32_t hdc = dc_alloc(0, 0);
    u32_unlock();
    return hdc;
}

uint32_t d2r_CreateCompatibleDC(uint32_t hdc) {
    u32_lock();
    uint32_t r = (hdc == 0 || dc_get(hdc)) ? dc_alloc(0, 1) : 0;
    u32_unlock();
    return r;
}

int d2r_DeleteDC(uint32_t hdc) {
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    if (!dc) { u32_unlock(); return 0; }
    memset(dc, 0, sizeof(*dc));
    u32_unlock();
    return 1;
}

uint32_t d2r_CreateCompatibleBitmap(uint32_t hdc, int32_t w, int32_t h) {
    u32_lock();
    uint32_t r = dc_get(hdc) && w > 0 && h > 0
                 ? obj_alloc(U32_OBJ_BITMAP, w, h, 0, 0) : 0;
    u32_unlock();
    return r;
}

uint32_t d2r_CreateBitmap(int32_t w, int32_t h, uint32_t planes,
                          uint32_t bits_per_pixel, uint32_t bits) {
    (void)planes; (void)bits_per_pixel; (void)bits;
    u32_lock();
    uint32_t r = (w > 0 && h > 0) ? obj_alloc(U32_OBJ_BITMAP, w, h, 0, 0) : 0;
    u32_unlock();
    return r;
}

uint32_t d2r_CreateDIBSection(d2r_memory *mem, uint32_t hdc, uint32_t bmi,
                              uint32_t usage, uint32_t bits_out,
                              uint32_t section, uint32_t offset) {
    (void)hdc;
    if (!mem || !bits_out || !d2r_mem_host_ptr(mem, bits_out, 4)) return 0;
    store_u32(mem, bits_out, 0);
    if (!bmi || !d2r_mem_host_ptr(mem, bmi, 40) ||
        load_u32(mem, bmi) != 40 || usage != 0 || section || offset ||
        d2r_load16(mem, bmi + 12, SHIM_PC) != 1) return 0;
    int32_t width = load_i32(mem, bmi + 4);
    int32_t height = load_i32(mem, bmi + 8);
    uint32_t bpp = d2r_load16(mem, bmi + 14, SHIM_PC);
    uint32_t compression = load_u32(mem, bmi + 16);
    if (compression != 0 /* BI_RGB */) return 0;
    if (bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return 0;
    if (width <= 0 || height == 0 || height == INT32_MIN) return 0;
    uint32_t w = (uint32_t)width;
    uint32_t h = (uint32_t)(height < 0 ? -(int64_t)height : height);
    uint64_t wide_stride = (((uint64_t)w * bpp + 31u) / 32u) * 4u;
    uint64_t wide_size = wide_stride * h;
    if (wide_size > U32_SCRATCH_LIMIT - U32_SCRATCH_BASE) return 0;
    uint32_t stride = (uint32_t)wide_stride, size = (uint32_t)wide_size;
    uint32_t colors = 0;
    if (bpp == 8) {
        colors = load_u32(mem, bmi + 32);
        if (!colors) colors = 256;
        if (colors > 256 || !d2r_mem_host_ptr(mem, bmi, 40 + colors * 4)) return 0;
    }
    u32_lock();
    uint32_t hobj = obj_alloc(U32_OBJ_DIB, (int32_t)w, (int32_t)h, 0, size);
    if (hobj == 0) { u32_unlock(); return 0; }
    u32_object *o = obj_get(hobj);
    o->bpp = bpp;
    o->stride = stride;
    o->bottom_up = height > 0;
    if (bpp == 8) {
        o->ctab = (uint8_t *)calloc(256, 4); /* RGBQUAD table, all black */
        if (!o->ctab) {
            memset(o, 0, sizeof(*o));
            u32_unlock();
            return 0;
        }
        for (uint32_t i = 0; i < colors * 4; i++)
            o->ctab[i] = d2r_load8(mem, bmi + 40 + i, SHIM_PC);
    }
    uint32_t bits = scratch_alloc(mem, size);
    if (bits == 0) {
        free(o->ctab);
        memset(o, 0, sizeof(*o));
        u32_unlock();
        return 0;
    }
    o->aux = bits;
    store_u32(mem, bits_out, bits);
    u32_unlock();
    return hobj;
}

uint32_t d2r_SetDIBColorTable(d2r_memory *mem, uint32_t hdc, uint32_t start,
                              uint32_t count, uint32_t entries) {
    if (!mem || !entries || !count || start >= 256) return 0;
    if (count > 256 - start) count = 256 - start;
    if (!d2r_mem_host_ptr(mem, entries, count * 4)) return 0;
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    u32_object *o = dc ? obj_get(dc->bitmap) : NULL;
    if (!o || !o->ctab) { u32_unlock(); return 0; }
    for (uint32_t i = 0; i < count * 4; i++)
        o->ctab[start * 4 + i] = d2r_load8(mem, entries + i, SHIM_PC);
    /* Retain pre-first-blit palette introspection (sequence zero is not
     * eligible for presentation), but never revive a deleted pending frame
     * or replace a published DIB through a palette-only call. */
    present_lock();
    if (g_present.dib == dc->bitmap ||
        (g_present.dib == 0 && g_present.present_seq == 0)) {
        memcpy(g_present_palette, o->ctab, sizeof(g_present_palette));
        g_present.dib = dc->bitmap;
        g_present.bits_addr = o->aux;
        g_present.width = o->a;
        g_present.height = o->b;
        g_present.stride = o->stride;
        g_present.top_down = !o->bottom_up;
        g_present.bpp = o->bpp;
        g_present.palette = g_present_palette;
        g_present.palette_version++;
        atomic_store_explicit(&g_present_pal_atomic, g_present.palette_version,
                              memory_order_release);
    }
    present_unlock();
    u32_unlock();
    return count;
}

const d2r_gdi_present_info *d2r_gdi_last_present(void) {
    return &g_present; /* unsynchronized: guest thread / quiesced only */
}

int d2r_gdi_present_snapshot(d2r_gdi_present_info *out,
                             uint8_t palette[D2R_GDI_PALETTE_BYTES]) {
    if (!out || !palette) return 0;
    present_lock();
    *out = g_present;
    memcpy(palette, g_present_palette, D2R_GDI_PALETTE_BYTES);
    present_unlock();
    out->palette = out->palette ? palette : NULL;
    return 1;
}

int d2r_gdi_present_changed(uint32_t last_seq, uint32_t last_pal_ver) {
    uint32_t seq = atomic_load_explicit(&g_present_seq_atomic, memory_order_acquire);
    if (!seq) return 0;
    uint32_t pal = atomic_load_explicit(&g_present_pal_atomic, memory_order_acquire);
    return seq != last_seq || pal != last_pal_ver;
}

uint32_t d2r_CreateFontA(d2r_memory *mem, int32_t height, int32_t width,
                         int32_t escapement, int32_t orientation,
                         int32_t weight, uint32_t italic, uint32_t underline,
                         uint32_t strikeout, uint32_t charset,
                         uint32_t out_precision, uint32_t clip_precision,
                         uint32_t quality, uint32_t pitch_family,
                         uint32_t face) {
    (void)mem; (void)escapement; (void)orientation; (void)weight;
    (void)italic; (void)underline; (void)strikeout; (void)charset;
    (void)out_precision; (void)clip_precision; (void)quality;
    (void)pitch_family; (void)face;
    u32_lock();
    uint32_t r = obj_alloc(U32_OBJ_FONT, height, width, 0, 0);
    u32_unlock();
    return r;
}

int d2r_DeleteObject(uint32_t obj) {
    if ((obj & 0x80000000u) != 0) return 0; /* stock objects never die */
    u32_lock();
    u32_object *o = obj_get(obj);
    if (!o) { u32_unlock(); return 0; }
    for (uint32_t i = 0; i < U32_MAX_DCS; i++) {
        if (!g_dcs[i].used) continue;
        if (g_dcs[i].font == obj || g_dcs[i].bitmap == obj ||
            g_dcs[i].palette == obj) {
            u32_unlock();
            return 0; /* selected into a DC, like Win32 */
        }
    }
    free(o->ctab);
    o->ctab = NULL;
    if (o->type == U32_OBJ_DIB && o->aux && o->size) {
        scratch_free(o->aux, o->size);
    }
    present_lock();
    if (g_present.dib == obj) g_present.dib = 0; /* bits are gone */
    present_unlock();
    memset(o, 0, sizeof(*o));
    u32_unlock();
    return 1;
}

uint32_t d2r_SelectObject(uint32_t hdc, uint32_t obj) {
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    u32_object *o = obj_get(obj);
    if (dc && (obj == 0x80000100u || obj == 0x8000000Au ||
               obj == 0x8000000Bu || obj == 0x8000000Cu ||
               obj == 0x8000000Du || obj == 0x8000000Eu ||
               obj == 0x80000010u || obj == 0x80000011u)) {
        uint32_t *slot = obj == 0x80000100u ? &dc->bitmap : &dc->font;
        if (slot == &dc->bitmap && !dc->is_memory) { u32_unlock(); return 0; }
        uint32_t prev = *slot;
        *slot = obj;
        u32_unlock();
        return prev;
    }
    if (!dc || !o) { u32_unlock(); return 0; }
    uint32_t *slot = NULL;
    if (o->type == U32_OBJ_FONT) {
        slot = &dc->font;
    } else if (o->type == U32_OBJ_BITMAP || o->type == U32_OBJ_DIB) {
        if (!dc->is_memory) { u32_unlock(); return 0; } /* bitmaps -> memDC */
        for (uint32_t i = 0; i < U32_MAX_DCS; i++)
            if (&g_dcs[i] != dc && g_dcs[i].used && g_dcs[i].bitmap == obj) {
                u32_unlock(); return 0;
            }
        slot = &dc->bitmap;
    } else if (o->type == U32_OBJ_PALETTE) {
        u32_unlock();
        return 0; /* use SelectPalette */
    }
    if (!slot) { u32_unlock(); return 0; }
    uint32_t prev = *slot;
    *slot = obj;
    u32_unlock();
    return prev;
}

uint32_t d2r_SelectPalette(uint32_t hdc, uint32_t palette, int force_bg) {
    (void)force_bg;
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    u32_object *o = obj_get(palette);
    if (!dc || (palette != 0x8000000Fu && (!o || o->type != U32_OBJ_PALETTE))) {
        u32_unlock(); return 0;
    }
    uint32_t prev = dc->palette;
    dc->palette = palette;
    u32_unlock();
    return prev;
}

uint32_t d2r_RealizePalette(uint32_t hdc) {
    (void)hdc;
    return 0; /* no system palette to map */
}

uint32_t d2r_CreatePalette(d2r_memory *mem, uint32_t log_palette) {
    if (!mem || log_palette == 0) return 0;
    if (!d2r_mem_host_ptr(mem, log_palette, 4) ||
        d2r_load16(mem, log_palette, SHIM_PC) != 0x0300) return 0;
    uint32_t count = d2r_load16(mem, log_palette + 2, SHIM_PC);
    if (!count || count > 256 || !d2r_mem_host_ptr(mem, log_palette, 4 + count * 4)) return 0;
    u32_lock();
    uint32_t r = obj_alloc(U32_OBJ_PALETTE, (int32_t)count, 0, count, 0);
    u32_object *o = obj_get(r);
    if (o) {
        o->ctab = malloc(count * 4);
        if (!o->ctab) { memset(o, 0, sizeof(*o)); r = 0; }
        else for (uint32_t i = 0; i < count * 4; i++)
            o->ctab[i] = d2r_load8(mem, log_palette + 4 + i, SHIM_PC);
    }
    u32_unlock();
    return r;
}

uint32_t d2r_SetPaletteEntries(d2r_memory *mem, uint32_t palette,
                               uint32_t start, uint32_t count,
                               uint32_t entries) {
    if (!mem || !entries || !count) return 0;
    u32_lock();
    u32_object *o = obj_get(palette);
    if (!o || o->type != U32_OBJ_PALETTE || start >= o->aux) {
        u32_unlock(); return 0;
    }
    if (count > o->aux - start) count = o->aux - start;
    if (!d2r_mem_host_ptr(mem, entries, count * 4)) { u32_unlock(); return 0; }
    for (uint32_t i = 0; i < count * 4; i++)
        o->ctab[start * 4 + i] = d2r_load8(mem, entries + i, SHIM_PC);
    u32_unlock();
    return count;
}

uint32_t d2r_SetTextColor(uint32_t hdc, uint32_t color) {
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    if (!dc) { u32_unlock(); return 0xFFFFFFFFu; }
    uint32_t prev = (uint32_t)dc->text_color;
    dc->text_color = (int32_t)color;
    u32_unlock();
    return prev;
}

uint32_t d2r_SetBkColor(uint32_t hdc, uint32_t color) {
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    if (!dc) { u32_unlock(); return 0xFFFFFFFFu; }
    uint32_t prev = (uint32_t)dc->bk_color;
    dc->bk_color = (int32_t)color;
    u32_unlock();
    return prev;
}

int d2r_SetBkMode(uint32_t hdc, int mode) {
    u32_lock();
    u32_dc *dc = dc_get(hdc);
    if (!dc) { u32_unlock(); return 0; }
    int32_t prev = dc->bk_mode;
    dc->bk_mode = mode;
    u32_unlock();
    return (int)prev;
}

uint32_t d2r_GetPixel(uint32_t hdc, int32_t x, int32_t y) {
    (void)hdc; (void)x; (void)y;
    return 0; /* black */
}

int d2r_GetCharWidthA(d2r_memory *mem, uint32_t hdc, uint32_t first,
                      uint32_t last, uint32_t buffer) {
    if (!mem || buffer == 0 || first > last || last - first > 4095) return 0;
    u32_lock();
    uint32_t count = last - first + 1;
    if (!dc_get(hdc) || !d2r_mem_host_ptr(mem, buffer, count * 4)) {
        u32_unlock(); return 0;
    }
    for (uint32_t i = 0; i < count; i++)
        d2r_store32(mem, buffer + 4u * i, 8, SHIM_PC);
    u32_unlock();
    return 1;
}

static int g_stretchblt_warned;

/* Nearest-neighbour blit from the src DIB into a 32bpp dst DIB. 8-bit
 * sources go through the preserved RGBQUAD color table (the present
 * palette); 32-bit sources copy through. */
static void blit_into_dib(d2r_memory *mem, u32_object *dst, u32_object *src,
                          int32_t dx, int32_t dy, int32_t dw, int32_t dh,
                          int32_t sx, int32_t sy, int32_t sw, int32_t sh) {
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
    int64_t row_start = dy < 0 ? -(int64_t)dy : 0;
    int64_t col_start = dx < 0 ? -(int64_t)dx : 0;
    int64_t row_end = (int64_t)dst->b - dy;
    int64_t col_end = (int64_t)dst->a - dx;
    if (row_end > dh) row_end = dh;
    if (col_end > dw) col_end = dw;
    for (int64_t row = row_start; row < row_end; row++) {
        int64_t srow = sy + row * sh / dh;
        if (srow < 0 || srow >= src->b) continue;
        uint32_t sr = (uint32_t)(src->bottom_up ? src->b - 1 - srow : srow);
        uint32_t dr = (uint32_t)(dst->bottom_up ? dst->b - 1 - (dy + row) : dy + row);
        uint32_t soff = sr * src->stride, doff = dr * dst->stride;
        for (int64_t col = col_start; col < col_end; col++) {
            int64_t scol = sx + col * sw / dw;
            if (scol < 0 || scol >= src->a) continue;
            uint32_t pixel;
            if (src->bpp == 8) {
                uint8_t idx = d2r_load8(mem, src->aux + soff + (uint32_t)scol,
                                        SHIM_PC);
                /* RGBQUAD bytes B,G,R,rsv == little-endian 0x00RRGGBB. */
                const uint8_t *rgb = src->ctab + (uint32_t)idx * 4;
                pixel = rgb[0] | ((uint32_t)rgb[1] << 8) | ((uint32_t)rgb[2] << 16);
            } else {
                pixel = d2r_load32(mem, src->aux + soff + (uint32_t)scol * 4u,
                                   SHIM_PC) & 0x00FFFFFFu;
            }
            d2r_store32(mem, dst->aux + doff + (uint32_t)(dx + col) * 4u,
                        pixel, SHIM_PC);
        }
    }
}

int d2r_StretchBlt(uint32_t dst_dc, int32_t x, int32_t y, int32_t w,
                   int32_t h, uint32_t src_dc, int32_t sx, int32_t sy,
                   int32_t sw, int32_t sh, uint32_t rop) {
    if (rop != 0x00CC0020u || w <= 0 || h <= 0 || sw <= 0 || sh <= 0)
        return 0; /* Supported subset: positive-scale SRCCOPY. */
    u32_lock();
    u32_dc *sdc = dc_get(src_dc);
    u32_dc *ddc = dc_get(dst_dc);
    if (!sdc || !ddc) { u32_unlock(); return 0; }
    u32_object *src = (sdc && sdc->bitmap) ? obj_get(sdc->bitmap) : NULL;
    u32_object *dst = (ddc && ddc->bitmap) ? obj_get(ddc->bitmap) : NULL;
    d2r_memory *mem = g_arena; /* registered via d2r_user32_set_memory */

    /* Present bookkeeping: the game's GDI backend presents its 8-bit
     * video DIB by blitting it to a window DC (BOOT.md §3/B10); the video
     * backend polls the present info. Only that shape is a present: a
     * blit into a memory DC is an off-screen copy, and a non-8bpp source
     * has no colour table the host could apply. */
    if (src && src->type == U32_OBJ_DIB && src->bpp == 8 && src->ctab &&
        !ddc->is_memory && mem) {
        present_lock();
        memcpy(g_present_palette, src->ctab, sizeof(g_present_palette));
        g_present.dib = sdc->bitmap;
        g_present.bits_addr = src->aux;
        g_present.width = src->a;
        g_present.height = src->b;
        g_present.stride = src->stride;
        g_present.top_down = !src->bottom_up;
        g_present.bpp = src->bpp;
        g_present.palette = g_present_palette;
        g_present.present_seq++;
        g_present.present_count++;
        atomic_store_explicit(&g_present_seq_atomic, g_present.present_seq,
                              memory_order_release);
        present_unlock();
    }

    if (mem && dst && dst->type == U32_OBJ_DIB && dst->bpp == 32 && src &&
        src->type == U32_OBJ_DIB && (src->bpp == 8 || src->bpp == 32)) {
        blit_into_dib(mem, dst, src, x, y, w, h, sx, sy, sw, sh);
    } else if (mem && !g_stretchblt_warned) {
        g_stretchblt_warned = 1;
        fprintf(stderr,
                "d2r-user32: StretchBlt without a 32bpp dst DIB draws "
                "nothing (8bpp DIB -> window DC publishes present info)\n");
    }
    u32_unlock();
    return 1;
}

int d2r_GdiFlush(void) { return 1; }

uint32_t d2r_GdiSetBatchLimit(uint32_t limit) {
    u32_lock();
    uint32_t prev = g_gdi_batch_limit;
    g_gdi_batch_limit = limit ? limit : 1;
    u32_unlock();
    return prev;
}

uint32_t d2r_GetStockObject(int32_t index) {
    if (index < 0 || index > 31) return 0;
    return 0x80000000u | (uint32_t)index;
}

/* ================================================================== */
/* IMM32 — "no IME"                                                    */
/* ================================================================== */
uint32_t d2r_ImmGetContext(uint32_t hwnd) {
    (void)hwnd;
    return 0; /* no input context: guest IME paths disable themselves */
}

int d2r_ImmReleaseContext(uint32_t hwnd, uint32_t context) {
    (void)hwnd; (void)context;
    return 1;
}

int d2r_ImmGetOpenStatus(uint32_t context) {
    (void)context;
    return 0;
}

int d2r_ImmSetOpenStatus(uint32_t context, int open) {
    (void)context; (void)open;
    return 0;
}

int d2r_ImmGetConversionStatus(uint32_t context, uint32_t conversion,
                               uint32_t sentence) {
    (void)context; (void)conversion; (void)sentence;
    return 0;
}

int d2r_ImmSetConversionStatus(uint32_t context, uint32_t conversion,
                               uint32_t sentence) {
    (void)context; (void)conversion; (void)sentence;
    return 0;
}

int32_t d2r_ImmGetCompositionStringA(uint32_t context, uint32_t index,
                                     uint32_t buffer, int32_t len) {
    (void)context; (void)index; (void)buffer; (void)len;
    return -1; /* no composition data (Win32 error convention) */
}

uint32_t d2r_ImmIsIME(uint32_t keyboard_layout) {
    (void)keyboard_layout;
    return 0;
}

int d2r_ImmSimulateHotKey(uint32_t hwnd, uint32_t hotkey) {
    (void)hwnd; (void)hotkey;
    return 0;
}

uint32_t d2r_ImmGetCandidateListCountA(uint32_t context,
                                       uint32_t list_count) {
    (void)context; (void)list_count;
    return 0; /* 0 lists; *list_count untouched (no context) */
}

uint32_t d2r_ImmGetCandidateListA(uint32_t context, uint32_t index,
                                  uint32_t list, int32_t len) {
    (void)context; (void)index; (void)list; (void)len;
    return 0;
}

/* ================================================================== */
/* Setup / hygiene                                                     */
/* ================================================================== */
void d2r_user32_set_backend(const d2r_user32_backend *backend) {
    u32_lock();
    if (backend)
        g_backend = *backend;
    else
        g_backend = g_headless_backend;
    u32_unlock();
}

void d2r_user32_set_memory(d2r_memory *mem) {
    u32_lock();
    g_arena = mem;
    u32_unlock();
}

void d2r_user32_reset(void) {
    u32_lock();
    for (uint32_t i = 0; i < U32_MAX_OBJECTS; i++) {
        free(g_objects[i].ctab);
        g_objects[i].ctab = NULL;
    }
    memset(g_classes, 0, sizeof(g_classes));
    memset(g_windows, 0, sizeof(g_windows));
    memset(g_timers, 0, sizeof(g_timers));
    memset(g_dcs, 0, sizeof(g_dcs));
    memset(g_objects, 0, sizeof(g_objects));
    memset(g_queue, 0, sizeof(g_queue));
    g_q_head = 0;
    g_q_count = 0;
    g_main_hwnd = 0;
    g_focus_hwnd = 0;
    g_active_hwnd = 0;
    g_quit_pending = 0;
    g_quit_code = 0;
    g_cursor_count = 0;
    g_cursor_hidden_by_set = 0;
    g_cursor_handle = 0;
    g_cursor_x = 0;
    g_cursor_y = 0;
    g_mode_w = 640;
    g_mode_h = 480;
    g_gdi_batch_limit = 10u;
    memset(g_key_down, 0, sizeof(g_key_down));
    memset(g_key_toggle, 0, sizeof(g_key_toggle));
    g_last_down_valid = 0;
    g_last_down_char_pending = 0;
    free(g_clip_text);
    g_clip_text = NULL;
    g_clip_len = 0;
    g_backend = g_headless_backend;
    present_lock();
    memset(&g_present, 0, sizeof(g_present));
    memset(g_present_palette, 0, sizeof(g_present_palette));
    atomic_store_explicit(&g_present_seq_atomic, 0u, memory_order_release);
    atomic_store_explicit(&g_present_pal_atomic, 0u, memory_order_release);
    present_unlock();
    g_scratch_top = U32_SCRATCH_BASE;
    g_free_scratch_count = 0;
    memset(g_free_scratch, 0, sizeof(g_free_scratch));
    g_stretchblt_warned = 0;
    u32_unlock();
}
