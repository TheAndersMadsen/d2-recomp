/* boot_probe.c — native startup probe for the lifted Game.exe.
 *
 * Loads the real PE with the production loader (d2r_pe_load), installs the
 * production dispatcher + import ABI contracts + winshim TEB, registers every
 * import adapter lane that tools/recomp/run_boot.py found and linked, and
 * calls one guest entry point (e.g. __security_init_cookie 0x68E662 or the
 * process entry 0x6854F2) on the main guest thread. It runs until the guest
 * returns, exits, traps, faults or times out, and prints line-oriented
 * diagnostics for run_boot.py to annotate with BOOT.md stages:
 *
 *   LANE <lane> <status> rc=<n> registered=<k>   adapter lanes (absent ones
 *                                                too — never stubbed here)
 *   REG <lane> <DLL>!<name|#ord> nargs=<n> conv=<stdcall|cdecl>
 *       [ level=<full|diag|stub>] [ reason="..."]
 *                                    level/reason when the lane stated them
 *                                    (d2r_register_shim_ex provenance;
 *                                    level full is the default and still
 *                                    printed)
 *   IMPORT <DLL>!<name|#ord> <shim|none> lane=<lane|->
 *   UNUSED <lane> <DLL>!<name|#ord>[ allowed]
 *                                    a registration no IAT import of the
 *                                    image references (HLE_AUDIT rule 2);
 *                                    "allowed" = waived by --allow-unused
 *                                    and never counted; any unallowed one
 *                                    FAILs with the count, exit 1, before
 *                                    PREFLIGHT (pre-guest setup failure)
 *   UNBOUND <DLL>!<name|#ord> class=<core|diag|->
 *                                    (--require-bound: an import the policy
 *                                    needs bound that resolved to no shim;
 *                                    FAILs with the count, exit 1, before
 *                                    PREFLIGHT — HLE_AUDIT P1#2)
 *   LEVEL-MISMATCH <DLL>!<name|#ord> level=<stub|full> class=<core|diag>
 *                                    (--required-imports loaded: a stub-
 *                                    level body on a core import, or a
 *                                    full body on a diag import — HLE_AUDIT
 *                                    P3#6; loud always, fatal under
 *                                    --require-levels)
 *   OVERRIDE <lane> replaces <lane> for DLL!name reason="..." <- "..."
 *                                    a lane replacing another's registration
 *                                    (last-wins); both sides' reasons are
 *                                    named ("-" when not stated);
 *                                    --fail-on-override makes any override
 *                                    a pre-guest setup failure instead
 *   RUN entry=<hex> nargs=<n>
 *   CALL <seq> <DLL>!<name> ret=<hex> args=<hex,...>[ strK="..."]
 *       (--trace only; strK = guest string argument K of an ANSI import)
 *   FRAME written|failed width=<n> height=<n> presents=<n> source=<s>
 *       | FRAME none  (--frame-fd only; at a timeout or process-exit
 *       report; source gdi-present or d2gfx-native)
 *   D2GFX table=<hex> modes_patched=<n>, D2GFX-STATS frames=<n> ...
 *       (--d2gfx native only)
 *   RET <seq> eax=<hex>                                   (--trace only;
 *       written when the shim returns; absent if it never does)
 *   BLOCKER kind=<cpu-trap|memory-trap|signal|timeout> ...
 *   LATE kind=<...> ...          a trap/signal after the first report
 *   LAST <seq> <DLL>!<name> ret=<hex> args=<...> ret_eax=<hex|pending>
 *   COUNT <DLL>!<name> <calls>
 *   WINSOCK mode=<offline|real> allow=<list> log=<fd|none> socket_stub_rc=<n>
 *       winsock_rc=<n> order=<ok|...>      (winsock lane linked; see below)
 *   STOP requested by=input              (live/scripted "stop" command)
 *   TEARDOWN quiesce=<ok|blocked> ...    guest threads parked at import
 *       boundaries, then "TEARDOWN winsock-reset ..." and "TEARDOWN iocp-reset"
 *   RESULT returned eax=<hex>
 *   EXIT process-exit in=<DLL>!<name>|- args=<hex,...>
 *   END
 *
 * Nothing here implements a Win32 API: an import without a registered shim
 * traps in the dispatcher and is reported as the blocker. Shim registrations
 * made by the adapter lanes are interposed (the lanes are compiled with
 * -Dd2r_register_shim=d2r_boot_traced_register_shim and the matching
 * d2r_register_shim_ex / ..._ordinal_ex renames) only to count calls and
 * keep a ring of the most recent imports; the registered body is called
 * unchanged with the same arity and convention, and the _ex provenance
 * (lane, reason) reaches the production registry unchanged. After the lane
 * loop the probe reconciles every registration against the image's IAT
 * thunks: a registration no import references is a load-time failure, the
 * same pre-guest class as the winsock ordering checks (HLE_AUDIT rule 2;
 * --allow-unused DLL![name|#ord]|DLL|lane=name waives a deliberate
 * speculative one — the runner passes the census lanes' waivers by
 * default).
 *
 * The FIRST report is authoritative. RESULT, EXIT and every BLOCKER claim
 * one atomic claim containing the exit code; only the winner prints its line. A later trap or signal
 * never prints a second BLOCKER: the timeout watchdog thread just returns, and any
 * other late trap or fault prints one LATE line, waits (bounded) for the
 * winner to finish its report, then exits with the winner's code, or with
 * its own code if the winner was a RESULT/EXIT (so a fault after RESULT can
 * never leave exit status 0).
 *
 * After RUN, all probe diagnostics go to fd 1 through write(): no stdio
 * lock is taken on the trap/signal paths, so a report cannot deadlock on a
 * stdout lock held by an interrupted thread. Formatting uses vsnprintf,
 * which is not on the POSIX async-signal-safe list; that part stays best
 * effort. The main thread has an alternate signal stack, so a host stack
 * overflow on it still produces a BLOCKER line; guest threads created
 * later do not inherit it.
 *
 * Real Winsock (docs/reversing/adapters/WINSOCK.md, docs/fleet/TCPIP_SESSION.md):
 * --winsock real|offline selects the backend before any lane registers
 * (default: D2R_WINSOCK_MODE, unset = offline); --winsock-allow overrides the
 * D2R_WINSOCK_ALLOW egress allowlist (default 127.0.0.0/8); --winsock-log-fd
 * receives the adapter's JSON-lines traffic log. With the winsock lane linked
 * a negative registrar result is a setup failure; real mode additionally
 * requires set_mode 0, socket_stub registered first, then winsock rc 30,
 * all before the first guest instruction.
 *
 * Teardown (timeout, stop, guest exit/return): new import calls park their
 * thread forever at the import boundary; once no thread runs guest code
 * outside an import or sits inside a WS2_32 import (bounded wait),
 * d2r_winsock_reset() runs with the arena alive, then d2r_iocp_reset();
 * otherwise the TEARDOWN line names the blocking thread and import.
 *
 * Exit codes: 0 guest returned, 1 setup failure, 2 usage/input error,
 * 3 trap, 4 timeout, 5 fatal signal, 6 stop with clean teardown, 7 stop
 * with teardown blocked (named on the TEARDOWN line); a guest process exit keeps the code
 * the adapter passed to exit() (the host keeps only its low 8 bits; the
 * EXIT line names the import call that was in flight on the exiting
 * thread, with its first argument dwords).
 */
#define _XOPEN_SOURCE 700       /* sigaltstack, SA_ONSTACK */

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/winshim.h"
#include "d2r/user32shim.h"
#include "d2r/d2gfx_driver.h"
#include "d2r/video_driver.h"
#include "d2r/winsock_adapters.h"
#include "game_control.h"

#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

/* Trace paths are created exclusively; every parent is opened without
 * following links. The runner normally supplies an already validated fd. */
