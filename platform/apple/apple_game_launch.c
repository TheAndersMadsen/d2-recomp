/* Real translated-game boot runner for Apple / portable SDL3 hosts (Gap A1). */
#define D2R_NO_WIN32_ALIASES 1

#include "apple_game_launch.h"
#include "apple_network_policy.h"
#include "apple_retail_time.h"
#include "apple_user32_input.h"
#include "game_control.h"
#include "jpeg_writer.h"
#include "d2r/advapi_adapters.h"
#include "d2r/audio_deferred_adapters.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/dsound_adapters.h"
#include "d2r/gdi32_adapters.h"
#include "d2r/glide3x.h"
#include "d2r/ijl11_ordinals.h"
#include "d2r/import_gap_adapters.h"
#include "d2r/kernel32_boot_adapters.h"
#include "d2r/kernel32_diag_adapters.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_filetime_adapters.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/kernel32_process_adapters.h"
#include "d2r/kernel32_rsrc_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/kernel32_text_adapters.h"
#include "d2r/kernel32_w_adapters.h"
#include "d2r/misc_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/socket_stub_adapters.h"
#include "d2r/dynamic_module.h"
#include "d2r/translated_module.h"
#ifdef D2R_HAVE_TRUST_ENV
#include "d2r/trust_env_adapters.h"
#endif
#ifdef D2R_HAVE_BINK_PLAYER
#include "bink_player.h"
#endif
#include "d2r/user32_adapters.h"
#include "d2r/user32shim.h"
#include "d2r/video_driver.h"
#include "d2r/win32_114d_adapters.h"
#include "d2r/winshim.h"
#include "d2r/winsock_adapters.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;
#ifdef D2R_HAVE_CHECKREV_MODULE
extern const d2r_target g_d2r_checkrev_targets[];
extern const uint32_t g_d2r_checkrev_target_count;
extern const d2r_import_contract g_d2r_checkrev_import_contracts[];
extern const uint32_t g_d2r_checkrev_import_contract_count;
#endif
#ifdef D2R_HAVE_WARDEN_MAIEV_MODULE
extern const d2r_target g_d2r_warden_maiev_targets[];
extern const uint32_t g_d2r_warden_maiev_target_count;
#endif

enum {
    D2R_LAUNCH_JMP_EXIT = 1,
    D2R_LAUNCH_JMP_STOP = 2,
    D2R_LAUNCH_JMP_TRAP = 3
};

typedef struct d2r_launch_ctx {
    d2r_apple_session *session;
    d2r_video_backend *capture;
    d2r_video_upload_indexed8_fn capture_indexed8;
    d2r_memory *mem;
    d2r_apple_launch_config *cfg;
    d2r_user32_backend inner_u32;
    int has_inner_u32;

    /* GDI -> Mode A / Mode B capture state */
    uint32_t last_present_seq;
    uint32_t last_palette_ver;
    d2r_palette last_pal;
    int has_pal;
    uint32_t surf_w;
    uint32_t surf_h;
    int surf_handle;
    uint32_t *shadow32;
    size_t shadow32_cap;

    /* What is on screen, read after each presented frame (cfg->game_state). */
    d2r_game_snapshot snap;
    uint32_t snap_serial;

    /* Cooperative stop / exit unwind. Only `owner`, the thread that entered
     * the guest, may jump to `unwind`; a guest worker thread that leaves the
     * process or traps reports through the two atomics instead. */
    jmp_buf unwind;
    int unwind_armed;
    void *cleanup_base;             /* owner's pthread cleanup list at setjmp */
    pthread_t owner;
    uint64_t thread_group;
    uint32_t exit_code;
    atomic_int worker_ended;        /* 0, or the D2R_LAUNCH_JMP_* to take */
    atomic_uint worker_exit_code;
    atomic_int trap_recorded;
} d2r_launch_ctx;

static d2r_launch_ctx *g_launch_ctx;
static void launch_pump_gdi(d2r_launch_ctx *ctx);

static int launch_on_owner(const d2r_launch_ctx *ctx) {
    return ctx && pthread_equal(pthread_self(), ctx->owner);
}
/* The owner's pthread cleanup list. Darwin keeps it as records that live in
 * the stack frames which pushed them and runs what is left of it when the
 * thread ends; glibc only visits its records on cancellation or pthread_exit. */
static void *launch_cleanup_top(void) {
#if defined(__APPLE__)
    return pthread_self()->__cleanup_stack;
#else
    return NULL;
#endif
}
/* Leave the guest from the owner thread. The jump skips every frame between
 * here and the launch call, and each nested guest call in between pushed a
 * cleanup handler (dispatch.c: it restores the thread's current CPU and stack
 * pointer). On Darwin a skipped record is a call through dead stack memory
 * once this thread returns, which crashed the app right after the game's own
 * exit. So run and unlink them first, as pthread_exit would, while their
 * frames are still alive. */
static _Noreturn void launch_unwind(d2r_launch_ctx *ctx, int why) {
#if defined(__APPLE__)
    pthread_t self = pthread_self();
    while (self->__cleanup_stack && (void *)self->__cleanup_stack != ctx->cleanup_base) {
        struct __darwin_pthread_handler_rec *rec = self->__cleanup_stack;
        self->__cleanup_stack = rec->__next;
        rec->__routine(rec->__arg);
    }
#endif
    longjmp(ctx->unwind, why);
}
/* The launch thread's way out of the guest: a host stop, or a worker thread
 * that ended the process or trapped. Called where the game pumps messages. */
static void launch_leave_if_asked(d2r_launch_ctx *ctx) {
    if (!ctx || !ctx->unwind_armed || !launch_on_owner(ctx)) return;
    if (ctx->session && d2r_apple_session_stopping(ctx->session)) {
        ctx->exit_code = 0u;
        launch_unwind(ctx, D2R_LAUNCH_JMP_STOP);
    }
    int why = atomic_load(&ctx->worker_ended);
    if (why) {
        ctx->exit_code = why == D2R_LAUNCH_JMP_EXIT ? atomic_load(&ctx->worker_exit_code) : 0u;
        launch_unwind(ctx, why);
    }
}
/* A thread that cannot continue in guest code unwinds via ExitThread when it
 * is a tracked shim worker so the host can join it and reclaim the arena. */
static void launch_park_thread(void) {
    if (d2r_runtime_is_worker_thread()) d2r_ExitThread(0);
    for (;;) pause();
}

static uint32_t sh_PeekMessageA_launch(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    d2r_launch_ctx *ctx = g_launch_ctx;
    if (ctx) {
        launch_pump_gdi(ctx);
        launch_leave_if_asked(ctx);
        if (ctx->session && !d2r_apple_session_checkpoint(ctx->session))
            launch_leave_if_asked(ctx);
    }
    uint32_t rc = (uint32_t)d2r_PeekMessageA(d2r_dispatch_memory(),
                                             a[0], a[1], a[2], a[3], a[4]);
    launch_leave_if_asked(ctx);
    return rc;
}

/* The game paces itself by spinning on Sleep(0) until GetTickCount says the
 * next frame is due. On Windows that already holds a core at 100%; on a phone
 * it is heat and battery for no frames. A millisecond of real sleep leaves
 * the core idle between frames and keeps the pacing: the frame is 40 ms and
 * the limiter still decides by the clock. */
static uint32_t sh_Sleep_launch(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    d2r_launch_ctx *ctx = g_launch_ctx;
    uint32_t ms = a[0] ? a[0] : 1u;
    if (ctx && launch_on_owner(ctx)) {
        while (ms > 0) {
            if (ctx->session && !d2r_apple_session_checkpoint(ctx->session))
                launch_leave_if_asked(ctx);
            launch_leave_if_asked(ctx);
            uint32_t slice = ms > 20u ? 20u : ms;
            d2r_Sleep(slice);
            ms -= slice;
        }
        launch_leave_if_asked(ctx);
        return 0;
    }
    d2r_Sleep(ms);
    return 0;
}

static void launch_on_guest_exit(uint32_t code, void *user) {
    d2r_launch_ctx *ctx = user;
    if (!ctx) return;
    if (launch_on_owner(ctx)) {
        if (!ctx->unwind_armed) return;
        ctx->exit_code = code;
        launch_unwind(ctx, D2R_LAUNCH_JMP_EXIT);
    }
    /* ExitProcess on a worker thread: the launch thread leaves at its next
     * message pump; this thread must not run guest code again. */
    atomic_store(&ctx->worker_exit_code, code);
    atomic_store(&ctx->worker_ended, D2R_LAUNCH_JMP_EXIT);
    launch_park_thread();
}

/* The guest cannot continue: an instruction the lifter does not model, or an
 * access outside its mapped memory. The first report is kept for the host. */
static void launch_trapped(d2r_launch_ctx *ctx, const char *text) {
    if (!ctx) return;
    if (ctx->cfg && !atomic_exchange(&ctx->trap_recorded, 1)) {
        snprintf(ctx->cfg->trap_msg, sizeof ctx->cfg->trap_msg, "%s", text);
        ctx->cfg->trapped = 1;
    }
    if (launch_on_owner(ctx)) {
        if (ctx->unwind_armed) launch_unwind(ctx, D2R_LAUNCH_JMP_TRAP);
        return;
    }
    atomic_store(&ctx->worker_ended, D2R_LAUNCH_JMP_TRAP);
    launch_park_thread();
}
static void launch_on_cpu_trap(const char *what, uint32_t pc, void *user) {
    char text[200];
    snprintf(text, sizeof text, "CPU trap at 0x%08x: %s", pc, what ? what : "(unknown)");
    launch_trapped(user, text);
}
static void launch_on_mem_trap(const d2r_trap_info *info, void *user) {
    char text[200];
    snprintf(text, sizeof text, "memory fault at 0x%08x: %s 0x%08x", info->pc,
             info->what ? info->what : "(unknown)", info->addr);
    launch_trapped(user, text);
}

/* After the run: the launch context is gone, but retained worker threads can
 * still exit or trap. Neither has anyone left to report to. */
static void launch_late_exit(uint32_t code, void *user) {
    (void)code; (void)user;
    launch_park_thread();
}
static void launch_late_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    fprintf(stderr, "d2r-launch: worker thread trapped after the run at 0x%08x: %s\n",
            pc, what ? what : "(unknown)");
    launch_park_thread();
}
static void launch_late_mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    fprintf(stderr, "d2r-launch: worker thread faulted after the run at 0x%08x: %s 0x%08x\n",
            info->pc, info->what ? info->what : "(unknown)", info->addr);
    launch_park_thread();
}

static void launch_pump_gdi(d2r_launch_ctx *ctx) {
    if (!ctx || !ctx->capture || !ctx->mem) return;
    if (!d2r_gdi_present_changed(ctx->last_present_seq, ctx->last_palette_ver))
        return;
    d2r_gdi_present_info gdi;
    uint8_t quads[D2R_GDI_PALETTE_BYTES];
    if (!d2r_gdi_present_snapshot(&gdi, quads)) return;
    if (gdi.dib == 0 || gdi.bits_addr == 0 || gdi.present_seq == 0) return;
    if (gdi.width <= 0 || gdi.height <= 0 || gdi.bpp != 8u) return;
    if (gdi.present_seq == ctx->last_present_seq &&
        gdi.palette_version == ctx->last_palette_ver)
        return;

    uint32_t w = (uint32_t)gdi.width;
    uint32_t h = (uint32_t)gdi.height;
    uint32_t stride = gdi.stride >= w ? gdi.stride : w;
    size_t src_bytes = (size_t)stride * (size_t)h;
    if (src_bytes > UINT32_MAX) return;
    const uint8_t *src = (const uint8_t *)d2r_mem_host_ptr(ctx->mem, gdi.bits_addr,
                                                           (uint32_t)src_bytes);
    if (!src) return;

    if (ctx->surf_handle <= 0 || w != ctx->surf_w || h != ctx->surf_h) {
        int next = ctx->capture->create_surface(ctx->capture->ctx, w, h);
        if (next <= 0) return;
        if (ctx->surf_handle > 0 && ctx->capture->destroy_surface)
            ctx->capture->destroy_surface(ctx->capture->ctx, ctx->surf_handle);
        ctx->surf_handle = next;
        ctx->surf_w = w;
        ctx->surf_h = h;
    }

    if (!ctx->has_pal || gdi.palette_version != ctx->last_palette_ver) {
        for (uint32_t i = 0; i < 256u; ++i) {
            uint8_t b = quads[i * 4u + 0u];
            uint8_t g = quads[i * 4u + 1u];
            uint8_t r = quads[i * 4u + 2u];
            ctx->last_pal.c[i] = d2r_rgba_pack(r, g, b, 255u);
        }
        ctx->has_pal = 1;
        ctx->capture->set_palette(ctx->capture->ctx, &ctx->last_pal);
    }

    d2r_rect full = {0u, 0u, w, h};
    if (ctx->capture_indexed8) {
        ctx->capture_indexed8(ctx->capture->ctx, ctx->surf_handle, src,
                              stride, &full, !gdi.top_down);
    } else {
        size_t need = (size_t)w * (size_t)h;
        if (need > ctx->shadow32_cap) {
            uint32_t *buf = (uint32_t *)realloc(ctx->shadow32, need * sizeof(uint32_t));
            if (!buf) return;
            ctx->shadow32 = buf;
            ctx->shadow32_cap = need;
        }
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t src_y = gdi.top_down ? y : (h - 1u - y);
            const uint8_t *row = src + (size_t)src_y * (size_t)stride;
            uint32_t *dst = ctx->shadow32 + (size_t)y * (size_t)w;
            for (uint32_t x = 0; x < w; ++x)
                dst[x] = ctx->last_pal.c[row[x]];
        }
        ctx->capture->upload_indices(ctx->capture->ctx, ctx->surf_handle,
                                     ctx->shadow32, w, &full);
    }
    ctx->capture->present(ctx->capture->ctx, ctx->surf_handle);

    ctx->last_present_seq = gdi.present_seq;
    ctx->last_palette_ver = gdi.palette_version;
    if (ctx->cfg) ctx->cfg->gdi_presents = gdi.present_count;

    /* The frame that just went out and the state it was drawn from belong
     * together: the game is between frames here, on its own thread. */
    if (ctx->cfg && ctx->cfg->game_state && launch_on_owner(ctx)) {
        (void)d2r_game_snapshot_read(d2r_game_read_memory, ctx->mem, &ctx->snap);
        ctx->snap.serial = ++ctx->snap_serial;
        ctx->cfg->game_state(ctx->cfg->game_state_user, &ctx->snap);
    }
}