static FILE *trace_open(const char *path, int supplied) {
    int fd = supplied >= 0 ? dup(supplied) : -1;
    if (path) {
        char *copy = strdup(path);
        if (!copy) return NULL;
        int dir = open(path[0] == '/' ? "/" : ".", O_RDONLY | O_DIRECTORY);
        char *save = NULL, *part = strtok_r(copy, "/", &save);
        while (dir >= 0 && part) {
            char *next = strtok_r(NULL, "/", &save);
            if (!strcmp(part, "..")) { close(dir); dir = -1; break; }
            if (next) {
                int child = openat(dir, part, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
                close(dir);
                dir = child;
            } else {
                fd = openat(dir, part, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
            }
            part = next;
        }
        if (dir >= 0) close(dir);
        free(copy);
    }
    struct stat st;
    if (fd < 0) return NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1 ||
        (fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDONLY) {
        close(fd);
        return NULL;
    }
    FILE *f = fdopen(fd, "w");
    if (!f) close(fd);
    return f;
}

/* ---- inputs supplied by the link ------------------------------------------ */

extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;

/* Generated by run_boot.py (boot_lanes.c): one row per expected adapter
 * lane. `reg` is NULL unless the lane's source was found and linked. */
typedef struct d2r_boot_lane {
    const char *name;
    const char *status;
    int (*reg)(d2r_memory *mem);
} d2r_boot_lane;
extern const d2r_boot_lane g_d2r_boot_lanes[];
extern const uint32_t g_d2r_boot_lane_count;

/* ---- interposed registrations --------------------------------------------- */

#define BOOT_SLOTS 1000u
#define BOOT_RING  64u

typedef struct boot_slot {
    char        dll[32];
    char        name[64];
    uint32_t    ordinal;     /* 0 for name registrations */
    uint32_t    nargs;
    d2r_conv    conv;
    const char *lane;
    const char *reason;      /* _ex provenance; NULL when not stated */
    uint8_t     level;       /* d2r_shim_level of the registration      */
    d2r_shim_fn fn;
    int         present;     /* GDI32!StretchBlt: a GDI present (capture) */
    int         pathlog;     /* 1 + index into g_path_apis, 0 if not logged */
    atomic_ulong calls;
} boot_slot;

typedef struct boot_call {
    uint64_t seq;
    uint32_t slot;
    uint32_t ret_addr;
    uint32_t nargs;
    uint32_t args[4];
    uint32_t eax;
    int      done;
} boot_call;

static boot_slot       g_slots[BOOT_SLOTS];
static uint32_t        g_slot_count;
static uint32_t        g_untraced;
static const char     *g_cur_lane = "-";
static atomic_ullong   g_seq;
static atomic_ullong g_seq;
static boot_call       g_ring[BOOT_RING];
static pthread_mutex_t g_ring_lock = PTHREAD_MUTEX_INITIALIZER;
static FILE           *g_trace;
static uint64_t        g_trace_max = 100000u;
static unsigned        g_timeout_s;
static uint32_t        g_noverrides;
static int             g_fail_on_override;

/* First-report state. Lock-free atomics are usable from signal handlers. */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "signal paths need lock-free int");
static atomic_int      g_report; /* 0: unclaimed; low byte: code + 1 */
#define REPORT_PUBLISHED 0x100
static atomic_int      g_done;        /* winner has written END */
static _Thread_local volatile sig_atomic_t t_reporting;  /* this thread won */
/* The traced import call in flight on this thread (NULL outside one). */
static _Thread_local const boot_call *t_inflight;

static void slot_label(const boot_slot *s, char *buf, size_t n) {
    if (s->ordinal)
        snprintf(buf, n, "%s!#%u", s->dll, s->ordinal);
    else
        snprintf(buf, n, "%s!%s", s->dll, s->name);
}

static void emit(const char *fmt, ...);
static void request_stop(void);

/* Optional winsock lane: weak, so probe builds without it still link. */
#pragma weak d2r_winsock_set_mode
#pragma weak d2r_winsock_set_allowlist
#pragma weak d2r_winsock_allowlist_text
#pragma weak d2r_winsock_set_traffic_log
#pragma weak d2r_winsock_reset
#pragma weak d2r_winsock_get_stats
#pragma weak d2r_winsock_table

/* ---- teardown gate: stop guest threads at import boundaries ---------------
 * traced_call publishes each thread's import depth/slot BEFORE testing
 * g_q_stop (seq_cst on both sides), so teardown either sees a thread inside
 * an import or that thread sees the stop and parks. A parked thread waits
 * forever at the import boundary holding no probe lock; the process exit
 * ends it. Threads register at their first traced import and deregister
 * through a TLS destructor. A guest callback running nested inside a host
 * import counts as inside that import: it cannot enter another import. */
#define Q_MAX 256u
typedef struct q_thread {
    int          used, parked;
    unsigned     id;
    atomic_uint  depth, slot;
} q_thread;
static q_thread        g_q[Q_MAX];
static unsigned        g_q_ids, g_q_overflow;
static pthread_mutex_t g_q_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_q_cond = PTHREAD_COND_INITIALIZER;  /* state changes */
static pthread_cond_t  g_q_park = PTHREAD_COND_INITIALIZER;  /* never signaled */
static atomic_int      g_q_stop;
static _Thread_local int t_q = -1;          /* index, -1 new, -2 untracked */
static _Thread_local int t_q_exempt;        /* the thread running teardown */
static pthread_key_t   g_q_key;
static pthread_once_t  g_q_once = PTHREAD_ONCE_INIT;

static void q_forget(void *p) {
    q_thread *t = p;
    pthread_mutex_lock(&g_q_lock);
    t->used = 0;
    pthread_cond_broadcast(&g_q_cond);
    pthread_mutex_unlock(&g_q_lock);
}
static void q_key_init(void) { (void)pthread_key_create(&g_q_key, q_forget); }

static q_thread *q_self(void) {
    if (t_q >= 0) return &g_q[t_q];
    if (t_q == -2) return NULL;
    pthread_once(&g_q_once, q_key_init);
    pthread_mutex_lock(&g_q_lock);
    for (uint32_t i = 0; i < Q_MAX && t_q < 0; i++)
        if (!g_q[i].used) {
            g_q[i].used = 1;
            g_q[i].parked = 0;
            g_q[i].id = ++g_q_ids;
            atomic_store(&g_q[i].depth, 0u);
            atomic_store(&g_q[i].slot, 0u);
            t_q = (int)i;
        }
    if (t_q < 0) { g_q_overflow++; t_q = -2; }
    pthread_mutex_unlock(&g_q_lock);
    if (t_q < 0) return NULL;
    (void)pthread_setspecific(g_q_key, &g_q[t_q]);
    return &g_q[t_q];
}

static _Noreturn void q_park(q_thread *t) {
    pthread_mutex_lock(&g_q_lock);
    t->parked = 1;
    pthread_cond_broadcast(&g_q_cond);
    for (;;) pthread_cond_wait(&g_q_park, &g_q_lock);
}

/* Returns the previous slot for q_leave (nested imports restore it). */
static uint32_t q_enter(uint32_t slot) {
    q_thread *t = t_q_exempt ? NULL : q_self();
    if (!t) return 0;
    uint32_t prev = atomic_exchange(&t->slot, slot);
    atomic_fetch_add(&t->depth, 1u);
    if (atomic_load(&g_q_stop)) q_park(t);
    return prev;
}

static void q_leave(uint32_t prev) {
    if (t_q_exempt || t_q < 0) return;
    q_thread *t = &g_q[t_q];
    atomic_store(&t->slot, prev);
    atomic_fetch_sub(&t->depth, 1u);
    if (atomic_load(&g_q_stop)) q_park(t);
}

static int q_slot_is_winsock(uint32_t slot) {
    return slot < BOOT_SLOTS && (!strcasecmp(g_slots[slot].dll, "WS2_32") ||
                                 !strcasecmp(g_slots[slot].dll, "WSOCK32"));
}

/* Under g_q_lock. 1 when quiescent; else names the first offender. */
static int q_quiescent(unsigned *threads, unsigned *parked, unsigned *inside,
                       char *why, size_t n) {
    int ok = 1;
    *threads = *parked = *inside = 0;
    for (uint32_t i = 0; i < Q_MAX; i++) {
        q_thread *t = &g_q[i];
        if (!t->used || (int)i == t_q) continue;
        ++*threads;
        if (t->parked) { ++*parked; continue; }
        uint32_t depth = atomic_load(&t->depth), slot = atomic_load(&t->slot);
        if (depth && !q_slot_is_winsock(slot)) { ++*inside; continue; }
        if (ok) {
            char lab[112] = "-";
            if (depth) slot_label(&g_slots[slot], lab, sizeof lab);
            snprintf(why, n, "thread=%u %s%s", t->id,
                     depth ? "inside=" : "running-guest-code", depth ? lab : "");
        }
        ok = 0;
    }
    return ok;
}

static int  g_ws_lane;          /* winsock registrar ran with a valid result */
static int  g_teardown_ok;

/* Park guest threads, then reset Winsock (arena alive), then IOCP. Bounded:
 * a thread that does not reach an import boundary within the bound is named
 * and the resets are skipped rather than raced (sockets close at exit). */
static void session_teardown(const char *reason) {
    static atomic_int once;
    if (atomic_exchange(&once, 1)) return;
    t_q_exempt = 1;
    atomic_store(&g_q_stop, 1);
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    unsigned threads = 0, parked = 0, inside = 0;
    char why[200] = "";
    int ok;
    pthread_mutex_lock(&g_q_lock);
    for (;;) {
        ok = q_quiescent(&threads, &parked, &inside, why, sizeof why);
        clock_gettime(CLOCK_MONOTONIC, &now);
        long ms = (long)(now.tv_sec - start.tv_sec) * 1000L +
                  (now.tv_nsec - start.tv_nsec) / 1000000L;
        if (ok || ms >= 5000) break;
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 20L * 1000L * 1000L;
        if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
        (void)pthread_cond_timedwait(&g_q_cond, &g_q_lock, &until);
    }
    pthread_mutex_unlock(&g_q_lock);
    long waited = (long)(now.tv_sec - start.tv_sec) * 1000L +
                  (now.tv_nsec - start.tv_nsec) / 1000000L;
    emit("TEARDOWN reason=%s quiesce=%s threads=%u parked=%u in_other_imports=%u "
         "untracked=%u waited_ms=%ld%s%s\n", reason, ok ? "ok" : "blocked", threads,
         parked, inside, g_q_overflow, waited, ok ? "" : " blocker=", ok ? "" : why);
    if (g_ws_lane && d2r_winsock_reset && d2r_winsock_get_stats) {
        d2r_winsock_stats b = d2r_winsock_get_stats();
        if (ok) {
            d2r_winsock_reset();
            d2r_winsock_stats a = d2r_winsock_get_stats();
            emit("TEARDOWN winsock-reset live_before=%u depth_before=%u live_after=%u "
                 "depth_after=%u blocked=%u log_events=%u log_errors=%u\n",
                 b.live_sockets, b.startup_depth, a.live_sockets, a.startup_depth,
                 a.blocked, a.log_events, a.log_errors);
            if (d2r_winsock_set_traffic_log) d2r_winsock_set_traffic_log(-1);
        } else {
            emit("TEARDOWN winsock-reset skipped live=%u depth=%u blocked=%u "
                 "(not quiescent; process exit closes descriptors)\n",
                 b.live_sockets, b.startup_depth, b.blocked);
        }
    }
    if (ok) {
        d2r_iocp_reset();
        emit("TEARDOWN iocp-reset done\n");
    }
    g_teardown_ok = ok;
}

/* ---- TEMPORARY probe-local workarounds (opt-in, --workaround NAME) ------
 * Each one patches a known import-adapter defect so the probe can measure
 * the NEXT blocker. They never run unless requested, are announced on a
 * WORKAROUND line, and count their applications in a WORKAROUND-STATS line
 * (docs/reversing/BOOT_PROGRESS.md lists the owning lane's fix request).
 *
 *   virtualalloc-null-commit: VirtualAlloc(NULL, n, MEM_COMMIT, p) reserves
 *     and commits on Windows; the winshim rejects it (ERROR_INVALID_
 *     PARAMETER). Forward it as MEM_COMMIT|MEM_RESERVE.
 *   createdirectory-already-exists: CreateDirectoryA on an existing
 *     directory fails with ERROR_ALREADY_EXISTS (183) on Windows; the
 *     winshim reports ERROR_FILE_EXISTS (80). Rewrite 80 -> 183. */
static int           g_wa_va_commit;
static atomic_ulong  g_wa_va_commit_hits;
static int           g_wa_mkdir;
static atomic_ulong  g_wa_mkdir_hits;

/* --trace: for ANSI imports (name ending in 'A'), show each dword argument
 * that points at a mapped, printable, NUL-terminated guest string. */
static int trace_str(d2r_memory *mem, uint32_t p, char *out, size_t cap) {
    size_t n = 0;
    if (p < 0x10000u) return 0;
    for (; n + 1 < cap; n++) {
        if (!d2r_mem_is_mapped(mem, p + (uint32_t)n, 1)) return 0;
        uint8_t ch = (uint8_t)d2r_load8(mem, p + (uint32_t)n, 0);
        if (!ch) break;
        if (ch < 0x20 || ch > 0x7E || ch == '"') return 0;
        out[n] = (char)ch;
    }
    out[n] = 0;
    return n >= 1;
}

/* ---- frame capture (--frame-fd, --shot-dir-fd) ------------------------------
 * GDI path: copy each completed present (8-bit indices, top-down, plus its
 * colour table) right after StretchBlt returns on the guest's own GDI
 * thread. The dumped frame is then the one the game showed, never a
 * half-redrawn DIB read at report time. */
static int             g_frame_fd = -1;
static int             g_shot_dir = -1;  /* --shot-dir-fd: scripted shots */
static int             g_capture;        /* frame or shot output requested */
static pthread_mutex_t g_cap_lock = PTHREAD_MUTEX_INITIALIZER;
static uint8_t        *g_cap_px;
static size_t          g_cap_cap;
static uint8_t         g_cap_pal[D2R_GDI_PALETTE_BYTES];
static int32_t         g_cap_w, g_cap_h;
static uint32_t        g_cap_count;      /* present_count of the copy, 0 none */

static void capture_present(d2r_memory *mem) {
    const d2r_gdi_present_info *p = d2r_gdi_last_present();
    if (!p || !p->palette || p->bpp != 8 || p->width <= 0 ||
        p->height <= 0 || p->width > 4096 || p->height > 4096 ||
        p->stride < (uint32_t)p->width)
        return;
    size_t need = (size_t)p->width * (size_t)p->height;
    pthread_mutex_lock(&g_cap_lock);
    if (p->present_count == g_cap_count) {
        pthread_mutex_unlock(&g_cap_lock);
        return;
    }
    if (need > g_cap_cap) {
        uint8_t *n = realloc(g_cap_px, need);
        if (!n) { pthread_mutex_unlock(&g_cap_lock); return; }
        g_cap_px = n;
        g_cap_cap = need;
    }
    int ok = 1;
    for (int32_t y = 0; ok && y < p->height; y++) {
        uint32_t src = p->bits_addr + p->stride *
            (uint32_t)(p->top_down ? y : p->height - 1 - y);
        uint8_t *dst = g_cap_px + (size_t)y * (size_t)p->width;
        const uint8_t *h = d2r_mem_host_ptr(mem, src, (uint32_t)p->width);
        if (h)
            memcpy(dst, h, (size_t)p->width);
        else if (d2r_mem_is_mapped(mem, src, (uint32_t)p->width))
            for (int32_t x = 0; x < p->width; x++)
                dst[x] = (uint8_t)d2r_load8(mem, src + (uint32_t)x, 0);
        else
            ok = 0;
    }
    if (ok) {
        memcpy(g_cap_pal, p->palette, sizeof g_cap_pal);
        g_cap_w = p->width;
        g_cap_h = p->height;
        g_cap_count = p->present_count;
    }
    pthread_mutex_unlock(&g_cap_lock);
}

static int write_all(int fd, const void *buf, size_t n) {
    const uint8_t *b = buf;
    while (n) {
        ssize_t w = write(fd, b, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return 0;
        b += w;
        n -= (size_t)w;
    }
    return 1;
}

/* The captured GDI present as a binary PPM. Returns 1 written, 0 failed,
 * -1 nothing captured yet. */
static int capture_ppm(int fd, int32_t *w, int32_t *h, uint32_t *count) {
    pthread_mutex_lock(&g_cap_lock);
    if (!g_cap_count) {
        pthread_mutex_unlock(&g_cap_lock);
        return -1;
    }
    char hdr[64];
    int hn = snprintf(hdr, sizeof hdr, "P6\n%d %d\n255\n", g_cap_w, g_cap_h);
    uint8_t *row = malloc((size_t)g_cap_w * 3u);
    int ok = row && write_all(fd, hdr, (size_t)hn);
    for (int32_t y = 0; ok && y < g_cap_h; y++) {
        const uint8_t *src = g_cap_px + (size_t)y * (size_t)g_cap_w;
        for (int32_t x = 0; x < g_cap_w; x++) {
            row[3 * x + 0] = g_cap_pal[4 * src[x] + 2];
            row[3 * x + 1] = g_cap_pal[4 * src[x] + 1];
            row[3 * x + 2] = g_cap_pal[4 * src[x] + 0];
        }
        ok = write_all(fd, row, (size_t)g_cap_w * 3u);
    }
    free(row);
    *w = g_cap_w;
    *h = g_cap_h;
    *count = g_cap_count;
    pthread_mutex_unlock(&g_cap_lock);
    return ok;
}

/* ---- guest path / registry request log (--paths-fd) -------------------------
 * One line per call of a path- or registry-taking ANSI import, written after
 * the shim returned (so it carries the result and LastError):
 *   <seq> <API> args=<hex,...> "<string args>" -> eax=<hex> err=<n> [out=...]
 * Key handles returned by the traced open/create calls are remembered, so
 * value queries and writes name their full key. */
typedef struct path_api {
    const char *name;
    uint8_t     strs;     /* bit k: arg k is an input guest string          */
    int8_t      out;      /* arg holding an output string (+out_off), or -1 */
    uint8_t     out_off;  /* byte offset of the string in that buffer       */
    int8_t      reg_out;  /* arg holding a PHKEY result, or -1              */
    uint8_t     reg;      /* arg 0 is an HKEY                               */
} path_api;

static const path_api g_path_apis[] = {
    {"CreateFileA",                0x01, -1,  0, -1, 0},
    {"FindFirstFileA",             0x01,  1, 44, -1, 0},
    {"FindNextFileA",              0x00,  1, 44, -1, 0},
    {"GetFileAttributesA",         0x01, -1,  0, -1, 0},
    {"SetFileAttributesA",         0x01, -1,  0, -1, 0},
    {"CreateDirectoryA",           0x01, -1,  0, -1, 0},
    {"RemoveDirectoryA",           0x01, -1,  0, -1, 0},
    {"DeleteFileA",                0x01, -1,  0, -1, 0},
    {"MoveFileA",                  0x03, -1,  0, -1, 0},
    {"CopyFileA",                  0x03, -1,  0, -1, 0},
    {"SetCurrentDirectoryA",       0x01, -1,  0, -1, 0},
    {"GetCurrentDirectoryA",       0x00,  1,  0, -1, 0},
    {"GetFullPathNameA",           0x01,  2,  0, -1, 0},
    {"GetModuleFileNameA",         0x00,  1,  0, -1, 0},
    {"GetModuleHandleA",           0x01, -1,  0, -1, 0},
    {"LoadLibraryA",               0x01, -1,  0, -1, 0},
    {"LoadLibraryExA",             0x01, -1,  0, -1, 0},
    {"LoadStringA",                0x00, -1,  0, -1, 0},
    {"GetDriveTypeA",              0x01, -1,  0, -1, 0},
    {"GetDiskFreeSpaceA",          0x01, -1,  0, -1, 0},
    {"GetVolumeInformationA",      0x01, -1,  0, -1, 0},
    {"GetPrivateProfileIntA",      0x0B, -1,  0, -1, 0},
    {"GetPrivateProfileStringA",   0x23,  3,  0, -1, 0},
    {"WritePrivateProfileStringA", 0x0F, -1,  0, -1, 0},
    {"SHGetFolderPathA",           0x00,  4,  0, -1, 0},
    {"RegOpenKeyA",                0x02, -1,  0,  2, 1},
    {"RegOpenKeyExA",              0x02, -1,  0,  4, 1},
    {"RegCreateKeyExA",            0x02, -1,  0,  7, 1},
    {"RegQueryValueExA",           0x02, -1,  0, -1, 1},
    {"RegSetValueExA",             0x02, -1,  0, -1, 1},
    {"RegDeleteValueA",            0x02, -1,  0, -1, 1},
    {"RegDeleteKeyA",              0x02, -1,  0, -1, 1},
    {"RegCloseKey",                0x00, -1,  0, -1, 1},
};
#define PATH_API_COUNT (sizeof g_path_apis / sizeof g_path_apis[0])

static FILE           *g_paths;
static pthread_mutex_t g_paths_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t        g_paths_lines;
static uint64_t        g_paths_max = 1000000u;

#define REG_NAMES 256u
static struct { uint32_t h; char path[200]; } g_regnames[REG_NAMES];

static int path_api_index(const char *dll, const char *name) {
    if (!name || !*name) return 0;
    if (strcasecmp(dll, "KERNEL32") && strcasecmp(dll, "ADVAPI32") &&
        strcasecmp(dll, "SHELL32") && strcasecmp(dll, "USER32"))
        return 0;
    for (size_t i = 0; i < PATH_API_COUNT; i++)
        if (!strcmp(g_path_apis[i].name, name)) return (int)i + 1;
    return 0;
}

/* Caller holds g_paths_lock. */
static const char *reg_key_name(uint32_t h, char *buf, size_t n) {
    switch (h) {
    case 0x80000000u: return "HKCR";
    case 0x80000001u: return "HKCU";
    case 0x80000002u: return "HKLM";
    case 0x80000003u: return "HKU";
    case 0x80000005u: return "HKCC";
    default: break;
    }
    for (uint32_t i = 0; i < REG_NAMES; i++)
        if (g_regnames[i].h == h && h) return g_regnames[i].path;
    snprintf(buf, n, "hkey:%08x", h);
    return buf;
}

static void reg_remember(uint32_t h, const char *parent, const char *sub) {
    uint32_t slot = REG_NAMES;
    for (uint32_t i = 0; i < REG_NAMES; i++) {
        if (g_regnames[i].h == h) { slot = i; break; }
        if (slot == REG_NAMES && !g_regnames[i].h) slot = i;
    }
    if (slot == REG_NAMES) slot = h % REG_NAMES;   /* full: overwrite */
    g_regnames[slot].h = h;
    snprintf(g_regnames[slot].path, sizeof g_regnames[slot].path, "%s%s%s",
             parent, sub && *sub ? "\\" : "", sub ? sub : "");
}

static void path_log(const boot_slot *s, uint64_t seq, d2r_cpu *c,
                     const uint32_t *a, uint32_t r, uint32_t err) {
    const path_api *pa = &g_path_apis[s->pathlog - 1];
    char str[200], kb[24];
    pthread_mutex_lock(&g_paths_lock);
    if (!g_paths || g_paths_lines >= g_paths_max) {
        pthread_mutex_unlock(&g_paths_lock);
        return;
    }
    g_paths_lines++;
    fprintf(g_paths, "%llu %s args=", (unsigned long long)seq, pa->name);
    uint32_t na = s->nargs < 4u ? s->nargs : 4u;
    for (uint32_t k = 0; k < na; k++)
        fprintf(g_paths, "%s%08x", k ? "," : "", a[k]);
    if (pa->reg && s->nargs)
        fprintf(g_paths, " key=%s", reg_key_name(a[0], kb, sizeof kb));
    for (uint32_t k = 0; k < s->nargs && k < 8u; k++) {
        if (!(pa->strs & (1u << k))) continue;
        if (trace_str(c->mem, a[k], str, sizeof str))
            fprintf(g_paths, " s%u=\"%s\"", k, str);
        else
            fprintf(g_paths, " s%u=%s", k, a[k] ? "?" : "NULL");
    }
    fprintf(g_paths, " -> eax=%08x err=%u", r, err);
    if (pa->out >= 0 && (uint32_t)pa->out < s->nargs && a[pa->out] &&
        trace_str(c->mem, a[pa->out] + pa->out_off, str, sizeof str))
        fprintf(g_paths, " out=\"%s\"", str);
    if (pa->reg_out >= 0 && (uint32_t)pa->reg_out < s->nargs && r == 0u &&
        d2r_mem_is_mapped(c->mem, a[pa->reg_out], 4)) {
        uint32_t h = d2r_load32(c->mem, a[pa->reg_out], 0);
        char parent[200];
        snprintf(parent, sizeof parent, "%s",
                 reg_key_name(a[0], kb, sizeof kb));
        if (trace_str(c->mem, a[1], str, sizeof str))
            reg_remember(h, parent, str);
        else
            reg_remember(h, parent, NULL);
        fprintf(g_paths, " hkey=%08x", h);
    }
    if (!strcmp(pa->name, "RegQueryValueExA") && r == 0u && s->nargs >= 6u &&
        a[3] && a[4] && a[5] && d2r_mem_is_mapped(c->mem, a[3], 4) &&
        d2r_mem_is_mapped(c->mem, a[5], 4)) {
        uint32_t type = d2r_load32(c->mem, a[3], 0);
        uint32_t len = d2r_load32(c->mem, a[5], 0);
        if (type == 4u && len == 4u && d2r_mem_is_mapped(c->mem, a[4], 4))
            fprintf(g_paths, " value=dword:%08x",
                    d2r_load32(c->mem, a[4], 0));
        else if ((type == 1u || type == 2u) &&
                 trace_str(c->mem, a[4], str, sizeof str))
            fprintf(g_paths, " value=sz:\"%s\"", str);
        else
            fprintf(g_paths, " value=type%u:len%u", type, len);
    }
    if (!strcmp(pa->name, "RegCloseKey") && r == 0u)
        for (uint32_t i = 0; i < REG_NAMES; i++)
            if (g_regnames[i].h == a[0]) g_regnames[i].h = 0;
    fputc('\n', g_paths);
    pthread_mutex_unlock(&g_paths_lock);
}

/* ---- registry seed (--reg) and write log (--reg-log-fd) ---------------------
 * Legacy sz/expand/dword/bin seeds remain supported. hex(TYPE):BYTES preserves
 * the exact type, length and bytes, including embedded NULs and empty values.
 * TYPE is decimal, one of the defined Windows registry types 0 through 11.
 * Old "bin:... # non-binary type" exports are irrecoverably ambiguous and are
 * deliberately rejected; recovering them requires independent type evidence. */
static FILE           *g_reglog;
static pthread_mutex_t g_reglog_lock = PTHREAD_MUTEX_INITIALIZER;

static int hexval(int ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int reg_seed(const char *spec) {
    static const struct { const char *tag; uint32_t type; } tags[] = {
        {"sz:", 1u}, {"expand:", 2u}, {"bin:", 3u}, {"dword:", 4u},
        {"hex(", 0u}};
    for (const char *eq = strchr(spec, '='); eq; eq = strchr(eq + 1, '=')) {
        for (size_t t = 0; t < sizeof tags / sizeof tags[0]; t++) {
            size_t tl = strlen(tags[t].tag);
            if (strncmp(eq + 1, tags[t].tag, tl)) continue;
            char path[520];
            size_t pl = (size_t)(eq - spec);
            if (!pl || pl >= sizeof path) return -1;
            memcpy(path, spec, pl);
            path[pl] = 0;
            const char *v = eq + 1 + tl;
            uint8_t data[512];
            uint32_t len = 0, type = tags[t].type;
            int raw = !strcmp(tags[t].tag, "hex(");
            if (raw) {
                if (*v < '0' || *v > '9') return -1;
                type = 0;
                do {
                    type = type * 10u + (uint32_t)(*v++ - '0');
                    if (type > 11u) {
                        fprintf(stderr, "registry seed: unsupported registry type\n");
                        return -1;
                    }
                } while (*v >= '0' && *v <= '9');
                if (v[0] != ')' || v[1] != ':') return -1;
                v += 2;
            }
            if (!raw && type == 4u) {
                char *end;
                unsigned long x = strtoul(v, &end, 0);
                if (!*v || *v == '-' || *end || x > 0xFFFFFFFFul) return -1;
                for (unsigned i = 0; i < 4; i++) data[i] = (uint8_t)(x >> (8*i));
                len = 4;
            } else if (raw || type == 3u) {
                for (; v[0] && v[1]; v += 2) {
                    int hi = hexval(v[0]), lo = hexval(v[1]);
                    if (hi < 0 || lo < 0 || len >= sizeof data) return -1;
                    data[len++] = (uint8_t)(hi << 4 | lo);
                }
                if (*v) return -1;
            } else {
                size_t vl = strlen(v);
                if (vl + 1 > sizeof data) return -1;
                memcpy(data, v, vl + 1);
                len = (uint32_t)vl + 1;
            }
            return d2r_registry_import(path, type, data, len) ? 0 : -1;
        }
    }
    return -1;
}

/* Emit a replayable record or an explicit, non-replayable error record. */
static int reg_export(FILE *out, const char *path, uint32_t type,
                      const uint8_t *data, uint32_t len) {
    if (type > 11u || len > 512u || (!data && len)) {
        fprintf(out, "%s=export-error:type-%u-length-%u\n", path, type, len);
        return -1;
    }
    int text = (type == 1u || type == 2u) && len && data && !data[len-1];
    for (uint32_t i = 0; text && i + 1 < len; i++)
        if (data[i] < 0x20 || data[i] > 0x7E) text = 0;
    if (text) {
        fprintf(out, "%s=%s:%.*s\n", path, type == 2u ? "expand" : "sz",
                (int)(len - 1), (const char *)data);
    } else if (type == 4u && len == 4u) {
        fprintf(out, "%s=dword:0x%08x\n", path,
                (uint32_t)data[0] | (uint32_t)data[1] << 8 |
                (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24);
    } else {
        if (type == 3u) fprintf(out, "%s=bin:", path);
        else fprintf(out, "%s=hex(%u):", path, type);
        for (uint32_t i = 0; i < len; i++) fprintf(out, "%02x", data[i]);
        fputc('\n', out);
    }
    return ferror(out) ? -1 : 0;
}

/* winshim persistence hook: fires under the shim lock after each mutation. */
static void reg_save(const char *path, uint32_t type, const uint8_t *data,
                     uint32_t len, void *user) {
    (void)user;
    pthread_mutex_lock(&g_reglog_lock);
    if (g_reglog) {
        if (reg_export(g_reglog, path, type, data, len))
            fprintf(stderr, "FAIL registry export: unsupported type/data or IO error (type=%u len=%u)\n", type, len);
        fflush(g_reglog);
    }
    pthread_mutex_unlock(&g_reglog_lock);
}

/* Optional: the guest's initial current directory (kernel32_files lane). */
extern int d2r_kernel32_files_set_current_directory(const char *win32_path)
    __attribute__((weak));

static uint32_t traced_call(uint32_t i, d2r_cpu *c, const uint32_t *a) {
    boot_slot *s = &g_slots[i];
    uint32_t q_prev = q_enter(i);   /* parks here once teardown has begun */
    uint32_t patched[4];
    if (g_wa_va_commit && !s->ordinal && s->nargs == 4u &&
        !strcasecmp(s->dll, "KERNEL32") && !strcmp(s->name, "VirtualAlloc") &&
        a[0] == 0u && a[2] == 0x1000u) {
        memcpy(patched, a, sizeof patched);
        patched[2] = 0x3000u;                  /* MEM_COMMIT | MEM_RESERVE */
        a = patched;
        atomic_fetch_add(&g_wa_va_commit_hits, 1u);
    }
    uint64_t seq = atomic_fetch_add(&g_seq, 1u);
    atomic_fetch_add(&s->calls, 1u);
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    boot_call rec = {seq, i, d2r_load32(c->mem, esp, 0), 0, {0}, 0, 0};
    rec.nargs = s->nargs < 4u ? s->nargs : 4u;
    for (uint32_t k = 0; k < rec.nargs; k++) rec.args[k] = a[k];
    pthread_mutex_lock(&g_ring_lock);
    g_ring[seq % BOOT_RING] = rec;
    if (g_trace && seq < g_trace_max) {
        char lab[112];
        slot_label(s, lab, sizeof lab);
        fprintf(g_trace, "CALL %llu %s ret=%08x args=", (unsigned long long)seq,
                lab, rec.ret_addr);
        for (uint32_t k = 0; k < rec.nargs; k++)
            fprintf(g_trace, "%s%08x", k ? "," : "", rec.args[k]);
        size_t ln = strlen(s->name);
        if (!s->ordinal && ln && s->name[ln - 1] == 'A') {
            char str[128];
            for (uint32_t k = 0; k < s->nargs && k < D2R_SHIM_MAX_ARGS; k++)
                if (trace_str(c->mem, a[k], str, sizeof str))
                    fprintf(g_trace, " str%u=\"%s\"", k, str);
        }
        fprintf(g_trace, "\n");
    }
    pthread_mutex_unlock(&g_ring_lock);
    const boot_call *prev = t_inflight;
    t_inflight = &rec;
    uint32_t r = s->fn(c, a);
    if (g_wa_mkdir && r == 0u && !s->ordinal &&
        !strcasecmp(s->dll, "KERNEL32") &&
        !strcmp(s->name, "CreateDirectoryA") && d2r_GetLastError() == 80u) {
        d2r_SetLastError(183u);                /* ERROR_ALREADY_EXISTS */
        atomic_fetch_add(&g_wa_mkdir_hits, 1u);
    }
    t_inflight = prev;
    if (s->present && r && g_capture) capture_present(c->mem);
    if (s->pathlog && g_paths) path_log(s, seq, c, a, r, d2r_GetLastError());
    pthread_mutex_lock(&g_ring_lock);
    if (g_ring[seq % BOOT_RING].seq == seq) {
        g_ring[seq % BOOT_RING].eax = r;
        g_ring[seq % BOOT_RING].done = 1;
    }
    if (g_trace && seq < g_trace_max)
        fprintf(g_trace, "RET %llu eax=%08x\n", (unsigned long long)seq, r);
    pthread_mutex_unlock(&g_ring_lock);
    q_leave(q_prev);                /* never returns to guest code after stop */
    return r;
}

/* BOOT_SLOTS fixed trampolines: tramp_<1000+i> forwards to slot i. */
#define BOOT_T(n) \
    static uint32_t tramp_##n(d2r_cpu *c, const uint32_t *a) { \
        return traced_call((uint32_t)(n - 1000), c, a); }
#define BOOT_T10(n)  BOOT_T(n##0) BOOT_T(n##1) BOOT_T(n##2) BOOT_T(n##3) \
    BOOT_T(n##4) BOOT_T(n##5) BOOT_T(n##6) BOOT_T(n##7) BOOT_T(n##8) BOOT_T(n##9)
#define BOOT_T100(n) BOOT_T10(n##0) BOOT_T10(n##1) BOOT_T10(n##2) \
    BOOT_T10(n##3) BOOT_T10(n##4) BOOT_T10(n##5) BOOT_T10(n##6) \
    BOOT_T10(n##7) BOOT_T10(n##8) BOOT_T10(n##9)
BOOT_T100(10) BOOT_T100(11) BOOT_T100(12) BOOT_T100(13) BOOT_T100(14)
BOOT_T100(15) BOOT_T100(16) BOOT_T100(17) BOOT_T100(18) BOOT_T100(19)

#define BOOT_P(n) tramp_##n,
#define BOOT_P10(n)  BOOT_P(n##0) BOOT_P(n##1) BOOT_P(n##2) BOOT_P(n##3) \
    BOOT_P(n##4) BOOT_P(n##5) BOOT_P(n##6) BOOT_P(n##7) BOOT_P(n##8) BOOT_P(n##9)
#define BOOT_P100(n) BOOT_P10(n##0) BOOT_P10(n##1) BOOT_P10(n##2) \
    BOOT_P10(n##3) BOOT_P10(n##4) BOOT_P10(n##5) BOOT_P10(n##6) \
    BOOT_P10(n##7) BOOT_P10(n##8) BOOT_P10(n##9)
static const d2r_shim_fn g_tramps[BOOT_SLOTS] = {
    BOOT_P100(10) BOOT_P100(11) BOOT_P100(12) BOOT_P100(13) BOOT_P100(14)
    BOOT_P100(15) BOOT_P100(16) BOOT_P100(17) BOOT_P100(18) BOOT_P100(19)
};

static boot_slot *find_slot(const char *dll, const char *name, uint32_t ord) {
    for (uint32_t i = 0; i < g_slot_count; i++) {
        boot_slot *s = &g_slots[i];
        if (strcasecmp(s->dll, dll)) continue;
        if (ord ? s->ordinal == ord : (!s->ordinal && !strcmp(s->name, name)))
            return s;
    }
    return NULL;
}

/* Strip a ".dll" suffix so "KERNEL32" and "KERNEL32.dll" share a slot the
 * same way the dispatcher matches them. */
static void dll_key(const char *dll, char *out, size_t n) {
    snprintf(out, n, "%s", dll ? dll : "");
    size_t len = strlen(out);
    if (len > 4 && !strcasecmp(out + len - 4, ".dll")) out[len - 4] = 0;
}

static int traced_register(const char *dll, const char *name, uint32_t ord,
                           d2r_shim_fn fn, uint32_t nargs, d2r_conv conv,
                           const char *lane, const char *reason,
                           d2r_shim_level level) {
    if (!dll || !fn || (!ord && !name))
        return ord ? d2r_register_shim_ordinal(dll, ord, fn, nargs, conv)
                   : d2r_register_shim(dll, name, fn, nargs, conv);
    char key[32];
    dll_key(dll, key, sizeof key);
    boot_slot *s = find_slot(key, name, ord);
    if (s && strcmp(s->lane, g_cur_lane)) {
        char lab[112];
        slot_label(s, lab, sizeof lab);
        printf("OVERRIDE %s replaces %s for %s reason=\"%s\" <- \"%s\"\n",
               g_cur_lane, s->lane, lab, reason ? reason : "-",
               s->reason ? s->reason : "-");
        g_noverrides++;
    }
    if (!s && g_slot_count < BOOT_SLOTS) {
        s = &g_slots[g_slot_count++];
        snprintf(s->dll, sizeof s->dll, "%s", key);
        snprintf(s->name, sizeof s->name, "%s", ord ? "" : name);
        s->ordinal = ord;
        atomic_init(&s->calls, 0u);
    }
    d2r_shim_fn use = fn;
    if (s) {
        s->fn = fn;
        s->nargs = nargs;
        s->conv = conv;
        s->lane = g_cur_lane;
        s->reason = reason;
        s->level = (uint8_t)level;
        s->present = !ord && !strcasecmp(key, "GDI32") &&
                     !strcmp(name, "StretchBlt");
        s->pathlog = ord ? 0 : path_api_index(key, name);
        use = g_tramps[s - g_slots];
        char lab[112];
        slot_label(s, lab, sizeof lab);
        if (reason && reason[0])
            printf("REG %s %s nargs=%u conv=%s level=%s reason=\"%s\"\n",
                   g_cur_lane, lab, nargs,
                   conv == D2R_CONV_CDECL ? "cdecl" : "stdcall",
                   level == D2R_SHIM_STUB ? "stub"
                   : level == D2R_SHIM_DIAG ? "diag" : "full",
                   reason);
        else
            printf("REG %s %s nargs=%u conv=%s level=%s\n", g_cur_lane, lab,
                   nargs, conv == D2R_CONV_CDECL ? "cdecl" : "stdcall",
                   level == D2R_SHIM_STUB ? "stub"
                   : level == D2R_SHIM_DIAG ? "diag" : "full");
    } else {
        g_untraced++;
    }
    /* the provenance reaches the production registry unchanged */
    return ord ? d2r_register_shim_ordinal_ex(dll, ord, use, nargs, conv,
                                              lane, reason, level)
               : d2r_register_shim_ex(dll, name, use, nargs, conv,
                                      lane, reason, level);
}

/* The adapter lanes are compiled with these names substituted for
 * d2r_register_shim / d2r_register_shim_ordinal and the matching _ex
 * provenance forms. */
int d2r_boot_traced_register_shim(const char *dll, const char *name,
                                  d2r_shim_fn fn, uint32_t nargs, d2r_conv conv);
int d2r_boot_traced_register_shim_ordinal(const char *dll, uint32_t ordinal,
                                          d2r_shim_fn fn, uint32_t nargs,
                                          d2r_conv conv);
int d2r_boot_traced_register_shim_ex(const char *dll, const char *name,
                                     d2r_shim_fn fn, uint32_t nargs,
                                     d2r_conv conv, const char *lane,
                                     const char *reason, d2r_shim_level level);
int d2r_boot_traced_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                             d2r_shim_fn fn, uint32_t nargs,
                                             d2r_conv conv, const char *lane,
                                             const char *reason,
                                             d2r_shim_level level);
int d2r_boot_traced_register_shim(const char *dll, const char *name,
                                  d2r_shim_fn fn, uint32_t nargs, d2r_conv conv) {
    return traced_register(dll, name, 0, fn, nargs, conv, NULL, NULL,
                           D2R_SHIM_FULL);
}
int d2r_boot_traced_register_shim_ordinal(const char *dll, uint32_t ordinal,
                                          d2r_shim_fn fn, uint32_t nargs,
                                          d2r_conv conv) {
    if (!ordinal) return d2r_register_shim_ordinal(dll, ordinal, fn, nargs, conv);
    return traced_register(dll, NULL, ordinal, fn, nargs, conv, NULL, NULL,
                           D2R_SHIM_FULL);
}
int d2r_boot_traced_register_shim_ex(const char *dll, const char *name,
                                     d2r_shim_fn fn, uint32_t nargs,
                                     d2r_conv conv, const char *lane,
                                     const char *reason,
                                     d2r_shim_level level) {
    return traced_register(dll, name, 0, fn, nargs, conv, lane, reason, level);
}
int d2r_boot_traced_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                             d2r_shim_fn fn, uint32_t nargs,
                                             d2r_conv conv, const char *lane,
                                             const char *reason,
                                             d2r_shim_level level) {
    if (!ordinal)
        return d2r_register_shim_ordinal_ex(dll, ordinal, fn, nargs, conv,
                                            lane, reason, level);
    return traced_register(dll, NULL, ordinal, fn, nargs, conv, lane, reason,
                           level);
}

/* ---- diagnostics ------------------------------------------------------------ */

/* Write one formatted line to fd 1 (see the header comment). */
static void emit(const char *fmt, ...) {
    char buf[640];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    size_t len = (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1;
    if (len && buf[len - 1] != '\n') buf[len - 1] = '\n';   /* truncated */
    for (size_t off = 0; off < len;) {
        ssize_t w = write(STDOUT_FILENO, buf + off, len - off);
        if (w > 0)
            off += (size_t)w;
        else if (!(w < 0 && errno == EINTR))
            return;
    }
}

static void fmt_args(char *buf, size_t n, const uint32_t *args, uint32_t k) {
    size_t off = 0;
    buf[0] = 0;
    for (uint32_t i = 0; i < k && off < n; i++) {
        int w = snprintf(buf + off, n - off, "%s%08x", i ? "," : "", args[i]);
        if (w < 0) break;
        off += (size_t)w;
    }
}

/* --frame-fd: the last GDI present (8-bit DIB + its colour table) as a
 * binary PPM, written by the timeout watchdog and the exit report (never
 * from a signal or trap context: the snapshot takes a leaf lock). Pixels
 * are not synchronized with a still-running guest thread. */
static d2r_memory *g_mem;
static int g_d2gfx_native;           /* --d2gfx native: d2gfx_driver.c */
/* Extra report lines (set by main; dump_tail itself links no driver code). */
static void (*g_report_extra)(void);

/* Native D2Gfx driver: its 8-bit top-down framebuffer and palette as a
 * binary PPM. Returns 1 written, 0 failed, -1 no surface yet. */
static int native_ppm(int fd, const d2r_d2gfx_info *gi) {
    if (!gi->fb_va || !gi->width || !gi->height || gi->width > 4096 ||
        gi->height > 4096 || !d2r_mem_is_mapped(g_mem, gi->fb_va,
                                                gi->width * gi->height))
        return -1;
    char hdr[64];
    int hn = snprintf(hdr, sizeof hdr, "P6\n%u %u\n255\n", gi->width,
                      gi->height);
    uint8_t *row = malloc((size_t)gi->width * 3u);
    int ok = row && write_all(fd, hdr, (size_t)hn);
    for (uint32_t y = 0; ok && y < gi->height; y++) {
        for (uint32_t x = 0; x < gi->width; x++) {
            uint32_t c = gi->palette.c[d2r_load8(g_mem,
                                        gi->fb_va + y * gi->width + x, 0)];
            row[3 * x + 0] = (uint8_t)c;           /* 0xAABBGGRR */
            row[3 * x + 1] = (uint8_t)(c >> 8);
            row[3 * x + 2] = (uint8_t)(c >> 16);
        }
        ok = write_all(fd, row, (size_t)gi->width * 3u);
    }
    free(row);
    return ok;
}

static int dump_native_frame(int fd) {
    static d2r_d2gfx_info gi;
    d2r_d2gfx_get_info(&gi);
    emit("D2GFX-STATS frames=%u presents=%u width=%u height=%u\n",
         gi.frames, gi.presents, gi.width, gi.height);
    if (fd < 0) return 0;
    int ok = native_ppm(fd, &gi);
    if (ok < 0) return 0;
    emit("FRAME %s width=%u height=%u presents=%u source=d2gfx-native\n",
         ok ? "written" : "failed", gi.width, gi.height, gi.presents);
    return 1;
}

static void report_d2gfx_stats(void) {
    if (g_frame_fd < 0) dump_native_frame(-1);  /* else dump_frame emits */
}

static int parse_u32(const char *s, uint32_t *out);

/* ---- scripted input (--input FILE) ------------------------------------------
 * A user32 host backend whose peek_message hands the guest one scripted
 * message at a time, so a headless run can drive the menus. One command
 * per line ('#' starts a comment; coordinates are client pixels):
 *   wait presents N | wait ms N     block until N more presents / host ms
 *   move X Y                        WM_MOUSEMOVE
 *   ldown X Y | lup [X Y] | lu [X Y] | rdown X Y | rup X Y
 *                                 (bare lup/lu releases at the last
 *                                 ldown/click point -- the FIFO held-walk)
 *   click X Y | rclick X Y          move, down, up, 2 presents apart
 *   key VK | keydown VK | keyup VK  VK: number or RETURN ESCAPE TAB SPACE
 *                                   BACK UP DOWN LEFT RIGHT
 *   text STRING                     one WM_CHAR per character
 *   shot NAME                       write the last present to the shot dir
 *   log TEXT                        an INPUT line on stdout
 *   stop                            end the session: teardown, exit 6/7
 * Each executed step prints "INPUT <step> line=<n> <command> presents=<p>".
 *
 * Programmatic game-control commands (docs/fleet/GAME_CONTROL_API.md; live
 * via --input-fd or scripted via --input). Unlike the message steps above
 * they do not synthesize window messages: they act on the guest directly,
 * executing on the guest thread that pumps messages (the same reentrancy
 * the user32 shim's wndproc dispatch uses), between frames:
 *   read ADDR LEN                   guest memory read (LEN <= 96); reply
 *                                   lines "MEM addr=%08x len=%u hex=<..>"
 *                                   (<= 48 bytes of hex per line)
 *   write ADDR HEXBYTES             guest memory write (<= 96 bytes);
 *                                   reply "MEMW addr=%08x len=%u"
 *   call ADDR [ARGS...]             call a lifted guest function with up
 *                                   to 8 dwords pushed on the guest stack
 *                                   (stdcall/cdecl shape); reply
 *                                   "CALLGUEST addr=%08x args=%u eax=%08x"
 *   walkto WX WY                    the walk_to primitive: stage the world
 *                                   point on a scratch slot, call the
 *                                   game's own D2COMMON_MapToAbsScreen,
 *                                   make the point viewport-relative with
 *                                   the game's viewport globals, zero the
 *                                   mouse globals (the d2bs pattern), then
 *                                   call the game's D2CLIENT_ClickMap
 *                                   dispatcher (left down + left up, the
 *                                   game's own run/walk flag) — the game's
 *                                   pathfinder does the movement. Reply
 *                                   "WALKTO wx= wy= sx= sy= run= eax0= eax1="
 *                                   or "WALKTO-ERR reason=..."
 * A bad address is a reported error (MEM-ERR / WALKTO-ERR), never a trap:
 * every range is checked with d2r_mem_can_access first. A guest function
 * called via call/walkto that traps reports through the ordinary BLOCKER
 * path (loud failure). The pinned 1.14b addresses and their derivation
 * live in docs/fleet/GAME_CONTROL_API.md. */
enum { IN_WAIT_PRESENTS, IN_WAIT_MS, IN_MSG, IN_SHOT, IN_LOG, IN_STOP,
       IN_MEM_READ, IN_MEM_WRITE, IN_GUEST_CALL, IN_GUEST_CALLF, IN_WALKTO,
       IN_TARGET, IN_SNAP };

typedef struct in_step {
    int      kind;
    int      line;
    uint32_t n;                 /* wait amount                              */
    uint32_t msg, wparam, lparam;
    int      x, y, moves;       /* moves: the cursor goes to x,y            */
    char     text[96];          /* shot name / log text / echo of command   */
    /* game-control steps (read/write/call/walkto)                            */
    uint32_t addr, mlen;        /* guest address + byte length              */
    uint8_t  mbytes[96];        /* write payload                            */
    uint32_t args[8];           /* guest call args (stack order)            */
    uint8_t  nargs;
    int32_t  wx, wy;            /* walkto world point                       */
} in_step;

static in_step  *g_in;
static uint32_t  g_in_count, g_in_cap, g_in_pos;
static uint32_t  g_in_base;     /* wait start (presents or ms)              */
static int       g_in_started;
static int       g_in_x, g_in_y, g_in_have_pos;
static int       g_in_last_down_x, g_in_last_down_y, g_in_have_down;
static uint32_t  g_shot_seq;

static uint32_t cur_presents(void) {
    if (g_d2gfx_native) {
        static d2r_d2gfx_info gi;
        d2r_d2gfx_get_info(&gi);
        return gi.presents;
    }
    const d2r_gdi_present_info *p = d2r_gdi_last_present();
    return p ? p->present_count : 0u;
}

static in_step *in_push(int kind, int line, const char *echo) {
    if (g_in_count >= 4096u) return NULL; /* bound scripted work and memory */
    if (g_in_count == g_in_cap) {
        uint32_t cap = g_in_cap ? g_in_cap * 2u : 64u;
        in_step *n = realloc(g_in, cap * sizeof *n);
        if (!n) return NULL;
        g_in = n;
        g_in_cap = cap;
    }
    in_step *s = &g_in[g_in_count++];
    memset(s, 0, sizeof *s);
    s->kind = kind;
    s->line = line;
    snprintf(s->text, sizeof s->text, "%s", echo);
    return s;
}

static int in_msg(int line, const char *echo, uint32_t msg, uint32_t wp,
                  int x, int y, int moves) {
    in_step *s = in_push(IN_MSG, line, echo);
    if (!s) return -1;
    s->msg = msg;
    s->wparam = wp;
    s->x = x;
    s->y = y;
    s->moves = moves;
    s->lparam = moves ? ((uint32_t)(y & 0xFFFF) << 16 | (uint32_t)(x & 0xFFFF))
                      : 0u;
    return 0;
}

static int in_key(int line, const char *echo, uint32_t msg, uint32_t vk) {
    in_step *s = in_push(IN_MSG, line, echo);
    if (!s) return -1;
    s->msg = msg;
    s->wparam = vk;
    s->lparam = msg == D2R_WM_KEYUP ? 0xC0000001u : 1u;
    return 0;
}

static int in_wait(int line, int kind, uint32_t n) {
    in_step *s = in_push(kind, line, kind == IN_WAIT_MS ? "wait ms"
                                                        : "wait presents");
    if (!s) return -1;
    s->n = n;
    return 0;
}

static int parse_vk(const char *v, uint32_t *out) {
    static const struct { const char *n; uint32_t vk; } names[] = {
        {"RETURN", 0x0D}, {"ENTER", 0x0D}, {"ESCAPE", 0x1B}, {"ESC", 0x1B},
        {"TAB", 0x09}, {"SPACE", 0x20}, {"BACK", 0x08}, {"LEFT", 0x25},
        {"UP", 0x26}, {"RIGHT", 0x27}, {"DOWN", 0x28}, {"SHIFT", 0x10},
        {"CONTROL", 0x11}, {"ALT", 0x12}};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (!strcasecmp(v, names[i].n)) { *out = names[i].vk; return 0; }
    if (strlen(v) == 1 && ((v[0] >= 'A' && v[0] <= 'Z') ||
                           (v[0] >= '0' && v[0] <= '9'))) {
        *out = (uint32_t)v[0];
        return 0;
    }
    char *end;
    unsigned long x = strtoul(v, &end, 0);
    if (!*v || *end || x > 0xFFu) return -1;
    *out = (uint32_t)x;
    return 0;
}

/* Expand one line atomically: a failed click/text expansion must not leave
 * a partial press in the queue. The 4096-step cap applies across the initial
 * script and every live line for this process lifetime. */
static int input_parse_line(char *ln, int line, const char *path) {
    uint32_t before = g_in_count;
    int rc = 0;
    char *hash = strchr(ln, '#');
    if (hash) *hash = 0;
    size_t L = strlen(ln);
    while (L && (ln[L - 1] == '\n' || ln[L - 1] == '\r' ||
                 ln[L - 1] == ' ' || ln[L - 1] == '\t'))
        ln[--L] = 0;
    char *p = ln;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return 0;
    char cmd[16] = "", a1[96] = "", a2[32] = "", extra[2];
    int n = sscanf(p, "%15s %95s %31s %1s", cmd, a1, a2, extra);
    const char *rest = p + strlen(cmd);
    while (*rest == ' ' || *rest == '\t') rest++;
    uint32_t ux = 0, uy = 0, u = 0;
    int xy = n == 3 && !parse_u32(a1, &ux) && !parse_u32(a2, &uy) &&
             ux < 0x8000u && uy < 0x8000u;
    int x = (int)ux, y = (int)uy;
    if (!strcmp(cmd, "wait") && n == 3 && !parse_u32(a2, &u) &&
        (!strcmp(a1, "presents") || !strcmp(a1, "ms")))
        rc = in_wait(line, a1[0] == 'm' ? IN_WAIT_MS : IN_WAIT_PRESENTS, u);
    else if (!strcmp(cmd, "move") && xy)
        rc = in_msg(line, p, D2R_WM_MOUSEMOVE, 0, x, y, 1);
    else if (!strcmp(cmd, "ldown") && xy) {
        rc = in_msg(line, p, D2R_WM_LBUTTONDOWN, D2R_MK_LBUTTON, x, y, 1);
        if (!rc) {              /* a bare lup/lu releases here (held-walk) */
            g_in_last_down_x = x;
            g_in_last_down_y = y;
            g_in_have_down = 1;
        }
    }
    else if ((!strcmp(cmd, "lup") || !strcmp(cmd, "lu")) &&
             (xy || n == 1)) {
        if (!xy && !g_in_have_down) {
            emit("FAIL input %s:%d: bare \"lu\" before any ldown/click\n",
                 path, line);
            rc = -1;
        } else
            rc = in_msg(line, p, D2R_WM_LBUTTONUP, 0,
                        xy ? x : g_in_last_down_x,
                        xy ? y : g_in_last_down_y, 1);
    }
    else if (!strcmp(cmd, "rdown") && xy)
        rc = in_msg(line, p, D2R_WM_RBUTTONDOWN, 2u, x, y, 1);
    else if (!strcmp(cmd, "rup") && xy)
        rc = in_msg(line, p, D2R_WM_RBUTTONUP, 0, x, y, 1);
    else if ((!strcmp(cmd, "click") || !strcmp(cmd, "rclick")) && xy) {
        int r = cmd[0] == 'r';
        rc = in_msg(line, p, D2R_WM_MOUSEMOVE, 0, x, y, 1);
        if (!rc) rc = in_wait(line, IN_WAIT_PRESENTS, 2);
        if (!rc) rc = in_msg(line, p, r ? D2R_WM_RBUTTONDOWN
                                        : D2R_WM_LBUTTONDOWN,
                             r ? 2u : D2R_MK_LBUTTON, x, y, 1);
        if (!rc) rc = in_wait(line, IN_WAIT_PRESENTS, 2);
        if (!rc) rc = in_msg(line, p, r ? D2R_WM_RBUTTONUP
                                        : D2R_WM_LBUTTONUP, 0, x, y, 1);
        if (!rc) rc = in_wait(line, IN_WAIT_PRESENTS, 2);
        if (!rc) {              /* a later bare lup/lu releases here */
            g_in_last_down_x = x;
            g_in_last_down_y = y;
            g_in_have_down = 1;
        }
    } else if ((!strcmp(cmd, "key") || !strcmp(cmd, "keydown") ||
                !strcmp(cmd, "keyup")) && n == 2 && !parse_vk(a1, &u)) {
        if (strcmp(cmd, "keyup")) rc = in_key(line, p, D2R_WM_KEYDOWN, u);
        if (!rc && !strcmp(cmd, "key"))
            rc = in_wait(line, IN_WAIT_PRESENTS, 1);
        if (!rc && strcmp(cmd, "keydown"))
            rc = in_key(line, p, D2R_WM_KEYUP, u);
    } else if (!strcmp(cmd, "text") && *rest) {
        for (const char *t = rest; !rc && *t; t++) {
            in_step *s = in_push(IN_MSG, line, p);
            if (!s) { rc = -1; break; }
            s->msg = D2R_WM_CHAR;
            s->wparam = (uint8_t)*t;
            s->lparam = 1u;
        }
    } else if (!strcmp(cmd, "shot") && n == 2 &&
               strspn(a1, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRS"
                          "TUVWXYZ0123456789_-") == strlen(a1) &&
               strlen(a1) < 48) {
        in_step *s = in_push(IN_SHOT, line, a1);
        rc = s ? 0 : -1;
    } else if (!strcmp(cmd, "log")) {
        in_step *s = in_push(IN_LOG, line, rest);
        rc = s ? 0 : -1;
    } else if (!strcmp(cmd, "stop") && n == 1) {
        in_step *s = in_push(IN_STOP, line, "stop");
        rc = s ? 0 : -1;
    } else if (!strcmp(cmd, "read") && n == 3 && !parse_u32(a1, &ux) &&
               !parse_u32(a2, &u) && u >= 1 && u <= 96) {
        in_step *s = in_push(IN_MEM_READ, line, p);
        if (!s) rc = -1;
        else { s->addr = ux; s->mlen = u; }
    } else if (!strcmp(cmd, "write") && (n == 3 || n == 4) &&
               !parse_u32(a1, &ux)) {
        /* payload = the hex after the address, read raw from the line
         * (a2's %31s cap is too small for it); even length, <= 96 bytes.
         * n == 4 is REQUIRED, not tolerant: a payload of >= 32 hex chars
         * (16 bytes) spills over %31s into `extra`, and the old n == 3
         * guard then rejected a VALID line — the fifo's parse-failure
         * path closes the stream permanently, so every >= 16-byte write
         * killed the lane mid-run (run47: error-invalid-or-oversized
         * line=187). Payloads > 192 hex chars still fail the length cap
         * below, and a 4th non-payload token still fails the strspn. */
        const char *hex = p + strlen(cmd);
        while (*hex == ' ' || *hex == '\t') hex++;
        hex += strlen(a1);
        while (*hex == ' ' || *hex == '\t') hex++;
        size_t hl = strlen(hex);
        in_step *s = NULL;
        if (hl >= 2 && hl <= 192 && hl % 2 == 0 &&
            strspn(hex, "0123456789abcdefABCDEF") == hl)
            s = in_push(IN_MEM_WRITE, line, p);
        if (!s) rc = -1;
        else {
            s->addr = ux;
            s->mlen = (uint32_t)(hl / 2);
            for (size_t i = 0; i < hl; i += 2) {
                unsigned byte;
                sscanf(hex + i, "%2x", &byte);
                s->mbytes[i / 2] = (uint8_t)byte;
            }
        }
    } else if (!strcmp(cmd, "call") && n >= 2 && !parse_u32(a1, &ux)) {
        const char *ap = p + strlen(cmd);
        while (*ap == ' ' || *ap == '\t') ap++;
        ap += strlen(a1);
        in_step *s = in_push(IN_GUEST_CALL, line, p);
        if (!s) rc = -1;
        else {
            s->addr = ux;
            rc = 0;
            while (rc == 0) {
                while (*ap == ' ' || *ap == '\t') ap++;
                if (!*ap) break;
                char tok[32];
                size_t tl = 0;
                while (*ap && *ap != ' ' && *ap != '\t' &&
                       tl + 1 < sizeof tok)
                    tok[tl++] = *ap++;
                tok[tl] = 0;
                uint32_t v;
                if (s->nargs >= 8 || parse_u32(tok, &v)) {
                    emit("FAIL input %s:%d: bad call arg \"%s\"\n",
                         path, line, tok);
                    rc = -1;
                    break;
                }
                s->args[s->nargs++] = v;
            }
        }
    } else if (!strcmp(cmd, "callf") && n >= 2 && !parse_u32(a1, &ux)) {
        const char *ap = p + strlen(cmd);
        while (*ap == ' ' || *ap == '\t') ap++;
        ap += strlen(a1);
        in_step *s = in_push(IN_GUEST_CALLF, line, p);
        if (!s) rc = -1;
        else {
            s->addr = ux;
            rc = 0;
            while (rc == 0) {
                while (*ap == ' ' || *ap == '\t') ap++;
                if (!*ap) break;
                char tok[32];
                size_t tl = 0;
                while (*ap && *ap != ' ' && *ap != '\t' &&
                       tl + 1 < sizeof tok)
                    tok[tl++] = *ap++;
                tok[tl] = 0;
                uint32_t v;
                if (s->nargs >= 8 || parse_u32(tok, &v)) {
                    emit("FAIL input %s:%d: bad callf arg \"%s\"\n",
                         path, line, tok);
                    rc = -1;
                    break;
                }
                s->args[s->nargs++] = v;
            }
        }
    } else if (!strcmp(cmd, "walkto") && n == 3 && !parse_u32(a1, &ux) &&
               !parse_u32(a2, &uy)) {
        in_step *s = in_push(IN_WALKTO, line, p);
        if (!s) rc = -1;
        else {
            s->wx = (int32_t)ux;
            s->wy = (int32_t)uy;
        }
    } else if (!strcmp(cmd, "target") &&
               ((n == 2 && (!strcmp(a1, "off") || !strcmp(a1, "none"))) ||
                (n == 3 && !parse_u32(a1, &ux) && ux < D2R_GAME_UNIT_TYPES &&
                 !parse_u32(a2, &u)))) {
        /* target off | none | TYPE ID: whom the game finds under the cursor
         * (game_control.h). Applied in order with the input around it. */
        in_step *s = in_push(IN_TARGET, line, p);
        if (!s) rc = -1;
        else {
            s->n = n == 3 ? D2R_GAME_TARGET_UNIT
                 : a1[1] == 'f' ? D2R_GAME_TARGET_CURSOR : D2R_GAME_TARGET_NOTHING;
            s->addr = ux;
            s->mlen = u;
        }
    } else if (!strcmp(cmd, "snap") && (n == 1 || (n == 2 && !strcmp(a1, "all")))) {
        /* snap [all]: the host's reading of the game's state, one line per
         * unit the player can act on (all: every unit read). */
        in_step *s = in_push(IN_SNAP, line, p);
        if (!s) rc = -1;
        else s->n = n == 2;
    } else {
        emit("FAIL input %s:%d: cannot parse \"%s\"\n", path, line, p);
        rc = -1;
    }
    if (rc) g_in_count = before;
    return rc;
}

/* Parse the initial script before guest entry. */
static int input_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { printf("FAIL input %s not readable\n", path); return -1; }
    char ln[256];
    int line = 0, rc = 0;
    while (rc == 0 && fgets(ln, sizeof ln, f)) {
        line++;
        if (!strchr(ln, '\n') && !feof(f)) {
            printf("FAIL input %s:%d: line too long\n", path, line);
            rc = -1;
            break;
        }
        rc = input_parse_line(ln, line, path);
    }
    if (ferror(f)) rc = -1;
    fclose(f);
    if (rc) printf("FAIL input %s:%d: invalid or oversized script\n", path, line);
    return rc;
}

/* Optional live ordinary-input channel. No guest state is changed here:
 * complete lines append the same WM_* steps as --input. The game continues
 * while no input is available; this is not a simulation pause/checkpoint.
 * input_peek runs under the USER32 lock, so reads MUST be nonblocking and
 * each poll is limited even if a writer floods comments or partial lines. */
static int g_input_fd = -1;
static char g_input_line[256];
static size_t g_input_length;
static unsigned g_input_line_number;

static int input_stream_open(int fd) {
    struct stat st;
    int flags = fcntl(fd, F_GETFL);
    if (g_input_fd >= 0 || flags < 0 || (flags & O_ACCMODE) == O_WRONLY ||
        fstat(fd, &st) || !S_ISFIFO(st.st_mode) ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
        return -1;
    g_input_fd = fd;
    g_input_length = 0;
    g_input_line_number = 0;
    return 0;
}

static void input_stream_close(const char *status) {
    emit("INPUT-STREAM %s line=%u steps=%u\n", status,
         g_input_line_number, g_in_count);
    close(g_input_fd);
    g_input_fd = -1;
    g_input_length = 0;
}

static void input_stream_poll(void) {
    if (g_input_fd < 0 || g_in_pos != g_in_count) return;
    for (unsigned budget = 0; budget < 256; budget++) {
        char ch;
        ssize_t n = read(g_input_fd, &ch, 1);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return;
            input_stream_close("error-read");
            return;
        }
        if (n == 0) {
            input_stream_close(g_input_length ? "error-incomplete-eof" : "eof");
            return;
        }
        if (ch == '\n') {
            g_input_line[g_input_length] = 0;
            g_input_length = 0;
            g_input_line_number++;
            uint32_t before = g_in_count;
            if (input_parse_line(g_input_line, (int)g_input_line_number,
                                 "--input-fd")) {
                input_stream_close("error-invalid-or-oversized");
                return;
            }
            if (g_in_count != before) {
                emit("INPUT-STREAM accepted line=%u added=%u steps=%u\n",
                     g_input_line_number, g_in_count - before, g_in_count);
                return;
            }
            continue;
        }
        if (ch == 0 || g_input_length == sizeof g_input_line - 1) {
            input_stream_close(ch == 0 ? "error-nul" : "error-line-too-long");
            return;
        }
        g_input_line[g_input_length++] = ch;
    }
}

static void input_shot(const in_step *s) {
    char name[128];
    snprintf(name, sizeof name, "%02u-%.48s.ppm", g_shot_seq++, s->text);
    if (g_shot_dir < 0) {
        emit("INPUT-SHOT %s skipped (no shot directory)\n", name);
        return;
    }
    int fd = openat(g_shot_dir, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW,
                    0600);
    if (fd < 0) {
        emit("INPUT-SHOT %s failed errno=%d\n", name, errno);
        return;
    }
    int32_t w = 0, h = 0;
    uint32_t count = 0;
    int ok;
    if (g_d2gfx_native) {
        static d2r_d2gfx_info gi;
        d2r_d2gfx_get_info(&gi);
        ok = native_ppm(fd, &gi);
        w = (int32_t)gi.width;
        h = (int32_t)gi.height;
        count = gi.presents;
    } else {
        ok = capture_ppm(fd, &w, &h, &count);
    }
    close(fd);
    emit("INPUT-SHOT %s %s width=%d height=%d present=%u\n", name,
         ok > 0 ? "written" : ok < 0 ? "empty" : "failed", w, h, count);
}

/* ---- programmatic game control (docs/fleet/GAME_CONTROL_API.md) -----------
 * The pinned LoD 1.14b Game.exe addresses. Every row was pinned this session
 * against the verified corpus binary (priv/game/1.14b/PC/Game.exe, the one
 * the loader boots) and cross-checked against the d2bs 1.14d pointers (the
 * uniform .data shift is -0x7f78, anchored on ClickMap's own blocked-flag
 * pair 0x7a5264->0x79d2ec) and against the binary's own decompiled bodies:
 *   0x45e4a0 D2CLIENT_ClickMap  __fastcall(flag->ECX, x->EDX, y, type)
 *           its first callee (0x456730) re-adds the viewport globals and
 *           calls AbsScreenToMap — inverting exactly the wrapper arithmetic
 *           below (d2bs Core.cpp ClickMap, verified line-by-line here)
 *   0x6446c0 D2COMMON_MapToAbsScreen (long*, long*): x'=(x-y)*16, y'=(x+y)*8
 *   0x644960 D2COMMON_AbsScreenToMap (referenced by 0x456730)
 *   0x79d294 ViewportX (read by 0x456700 = d2bs GetMouseXOffset 0x45afc0)
 *   0x79d290 ViewportY (read by 0x4566f0 = d2bs GetMouseYOffset 0x45afb0)
 *   0x79d29c camera Z (0x456730 computes ViewportX - Z)
 *   0x79eb38/0x79eb34 mouse X/Y (the mir-verified IngameMousePosition pair;
 *           equals d2bs MouseX/Y 0x7a6ab0/0x7a6aac under the same shift)
 *   0x7986e8 AlwaysRun (d2bs 0x7a0660; xref shape = the options toggle)
 * All four functions are in the lifted dispatch table (targets.o), so
 * d2r_call_guest runs them lifted. */
#define CTL_CLICKMAP        0x45e4a0u
#define CTL_MAPTOABSSCREEN  0x6446c0u
#define CTL_VIEWPORT_X      0x79d294u
#define CTL_VIEWPORT_Y      0x79d290u
#define CTL_MOUSE_X         0x79eb38u
#define CTL_MOUSE_Y         0x79eb34u
#define CTL_ALWAYS_RUN      0x7986e8u
/* Scratch slot for pointer arguments: 16 bytes at the top of the committed
 * 1 MiB main stack, ABOVE the initial ESP (0x2ff000) — guest pushes grow
 * down, so the guest never writes this page (d2r_thread_setup_main commits
 * [0x200000, 0x300000)). */
#define CTL_SCRATCH         0x002ff800u
#define CTL_SCRATCH_SPAN    16u

/* Version-selected runtime game-control addresses (1.14b default; 1.14d via
 * --game-version 1.14d or auto-detected from 1.14d entry 0x00682985).
 * Verified against tools/fleet/game_control_addrs.py (50/50 body-verified). */
typedef struct ctl_addrs {
    const char *version;
    uint32_t    click_map;
    uint32_t    map_to_abs_screen;
    uint32_t    viewport_y;         /* Y FIRST in memory: +0=Y, +4=X */
    uint32_t    viewport_x;
    uint32_t    mouse_x;
    uint32_t    mouse_y;
    uint32_t    always_run;
    uint32_t    click_map_blocked;
} ctl_addrs;

static const ctl_addrs g_ctl_114b = {
    .version           = "1.14b",
    .click_map         = CTL_CLICKMAP,
    .map_to_abs_screen = CTL_MAPTOABSSCREEN,
    .viewport_y        = CTL_VIEWPORT_Y,
    .viewport_x        = CTL_VIEWPORT_X,
    .mouse_x           = CTL_MOUSE_X,
    .mouse_y           = CTL_MOUSE_Y,
    .always_run        = CTL_ALWAYS_RUN,
    .click_map_blocked = 0x0079d2ecu,
};

static const ctl_addrs g_ctl_114d = {
    .version           = "1.14d",
    .click_map         = 0x00462d00u,
    .map_to_abs_screen = 0x00643260u,
    .viewport_y        = 0x007a5208u, /* Y FIRST in memory: +0=Y, +4=X */
    .viewport_x        = 0x007a520cu,
    .mouse_x           = 0x007a6ab0u,
    .mouse_y           = 0x007a6aacu,
    .always_run        = 0x007a0660u,
    .click_map_blocked = 0x007a5264u,
};

static const ctl_addrs *g_ctl = &g_ctl_114b;

static int ctl_can(uint32_t addr, uint32_t len, int prot) {
    d2r_memory *m = d2r_dispatch_memory();
    return m && d2r_mem_can_access(m, addr, len, prot);
}

static void ctl_do_read(const in_step *s) {
    d2r_memory *m = d2r_dispatch_memory();
    if (!m || !d2r_mem_can_access(m, s->addr, s->mlen, D2R_PROT_READ)) {
        emit("MEM-ERR addr=%08x len=%u op=read reason=not-accessible\n",
             s->addr, s->mlen);
        return;
    }
    const uint8_t *p = d2r_mem_host_ptr(m, s->addr, s->mlen);
    if (!p) {
        emit("MEM-ERR addr=%08x len=%u op=read reason=no-host-ptr\n",
             s->addr, s->mlen);
        return;
    }
    for (uint32_t off = 0; off < s->mlen; off += 48u) {
        uint32_t n = s->mlen - off > 48u ? 48u : s->mlen - off;
        char hex[96 + 1];
        for (uint32_t i = 0; i < n; i++)
            snprintf(hex + 2 * i, 3, "%02x", p[off + i]);
        emit("MEM addr=%08x len=%u hex=%s\n", s->addr + off, n, hex);
    }
}

static void ctl_do_write(const in_step *s) {
    d2r_memory *m = d2r_dispatch_memory();
    if (!m || !d2r_mem_can_access(m, s->addr, s->mlen,
                                  D2R_PROT_READ | D2R_PROT_WRITE)) {
        emit("MEM-ERR addr=%08x len=%u op=write reason=not-accessible\n",
             s->addr, s->mlen);
        return;
    }
    uint8_t *p = d2r_mem_host_ptr(m, s->addr, s->mlen);
    if (!p) {
        emit("MEM-ERR addr=%08x len=%u op=write reason=no-host-ptr\n",
             s->addr, s->mlen);
        return;
    }
    memcpy(p, s->mbytes, s->mlen);
    emit("MEMW addr=%08x len=%u\n", s->addr, s->mlen);
}

static void ctl_do_call(const in_step *s) {
    d2r_cpu *c = d2r_current_cpu();
    if (!c) {
        emit("CALLGUEST-ERR addr=%08x reason=no-guest-thread\n", s->addr);
        return;
    }
    uint32_t eax = d2r_call_guest(c, s->addr, s->nargs ? s->args : NULL,
                                  s->nargs);
    emit("CALLGUEST addr=%08x args=%u eax=%08x\n", s->addr, s->nargs, eax);
}

/* callf ADDR A1 [A2 ...]: the MSVC __fastcall shape — args[0] rides ECX,
 * args[1] rides EDX, args[2..] go to the guest stack (caller-cleanup;
 * d2r_call_guest restores ESP either way). This is how the game's own
 * unit accessors are reached: GetPlayerUnit()/GetUnitX(pUnit)/GetUnitY. */
static void ctl_do_callf(const in_step *s) {
    d2r_cpu *c = d2r_current_cpu();
    if (!c) {
        emit("CALLGUESTF-ERR addr=%08x reason=no-guest-thread\n", s->addr);
        return;
    }
    if (s->nargs < 1) {
        /* no-arg fastcall (GetPlayerUnit): zero the arg registers so the
         * call is deterministic */
        d2r_reg_put(c, D2R_REG_ECX, 4, 0u);
        d2r_reg_put(c, D2R_REG_EDX, 4, 0u);
    } else {
        d2r_reg_put(c, D2R_REG_ECX, 4, s->args[0]);
        d2r_reg_put(c, D2R_REG_EDX, 4, s->nargs > 1 ? s->args[1] : 0u);
    }
    uint32_t stack_args = s->nargs > 2u ? (uint32_t)s->nargs - 2u : 0u;
    uint32_t eax = d2r_call_guest(c, s->addr,
                                  stack_args ? s->args + 2 : NULL,
                                  stack_args);
    emit("CALLGUESTF addr=%08x ecx=%08x args=%u eax=%08x\n",
         s->addr, s->args[0], s->nargs, eax);
}

static uint32_t ctl_load32(uint32_t addr) {
    d2r_memory *m = d2r_dispatch_memory();
    uint32_t v = 0;
    if (m && d2r_mem_can_access(m, addr, 4, D2R_PROT_READ))
        memcpy(&v, d2r_mem_host_ptr(m, addr, 4), 4);
    return v;
}

/* walk_to(world_x, world_y): the game's own projection computes the exact
 * viewport-relative screen point for the world cell, then the walk order
 * is delivered as ORDINARY input messages (move + left down + left up) so
 * the game's own WndProc click pipeline resolves walk-vs-interact and its
 * pathfinder does the movement — the identical mechanism as a real click,
 * with none of our screen calibration (runs 12-22's blocker).
 *
 * Why not calling the ClickMap dispatcher directly (runs 28-30): the
 * dispatcher is the click-STATE machine — its guard is the click-mode
 * table FUN_0044eef0 (table[flag], 0x79a848: run31 measured table[0]=1,
 * table[1..5]=0) and its case handlers run on the global click state
 * (ESI), so a synthetic dispatch with register-passed args does not
 * reproduce a real click's state transitions (the down ran, the hero
 * walked to whichever NPC stood at/near the resolved point, and the up
 * was refused every time: eax1=0 in runs 29/30/31). The WndProc path
 * needs no state surgery: the messages ARE the real input. */
static void ctl_do_walkto(const in_step *s) {
    d2r_memory *m = d2r_dispatch_memory();
    d2r_cpu *c = d2r_current_cpu();
    if (!m || !c) {
        emit("WALKTO-ERR reason=no-guest-context\n");
        return;
    }
    if (!ctl_can(g_ctl->map_to_abs_screen, 16, D2R_PROT_READ) ||
        !ctl_can(g_ctl->viewport_y, 16, D2R_PROT_READ)) {
        emit("WALKTO-ERR reason=pinned-range-not-accessible\n");
        return;
    }
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    if (esp < 0x100u || !ctl_can(esp - 0x100u, 0x100u,
                                 D2R_PROT_READ | D2R_PROT_WRITE)) {
        emit("WALKTO-ERR reason=stack-window-not-accessible\n");
        return;
    }
    /* 1. the game's own world->absolute-screen projection: the pair rides
     *    the stack with the call; the pointer args reference it. */
    uint32_t pargs[4] = {esp - 8u, esp - 4u,
                         (uint32_t)s->wx, (uint32_t)s->wy};
    d2r_call_guest(c, g_ctl->map_to_abs_screen, pargs, 4);
    int32_t sx = (int32_t)ctl_load32(esp - 8u);
    int32_t sy = (int32_t)ctl_load32(esp - 4u);
    /* 2. viewport-relative (what a real WM click carries; ClickMap's own
     *    first callee re-adds these and un-projects with AbsScreenToMap). */
    sx -= (int32_t)ctl_load32(g_ctl->viewport_x);
    sy -= (int32_t)ctl_load32(g_ctl->viewport_y);
    /* 3. deliver as ordinary input: move, left down, settle, left up. */
    in_step *st = in_push(IN_MSG, s->line, "walkto-move");
    if (st) {
        st->msg = D2R_WM_MOUSEMOVE;
        st->wparam = 0;
        st->x = sx;
        st->y = sy;
        st->moves = 1;
        st->lparam = (uint32_t)(sy & 0xFFFF) << 16 | (uint32_t)(sx & 0xFFFF);
    }
    st = in_push(IN_MSG, s->line, "walkto-down");
    if (st) {
        st->msg = D2R_WM_LBUTTONDOWN;
        st->wparam = D2R_MK_LBUTTON;
        st->x = sx;
        st->y = sy;
        st->moves = 1;
        st->lparam = (uint32_t)(sy & 0xFFFF) << 16 | (uint32_t)(sx & 0xFFFF);
        g_in_last_down_x = sx;      /* a later bare lu releases here */
        g_in_last_down_y = sy;
        g_in_have_down = 1;
    }
    st = in_push(IN_WAIT_PRESENTS, s->line, "walkto-click-delay");
    if (st) st->n = 3;
    st = in_push(IN_MSG, s->line, "walkto-up");
    if (st) {
        st->msg = D2R_WM_LBUTTONUP;
        st->wparam = 0;
        st->x = sx;
        st->y = sy;
        st->moves = 1;
        st->lparam = (uint32_t)(sy & 0xFFFF) << 16 | (uint32_t)(sx & 0xFFFF);
    }
    emit("WALKTO wx=%d wy=%d sx=%d sy=%d queued=input-click\n",
         s->wx, s->wy, sx, sy);
}

static void ctl_do_target(const in_step *s) {
    d2r_game_target_set((d2r_game_target_mode)s->n, s->addr, s->mlen);
    unsigned type = 0;
    uint32_t id = 0;
    int mode = d2r_game_target_get(&type, &id);
    emit("TARGET mode=%d type=%u id=%u ready=%d answers=%llu\n", mode, type, id,
         d2r_game_target_ready(), (unsigned long long)d2r_game_target_answers());
}

static void ctl_do_snap(const in_step *s) {
    static d2r_game_snapshot snap;       /* message-pump thread only */
    static const char *const roles[D2R_GAME_ROLE_COUNT] = {
        "none", "enemy", "npc", "item", "object", "exit", "player"};
    if (!d2r_game_snapshot_read(d2r_game_read_memory, d2r_dispatch_memory(), &snap)) {
        emit("SNAP in_game=0 screen=%ux%u\n", snap.screen_w, snap.screen_h);
        return;
    }
    for (unsigned i = 0; i < snap.unit_count; i++) {
        const d2r_game_unit *u = &snap.units[i];
        if (!s->n && u->role == D2R_GAME_ROLE_NONE) continue;
        emit("SNAP-UNIT type=%u class=%u id=%u mode=%u role=%s flags=%08x "
             "world=%d,%d screen=%d,%d dist=%u\n", u->type, u->klass, u->id, u->mode,
             roles[u->role], u->flags, u->wx >> 16, u->wy >> 16, u->sx, u->sy, u->dist);
    }
    emit("SNAP in_game=1 screen=%ux%u ui=%010llx hero=%u world=%d,%d screen=%d,%d "
         "mode=%u level=%u side=%u hover=%u/%u/%u hover_item=%u cursor_item=%u "
         "mouse=%d,%d units=%u dropped=%u\n", snap.screen_w, snap.screen_h,
         (unsigned long long)snap.ui, snap.hero.id, snap.hero.wx >> 16,
         snap.hero.wy >> 16, snap.hero.sx, snap.hero.sy, snap.hero.mode, snap.level,
         snap.panel_side, snap.hover_active, snap.hover_type, snap.hover_id,
         snap.hover_item, snap.cursor_item, snap.mouse_x, snap.mouse_y,
         snap.unit_count, snap.dropped);
}

/* user32 backend: called by the shim (holding its lock) on the thread that
 * pumps messages. Never re-enters user32. */
static void in_advance(void) {
    if (++g_in_pos == g_in_count)
        emit("INPUT done steps=%u presents=%u\n", g_in_count, cur_presents());
}

static int input_peek(void *user, d2r_user32_msg *out, int remove) {
    (void)user;
    input_stream_poll();
    while (g_in_pos < g_in_count) {
        in_step *s = &g_in[g_in_pos];
        if (s->kind == IN_WAIT_PRESENTS || s->kind == IN_WAIT_MS) {
            uint32_t now = s->kind == IN_WAIT_MS ? d2r_GetTickCount()
                                                 : cur_presents();
            if (!g_in_started) { g_in_base = now; g_in_started = 1; }
            if (now - g_in_base < s->n) return 0;
            g_in_started = 0;
            in_advance();
            continue;
        }
        if (s->kind == IN_MSG && !remove) {
            memset(out, 0, sizeof *out);
            out->message = s->msg;
            out->wparam = s->wparam;
            out->lparam = s->lparam;
            out->time = d2r_GetTickCount();
            out->pt_x = s->moves ? s->x : g_in_x;
            out->pt_y = s->moves ? s->y : g_in_y;
            return 1;
        }
        emit("INPUT %u line=%d %s presents=%u\n", g_in_pos, s->line,
             s->kind == IN_SHOT ? "shot" : s->text, cur_presents());
        in_step cur = *s;
        s = &cur;
        in_advance();
        if (s->kind == IN_SHOT) { input_shot(s); continue; }
        if (s->kind == IN_LOG) continue;
        if (s->kind == IN_STOP) { request_stop(); continue; }
        if (s->kind == IN_MEM_READ) { ctl_do_read(s); continue; }
        if (s->kind == IN_MEM_WRITE) { ctl_do_write(s); continue; }
        if (s->kind == IN_GUEST_CALL) { ctl_do_call(s); continue; }
        if (s->kind == IN_GUEST_CALLF) { ctl_do_callf(s); continue; }
        if (s->kind == IN_WALKTO) { ctl_do_walkto(s); continue; }
        if (s->kind == IN_TARGET) { ctl_do_target(s); continue; }
        if (s->kind == IN_SNAP) { ctl_do_snap(s); continue; }
        if (s->moves) {
            g_in_x = s->x;
            g_in_y = s->y;
            g_in_have_pos = 1;
        }
        memset(out, 0, sizeof *out);
        out->message = s->msg;
        out->wparam = s->wparam;
        out->lparam = s->lparam;
        out->time = d2r_GetTickCount();
        out->pt_x = g_in_x;
        out->pt_y = g_in_y;
        return 1;
    }
    return 0;
}

static int input_cursor(void *user, int *x, int *y) {
    (void)user;
    if (!g_in_have_pos) return 0;
    *x = g_in_x;
    *y = g_in_y;
    return 1;
}

static const d2r_user32_backend g_input_backend = {
    .peek_message = input_peek,
    .get_cursor_pos = input_cursor,
};

/* The final frame: the last captured GDI present (see capture_present), or
 * the native driver's framebuffer. */
static void dump_frame(void) {
    int fd = g_frame_fd;
    g_frame_fd = -1;
    if (g_d2gfx_native) {
        int done = dump_native_frame(fd);
        if (fd < 0) return;
        if (done) { close(fd); return; }
    }
    if (fd < 0) return;
    int32_t w = 0, h = 0;
    uint32_t count = 0;
    int ok = capture_ppm(fd, &w, &h, &count);
    close(fd);
    if (ok < 0)
        emit("FRAME none\n");
    else
        emit("FRAME %s width=%d height=%d presents=%u source=gdi-present\n",
             ok ? "written" : "failed", w, h, count);
}

/* trylock: a trap or signal may arrive while a thread holds the lock. The
 * trace file is only written under it, so it is flushed only when held.
 * `wait_ms` > 0 (watchdog thread only, never a signal/trap context on the
 * holder's own thread) retries for that long: the holder keeps running and
 * releases the lock within one import call. */
static void dump_tail(int wait_ms) {
    int locked = pthread_mutex_trylock(&g_ring_lock) == 0;
    for (int i = 0; !locked && i < wait_ms; i++) {
        struct timespec ts = {0, 1000L * 1000L};
        nanosleep(&ts, NULL);
        locked = pthread_mutex_trylock(&g_ring_lock) == 0;
    }
    uint64_t n = atomic_load(&g_seq);
    uint64_t first = n > BOOT_RING ? n - BOOT_RING : 0;
    for (uint64_t q = first; locked && q < n; q++) {
        const boot_call *r = &g_ring[q % BOOT_RING];
        if (r->seq != q) continue;
        char lab[112], args[64], eax[16];
        slot_label(&g_slots[r->slot], lab, sizeof lab);
        fmt_args(args, sizeof args, r->args, r->nargs);
        if (r->done)
            snprintf(eax, sizeof eax, "%08x", r->eax);
        else
            snprintf(eax, sizeof eax, "pending");
        emit("LAST %llu %s ret=%08x args=%s ret_eax=%s\n",
             (unsigned long long)q, lab, r->ret_addr, args, eax);
    }
    if (locked) {
        if (g_trace) fflush(g_trace);
        pthread_mutex_unlock(&g_ring_lock);
    } else {
        emit("WARN ring details omitted; trace file not flushed (ring lock busy at report time)\n");
    }
    for (uint32_t i = 0; i < g_slot_count; i++) {
        unsigned long k = atomic_load(&g_slots[i].calls);
        if (!k) continue;
        char lab[112];
        slot_label(&g_slots[i], lab, sizeof lab);
        emit("COUNT %s %lu\n", lab, k);
    }
    if (g_wa_va_commit)
        emit("WORKAROUND-STATS virtualalloc-null-commit applied=%lu\n",
             atomic_load(&g_wa_va_commit_hits));
    if (g_wa_mkdir)
        emit("WORKAROUND-STATS createdirectory-already-exists applied=%lu\n",
             atomic_load(&g_wa_mkdir_hits));
    if (g_paths) {
        if (pthread_mutex_trylock(&g_paths_lock) == 0) {
            fflush(g_paths);
            emit("PATHS lines=%llu%s\n", (unsigned long long)g_paths_lines,
                 g_paths_lines >= g_paths_max ? " (capped)" : "");
            pthread_mutex_unlock(&g_paths_lock);
        } else {
            emit("WARN path log not flushed (lock busy at report time)\n");
        }
    }
    if (g_in_count)
        emit("INPUT-STATS steps=%u executed=%u\n", g_in_count, g_in_pos);
    if (g_report_extra) g_report_extra();
    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    emit("STATS import_calls=%llu shim_calls=%llu unresolved=%llu\n",
         (unsigned long long)n, (unsigned long long)st.shim_calls,
         (unsigned long long)st.unresolved);
}

/* Claim the single first report. Returns 1 for the winner. */
static int claim(int code) {
    int expected = 0;
    /* Mark an attempt before publishing: reentry here must never wait on
     * this interrupted thread. Claim and exit code are one atomic value. */
    sig_atomic_t previous = t_reporting;
    t_reporting = 1;
    if (!atomic_compare_exchange_strong(&g_report, &expected, code + 1)) {
        t_reporting = previous;
        return 0;
    }
    return 1;
}

static void report_published(void) {
    atomic_fetch_or(&g_report, REPORT_PUBLISHED);
}

/* The winner's report is complete; the caller exits right after. */
static void report_done(void) {
    emit("END\n");
    atomic_store(&g_done, 1);
}

/* A trap or fatal signal after the first report was claimed: never a
 * second BLOCKER. On another thread, wait (bounded; nanosleep is
 * async-signal-safe) for the winner to finish; then exit with the winner's
 * code, or with `own` if the winner was RESULT/EXIT (code 0). */
static _Noreturn void late(int own, const char *line) {
    emit("%s", line);
    if (!t_reporting) {
        struct timespec ts = {0, 10L * 1000L * 1000L};
        for (int i = 0; i < 500 && !atomic_load(&g_done); i++)
            nanosleep(&ts, NULL);
    }
    int state = atomic_load(&g_report);
    if (!(state & REPORT_PUBLISHED))
        emit("WARN first report interrupted before publication; diagnostics incomplete\n");
    int code = (state & 0xff) - 1;
    _exit(code ? code : own);
}

static void on_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    char where[160];
    d2r_dispatch_describe(pc, where, sizeof where);
    if (!claim(3)) {
        char line[400];
        snprintf(line, sizeof line, "LATE kind=cpu-trap pc=%08x where=%s "
                 "what=%s\n", pc, where, what ? what : "?");
        late(3, line);
    }
    emit("BLOCKER kind=cpu-trap pc=%08x where=%s what=%s\n", pc, where,
         what ? what : "?");
    report_published();
    dump_tail(0);
    report_done();
    _exit(3);
}

static void on_mem_trap(const d2r_trap_info *t, void *user) {
    (void)user;
    char where[160];
    d2r_dispatch_describe(t->pc, where, sizeof where);
    if (!claim(3)) {
        char line[400];
        snprintf(line, sizeof line, "LATE kind=memory-trap pc=%08x where=%s "
                 "addr=%08x width=%u what=%s\n", t->pc, where, t->addr,
                 t->width, t->what ? t->what : "?");
        late(3, line);
    }
    emit("BLOCKER kind=memory-trap pc=%08x where=%s addr=%08x width=%u "
         "what=%s\n", t->pc, where, t->addr, t->width,
         t->what ? t->what : "?");
    report_published();
    dump_tail(0);
    report_done();
    _exit(3);
}

static void on_signal(int sig) {
    if (!claim(5)) {
        char line[64];
        snprintf(line, sizeof line, "LATE kind=signal sig=%d\n", sig);
        late(5, line);
    }
    emit("BLOCKER kind=signal sig=%d\n", sig);
    report_published();
    dump_tail(0);
    report_done();
    _exit(5);
}

/* Timeout watchdog: a separate thread, so the report never interrupts a
 * guest thread inside the ring lock (an alarm signal did, and then had to
 * omit every LAST record). Losing the claim means another report is in
 * progress; its winner finishes and exits. */
static pthread_mutex_t g_wd_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_wd_cond = PTHREAD_COND_INITIALIZER;
static int             g_stop_req;

/* "stop" input step (USER32 thread, under the USER32 lock): only signals. */
static void request_stop(void) {
    pthread_mutex_lock(&g_wd_lock);
    g_stop_req = 1;
    pthread_cond_signal(&g_wd_cond);
    pthread_mutex_unlock(&g_wd_lock);
}

static void *watchdog(void *arg) {
    (void)arg;
    struct timespec due;
    clock_gettime(CLOCK_REALTIME, &due);
    due.tv_sec += (time_t)g_timeout_s;
    int timed_out = 0;
    pthread_mutex_lock(&g_wd_lock);
    while (!g_stop_req && !timed_out) {
        if (g_timeout_s)
            timed_out = pthread_cond_timedwait(&g_wd_cond, &g_wd_lock, &due) == ETIMEDOUT;
        else
            pthread_cond_wait(&g_wd_cond, &g_wd_lock);
    }
    int stop = g_stop_req;
    pthread_mutex_unlock(&g_wd_lock);
    if (stop) {
        if (!claim(6)) return NULL;
        emit("STOP requested by=input\n");
        report_published();
        session_teardown("stop");
        dump_tail(2000);
        dump_frame();
        report_done();
        _exit(g_teardown_ok ? 6 : 7);
    }
    if (!claim(4)) return NULL;
    emit("BLOCKER kind=timeout seconds=%u\n", g_timeout_s);
    report_published();
    session_teardown("timeout");
    dump_tail(2000);
    dump_frame();
    report_done();
    _exit(4);
}

/* atexit: a guest exit() inside an adapter, or main's own return. */
static void on_exit_report(void) {
    if (!claim(0)) {
        if (t_reporting) return;    /* main's RESULT report is complete */
        late(0, "LATE kind=process-exit\n");
    }
    const boot_call *r = t_inflight;
    char lab[112] = "-", args[64] = "";
    if (r) {
        slot_label(&g_slots[r->slot], lab, sizeof lab);
        fmt_args(args, sizeof args, r->args, r->nargs);
    }
    emit("EXIT process-exit in=%s args=%s\n", lab, args);
    report_published();
    session_teardown("process-exit");
    dump_tail(0);
    dump_frame();
    report_done();
}

/* Bounded prerequisite, enabled only by the runner's explicit build option.
 * This owner has NO guest-start API. Its only external producer is the real
 * watchdog below. A running guest needs an independently proven stop boundary.
 * Binding owns output close; Apple remains audio-unconfigured. */
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
#include "game_media_session.h"

typedef struct boot_media {
    d2r_memory *memory;
    d2r_pe_image *image;
    d2r_game_media_session *owner;
    d2r_apple_lifecycle *life;
    d2r_apple_controls controls;
    d2r_apple_user32_input input;
    d2r_mock_video video;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t watchdog;
    int sync_ready, watchdog_started, stop, fenced, gfx;
    unsigned seconds;
} boot_media;

static void *boot_media_watchdog(void *user) {
    boot_media *b = user;
    struct timespec end;
    clock_gettime(CLOCK_REALTIME, &end);
    end.tv_sec += b->seconds;
    pthread_mutex_lock(&b->lock);
    int rc = 0;
    while (!b->stop && !rc)
        rc = pthread_cond_timedwait(&b->wake, &b->lock, &end);
    int expired = !b->stop;
    pthread_mutex_unlock(&b->lock);
    if (expired) {
        /* Process containment only: NEVER clean retirement. */
        emit("FAIL media watchdog rc=%d; fatal exit, resources not retired\n", rc);
        _exit(4);
    }
    return NULL;
}
static d2r_apple_completion_status boot_media_fence(void *user) {
    boot_media *b = user;
    if (b->fenced) return D2R_APPLE_COMPLETION_READY;
    if (b->sync_ready) {
        pthread_mutex_lock(&b->lock);
        b->stop = 1; /* closes this owner's producer admission */
        pthread_cond_broadcast(&b->wake);
        pthread_mutex_unlock(&b->lock);
    }
    if (b->watchdog_started) {
        if (pthread_join(b->watchdog, NULL)) return D2R_APPLE_COMPLETION_FAILED;
        b->watchdog_started = 0;
    }
    b->fenced = 1;
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status boot_media_release(void *user) {
    boot_media *b = user;
    if (!b->fenced) return D2R_APPLE_COMPLETION_FAILED;
    if (b->gfx) {
        d2r_d2gfx_uninstall(b->memory); /* union still owned by composition */
        d2r_d2gfx_set_backend(NULL);
        b->gfx = 0;
    }
    return D2R_APPLE_COMPLETION_READY;
}
static d2r_apple_completion_status boot_media_resources(void *user) {
    boot_media *b = user;
    if (!b->fenced || b->gfx || d2r_dispatch_memory())
        return D2R_APPLE_COMPLETION_FAILED;
    if (b->image) {
        if (d2r_pe_destroy(b->image)) return D2R_APPLE_COMPLETION_PENDING;
        b->image = NULL;
    }
    if (b->memory) {
        if (d2r_mem_destroy(b->memory)) return D2R_APPLE_COMPLETION_PENDING;
        if (g_mem == b->memory) g_mem = NULL;
        b->memory = NULL;
    }
    if (b->life) { d2r_apple_lifecycle_destroy(b->life); b->life = NULL; }
    if (b->sync_ready) {
        pthread_cond_destroy(&b->wake);
        pthread_mutex_destroy(&b->lock);
        b->sync_ready = 0;
    }
    return D2R_APPLE_COMPLETION_READY;
}
static int boot_media_abort(boot_media *b, char *error, size_t size) {
    if (b->owner) {
        int rc = d2r_game_media_session_abort_unstarted(b->owner, error, size);
        if (rc != 1) return rc;
        return d2r_game_media_session_destroy(&b->owner) ? 1 : -2;
    }
    /* prepare may fail before acquiring a runtime owner. */
    if (boot_media_fence(b) != D2R_APPLE_COMPLETION_READY ||
        boot_media_release(b) != D2R_APPLE_COMPLETION_READY) return -2;
    return boot_media_resources(b) == D2R_APPLE_COMPLETION_READY ? 1 : 0;
}
static int boot_media_prepare(boot_media *b, const d2r_game_launch_spec *launch,
    const d2r_dsound_output_hooks *output, void *output_user, int native_gfx,
    unsigned seconds, char *error, size_t size) {
    /* b is single-use and must survive all pending/failed cleanup attempts. */
    b->life = d2r_apple_lifecycle_create(NULL, NULL);
    if (!b->life) return 0;
    d2r_apple_user32_input_init(&b->input, &b->controls, NULL, NULL, NULL);
    if (pthread_mutex_init(&b->lock, NULL)) return 0;
    if (pthread_cond_init(&b->wake, NULL)) {
        pthread_mutex_destroy(&b->lock);
        return 0;
    }
    b->sync_ready = 1;
    d2r_game_media_session_config config = {
        .memory=b->memory, .image=b->image, .launch=launch,
        .destination=d2r_video_mock(&b->video), .max_pixels=1,
        .lifecycle=b->life, .input=&b->input,
        .approval=D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED,
        .output=output, .output_user=output_user,
        .hooks={boot_media_fence, boot_media_release, boot_media_resources, b}
    };
    if (!d2r_game_media_session_prepare(&b->owner, &config, error, size)) return 0;
    if (native_gfx) {
        const d2r_game_launch_spec *spec = d2r_game_media_session_spec(b->owner);
        if (d2r_d2gfx_install(b->memory, spec->targets, spec->target_count,
                             D2R_D2GFX_MODES_DEFAULT) < 0) return 0;
        b->gfx = 1;
        d2r_d2gfx_set_backend(d2r_video_mock(&b->video));
    }
    b->seconds = seconds;
    if (seconds) {
        if (pthread_create(&b->watchdog, NULL, boot_media_watchdog, b)) return 0;
        b->watchdog_started = 1;
    }
    return 1;
}
#endif

/* ---- main ------------------------------------------------------------------- */

static void usage(void) {
    fprintf(stderr,
        "usage: boot_probe --image Game.exe [--entry HEX] [--arg HEX]...\n"
        "                  [--cmdline STR] [--module-path STR] [--root DIR]\n"
        "                  [--timeout SEC] [--trace FILE] [--trace-max N]\n"
        "                  [--frame-fd FD] [--d2gfx game|native]\n"
        "                  [--paths-fd FD] [--reg-log-fd FD] [--reg SPEC]...\n"
        "                  [--cwd WINPATH] [--input FILE] [--input-fd FD] [--shot-dir-fd FD]\n"
        "                  [--workaround virtualalloc-null-commit|\n"
        "                                createdirectory-already-exists]...\n"
        "                  [--winsock offline|real] [--winsock-allow LIST]\n"
        "                  [--winsock-log-fd FD] [--preflight-only]\n"
        "                  [--allow-unused DLL![name|#ord]|DLL|lane=name]...\n"
        "                  [--require-bound core|all] [--required-imports FILE]\n"
        "                  [--require-levels] [--fail-on-override]\n"
        "                  [--game-version 1.14b|1.14d]\n"
        "note: at most %u --arg dwords; more is a usage error, never a silent drop\n",
        (unsigned)D2R_SHIM_MAX_ARGS);
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
    fprintf(stderr, "opt-in prerequisite: --media-preflight --preflight-only\n"
                    "  --media-pe-sha256 SHA --media-closure-sha256 SHA\n"
                    "  --module-path WINPATH --cwd WINPATH --root DIR\n"
                    "  runner-verified frozen inputs only; output=none; no guest entry\n");
#endif
}

static int parse_u32(const char *s, uint32_t *out) {
    char *end;
    unsigned long v = strtoul(s, &end, 0);
    if (!*s || *end || v > 0xFFFFFFFFul) return -1;
    *out = (uint32_t)v;
    return 0;
}

/* ---- rule 2: registered-but-unreferenced aborts at load -------------------
 * After the lane loop the preflight walk marks the g_slots entry of every
 * IAT thunk of the image; a registration no thunk references is printed as
 * UNUSED and fails the run before PREFLIGHT, in the same pre-guest
 * setup-failure class as the winsock ordering checks (HLE_AUDIT rule 2).
 * --allow-unused SPEC (repeatable) keeps a deliberate speculative
 * registration honest: SPEC is DLL![name|#ord] (exact name, like the
 * registry), a bare DLL (every import of it), or lane=<name> (every
 * registration of that lane — the census lanes register beyond the 1.14b
 * IAT by design). A waived slot prints as "UNUSED ... allowed" and never
 * counts toward the FAIL. */
static uint8_t     g_slot_referenced[BOOT_SLOTS];
static const char *g_allow_unused[64];
static uint32_t    g_nallow_unused;

static void mark_referenced(const char *key, const char *name, uint32_t ord) {
    for (uint32_t i = 0; i < g_slot_count; i++) {
        boot_slot *s = &g_slots[i];
        if (strcasecmp(s->dll, key)) continue;
        if (ord ? s->ordinal == ord : (!s->ordinal && !strcmp(s->name, name)))
            g_slot_referenced[i] = 1;
    }
}

static int unused_allowed(const boot_slot *s) {
    for (uint32_t i = 0; i < g_nallow_unused; i++) {
        const char *raw = g_allow_unused[i];
        if (!strncasecmp(raw, "lane=", 5)) {       /* whole-lane waiver */
            if (!strcasecmp(s->lane, raw + 5)) return 1;
            continue;
        }
        char spec[96], key[32];
        snprintf(spec, sizeof spec, "%s", raw);
        char *name = strchr(spec, '!');
        if (name) *name++ = 0;
        dll_key(spec, key, sizeof key);
        if (strcasecmp(s->dll, key)) continue;
        if (!name || !name[0]) return 1;
        if (name[0] == '#') {
            uint32_t ord;
            if (s->name[0] == 0 && !parse_u32(name + 1, &ord) &&
                s->ordinal == ord)
                return 1;
        } else if (!s->ordinal && !strcmp(s->name, name)) {
            return 1;
        }
    }
    return 0;
}

/* ---- rule 1/3 policies: --require-bound and the level cross-check ---------
 * HLE_AUDIT P1#2: unbound becomes a policy, not a statistic.
 * --require-bound core|all FAILs the run before PREFLIGHT when an import the
 * policy needs bound resolved to no shim: "all" is every IAT import, "core"
 * is the core class of --required-imports (metadata/boot/
 * required_imports.txt: "import<TAB>stage<TAB>core|diag", '#' comments).
 * The same file drives the HLE_AUDIT P3#6 level cross-check: a stub-level
 * body on a core import, or a full body on a diag import, is a loud
 * LEVEL-MISMATCH line always, and a pre-guest failure under
 * --require-levels. */
#define REQ_MAX 512u
typedef struct req_row {
    char key[96];   /* upper-cased DLL (".dll" stripped)!name|#ord        */
    int  core;      /* 1 = core class, 0 = diag class                     */
} req_row;
static req_row    g_req[REQ_MAX];
static uint32_t   g_nreq;
static int        g_require_bound;   /* 0 off, 1 core, 2 all             */
static int        g_require_levels;

static int required_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        printf("FAIL required imports %s not readable\n", path);
        return -1;
    }
    char ln[512];
    while (g_nreq < REQ_MAX && fgets(ln, sizeof ln, f)) {
        if (ln[0] == '#' || ln[0] == '\n' || !ln[0]) continue;
        char *nl = strchr(ln, '\n');
        if (nl) *nl = 0;
        char *imp = strtok(ln, "\t");
        char *stage = strtok(NULL, "\t");
        char *cls = strtok(NULL, "\t");
        if (!imp || !stage || !cls) continue;      /* not a data row */
        char *bang = strchr(imp, '!');
        if (!bang || !bang[1]) continue;
        req_row *r = &g_req[g_nreq];
        size_t used = 0;
        for (const char *p = imp; p < bang && used < sizeof r->key - 1; p++) {
            if (strncasecmp(p, ".dll", 4) == 0) break;    /* strip suffix */
            r->key[used++] = (char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
        }
        r->key[used] = 0;
        /* the slice writes ordinals as Ordinal_N; the registry keys #N */
        if (!strncasecmp(bang + 1, "Ordinal_", 8)) {
            uint32_t ord;
            if (!parse_u32(bang + 9, &ord)) {
                snprintf(r->key + used, sizeof r->key - used, "!#%u",
                         (unsigned)ord);
                r->core = strcmp(cls, "core") == 0;
                if (!r->core && strcmp(cls, "diag") != 0) continue;
                g_nreq++;
                continue;
            }
        }
        snprintf(r->key + used, sizeof r->key - used, "!%s", bang + 1);
        r->core = strcmp(cls, "core") == 0;
        if (!r->core && strcmp(cls, "diag") != 0) continue;
        g_nreq++;
    }
    fclose(f);
    return 0;
}

static const req_row *required_find(const char *key, const char *name,
                                    uint32_t ord) {
    char lab[112];
    size_t used = 0;
    for (const char *p = key; *p && used < sizeof lab - 1; p++)
        lab[used++] = (char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
    if (ord && (!name || !name[0]))
        snprintf(lab + used, sizeof lab - used, "!#%u", (unsigned)ord);
    else
        snprintf(lab + used, sizeof lab - used, "!%s", name ? name : "");
    for (uint32_t i = 0; i < g_nreq; i++)
        if (!strcmp(g_req[i].key, lab)) return &g_req[i];
    return NULL;
}

int main(int argc, char **argv) {
    const char *image = NULL, *cmdline = "Game.exe", *module = NULL;
    const char *root = NULL, *trace = NULL;
    int trace_fd = -1, input_fd = -1;
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
    int media_preflight = 0;
    const char *pe_digest = NULL, *closure_digest = NULL;
#endif
    uint32_t entry = 0, args[D2R_SHIM_MAX_ARGS], nargs = 0, timeout = 30;
    int have_entry = 0, preflight_only = 0;
    const char *cwd = NULL, *input = NULL, *regs[64];
    const char *required_imports = NULL, *require_bound = NULL;
    const char *game_version = NULL;
    uint32_t nregs = 0;
    int paths_fd = -1, reglog_fd = -1;
    int ws_mode = -1, ws_log_fd = -1;     /* -1: D2R_WINSOCK_MODE decides */
    const char *ws_allow = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        uint32_t x;
        if (!strcmp(a, "--preflight-only")) { preflight_only = 1; continue; }
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
        if (!strcmp(a, "--media-preflight")) { media_preflight = 1; continue; }
#endif
        if (!strcmp(a, "--require-levels")) { g_require_levels = 1; continue; }
        if (!strcmp(a, "--fail-on-override")) { g_fail_on_override = 1; continue; }
        if (!v) { usage(); return 2; }
        i++;
        if (!strcmp(a, "--image")) image = v;
        else if (!strcmp(a, "--allow-unused") &&
                 g_nallow_unused < sizeof g_allow_unused /
                                   sizeof g_allow_unused[0])
            g_allow_unused[g_nallow_unused++] = v;
        else if (!strcmp(a, "--require-bound") &&
                 (!strcmp(v, "core") || !strcmp(v, "all")))
            require_bound = v;
        else if (!strcmp(a, "--required-imports")) required_imports = v;
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
        else if (!strcmp(a, "--media-pe-sha256")) pe_digest = v;
        else if (!strcmp(a, "--media-closure-sha256")) closure_digest = v;
#endif
        else if (!strcmp(a, "--cmdline")) cmdline = v;
        else if (!strcmp(a, "--module-path")) module = v;
        else if (!strcmp(a, "--root")) root = v;
        else if (!strcmp(a, "--trace")) trace = v;
        else if (!strcmp(a, "--trace-fd") && !parse_u32(v, &x) && x <= INT32_MAX) trace_fd = (int)x;
        else if (!strcmp(a, "--entry") && !parse_u32(v, &entry)) have_entry = 1;
        else if (!strcmp(a, "--arg") && nargs < D2R_SHIM_MAX_ARGS &&
                 !parse_u32(v, &x)) args[nargs++] = x;
        else if (!strcmp(a, "--timeout") && !parse_u32(v, &timeout)) {}
        else if (!strcmp(a, "--trace-max") && !parse_u32(v, &x)) g_trace_max = x;
        else if (!strcmp(a, "--frame-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            g_frame_fd = (int)x;
        else if (!strcmp(a, "--paths-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            paths_fd = (int)x;
        else if (!strcmp(a, "--reg-log-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            reglog_fd = (int)x;
        else if (!strcmp(a, "--shot-dir-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            g_shot_dir = (int)x;
        else if (!strcmp(a, "--reg") && nregs < sizeof regs / sizeof regs[0])
            regs[nregs++] = v;
        else if (!strcmp(a, "--cwd")) cwd = v;
        else if (!strcmp(a, "--input")) input = v;
        else if (!strcmp(a, "--input-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            input_fd = (int)x;
        else if (!strcmp(a, "--d2gfx") && (!strcmp(v, "native") ||
                                           !strcmp(v, "game")))
            g_d2gfx_native = !strcmp(v, "native");
        else if (!strcmp(a, "--workaround") &&
                 !strcmp(v, "virtualalloc-null-commit")) g_wa_va_commit = 1;
        else if (!strcmp(a, "--workaround") &&
                 !strcmp(v, "createdirectory-already-exists")) g_wa_mkdir = 1;
        else if (!strcmp(a, "--winsock") && (!strcmp(v, "real") ||
                                             !strcmp(v, "offline")))
            ws_mode = !strcmp(v, "real");
        else if (!strcmp(a, "--winsock-allow")) ws_allow = v;
        else if (!strcmp(a, "--winsock-log-fd") && !parse_u32(v, &x) && x <= INT32_MAX)
            ws_log_fd = (int)x;
        else if (!strcmp(a, "--game-version") &&
                 (!strcmp(v, "1.14b") || !strcmp(v, "1.14d")))
            game_version = v;
        else { usage(); return 2; }
    }
    if (!image || (!have_entry && !preflight_only)) { usage(); return 2; }
    if (game_version) {
        g_ctl = !strcmp(game_version, "1.14d") ? &g_ctl_114d : &g_ctl_114b;
    } else if (have_entry && (entry == 0x00682985u || entry == 0x0068c8a5u)) {
        g_ctl = &g_ctl_114d;
    } else {
        g_ctl = &g_ctl_114b;
    }
    /* The selected-unit override exists for 1.14d only (game_control.h). It
     * needs a game archive built with the hook point and is idle otherwise. */
    if (g_ctl == &g_ctl_114d && d2r_game_target_install())
        fprintf(stderr, "boot_probe: no free guest hook slot for the target override\n");
    /* HLE_AUDIT P1#2/P3#6 policy inputs: "core" and the level cross-check
     * both read the required-imports slice; "all" needs no file. */
    if (require_bound)
        g_require_bound = !strcmp(require_bound, "all") ? 2 : 1;
    if ((g_require_bound == 1 || g_require_levels) && !required_imports) {
        fprintf(stderr, "FAIL --require-bound core / --require-levels need "
                        "--required-imports FILE\n");
        return 2;
    }
    if (required_imports && required_load(required_imports)) return 2;

#ifdef D2R_BOOT_MEDIA_PREFLIGHT
    if (media_preflight && (!preflight_only || have_entry || nargs || !pe_digest ||
        !closure_digest || !module || !cwd || !root || input || input_fd >= 0 || nregs ||
        trace || trace_fd >= 0 || paths_fd >= 0 || reglog_fd >= 0 ||
        g_frame_fd >= 0 || g_shot_dir >= 0 || g_wa_va_commit || g_wa_mkdir)) {
        fprintf(stderr, "FAIL media preflight requires runner identity/config; no guest entry or diagnostic producers\n");
        return 2;
    }
    if (!media_preflight && (pe_digest || closure_digest)) return 2;
#endif
    if (ws_log_fd >= 0) {
        struct stat st;
        int fl = fcntl(ws_log_fd, F_GETFL);
        if (fl < 0 || (fl & O_ACCMODE) == O_RDONLY || fstat(ws_log_fd, &st) ||
            !(S_ISREG(st.st_mode) || S_ISFIFO(st.st_mode))) {
            printf("FAIL winsock log descriptor (writable file or pipe required)\n");
            return 2;
        }
    }
    FILE *f = fopen(image, "rb");
    if (!f) { printf("FAIL input image %s not readable\n", image); return 2; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *file = len > 0 ? malloc((size_t)len) : NULL;
    if (!file || fread(file, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        printf("FAIL input image %s unreadable\n", image);
        return 2;
    }
    fclose(f);
    if ((trace || trace_fd >= 0) && !(g_trace = trace_open(trace, trace_fd))) {
        printf("FAIL trace file %s\n", trace ? trace : "descriptor");
        return 2;
    }
    if (paths_fd >= 0 && !(g_paths = trace_open(NULL, paths_fd))) {
        printf("FAIL path log descriptor\n");
        return 2;
    }
    if (reglog_fd >= 0 && !(g_reglog = trace_open(NULL, reglog_fd))) {
        printf("FAIL registry log descriptor\n");
        return 2;
    }
    if (g_shot_dir >= 0) {
        struct stat st;
        if (fstat(g_shot_dir, &st) || !S_ISDIR(st.st_mode)) {
            printf("FAIL shot directory descriptor\n");
            return 2;
        }
    }
    if (input && input_load(input)) return 2;
    if (input_fd >= 0 && input_stream_open(input_fd)) {
        printf("FAIL input stream descriptor (readable pipe required)\n");
        return 2;
    }
    g_capture = g_frame_fd >= 0 || g_shot_dir >= 0;

    d2r_cpu_set_trap(on_cpu_trap, NULL);
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) { printf("FAIL arena reserve\n"); return 1; }
    g_mem = mem;
    d2r_mem_set_trap(mem, on_mem_trap, NULL);
    d2r_pe_image *img;
    int load_rc = d2r_pe_load(mem, file, (uint32_t)len, 0, &img);
    free(file); /* the loader copied the sections into the arena */
    if (load_rc) {
        printf("FAIL load: %s\n", d2r_pe_last_error());
        return 1;
    }
    printf("IMAGE base=%08x entry=%08x thunks=%u targets=%u contracts=%u\n",
           d2r_pe_base(img), d2r_pe_entry(img), d2r_pe_thunk_count(img),
           g_d2r_target_count, g_d2r_import_contract_count);
#ifdef D2R_BOOT_MEDIA_PREFLIGHT
    if (media_preflight) {
        /* Exclusive branch: no legacy dispatch, lane registration or entry.
         * Runner verifies these digests against its frozen load/build inputs;
         * runtime validates format/geometry, not cryptographic authenticity. */
        static boot_media media;
        media.memory = mem; media.image = img;
        d2r_game_launch_spec launch = {
            .targets=g_d2r_targets, .target_count=g_d2r_target_count,
            .contracts=g_d2r_import_contracts, .contract_count=g_d2r_import_contract_count,
            .identity={pe_digest, closure_digest, d2r_pe_base(img), d2r_pe_size_of_image(img)},
            .entry=d2r_pe_entry(img), .command_line=cmdline, .module_path=module,
            .current_directory=cwd, .sandbox_root=root
        };
        char error[256] = "";
        int ready = boot_media_prepare(&media, &launch, NULL, NULL,
                                        g_d2gfx_native, timeout, error, sizeof error);
        printf("MEDIA preflight ready=%d output=none owner=binding guest-start=disabled %s\n",
               ready, error);
        int rc = 0;
        for (int attempt = 0; attempt < 100 && rc != 1; ++attempt) {
            rc = boot_media_abort(&media, error, sizeof error);
            if (rc != 1) {
                struct timespec pause = {0, 1000000};
                nanosleep(&pause, NULL);
            }
        }
        if (rc != 1) {
            printf("FAIL media cleanup retained rc=%d %s; process exit is not retirement\n", rc, error);
            return 1; /* static owner/arena retained until process termination */
        }
        printf("MEDIA retired; no native playback or guest execution\nEND\n");
        return ready ? 0 : 1;
    }
#endif
    d2r_dispatch_init(mem, g_d2r_targets, g_d2r_target_count);
    if (d2r_dispatch_add_image(img)) { printf("FAIL add image\n"); return 1; }
    d2r_dispatch_set_contracts(g_d2r_import_contracts,
                               g_d2r_import_contract_count);
    if (g_d2gfx_native) {
        /* docs/reversing/VIDEO_SEAM.md: native driver table in place of
         * the game's mode entries; frames go to a recording mock backend
         * (the FRAME dump reads the driver's own framebuffer). */
        int gfx = d2r_d2gfx_install(mem, g_d2r_targets, g_d2r_target_count,
                                    D2R_D2GFX_MODES_DEFAULT);
        printf("D2GFX table=%08x modes_patched=%d\n", D2R_D2GFX_TABLE_VA, gfx);
        if (gfx < 0) { printf("FAIL d2gfx install\n"); return 1; }
        static d2r_mock_video mv;
        d2r_d2gfx_set_backend(d2r_video_mock(&mv));
        g_report_extra = report_d2gfx_stats;
    }

    /* Process setup before any guest code: command line, module, sandbox. */
    d2r_shim_set_command_line(mem, cmdline);
    if (module) d2r_shim_set_module_path(module);
    if (root) d2r_file_set_root(root);
    if (g_reglog) d2r_registry_set_persist(reg_save, NULL, NULL);
    for (uint32_t i = 0; i < nregs; i++) {
        if (reg_seed(regs[i])) {
            printf("FAIL registry seed \"%s\"\n", regs[i]);
            return 2;
        }
        printf("REGSEED %s\n", regs[i]);
    }
    if (g_wa_va_commit)
        printf("WORKAROUND virtualalloc-null-commit (TEMPORARY probe-local "
               "patch of a winshim defect; not adapter behaviour)\n");
    if (g_wa_mkdir)
        printf("WORKAROUND createdirectory-already-exists (TEMPORARY "
               "probe-local patch of a winshim defect; not adapter "
               "behaviour)\n");
    printf("PROCESS cmdline=\"%s\" module=%s root=%s\n", cmdline,
           module ? module : "(default)", root ? root : "(none)");

    /* Winsock selection precedes every lane (WINSOCK.md registration order). */
    int ws_linked = 0, ws_idx = -1, stub_idx = -1, ws_rc = INT_MIN, stub_rc = INT_MIN;
    for (uint32_t i = 0; i < g_d2r_boot_lane_count; i++)
        if (g_d2r_boot_lanes[i].reg && !strcmp(g_d2r_boot_lanes[i].name, "winsock"))
            ws_linked = 1;
    const char *ws_env = getenv("D2R_WINSOCK_MODE");
    int ws_real = ws_mode >= 0 ? ws_mode : (ws_env && !strcmp(ws_env, "real"));
    if ((ws_mode >= 0 || ws_allow || ws_log_fd >= 0 || ws_real) &&
        (!ws_linked || !d2r_winsock_set_mode || !d2r_winsock_set_allowlist ||
         !d2r_winsock_set_traffic_log || !d2r_winsock_reset || !d2r_winsock_table)) {
        printf("FAIL winsock options need the linked winsock lane\n");
        return 1;
    }
    if (ws_mode >= 0) {
        int rc = d2r_winsock_set_mode(ws_mode ? D2R_WINSOCK_REAL : D2R_WINSOCK_OFFLINE);
        printf("WINSOCK-SETUP set_mode=%s rc=%d\n", ws_mode ? "real" : "offline", rc);
        if (rc != 0) { printf("FAIL winsock set_mode rc=%d (pre-guest)\n", rc); return 1; }
    }
    if (ws_allow && d2r_winsock_set_allowlist(ws_allow)) {
        printf("FAIL invalid --winsock-allow \"%s\"\n", ws_allow);
        return 2;
    }
    if (ws_log_fd >= 0) d2r_winsock_set_traffic_log(ws_log_fd);

    /* Frozen registration: every lane before the first guest instruction. */
    for (uint32_t i = 0; i < g_d2r_boot_lane_count; i++) {
        const d2r_boot_lane *l = &g_d2r_boot_lanes[i];
        if (!l->reg) {
            printf("LANE %s %s rc=- registered=0\n", l->name, l->status);
            continue;
        }
        uint32_t before = g_slot_count, unt = g_untraced;
        g_cur_lane = l->name;
        int rc = l->reg(mem);
        g_cur_lane = "-";
        printf("LANE %s %s rc=%d registered=%u\n", l->name, l->status, rc,
               g_slot_count - before + g_untraced - unt);
        if (!strcmp(l->name, "socket_stub")) { stub_idx = (int)i; stub_rc = rc; }
        if (!strcmp(l->name, "winsock")) { ws_idx = (int)i; ws_rc = rc; }
    }
    if (ws_linked) {
        uint32_t want = 0;
        if (d2r_winsock_table) d2r_winsock_table(&want);
        char allow[400] = "-";
        if (ws_real && d2r_winsock_allowlist_text)
            d2r_winsock_allowlist_text(allow, sizeof allow);
        const char *order = stub_idx < 0 ? "socket_stub-missing" :
                            stub_idx < ws_idx ? "ok" : "socket_stub-after-winsock";
        printf("WINSOCK mode=%s allow=%s log=%s socket_stub_rc=%d winsock_rc=%d "
               "want=%u order=%s\n", ws_real ? "real" : "offline", allow,
               ws_log_fd >= 0 ? "fd" : "none", stub_rc, ws_rc, want, order);
        if (ws_rc < 0) {
            printf("FAIL winsock registrar rc=%d (pre-guest)\n", ws_rc);
            return 1;
        }
        if (ws_real && (stub_rc <= 0 || strcmp(order, "ok") || ws_rc != (int)want)) {
            printf("FAIL real winsock needs socket_stub then winsock rc=%u (pre-guest)\n",
                   want);
            return 1;
        }
        g_ws_lane = 1;
    }
    if (g_untraced)
        printf("WARN %u registrations exceeded %u trace slots (untraced)\n",
               g_untraced, BOOT_SLOTS);
    /* HLE_AUDIT P2#3: last-wins is the registry's rule, but a host may
     * declare that no lane may shadow another here; --fail-on-override
     * turns any OVERRIDE into the same pre-guest setup failure. */
    if (g_fail_on_override && g_noverrides) {
        printf("FAIL %u undeclared override(s) (pre-guest); a lane replaced "
               "another's registration and --fail-on-override forbids "
               "that\n", g_noverrides);
        return 1;
    }
    /* After the lanes: the files lane owns the current directory and the
     * user32 lane may install its own backend. */
    if (cwd) {
        if (!d2r_kernel32_files_set_current_directory) {
            printf("FAIL --cwd needs the kernel32_files lane\n");
            return 2;
        }
        int ok = d2r_kernel32_files_set_current_directory(cwd) == 0;
        printf("CWD %s %s\n", cwd, ok ? "set" : "refused");
        if (!ok) return 2;
    }
    if (input || g_input_fd >= 0) {
        d2r_user32_set_backend(&g_input_backend);
        if (input) printf("INPUT script=%s steps=%u\n", input, g_in_count);
        if (g_input_fd >= 0)
            printf("INPUT-STREAM ready fd=%d max_line=255 max_steps=4096\n", g_input_fd);
    }

    /* Preflight: what each IAT import resolves to under the contracts. */
    uint32_t bound = 0, total = d2r_pe_thunk_count(img);
    memset(g_slot_referenced, 0, sizeof g_slot_referenced);
    static char unbound_labels[256][160];
    static uint32_t n_unbound_policy;
    static char level_lines[64][160];
    static uint32_t n_level_lines;
    for (uint32_t i = 0; i < total; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        char desc[200], key[32], lab[112];
        d2r_dispatch_describe(t->thunk_addr, desc, sizeof desc);
        int ok = strstr(desc, "[shim]") != NULL;
        dll_key(t->dll, key, sizeof key);
        const boot_slot *s = find_slot(key, t->name,
                                       t->by_ordinal ? t->ordinal : 0);
        mark_referenced(key, t->name, t->by_ordinal ? t->ordinal : 0);
        if (t->by_ordinal)
            snprintf(lab, sizeof lab, "%s!#%u", key, t->ordinal);
        else
            snprintf(lab, sizeof lab, "%s!%s", key, t->name);
        printf("IMPORT %s %s lane=%s\n", lab,
               ok ? "shim" : (s ? "rejected" : "none"), s ? s->lane : "-");
        bound += (uint32_t)ok;
        /* the policy rows are collected here, printed after the UNUSED
         * block: the same pre-guest setup-failure class (HLE_AUDIT
         * P1#2 + P3#6) */
        if (!ok && g_require_bound) {
            const req_row *rq = g_nreq ? required_find(key, t->name,
                                t->by_ordinal ? t->ordinal : 0) : NULL;
            int needed = g_require_bound == 2 || (rq && rq->core);
            if (needed && n_unbound_policy < sizeof unbound_labels /
                                                 sizeof unbound_labels[0]) {
                snprintf(unbound_labels[n_unbound_policy],
                         sizeof unbound_labels[0], "UNBOUND %s class=%s",
                         lab, rq ? (rq->core ? "core" : "diag") : "-");
                n_unbound_policy++;
            }
        }
        if (ok && s && g_nreq) {
            const req_row *rq = required_find(key, t->name,
                                              t->by_ordinal ? t->ordinal : 0);
            if (rq && ((rq->core && s->level == D2R_SHIM_STUB) ||
                       (!rq->core && s->level == D2R_SHIM_FULL)) &&
                n_level_lines < sizeof level_lines / sizeof level_lines[0])
                snprintf(level_lines[n_level_lines++],
                         sizeof level_lines[0],
                         "LEVEL-MISMATCH %s level=%s class=%s", lab,
                         s->level == D2R_SHIM_STUB ? "stub" : "full",
                         rq->core ? "core" : "diag");
        }
    }
    /* HLE_AUDIT rule 2: a registration no import references never runs —
     * surface it before PREFLIGHT instead of letting it hide behind the
     * startup REG line. */
    uint32_t unused = 0;
    for (uint32_t i = 0; i < g_slot_count; i++) {
        if (g_slot_referenced[i]) continue;
        char lab[112];
        slot_label(&g_slots[i], lab, sizeof lab);
        int allowed = unused_allowed(&g_slots[i]);
        printf("UNUSED %s %s%s\n", g_slots[i].lane, lab,
               allowed ? " allowed" : "");
        if (!allowed) unused++;
    }
    if (unused) {
        printf("FAIL %u registered shim(s) referenced by no import "
               "(pre-guest); waive a deliberate one with --allow-unused "
               "DLL![name|#ord] or lane=<name>\n", unused);
        return 1;
    }
    /* HLE_AUDIT P1#2: unbound is a policy, not a statistic — a required
     * import with no shim never runs, so say so before PREFLIGHT. */
    for (uint32_t i = 0; i < n_unbound_policy; i++)
        printf("%s\n", unbound_labels[i]);
    if (n_unbound_policy) {
        printf("FAIL require-bound %s: %u required import(s) unbound "
               "(pre-guest)\n",
               g_require_bound == 2 ? "all" : "core", n_unbound_policy);
        return 1;
    }
    /* HLE_AUDIT P3#6: the declared body grade against the core/diag
     * classification — a stub on a core import, or a full body on a diag
     * import, is a reclassification question and stays loud here. */
    for (uint32_t i = 0; i < n_level_lines; i++)
        printf("%s\n", level_lines[i]);
    if (n_level_lines && g_require_levels) {
        printf("FAIL %u level mismatch(es) (pre-guest); reclassify the "
               "import or fix the body grade\n", n_level_lines);
        return 1;
    }
    printf("PREFLIGHT imports=%u bound=%u unbound=%u\n", total, bound,
           total - bound);
    if (preflight_only) {
        printf("END\n");
        return 0;
    }

    static d2r_cpu cpu;
    if (d2r_thread_setup_main(&cpu, mem)) {
        printf("FAIL main thread setup\n");
        return 1;
    }
    /* Main-thread alternate stack: a host stack overflow still reports. */
    static char altstack[256u * 1024u];
    stack_t ss;
    memset(&ss, 0, sizeof ss);
    ss.ss_sp = altstack;
    ss.ss_size = sizeof altstack;
    int onstack = sigaltstack(&ss, NULL) == 0;
    if (!onstack)
        printf("WARN sigaltstack failed; no host stack-overflow report\n");
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sa.sa_flags = onstack ? SA_ONSTACK : 0;
    sigemptyset(&sa.sa_mask);
    int sigs[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    for (size_t i = 0; i < sizeof sigs / sizeof sigs[0]; i++)
        sigaction(sigs[i], &sa, NULL);
    /* The timeout is a watchdog thread, not alarm(): a stray SIGALRM is
     * ignored rather than killing the probe mid-report. */
    signal(SIGALRM, SIG_IGN);
    atexit(on_exit_report);
    g_timeout_s = timeout;
    printf("RUN entry=%08x nargs=%u timeout=%u\n", entry, nargs, timeout);
    fflush(stdout);
    pthread_t wd;   /* always: it also serves the "stop" input step */
    if (pthread_create(&wd, NULL, watchdog, NULL) != 0) {
        printf("FAIL watchdog thread\n");
        return 1;
    }
    uint32_t eax = d2r_call_guest(&cpu, entry, nargs ? args : NULL, nargs);
    if (!claim(0)) late(3, "LATE kind=guest-return\n");
    emit("RESULT returned eax=%08x\n", eax);
    report_published();
    session_teardown("guest-return");
    dump_tail(0);
    report_done();
    return 0;
}