static void launch_on_glide_frame(void *user, uint32_t w, uint32_t h) {
    (void)w;
    (void)h;
    d2r_launch_ctx *ctx = user;
    if (!ctx) return;
    if (ctx->cfg) ctx->cfg->glide_presents++;
    if (ctx->cfg && ctx->cfg->game_state && launch_on_owner(ctx)) {
        (void)d2r_game_snapshot_read(d2r_game_read_memory, ctx->mem, &ctx->snap);
        ctx->snap.serial = ++ctx->snap_serial;
        ctx->cfg->game_state(ctx->cfg->game_state_user, &ctx->snap);
    }
    launch_leave_if_asked(ctx);
    if (ctx->session && !d2r_apple_session_checkpoint(ctx->session))
        launch_leave_if_asked(ctx);
}

static int launch_check_stop_locked(d2r_launch_ctx *ctx, d2r_user32_msg *out, int remove) {
    (void)remove;
    if (!ctx || !ctx->session) return 0;
    if (!d2r_apple_session_stopping(ctx->session)) return 0;
    if (out) {
        memset(out, 0, sizeof *out);
        out->message = D2R_WM_QUIT;
        return 1;
    }
    return 0;
}

static int wrap_peek_message(void *user, d2r_user32_msg *out, int remove) {
    d2r_launch_ctx *ctx = user;
    /* peek_message runs WITH user32shim's lock held (user32shim.h): never call
     * d2r_apple_session_checkpoint() or launch_pump_gdi() here. Both run in
     * unlocked wrappers (sh_PeekMessageA_launch / wrap_wait_message). */
    if (launch_check_stop_locked(ctx, out, remove)) return 1;
    if (!ctx->has_inner_u32 || !ctx->inner_u32.peek_message) return 0;
    for (;;) {
        int got = ctx->inner_u32.peek_message(ctx->inner_u32.user, out, remove);
        if (got != 1 || !out || out->message != D2R_APPLE_WM_TARGET) return got;
        /* Not the game's: the touch layer's choice of target, queued between
         * the clicks it belongs to. Take it out and apply it here, in order
         * with them. */
        if (!remove) (void)ctx->inner_u32.peek_message(ctx->inner_u32.user, out, 1);
        d2r_game_target_apply(out->wparam, out->lparam);
    }
}

static int wrap_wait_message(void *user, uint32_t timeout_ms) {
    d2r_launch_ctx *ctx = user;
    launch_pump_gdi(ctx);
    /* wait_message runs UNLOCKED (user32shim.h); safe to unwind on stop. */
    launch_leave_if_asked(ctx);
    if (ctx->session && !d2r_apple_session_checkpoint(ctx->session)) {
        if (ctx->unwind_armed && launch_on_owner(ctx)) {
            ctx->exit_code = 0u;
            launch_unwind(ctx, D2R_LAUNCH_JMP_STOP);
        }
        return 1;
    }
    if (ctx->has_inner_u32 && ctx->inner_u32.wait_message) {
        uint32_t slice = timeout_ms > 16u ? 16u : timeout_ms;
        return ctx->inner_u32.wait_message(ctx->inner_u32.user, slice);
    }
    return 0;
}

static void wrap_set_title(void *user, const char *title) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.set_window_title)
        ctx->inner_u32.set_window_title(ctx->inner_u32.user, title);
}

static void wrap_set_size(void *user, int w, int h) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.set_window_size)
        ctx->inner_u32.set_window_size(ctx->inner_u32.user, w, h);
}

static void wrap_get_client_size(void *user, int *w, int *h) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.get_client_size)
        ctx->inner_u32.get_client_size(ctx->inner_u32.user, w, h);
}

static void wrap_show_cursor(void *user, int visible) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.show_cursor)
        ctx->inner_u32.show_cursor(ctx->inner_u32.user, visible);
}

static void wrap_set_cursor_pos(void *user, int x, int y) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.set_cursor_pos)
        ctx->inner_u32.set_cursor_pos(ctx->inner_u32.user, x, y);
}

static int wrap_get_cursor_pos(void *user, int *x, int *y) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.get_cursor_pos)
        return ctx->inner_u32.get_cursor_pos(ctx->inner_u32.user, x, y);
    return 0;
}

static int wrap_message_box(void *user, const char *text,
                            const char *caption, uint32_t flags) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.message_box)
        return ctx->inner_u32.message_box(ctx->inner_u32.user, text, caption, flags);
    return 1; /* IDOK */
}

static int32_t wrap_async_key_state(void *user, uint32_t vk) {
    d2r_launch_ctx *ctx = user;
    if (ctx->has_inner_u32 && ctx->inner_u32.async_key_state)
        return ctx->inner_u32.async_key_state(ctx->inner_u32.user, vk);
    return 0;
}

static int wrap_clipboard_set(void *user, const char *text, uint32_t len) {
    d2r_launch_ctx *ctx = user;
    if (ctx->cfg && ctx->cfg->clipboard_set)
        return ctx->cfg->clipboard_set(ctx->cfg->clipboard_user, text, len);
    return 0;
}

static uint32_t wrap_clipboard_get(void *user, char *out, uint32_t cap) {
    d2r_launch_ctx *ctx = user;
    if (ctx->cfg && ctx->cfg->clipboard_get)
        return ctx->cfg->clipboard_get(ctx->cfg->clipboard_user, out, cap);
    return 0u;
}

static int launch_ijl11_writer(void *user, const char *guest_path,
                               const uint8_t *pixels, uint32_t width,
                               uint32_t height, uint32_t stride_bytes,
                               int is_bgr, int bottom_up, int quality) {
    (void)user;
    if (!guest_path || !guest_path[0]) return -1;
    uint8_t *jpg = NULL;
    size_t jpg_len = 0u;
    if (d2r_jpeg_encode_rgb24(pixels, width, height, stride_bytes, is_bgr,
                              bottom_up, quality, &jpg, &jpg_len) != 0)
        return -1;
    int rc = -1;
    uint32_t h = d2r_CreateFileA(guest_path, D2R_GENERIC_WRITE, 0u,
                                 D2R_CREATE_ALWAYS, 0u);
    if (h != D2R_INVALID_HANDLE) {
        size_t off = 0u;
        int ok = 1;
        while (off < jpg_len) {
            size_t rem = jpg_len - off;
            uint32_t chunk = rem > 65536u ? 65536u : (uint32_t)rem;
            uint32_t wrote = 0u;
            if (!d2r_WriteFile(h, jpg + off, chunk, &wrote) || wrote != chunk) {
                ok = 0;
                break;
            }
            off += wrote;
        }
        (void)d2r_CloseHandle(h);
        if (ok) {
            rc = 0;
            fprintf(stderr, "d2r-launch: saved JPEG screenshot %s (%ux%u, %zu bytes)\n",
                    guest_path, width, height, jpg_len);
        }
    }
    free(jpg);
    return rc;
}

/* ---- the game's options ------------------------------------------------------
 * The game keeps them in the registry (resolution, gamma, contrast, ...). They
 * live in a small text file in the save directory, one value a line as
 *     ROOT\Key\...\Value=hex(TYPE):BYTES
 * (the form the headless driver's --reg takes), rewritten whenever the game
 * changes one. */
static char g_reg_file[1200];
/* cfg->save_set: the folder the game was told to keep this run's heroes in,
 * as the game names it; empty when the run is the player's own. */
static char g_save_folder[96];

static int reg_hex(int ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}
static int reg_same(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        int x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'A' && x <= 'Z') x += 'a' - 'A';
        if (y >= 'A' && y <= 'Z') y += 'a' - 'A';
        if (x != y) return 0;
        if (!x) break;
    }
    return 1;
}
/* Does `path` name the value `tail` (compared from the end, any case)? */
static int reg_ends_with(const char *path, const char *tail) {
    size_t n = strlen(path), m = strlen(tail);
    return n >= m && reg_same(path + n - m, tail, m);
}
/* Bring the stored values back. Returns 1 when the resolution is among them. */
static int launch_registry_load(int *has_perspective_out) {
    if (has_perspective_out) *has_perspective_out = 0;
    FILE *f = g_reg_file[0] ? fopen(g_reg_file, "r") : NULL;
    if (!f) return 0;
    int resolution = 0;
    char line[2400];
    while (fgets(line, sizeof line, f)) {
        char *mark = NULL;
        for (char *at = strstr(line, "=hex("); at; at = strstr(at + 1, "=hex(")) mark = at;
        if (!mark) continue;
        *mark = '\0';
        char *v = mark + 5;
        uint32_t type = 0, len = 0;
        if (*v < '0' || *v > '9') continue;
        while (*v >= '0' && *v <= '9' && type <= 11u) type = type * 10u + (uint32_t)(*v++ - '0');
        if (type > 11u || v[0] != ')' || v[1] != ':') continue;
        v += 2;
        uint8_t data[512];
        int bad = 0;
        for (; reg_hex(v[0]) >= 0 && reg_hex(v[1]) >= 0; v += 2) {
            if (len >= sizeof data) { bad = 1; break; }
            data[len++] = (uint8_t)(reg_hex(v[0]) << 4 | reg_hex(v[1]));
        }
        if (bad || (*v && *v != '\n' && *v != '\r')) continue;
        if (d2r_registry_import(line, type, data, len)) {
            if (reg_ends_with(line, "\\Diablo II\\Resolution"))
                resolution = 1;
            else if (has_perspective_out &&
                     reg_ends_with(line, "\\Diablo II\\Perspective"))
                *has_perspective_out = 1;
        }
    }
    fclose(f);
    return resolution;
}
/* The registry's persistence hook: called under the shim lock after a value
 * changed. The file is small; it is written whole and renamed into place. */
static void launch_registry_save(const char *path, uint32_t type, const uint8_t *data,
                                 uint32_t len, void *user) {
    (void)user;
    /* Given a folder that does not exist, the game goes back to its usual
     * one and writes that here. For a run that asked for heroes of its own
     * that folder is the player's: the run ends, before any hero is listed. */
    if (g_save_folder[0] && path && reg_ends_with(path, "\\Diablo II\\NewSavePath") &&
        !(data && len == strlen(g_save_folder) + 1u && reg_same((const char *)data, g_save_folder, len))) {
        fprintf(stderr, "d2r-launch: the game left the folder of this run's saved games (%s); stopping\n",
                g_save_folder);
        fflush(stderr);
        _exit(70);
    }
    if (!g_reg_file[0] || !path || !path[0] || type > 11u || len > 512u || (!data && len) ||
        strpbrk(path, "\r\n"))
        return;
    char tmp[sizeof g_reg_file + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", g_reg_file);
    FILE *out = fopen(tmp, "w");
    if (!out) return;
    FILE *in = fopen(g_reg_file, "r");
    size_t plen = strlen(path);
    char line[2400];
    while (in && fgets(line, sizeof line, in)) {
        size_t n = strlen(line);
        if (n > plen + 5 && reg_same(line, path, plen) && !strncmp(line + plen, "=hex(", 5))
            continue; /* the value being replaced */
        fputs(line, out);
        if (n && line[n - 1] != '\n') fputc('\n', out);
    }
    if (in) fclose(in);
    fprintf(out, "%s=hex(%u):", path, type);
    for (uint32_t i = 0; i < len; ++i) fprintf(out, "%02x", data[i]);
    fputc('\n', out);
    int ok = !ferror(out);
    ok = fclose(out) == 0 && ok;
    if (!ok || rename(tmp, g_reg_file) != 0) remove(tmp);
}

static uint8_t *read_whole_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 64 * 1024 * 1024) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (size_t)sz;
    return buf;
}

/* The traffic log the player asked for, or -1. The lane borrows the
 * descriptor: it stays open until after d2r_winsock_reset() has written its
 * summary line (winsock_adapters.h). */
static int g_net_log_fd = -1;

static int register_all_adapters(d2r_memory *mem, const d2r_apple_launch_config *cfg) {
    /* Whether the game may reach the Internet is decided here, once, before
     * any lane registers and while no guest thread runs. */
    d2r_apple_network_policy network = d2r_apple_network_policy_decide(cfg->battlenet);
    if (d2r_apple_network_policy_apply(&network) != 0) {
        fprintf(stderr, "d2r-launch: the network lane refused the Battle.net setting\n");
        return -1;
    }
    if (cfg->battlenet) {
        fprintf(stderr, "d2r-launch: Battle.net is enabled for this run: the game's own "
                        "code may connect to Blizzard's servers (real Winsock, egress 0.0.0.0/0)\n");
        /* The game reads its CD keys from files in the game folder. Without
         * them it cannot log on; say so before the player wonders. */
        int classic = 0, expansion = 0;
        (void)d2r_apple_battlenet_keys_present(cfg->game_root, &classic, &expansion);
        if (!classic || !expansion) {
            const char *missing = !classic && !expansion
                ? "no Diablo II or Lord of Destruction CD-key file"
                : !classic ? "no Diablo II CD-key file" : "no Lord of Destruction CD-key file";
            fprintf(stderr, "d2r-launch: %s in %s: install keys with "
                            "`python3 tools/bnet/cdkey.py install --game-dir \"%s\"` "
                            "(docs/platform/BATTLENET.md)\n",
                    missing, cfg->game_root, cfg->game_root);
        }
    }
    if (cfg->net_log_path && cfg->net_log_path[0]) {
        g_net_log_fd = open(cfg->net_log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (g_net_log_fd < 0) {
            fprintf(stderr, "d2r-launch: cannot write the network log %s (errno %d)\n",
                    cfg->net_log_path, errno);
            return -1;
        }
        d2r_winsock_set_traffic_log(g_net_log_fd);
    }
    if (d2r_register_kernel32_memory() < 0) return -1;
    if (d2r_register_kernel32_process() < 0) return -1;
    if (d2r_register_kernel32_files() < 0) return -1;
    if (d2r_register_kernel32_sync() < 0) return -1;
    if (d2r_register_kernel32_text() < 0) return -1;
    if (d2r_register_kernel32_rsrc() < 0) return -1;
    if (d2r_register_kernel32_diag() < 0) return -1;
    if (d2r_register_kernel32_filetime() < 0) return -1;
    if (d2r_register_kernel32_boot() < 0) return -1;
    if (d2r_register_kernel32_w() < 0) return -1;
    if (d2r_register_advapi() < 0) return -1;
    if (d2r_register_user32() < 0) return -1;
    if (d2r_register_gdi32() < 0) return -1;
    if (d2r_register_misc() < 0) return -1;
    if (cfg->use_glide &&
        d2r_misc_register_native_module("glide3x.dll", d2r_glide3x_proc_address) < 0)
        return -1;
    if (d2r_register_ijl11() < 0) return -1;
    d2r_ijl11_set_writer(launch_ijl11_writer, NULL);
    if (d2r_register_audio_stubs() < 0) return -1;
    if (d2r_register_audio_deferred() < 0) return -1;
    if (d2r_register_import_gap() < 0) return -1;
    if (d2r_register_socket_stubs() < 0) return -1;
    if (d2r_register_winsock() < 0) return -1;
    if (d2r_register_win32_114d(mem) < 0) return -1;
#ifdef D2R_HAVE_TRUST_ENV
    if (d2r_register_trust_env() < 0) return -1;
    d2r_trust_env_set_module_path_fn(d2r_misc_module_path);
#endif
    if (cfg->enable_audio) {
        if (d2r_register_dsound_adapters() < 0) return -1;
    }
    return 0;
}

static void reset_all_adapters(int skip_sync_reset, int skip_registry_reset) {
    d2r_user32_set_backend(NULL);
#ifdef D2R_HAVE_TRUST_ENV
    d2r_trust_env_reset();
#endif
    d2r_win32_114d_reset();
    d2r_winsock_reset();
    if (g_net_log_fd >= 0) {
        d2r_winsock_set_traffic_log(-1);
        close(g_net_log_fd);
        g_net_log_fd = -1;
    }
    d2r_socket_stub_reset();
    d2r_kernel32_boot_reset();
    (void)d2r_audio_set_bink_playback(NULL);
    d2r_ijl11_set_writer(NULL, NULL);
    d2r_misc_reset();
    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    d2r_advapi_reset();
    d2r_kernel32_text_reset();
    if (!skip_sync_reset) d2r_kernel32_sync_reset();
    d2r_kernel32_files_reset();
    d2r_kernel32_process_reset();
    if (!skip_registry_reset) d2r_registry_reset();
    d2r_file_set_root(NULL);
}

static const d2r_target *merge_sorted_targets(const d2r_target *a, uint32_t na,
                                              const d2r_target *b, uint32_t nb,
                                              uint32_t *out_n,
                                              d2r_target **owned_buf) {
    if (!b || nb == 0u) {
        *out_n = na;
        return a;
    }
    d2r_target *buf = (d2r_target *)malloc(((size_t)na + (size_t)nb) * sizeof *buf);
    if (!buf) {
        *out_n = na;
        return a;
    }
    uint32_t i = 0u, j = 0u, k = 0u;
    while (i < na && j < nb) {
        if (a[i].addr <= b[j].addr) buf[k++] = a[i++];
        else buf[k++] = b[j++];
    }
    while (i < na) buf[k++] = a[i++];
    while (j < nb) buf[k++] = b[j++];
    free(*owned_buf);
    *owned_buf = buf;
    *out_n = k;
    return buf;
}

int d2r_apple_game_launch_run(d2r_apple_session *session,
                              d2r_u32_host *boot_host,
                              d2r_memory *arena,
                              d2r_apple_launch_config *cfg) {
    if (!session || !arena || !cfg || !cfg->game_root || !cfg->game_root[0])
        return 1;

    char exe_path[1024];
    int n = snprintf(exe_path, sizeof exe_path, "%s/Game.exe", cfg->game_root);
    if (n <= 0 || (size_t)n >= sizeof exe_path) return 2;

    size_t pe_len = 0;
    uint8_t *pe_bytes = read_whole_file(exe_path, &pe_len);
    if (!pe_bytes) {
        fprintf(stderr, "d2r-launch: failed to read %s\n", exe_path);
        return 3;
    }
    /* Battle.net is told Game.exe's date when the game logs on. The patcher
     * stamps that date on the file; a copy that lost it gets it back here,
     * and only when the bytes are the retail build (the stamp checks). */
    if (cfg->battlenet) {
        char note[640];
        d2r_retail_time_result stamped = d2r_apple_stamp_retail_game_exe(exe_path, note, sizeof note);
        if (stamped != D2R_RETAIL_TIME_ALREADY && stamped != D2R_RETAIL_TIME_BAD_ARGS)
            fprintf(stderr, "d2r-launch: %s\n", note);
    }

    d2r_pe_image *img = NULL;
    int load_rc = d2r_pe_load(arena, pe_bytes, (uint32_t)pe_len, 0, &img);
    free(pe_bytes);
    if (load_rc != 0 || !img) {
        fprintf(stderr, "d2r-launch: d2r_pe_load failed (%d)\n", load_rc);
        return 4;
    }

    d2r_target *merged_targets = NULL;
    const d2r_target *use_targets = g_d2r_targets;
    uint32_t use_target_count = g_d2r_target_count;
    if (cfg->enable_audio) {
        uint32_t ds_count = 0;
        const d2r_target *ds_targets = d2r_dsound_targets(&ds_count);
        use_targets = merge_sorted_targets(use_targets, use_target_count,
                                           ds_targets, ds_count,
                                           &use_target_count, &merged_targets);
    }
    if (cfg->use_glide) {
        uint32_t gl_count = 0;
        const d2r_target *gl_targets = d2r_glide3x_targets(&gl_count);
        use_targets = merge_sorted_targets(use_targets, use_target_count,
                                           gl_targets, gl_count,
                                           &use_target_count, &merged_targets);
    }

    const d2r_import_contract *use_contracts = g_d2r_import_contracts;
    uint32_t use_contract_count = g_d2r_import_contract_count;
#ifdef D2R_HAVE_CHECKREV_MODULE
    if (cfg->battlenet) {
        d2r_translated_module_def mod = {
            .name = "CheckRevision.dll",
            .sha256_hex = D2R_CHECKREV_SHA256_HEX,
            .targets = g_d2r_checkrev_targets,
            .target_count = g_d2r_checkrev_target_count,
            .contracts = g_d2r_checkrev_import_contracts,
            .contract_count = g_d2r_checkrev_import_contract_count
        };
        char tm_err[256] = {0};
        if (d2r_translated_module_bind(&mod, 1u, tm_err, sizeof tm_err) != 0) {
            fprintf(stderr, "d2r-launch: d2r_translated_module_bind failed: %s\n", tm_err);
            free(merged_targets);
            d2r_pe_destroy(img);
            return 5;
        }
        d2r_translated_module_tables tm_tables;
        if (d2r_translated_module_merge_tables(use_targets, use_target_count,
                                               use_contracts, use_contract_count,
                                               &tm_tables, tm_err, sizeof tm_err) != 0) {
            fprintf(stderr, "d2r-launch: d2r_translated_module_merge_tables failed: %s\n", tm_err);
            d2r_translated_module_unbind();
            free(merged_targets);
            d2r_pe_destroy(img);
            return 5;
        }
        use_targets = tm_tables.targets;
        use_target_count = tm_tables.target_count;
        use_contracts = tm_tables.contracts;
        use_contract_count = tm_tables.contract_count;
        fprintf(stderr, "d2r-launch: translated module bound: CheckRevision.dll "
                        "(sha256=%.16s..., targets=%u, contracts=%u)\n",
                D2R_CHECKREV_SHA256_HEX, g_d2r_checkrev_target_count,
                g_d2r_checkrev_import_contract_count);
    }
#else
    if (cfg->battlenet) {
        fprintf(stderr, "d2r-launch: warning: CheckRevision.dll module is not linked in this build; "
                        "Battle.net version checks require building with -DD2R_CHECKREV_LIB=... "
                        "-DD2R_CHECKREV_SHA256=... (docs/platform/BATTLENET.md)\n");
    }
#endif

    d2r_dispatch_init(arena, use_targets, use_target_count);
    if (d2r_dispatch_add_image(img) != 0) {
        fprintf(stderr, "d2r-launch: d2r_dispatch_add_image failed\n");
        d2r_dispatch_shutdown();
        d2r_dynamic_module_unbind();
        d2r_translated_module_unbind();
        free(merged_targets);
        d2r_pe_destroy(img);
        return 5;
    }
    d2r_dispatch_set_contracts(use_contracts, use_contract_count);
#ifdef D2R_HAVE_WARDEN_MAIEV_MODULE
    if (cfg->battlenet) {
        d2r_dynamic_module_def dm = {
            .name = "warden-maiev",
            .sha256_hex = D2R_WARDEN_MAIEV_SHA256_HEX,
            .canonical_base = D2R_WARDEN_MAIEV_BASE,
            .mapped_size = D2R_WARDEN_MAIEV_SIZE,
            .targets = g_d2r_warden_maiev_targets,
            .target_count = g_d2r_warden_maiev_target_count
        };
        char dm_err[256] = {0};
        if (d2r_dynamic_module_bind(&dm, 1u, dm_err, sizeof dm_err) != 0) {
            fprintf(stderr, "d2r-launch: d2r_dynamic_module_bind failed: %s\n", dm_err);
            d2r_dispatch_shutdown();
            d2r_translated_module_unbind();
            free(merged_targets);
            d2r_pe_destroy(img);
            return 5;
        }
        fprintf(stderr, "d2r-launch: dynamic translated module bound: warden-maiev "
                        "(sha256=%.16s..., targets=%u)\n",
                D2R_WARDEN_MAIEV_SHA256_HEX, g_d2r_warden_maiev_target_count);
    }
#endif

    const char *cmdline = cfg->cmdline ? cfg->cmdline
        : (cfg->use_glide
           ? (cfg->enable_audio ? "Game.exe -w -3dfx" : "Game.exe -w -3dfx -ns")
           : (cfg->enable_audio ? "Game.exe -w" : "Game.exe -w -ns"));
    d2r_shim_set_command_line(arena, cmdline);
    fprintf(stderr, "d2r-launch: cmdline=\"%s\" video=%s\n",
            cmdline, cfg->use_glide ? (cfg->glide_backend ? "glide-metal" : "glide-sw") : "gdi");
    d2r_shim_set_module_path("C:\\Game.exe");
    d2r_file_set_root(cfg->game_root);
    /* The game's temp folder is C:\Temp\ to it (GetTempPathA's fixed answer),
     * so it is the "Temp" folder of the game folder here. Windows always has
     * a temp directory and the game writes into it (Battle.net extracts its
     * version module there); make sure it exists, as the Windows install
     * does. */
    {
        char temp_dir[1100];
        int t = snprintf(temp_dir, sizeof temp_dir, "%s/Temp", cfg->game_root);
        if (t > 0 && (size_t)t < sizeof temp_dir &&
            mkdir(temp_dir, 0700) != 0 && errno != EEXIST)
            fprintf(stderr, "d2r-launch: cannot create the game's temp folder %s (errno %d); "
                            "the game will fail to write temp files\n", temp_dir, errno);
        /* Create parent folders returned by SHGetFolderPathA so non-recursive
         * CreateDirectoryA("...\\Blizzard Entertainment") calls (e.g. bncache.dat) succeed. */
        static const char *const k_profile_dirs[] = {
            "Users",
            "Users/Player",
            "Users/Player/Desktop",
            "Users/Player/My Documents",
            "Users/Player/Application Data",
            "Users/Player/Local Settings",
            "Users/Player/Local Settings/Application Data",
            "Users/Player/All Users",
            "Users/Player/All Users/Application Data",
        };
        for (size_t i = 0; i < sizeof k_profile_dirs / sizeof k_profile_dirs[0]; ++i) {
            char dir[1200];
            int d = snprintf(dir, sizeof dir, "%s/%s", cfg->game_root, k_profile_dirs[i]);
            if (d > 0 && (size_t)d < sizeof dir)
                (void)mkdir(dir, 0700);
        }
    }

    /* The player's own options first, then what this host decides. */
    g_reg_file[0] = '\0';
    if (cfg->save_root && cfg->save_root[0]) {
        int m = snprintf(g_reg_file, sizeof g_reg_file, "%s/d2r-registry.txt", cfg->save_root);
        if (m <= 0 || (size_t)m >= sizeof g_reg_file) g_reg_file[0] = '\0';
    }
    int has_perspective = 0;
    int has_resolution = launch_registry_load(&has_perspective);
    static const char k_install_path[] = "C:\\";
    (void)d2r_registry_import(
        "HKLM\\SOFTWARE\\Blizzard Entertainment\\Diablo II\\InstallPath",
        1u /* REG_SZ */, (const uint8_t *)k_install_path, (uint32_t)sizeof(k_install_path));
    (void)d2r_registry_import(
        "HKCU\\Software\\Blizzard Entertainment\\Diablo II\\InstallPath",
        1u /* REG_SZ */, (const uint8_t *)k_install_path, (uint32_t)sizeof(k_install_path));
    if (cfg->prefer_small_screen && !has_resolution) {
        static const uint8_t k_640x480[4] = {0, 0, 0, 0};
        (void)d2r_registry_import(
            "HKCU\\Software\\Blizzard Entertainment\\Diablo II\\Resolution",
            4u /* REG_DWORD */, k_640x480, (uint32_t)sizeof k_640x480);
    }
    if (cfg->use_glide && !has_perspective) {
        static const uint8_t k_one[4] = {1, 0, 0, 0};
        (void)d2r_registry_import(
            "HKCU\\Software\\Blizzard Entertainment\\Diablo II\\Perspective",
            4u /* REG_DWORD */, k_one, (uint32_t)sizeof k_one);
    }
    g_save_folder[0] = '\0';
    if (cfg->save_set && cfg->save_set[0]) {
        /* The game reads where its heroes are from NewSavePath, and keeps to
         * it only when that folder is there already. */
        char host[1400];
        int ok = 0, m = snprintf(g_save_folder, sizeof g_save_folder, "\\Diablo II\\Save-%s\\", cfg->save_set);
        if (m > 0 && (size_t)m < sizeof g_save_folder && !strpbrk(cfg->save_set, "/\\.")) {
            int n = snprintf(host, sizeof host, "%s/Diablo II", cfg->game_root);
            ok = n > 0 && (size_t)n < sizeof host && (mkdir(host, 0700) == 0 || errno == EEXIST);
            n = snprintf(host, sizeof host, "%s/Diablo II/Save-%s", cfg->game_root, cfg->save_set);
            struct stat made;
            ok = ok && n > 0 && (size_t)n < sizeof host && (mkdir(host, 0700) == 0 || errno == EEXIST) &&
                 stat(host, &made) == 0 && S_ISDIR(made.st_mode);
        }
        if (!ok || !d2r_registry_import(
                "HKCU\\Software\\Blizzard Entertainment\\Diablo II\\NewSavePath",
                1u /* REG_SZ */, (const uint8_t *)g_save_folder, (uint32_t)m + 1u)) {
            fprintf(stderr, "d2r-launch: no folder for the saved games named %s\n", cfg->save_set);
            g_save_folder[0] = '\0';
            d2r_dispatch_shutdown();
            d2r_dynamic_module_unbind();
            d2r_translated_module_unbind();
            free(merged_targets);
            d2r_pe_destroy(img);
            return 6;
        }
        fprintf(stderr, "d2r-launch: heroes of this run in %s\n", host);
    }
    if (g_reg_file[0]) d2r_registry_set_persist(launch_registry_save, NULL, NULL);

    if (register_all_adapters(arena, cfg) != 0) {
        fprintf(stderr, "d2r-launch: adapter registration failed\n");
        reset_all_adapters(0, 0);
        d2r_dispatch_shutdown();
        d2r_dynamic_module_unbind();
        d2r_translated_module_unbind();
        free(merged_targets);
        d2r_pe_destroy(img);
        return 6;
    }
    (void)d2r_misc_add_image(img);
    if (d2r_register_shim("USER32.dll", "PeekMessageA", sh_PeekMessageA_launch,
                          5u, D2R_CONV_STDCALL) < 0 ||
        d2r_register_shim("KERNEL32.dll", "Sleep", sh_Sleep_launch,
                          1u, D2R_CONV_STDCALL) < 0) {
        fprintf(stderr, "d2r-launch: PeekMessageA/Sleep wrapper registration failed\n");
        reset_all_adapters(0, 0);
        d2r_dispatch_shutdown();
        d2r_dynamic_module_unbind();
        d2r_translated_module_unbind();
        free(merged_targets);
        d2r_pe_destroy(img);
        return 6;
    }

    (void)d2r_kernel32_files_set_current_directory("C:\\");

    /* Preflight IAT coverage */
    uint32_t total = d2r_pe_thunk_count(img);
    uint32_t bound = 0;
    for (uint32_t i = 0; i < total; ++i) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        char desc[200];
        d2r_dispatch_describe(t->thunk_addr, desc, sizeof desc);
        if (strstr(desc, "[shim]") != NULL) ++bound;
    }
    cfg->iat_total = total;
    cfg->iat_bound = bound;
    cfg->entry_va = d2r_pe_entry(img);
    fprintf(stderr, "d2r-launch: PREFLIGHT entry=0x%08x imports=%u bound=%u unbound=%u\n",
            cfg->entry_va, total, bound, total - bound);

    /* Static: a worker thread can still be inside one of the hooks above
     * when this function returns. */
    static d2r_launch_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.owner = pthread_self();
    ctx.surf_handle = 0;
    ctx.session = session;
    ctx.capture = d2r_apple_session_capture_backend(session);
    ctx.capture_indexed8 = d2r_apple_session_capture_indexed8(session);
    ctx.mem = arena;
    ctx.cfg = cfg;
    if (boot_host) {
        d2r_u32_host_backend(boot_host, &ctx.inner_u32);
        ctx.has_inner_u32 = 1;
    }

    d2r_user32_backend wrapped = {
        .user = &ctx,
        .peek_message = wrap_peek_message,
        .wait_message = wrap_wait_message,
        .set_window_title = wrap_set_title,
        .set_window_size = wrap_set_size,
        .get_client_size = wrap_get_client_size,
        .show_cursor = wrap_show_cursor,
        .set_cursor_pos = wrap_set_cursor_pos,
        .get_cursor_pos = wrap_get_cursor_pos,
        .message_box = wrap_message_box,
        .clipboard_set = (cfg->clipboard_set && cfg->clipboard_get) ? wrap_clipboard_set : NULL,
        .clipboard_get = (cfg->clipboard_set && cfg->clipboard_get) ? wrap_clipboard_get : NULL,
        .async_key_state = wrap_async_key_state
    };
    d2r_user32_set_backend(&wrapped);

    d2r_cpu cpu;
    if (d2r_thread_setup_main(&cpu, arena) != 0) {
        fprintf(stderr, "d2r-launch: d2r_thread_setup_main failed\n");
        reset_all_adapters(0, 0);
        d2r_dispatch_shutdown();
        d2r_dynamic_module_unbind();
        d2r_translated_module_unbind();
        free(merged_targets);
        d2r_pe_destroy(img);
        return 7;
    }

    /* Answer the game's "what is under the cursor" by unit id when the touch
     * layer asks (a build without the hook point leaves the cursor in charge).
     * For seeing what that buys, D2R_TARGET_HOOK=off leaves it out, and
     * D2R_TARGET_HOOK=walk-only keeps it for walking (a walking click then
     * still opens nothing it passes) but leaves every press on a unit to the
     * cursor: loot under somebody's feet is then not to be had. */
    const char *hook = getenv("D2R_TARGET_HOOK");
    if (!hook || strcmp(hook, "off")) (void)d2r_game_target_install();
    d2r_game_target_named(!(hook && !strcmp(hook, "walk-only")));

    d2r_runtime_lifecycle_reset();
    (void)d2r_thread_group_begin(arena, &ctx.thread_group);

    g_launch_ctx = &ctx;
    d2r_kernel32_process_set_exit_hook(launch_on_guest_exit, &ctx);
    d2r_cpu_set_trap(launch_on_cpu_trap, &ctx);
    d2r_mem_set_trap(arena, launch_on_mem_trap, &ctx);

    if (cfg->use_glide) {
        d2r_glide3x_init(arena, cfg->glide_backend,
                         cfg->glide_backend ? NULL : ctx.capture);
        d2r_glide3x_set_frame_callback(launch_on_glide_frame, &ctx);
    }

#ifdef D2R_HAVE_BINK_PLAYER
    d2r_bink_player * volatile bink_player = d2r_bink_player_create();
    if (bink_player) {
        d2r_bink_playback bink_cb;
        d2r_bink_player_get_callbacks(bink_player, &bink_cb);
        if (d2r_audio_set_bink_playback(&bink_cb) != 0) {
            fprintf(stderr, "d2r-launch: d2r_audio_set_bink_playback rejected\n");
            d2r_bink_player_destroy(bink_player);
            bink_player = NULL;
        }
    }
#endif

    int rc = 0;
    ctx.cleanup_base = launch_cleanup_top();
    volatile int jmp_rc = setjmp(ctx.unwind);
    if (jmp_rc == 0) {
        ctx.unwind_armed = 1;
        uint32_t eax = d2r_call_guest(&cpu, cfg->entry_va, NULL, 0u);
        ctx.unwind_armed = 0;
        cfg->guest_exit_code = eax;
        rc = 0;
    } else if (jmp_rc == D2R_LAUNCH_JMP_EXIT) {
        ctx.unwind_armed = 0;
        cfg->guest_exit_code = ctx.exit_code;
        rc = 0;
    } else if (jmp_rc == D2R_LAUNCH_JMP_STOP) {
        ctx.unwind_armed = 0;
        cfg->guest_exit_code = 0u;
        rc = 0;
    } else {
        ctx.unwind_armed = 0;
        fprintf(stderr, "d2r-launch: %s\n", cfg->trap_msg);
        rc = 8;
    }

    /* Publish any final GDI frame before teardown */
    launch_pump_gdi(&ctx);
    if (ctx.surf_handle > 0 && ctx.capture && ctx.capture->destroy_surface) {
        ctx.capture->destroy_surface(ctx.capture->ctx, ctx.surf_handle);
        ctx.surf_handle = 0;
    }

    /* Cooperative worker stop + join before releasing dispatch tables / arena.
     * Keep d2r_registry_reset() for app_main after d2r_dsound_shutdown() so
     * DirectSound VirtualFree releases succeed while g_vm is still intact. */
    d2r_file_flush_all();
    d2r_runtime_set_stopping(1);
    if (ctx.thread_group)
        (void)d2r_thread_group_close_admission(ctx.thread_group);
    d2r_iocp_reset();
    uint32_t rem_workers = d2r_runtime_join_workers(500) ? 0u
        : d2r_runtime_active_workers();
    int joined_all = (rem_workers == 0u) &&
        (!ctx.thread_group ||
         d2r_thread_group_join_barrier(ctx.thread_group) == D2R_THREAD_GROUP_COMPLETE);

    d2r_cpu_set_trap(launch_late_trap, NULL);
    d2r_mem_set_trap(arena, launch_late_mem_trap, NULL);
    d2r_kernel32_process_set_exit_hook(launch_late_exit, NULL);
    g_launch_ctx = NULL;
    d2r_user32_set_backend(NULL);
    d2r_game_target_set(D2R_GAME_TARGET_CURSOR, 0, 0);
    free(ctx.shadow32);
    ctx.shadow32 = NULL;
    cfg->stopped_by_host = jmp_rc == D2R_LAUNCH_JMP_STOP;
    if (joined_all) {
        if (ctx.thread_group) {
            (void)d2r_thread_group_end(ctx.thread_group);
            ctx.thread_group = 0;
        }
        d2r_guest_hook_reset();
        if (cfg->use_glide) d2r_glide3x_shutdown();
#ifdef D2R_HAVE_BINK_PLAYER
        (void)d2r_audio_set_bink_playback(NULL);
        if (bink_player) {
            d2r_bink_player_destroy(bink_player);
            bink_player = NULL;
        }
#endif
        reset_all_adapters(0, 1);
        d2r_dispatch_shutdown();
        d2r_dynamic_module_unbind();
        d2r_translated_module_unbind();
        free(merged_targets);
        d2r_pe_destroy(img);
        cfg->threads_retained = 0;
    } else {
        (void)img;
        (void)merged_targets;
        fprintf(stderr, "d2r-launch: retaining arena (%u worker threads still active)\n",
                rem_workers);
        cfg->threads_retained = 1;
    }
    fprintf(stderr, "d2r-launch: DONE rc=%d exit_code=%u gdi_presents=%u glide_presents=%u iat=%u/%u\n",
            rc, cfg->guest_exit_code, cfg->gdi_presents, cfg->glide_presents,
            cfg->iat_bound, cfg->iat_total);
    return rc;
}
