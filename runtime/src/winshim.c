/* d2r/winshim.c — implementation of the Win32 shim surface.
 * See include/d2r/winshim.h for the contract and docs/reversing/SHIMS.md
 * for the design notes. Compile: -std=c11 -Wall -Wextra (no -lpthread
 * needed on glibc >= 2.34 / Apple; the thread implementation requires
 * a POSIX pthread host).
 *
 * Memory model: guest pointers are 32-bit linear addresses in the
 * d2r_memory arena. Shims read/write them through the guarded load/store
 * API with the marker PC D2R_SHIM_PC; a host pointer is only ever derived
 * from a host-side copy, never from a guest address. Trap logs show
 * D2R_SHIM_PC so shim faults are distinguishable from lifted-code faults.
 *
 * Thread safety: every process-global structure (heaps, file table,
 * registry, TLS bitmap, environment) is guarded by one recursive shim
 * lock. Events and critical sections carry their own primitives and do
 * not take the shim lock, so waiting never blocks unrelated shims.
 */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
/* strict -std=c11 hides POSIX declarations (nanosleep, strcasecmp,
 * clock_gettime, opendir) unless we ask for them explicitly */
#define _POSIX_C_SOURCE 200809L
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#endif

#include "d2r/winshim.h"

#include <ctype.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define D2R_HAVE_PTHREADS 1
#define D2R_HAVE_POSIX 1
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <strings.h>  /* strcasecmp */
#include <sys/stat.h> /* stat */
#include <unistd.h>   /* getpid */
#endif

/* Marker "original address" for guarded accesses made by shims; shows up in
 * trap logs so shim faults are distinguishable from lifted-code faults. */
#define D2R_SHIM_PC 0xFFFFFFFCu

/* Guest strings/blocks are capped at 1 MiB through the shim (guard against
 * malformed guests running away); real D2 strings are far below this. */
#define D2R_GUEST_STR_MAX (1u << 20)

/* ------------------------------------------------------------------ */
/* Small guarded-access helpers                                         */
/* ------------------------------------------------------------------ */

/* forward: file-enumeration (FindFirstFile family, defined below) */
static int find_handle_valid(uint32_t handle);
/* forward: completion-port associations (I/O completion section) */
static void iocp_forget_handle(uint32_t handle);
static void find_close_all(void);

static uint32_t rd(d2r_memory *mem, uint32_t addr) {
    return d2r_load32(mem, addr, D2R_SHIM_PC);
}
static void wr(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, D2R_SHIM_PC);
}
static uint8_t rd8(d2r_memory *mem, uint32_t addr) {
    return d2r_load8(mem, addr, D2R_SHIM_PC);
}
static void wr8(d2r_memory *mem, uint32_t addr, uint8_t v) {
    d2r_store8(mem, addr, v, D2R_SHIM_PC);
}
static void wr16(d2r_memory *mem, uint32_t addr, uint16_t v) {
    d2r_store16(mem, addr, v, D2R_SHIM_PC);
}
/* Host buffer -> guest copy (memcpy semantics through the guard). */
static void guest_write(d2r_memory *mem, uint32_t addr, const void *data,
                        uint32_t n) {
    d2r_mem_write_proto_seed(mem, addr, data, n, D2R_SHIM_PC);
}
static int range_ok(d2r_memory *mem, uint32_t addr, uint32_t n) {
    return (uint64_t)addr + n <= d2r_mem_size(mem);
}

/* ------------------------------------------------------------------ */
/* Process-global shim lock (recursive: public shims may nest through   */
/* internal helpers and user persistence callbacks).                    */
/* ------------------------------------------------------------------ */

#ifdef D2R_HAVE_PTHREADS
static pthread_mutex_t g_shim_lock;
static pthread_once_t  g_shim_lock_once = PTHREAD_ONCE_INIT;

static void shim_lock_init(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_shim_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}
static void shim_lock(void) {
    pthread_once(&g_shim_lock_once, shim_lock_init);
    pthread_mutex_lock(&g_shim_lock);
}
static void shim_unlock(void) {
    pthread_mutex_unlock(&g_shim_lock);
}
#else
static void shim_lock(void) {}
static void shim_unlock(void) {}
#endif

/* ------------------------------------------------------------------ */
/* Time & cooperative runtime lifecycle                                 */
/* ------------------------------------------------------------------ */

static int64_t now_ns_monotonic(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + (int64_t)ts.tv_nsec;
}

static int64_t now_ns_realtime(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + (int64_t)ts.tv_nsec;
}

/* Leaf locks (NEVER acquire shim_lock, sync g_mu, g_io_mu, or guest CS under them). */
static atomic_int g_rt_paused;
static atomic_int g_rt_stopping;
static atomic_uint g_rt_active_workers;
static uint32_t g_workers_parked;
static int (*g_holds_cs_hook)(void);
static _Thread_local int g_rt_in_worker;
static void io_wake_if_running(void);
static int g_clock_frozen;
static int64_t g_clock_freeze_start_ns;
static int64_t g_clock_frozen_total_ns;
#ifdef D2R_HAVE_PTHREADS
static int cond_init(pthread_cond_t *cv, uint32_t *monotonic);
static void deadline_after(uint32_t timeout_ms, uint32_t monotonic,
                           struct timespec *due);
static pthread_mutex_t g_clock_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_pause_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_pause_cv;
static uint32_t        g_pause_monotonic;
static pthread_once_t  g_pause_once = PTHREAD_ONCE_INIT;

static void pause_init(void) {
    if (cond_init(&g_pause_cv, &g_pause_monotonic) != 0) abort();
}
static void pause_lock(void) {
    pthread_once(&g_pause_once, pause_init);
    pthread_mutex_lock(&g_pause_mu);
}
static void pause_unlock(void) {
    pthread_mutex_unlock(&g_pause_mu);
}
#endif

static int64_t adjusted_monotonic_ns(void) {
    int64_t raw = now_ns_monotonic();
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_lock(&g_clock_mu);
    int frozen = g_clock_frozen;
    int64_t start = g_clock_freeze_start_ns;
    int64_t total = g_clock_frozen_total_ns;
    pthread_mutex_unlock(&g_clock_mu);
    return (frozen ? start : raw) - total;
#else
    return (g_clock_frozen ? g_clock_freeze_start_ns : raw) - g_clock_frozen_total_ns;
#endif
}

void d2r_runtime_set_holds_cs_hook(int (*fn)(void)) {
    g_holds_cs_hook = fn;
}

void d2r_runtime_set_clock_freeze(int enabled) {
    int want = enabled != 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_lock(&g_clock_mu);
#endif
    if (want && !g_clock_frozen) {
        g_clock_freeze_start_ns = now_ns_monotonic();
        g_clock_frozen = 1;
    } else if (!want && g_clock_frozen) {
        int64_t now = now_ns_monotonic();
        if (now > g_clock_freeze_start_ns)
            g_clock_frozen_total_ns += now - g_clock_freeze_start_ns;
        g_clock_frozen = 0;
    }
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_unlock(&g_clock_mu);
#endif
}

void d2r_runtime_lifecycle_reset(void) {
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_lock(&g_clock_mu);
#endif
    g_clock_frozen = 0;
    g_clock_freeze_start_ns = 0;
    g_clock_frozen_total_ns = 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_unlock(&g_clock_mu);
    pause_lock();
    atomic_store(&g_rt_paused, 0);
    atomic_store(&g_rt_stopping, 0);
    g_workers_parked = 0;
    pthread_cond_broadcast(&g_pause_cv);
    pause_unlock();
#else
    atomic_store(&g_rt_paused, 0);
    atomic_store(&g_rt_stopping, 0);
    g_workers_parked = 0;
#endif
}

void d2r_runtime_set_paused(int paused) {
#ifdef D2R_HAVE_PTHREADS
    pause_lock();
    atomic_store(&g_rt_paused, paused != 0);
    pthread_cond_broadcast(&g_pause_cv);
    pause_unlock();
    if (paused) io_wake_if_running();
#else
    atomic_store(&g_rt_paused, paused != 0);
#endif
}

int d2r_runtime_is_paused(void) {
    return atomic_load(&g_rt_paused) != 0;
}

void d2r_runtime_set_stopping(int stopping) {
#ifdef D2R_HAVE_PTHREADS
    pause_lock();
    atomic_store(&g_rt_stopping, stopping != 0);
    pthread_cond_broadcast(&g_pause_cv);
    pause_unlock();
#else
    atomic_store(&g_rt_stopping, stopping != 0);
#endif
}

int d2r_runtime_is_stopping(void) {
    return atomic_load(&g_rt_stopping) != 0;
}

int d2r_runtime_is_worker_thread(void) {
    return g_rt_in_worker != 0;
}

void d2r_runtime_worker_exit_if_stopping(void) {
    if (!g_rt_in_worker || !atomic_load(&g_rt_stopping)) return;
    int (*holds_cs)(void) = g_holds_cs_hook;
    if (holds_cs && holds_cs()) return;
    d2r_ExitThread(0);
}

uint32_t d2r_runtime_active_workers(void) {
    return atomic_load(&g_rt_active_workers);
}

int d2r_runtime_worker_checkpoint(void) {
    if (!atomic_load(&g_rt_paused) && !atomic_load(&g_rt_stopping)) return 0;
    if (atomic_load(&g_rt_stopping)) return 1;
    if (!g_rt_in_worker) return 0;
    int (*holds_cs)(void) = g_holds_cs_hook;
    if (holds_cs && holds_cs()) return atomic_load(&g_rt_stopping) != 0;
#ifdef D2R_HAVE_PTHREADS
    pause_lock();
    g_workers_parked++;
    pthread_cond_broadcast(&g_pause_cv);
    while (atomic_load(&g_rt_paused) && !atomic_load(&g_rt_stopping))
        pthread_cond_wait(&g_pause_cv, &g_pause_mu);
    g_workers_parked--;
    int stopping = atomic_load(&g_rt_stopping) != 0;
    pause_unlock();
    return stopping;
#else
    return atomic_load(&g_rt_stopping) != 0;
#endif
}

int d2r_runtime_wait_workers_parked(uint32_t timeout_ms) {
#ifdef D2R_HAVE_PTHREADS
    pause_lock();
    struct timespec due;
    deadline_after(timeout_ms, g_pause_monotonic, &due);
    while (g_workers_parked < atomic_load(&g_rt_active_workers) &&
           !atomic_load(&g_rt_stopping)) {
        if (timeout_ms == 0 ||
            pthread_cond_timedwait(&g_pause_cv, &g_pause_mu, &due) == ETIMEDOUT)
            break;
    }
    int ok = g_workers_parked >= atomic_load(&g_rt_active_workers) ||
             atomic_load(&g_rt_stopping);
    pause_unlock();
    return ok;
#else
    (void)timeout_ms;
    return 1;
#endif
}

int d2r_runtime_join_workers(uint32_t timeout_ms) {
#ifdef D2R_HAVE_PTHREADS
    pause_lock();
    struct timespec due;
    deadline_after(timeout_ms, g_pause_monotonic, &due);
    while (atomic_load(&g_rt_active_workers) > 0) {
        if (timeout_ms == 0 ||
            pthread_cond_timedwait(&g_pause_cv, &g_pause_mu, &due) == ETIMEDOUT)
            break;
    }
    int done = atomic_load(&g_rt_active_workers) == 0;
    pause_unlock();
    return done;
#else
    (void)timeout_ms;
    return atomic_load(&g_rt_active_workers) == 0;
#endif
}

uint32_t d2r_GetTickCount(void) {
    d2r_runtime_worker_exit_if_stopping();
    return (uint32_t)(adjusted_monotonic_ns() / 1000000);
}

uint32_t d2r_timeGetTime(void) { return d2r_GetTickCount(); }

int d2r_QueryPerformanceCounter(int64_t *counter) {
    if (!counter) return 0;
    *counter = adjusted_monotonic_ns();
    return 1;
}

int d2r_QueryPerformanceFrequency(int64_t *frequency) {
    if (!frequency) return 0;
    *frequency = 1000000000; /* nanosecond ticks — relative use only */
    return 1;
}

void d2r_Sleep(uint32_t milliseconds) {
    if (d2r_runtime_worker_checkpoint()) {
        d2r_runtime_worker_exit_if_stopping();
        return;
    }
    if (milliseconds == 0) return;
    uint32_t rem = milliseconds;
    while (rem > 0) {
        uint32_t slice = rem > 20u ? 20u : rem;
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = (long)slice * 1000000L;
        while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
            /* resume remaining slice */
        }
        rem -= slice;
        if (d2r_runtime_worker_checkpoint()) {
            d2r_runtime_worker_exit_if_stopping();
            return;
        }
    }
}

void d2r_GetSystemTimeAsFileTime(d2r_memory *mem, uint32_t ft_addr) {
    /* 100 ns ticks since 1601-01-01 UTC; Win32 epoch offset in seconds. */
    const int64_t sec1601 = 11644473600;
    int64_t ns = now_ns_realtime();
    uint64_t ft = (uint64_t)(ns / 100 + sec1601 * 10000000);
    uint8_t raw[8];
    for (int i = 0; i < 8; i++) raw[i] = (uint8_t)(ft >> (8 * i));
    guest_write(mem, ft_addr, raw, 8);
}

/* ------------------------------------------------------------------ */
/* TEB / TLS / LastError                                                */
/* ------------------------------------------------------------------ */

static _Thread_local d2r_teb  d2r_teb_storage; /* mode 1: native TLS       */
static _Thread_local d2r_teb *d2r_teb_ptr;     /* mode 2: arena-installed  */

/* Each native thread registers its currently bound TEB. The pthread key
 * destructor removes the TLS-resident list node before native TLS expires.
 * Hosts must unbind arena TEBs before freeing their backing memory. Slot
 * allocation/reuse must be synchronized with guest direct FS slot accesses;
 * the shim lock serializes accessors, bindings and the live list itself. */
typedef struct teb_binding {
    struct teb_binding *next;
    d2r_teb *teb;
    d2r_teb *native;
    int linked;
} teb_binding;
static teb_binding *g_teb_bindings;
static _Thread_local teb_binding g_teb_binding;
#ifdef D2R_HAVE_PTHREADS
static pthread_key_t g_teb_key;
static pthread_once_t g_teb_key_once = PTHREAD_ONCE_INIT;
static void teb_binding_remove(void *arg) {
    teb_binding *binding = arg;
    shim_lock();
    teb_binding **p = &g_teb_bindings;
    while (*p && *p != binding) p = &(*p)->next;
    if (*p) *p = binding->next;
    binding->linked = 0;
    shim_unlock();
}
static void teb_key_init(void) {
    if (pthread_key_create(&g_teb_key, teb_binding_remove) != 0) abort();
}
#endif

/* Requires shim_lock. */
static d2r_teb *teb_current_locked(void) {
    if (!d2r_teb_ptr) {
        d2r_teb_ptr = &d2r_teb_storage;
        if (!d2r_teb_storage.self)
            d2r_teb_storage.self = (uint32_t)(uintptr_t)&d2r_teb_storage;
    }
    if (!g_teb_binding.linked) {
#ifdef D2R_HAVE_PTHREADS
        pthread_once(&g_teb_key_once, teb_key_init);
        if (pthread_setspecific(g_teb_key, &g_teb_binding) != 0) abort();
#endif
        g_teb_binding.next = g_teb_bindings;
        g_teb_binding.native = &d2r_teb_storage;
        g_teb_binding.linked = 1;
        g_teb_bindings = &g_teb_binding;
    }
    g_teb_binding.teb = d2r_teb_ptr;
    return d2r_teb_ptr;
}

d2r_teb *d2r_teb_current(void) {
    shim_lock();
    d2r_teb *t = teb_current_locked();
    shim_unlock();
    return t;
}

d2r_teb *d2r_teb_install(d2r_teb *teb) {
    shim_lock();
    d2r_teb *prev = teb_current_locked();
    d2r_teb_ptr = teb; /* NULL re-binds the thread-local default */
    (void)teb_current_locked();
    shim_unlock();
    return prev;
}

/* Process-wide allocation bitmap for TLS slots (Win32 keeps this in PEB). */
static uint64_t tls_slot_used;

uint32_t d2r_TlsAlloc(void) {
    shim_lock();
    uint32_t rc;
    if (tls_slot_used == UINT64_MAX) {
        rc = D2R_TEB_OUT_OF_INDEXES;
    } else {
        unsigned idx = (unsigned)__builtin_ctzll(~tls_slot_used);
        tls_slot_used |= (uint64_t)1 << idx;
        (void)teb_current_locked();
        for (teb_binding *b = g_teb_bindings; b; b = b->next) {
            b->teb->tls_slots[idx] = 0;
            b->native->tls_slots[idx] = 0;
        }
        rc = idx;
    }
    shim_unlock();
    return rc;
}

int d2r_TlsFree(uint32_t idx) {
    shim_lock();
    int rc = 0;
    if (idx < D2R_TEB_TLS_SLOT_COUNT &&
        (tls_slot_used & ((uint64_t)1 << idx))) {
        tls_slot_used &= ~((uint64_t)1 << idx);
        d2r_teb_current()->tls_slots[idx] = 0;
        rc = 1;
    }
    shim_unlock();
    return rc;
}

void *d2r_TlsGetValue(uint32_t idx) {
    if (idx >= D2R_TEB_TLS_SLOT_COUNT) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return NULL;
    }
    /* Win32: "sets the last error to NO_ERROR for any success, regardless
     * of the return value" (TlsGetValue, processthreadsapi; the MSDN TLS
     * sample keys (NULL && GetLastError()!=ERROR_SUCCESS) off this). Guest
     * CRT discriminators spin without it — see docs/fleet/TLS_FIDELITY.md.
     * Applied verbatim from glm2-tls-fidelity's proposed diff. */
    d2r_SetLastError(D2R_ERROR_SUCCESS);
    shim_lock();
    uint32_t value = teb_current_locked()->tls_slots[idx];
    shim_unlock();
    return (void *)(uintptr_t)value;
}

int d2r_TlsSetValue(uint32_t idx, void *value) {
    if (idx >= D2R_TEB_TLS_SLOT_COUNT) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    shim_lock();
    teb_current_locked()->tls_slots[idx] = (uint32_t)(uintptr_t)value;
    shim_unlock();
    return 1;
}

uint32_t d2r_GetLastError(void) {
    return d2r_teb_current()->last_error_value;
}

void d2r_SetLastError(uint32_t error) {
    d2r_teb_current()->last_error_value = error;
}

/* ------------------------------------------------------------------ */
/* Critical sections (recursive, like Win32 CRITICAL_SECTION)           */
/* ------------------------------------------------------------------ */

#define D2R_CS_MAGIC 0x43535432u /* "CST2" */

#ifdef D2R_HAVE_PTHREADS
static uint32_t this_thread_id(void) {
    return (uint32_t)(uintptr_t)pthread_self();
}
#endif

static int cs_init(d2r_critical_section *cs) {
    if (!cs) return 0;
    memset(cs, 0, sizeof *cs);
#ifdef D2R_HAVE_PTHREADS
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    /* Win32 CRITICAL_SECTIONs are recursive on the owning thread. */
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    int rc = pthread_mutex_init((pthread_mutex_t *)(void *)cs->nat.raw, &attr);
    pthread_mutexattr_destroy(&attr);
    cs->magic = (rc == 0) ? D2R_CS_MAGIC : 0;
#else
    cs->magic = D2R_CS_MAGIC; /* single-threaded fallback */
#endif
    return cs->magic == D2R_CS_MAGIC;
}

void d2r_InitializeCriticalSection(d2r_critical_section *cs) {
    (void)cs_init(cs);
}

int d2r_InitializeCriticalSectionAndSpinCount(d2r_critical_section *cs,
                                              uint32_t spin_count) {
    (void)spin_count; /* accepted, unused: we never spin (see SHIMS.md) */
    return cs_init(cs) ? 1 : 0;
}

uint32_t d2r_SetCriticalSectionSpinCount(d2r_critical_section *cs,
                                         uint32_t spin_count) {
    (void)cs;
    (void)spin_count;
    return 0; /* we never spin, so the "previous" count is 0 */
}

void d2r_DeleteCriticalSection(d2r_critical_section *cs) {
    if (!cs || cs->magic != D2R_CS_MAGIC) return;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_destroy((pthread_mutex_t *)(void *)cs->nat.raw);
#endif
    cs->magic = 0;
}

void d2r_EnterCriticalSection(d2r_critical_section *cs) {
    if (!cs) return;
#ifdef D2R_HAVE_PTHREADS
    if (cs->magic != D2R_CS_MAGIC) d2r_InitializeCriticalSection(cs);
    pthread_mutex_lock((pthread_mutex_t *)(void *)cs->nat.raw);
    if (cs->depth == 0) cs->owner = this_thread_id();
#endif
    cs->depth++;
}

void d2r_LeaveCriticalSection(d2r_critical_section *cs) {
    if (!cs || cs->depth == 0) return;
    cs->depth--;
#ifdef D2R_HAVE_PTHREADS
    if (cs->depth == 0) cs->owner = 0;
    pthread_mutex_unlock((pthread_mutex_t *)(void *)cs->nat.raw);
#endif
}

int d2r_TryEnterCriticalSection(d2r_critical_section *cs) {
    if (!cs) return 0;
#ifdef D2R_HAVE_PTHREADS
    if (cs->magic != D2R_CS_MAGIC) d2r_InitializeCriticalSection(cs);
    if (pthread_mutex_trylock((pthread_mutex_t *)(void *)cs->nat.raw) != 0)
        return 0;
    if (cs->depth == 0) cs->owner = this_thread_id();
#endif
    cs->depth++;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Events (manual/auto reset, condvar-backed)                           */
/*                                                                      */
/* Prefer CLOCK_MONOTONIC; Darwin lacks pthread_condattr_setclock, so   */
/* use its default CLOCK_REALTIME and a matching deadline. Compute the */
/* absolute deadline once so spurious wakeups cannot restart a timeout.*/
/* ------------------------------------------------------------------ */

#define D2R_EVENT_MAGIC 0x45565432u /* "EVT2" */

#ifdef D2R_HAVE_PTHREADS
static int cond_init(pthread_cond_t *cv, uint32_t *monotonic) {
    pthread_condattr_t attr;
    *monotonic = 0;
    int rc = pthread_condattr_init(&attr);
    if (rc != 0) return rc;
#if !defined(__APPLE__) && !defined(D2R_SHIM_REALTIME_CONDVARS) && \
    defined(_POSIX_CLOCK_SELECTION) && _POSIX_CLOCK_SELECTION >= 0
    if (pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0)
        *monotonic = 1;
#endif
    rc = pthread_cond_init(cv, &attr);
    pthread_condattr_destroy(&attr);
    return rc;
}
#endif

static int event_init(d2r_event *ev, int manual_reset, int initial_state) {
#ifdef D2R_HAVE_PTHREADS
    if (pthread_mutex_init((pthread_mutex_t *)(void *)ev->mtx.raw, NULL) != 0)
        return 0;
    int rc = cond_init((pthread_cond_t *)(void *)ev->cv.raw, &ev->monotonic);
    if (rc != 0) {
        pthread_mutex_destroy((pthread_mutex_t *)(void *)ev->mtx.raw);
        return 0;
    }
#endif
    ev->magic = D2R_EVENT_MAGIC;
    ev->manual_reset = manual_reset ? 1u : 0u;
    ev->signaled = initial_state ? 1u : 0u;
    ev->waiters = 0;
    return 1;
}

d2r_event *d2r_CreateEventW(d2r_event *ev, int manual_reset,
                            int initial_state, const uint16_t *name) {
    /* Named events are unsupported: D2 only creates anonymous events. */
    if (!ev || name) return NULL;
    if (!event_init(ev, manual_reset, initial_state)) return NULL;
    return ev;
}

d2r_event *d2r_CreateEventA(d2r_event *ev, int manual_reset,
                            int initial_state, const char *name) {
    if (!ev || name) return NULL;
    if (!event_init(ev, manual_reset, initial_state)) return NULL;
    return ev;
}

int d2r_SetEvent(d2r_event *ev) {
    if (!ev || ev->magic != D2R_EVENT_MAGIC) return 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_t *mtx = (pthread_mutex_t *)(void *)ev->mtx.raw;
    pthread_cond_t  *cv  = (pthread_cond_t *)(void *)ev->cv.raw;
    pthread_mutex_lock(mtx);
    ev->signaled = 1;
    /* Auto-reset: signal wakes exactly ONE waiter; it consumes the state
     * under the lock on its way out. Manual-reset: wake everyone. */
    if (ev->manual_reset)
        pthread_cond_broadcast(cv);
    else
        pthread_cond_signal(cv);
    pthread_mutex_unlock(mtx);
#else
    ev->signaled = 1;
#endif
    return 1;
}

int d2r_ResetEvent(d2r_event *ev) {
    if (!ev || ev->magic != D2R_EVENT_MAGIC) return 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_t *mtx = (pthread_mutex_t *)(void *)ev->mtx.raw;
    pthread_mutex_lock(mtx);
#endif
    ev->signaled = 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_unlock(mtx);
#endif
    return 1;
}

#ifdef D2R_HAVE_PTHREADS
/* Deadline = now + timeout_ms on the clock selected at condvar init. */
static void deadline_after(uint32_t timeout_ms, uint32_t monotonic,
                            struct timespec *due) {
    int64_t ns = (monotonic ? now_ns_monotonic() : now_ns_realtime()) +
                 (int64_t)timeout_ms * 1000000;
    due->tv_sec  = (time_t)(ns / 1000000000);
    due->tv_nsec = (long)(ns % 1000000000);
}
#endif

uint32_t d2r_WaitForSingleObject(d2r_event *ev, uint32_t timeout_ms) {
    if (!ev || ev->magic != D2R_EVENT_MAGIC) return D2R_WAIT_TIMEOUT;
#ifdef D2R_HAVE_PTHREADS
    if (d2r_runtime_worker_checkpoint()) {
        d2r_runtime_worker_exit_if_stopping();
        return D2R_WAIT_FAILED;
    }
    pthread_mutex_t *mtx = (pthread_mutex_t *)(void *)ev->mtx.raw;
    pthread_cond_t  *cv  = (pthread_cond_t *)(void *)ev->cv.raw;
    int timed = (timeout_ms != D2R_WAIT_INFINITE);
    int64_t end_ns = timed ? now_ns_monotonic() + (int64_t)timeout_ms * 1000000 : 0;
    pthread_mutex_lock(mtx);
    while (!ev->signaled) {
        int64_t rem_ms = 20;
        if (timed) {
            int64_t rem_ns = end_ns - now_ns_monotonic();
            if (rem_ns <= 0) {
                pthread_mutex_unlock(mtx);
                return D2R_WAIT_TIMEOUT;
            }
            rem_ms = (rem_ns + 999999) / 1000000;
            if (rem_ms > 20) rem_ms = 20;
        }
        struct timespec slice_due;
        deadline_after((uint32_t)rem_ms, ev->monotonic, &slice_due);
        ev->waiters++;
        int rc = pthread_cond_timedwait(cv, mtx, &slice_due);
        ev->waiters--;
        if (ev->signaled) break;
        if (rc != 0 && rc != ETIMEDOUT) {
            pthread_mutex_unlock(mtx);
            return D2R_WAIT_FAILED;
        }
        if (timed && now_ns_monotonic() >= end_ns) {
            pthread_mutex_unlock(mtx);
            return D2R_WAIT_TIMEOUT;
        }
        if (atomic_load(&g_rt_stopping) || (g_rt_in_worker && atomic_load(&g_rt_paused))) {
            pthread_mutex_unlock(mtx);
            if (d2r_runtime_worker_checkpoint()) {
                d2r_runtime_worker_exit_if_stopping();
                return D2R_WAIT_FAILED;
            }
            pthread_mutex_lock(mtx);
        }
    }
    if (!ev->manual_reset) ev->signaled = 0; /* auto-reset: consume */
    pthread_mutex_unlock(mtx);
    return D2R_WAIT_OBJECT_0;
#else
    /* Single-threaded fallback: infinite waits would deadlock, so this
     * degenerates to a poll. Lifted code runs single-threaded until the
     * platform shell brings worker threads up. */
    if (ev->signaled) {
        if (!ev->manual_reset) ev->signaled = 0;
        return D2R_WAIT_OBJECT_0;
    }
    return D2R_WAIT_TIMEOUT;
#endif
}

int d2r_CloseEvent(d2r_event *ev) {
    if (!ev || ev->magic != D2R_EVENT_MAGIC) return 0;
#ifdef D2R_HAVE_PTHREADS
    pthread_mutex_destroy((pthread_mutex_t *)(void *)ev->mtx.raw);
    pthread_cond_destroy((pthread_cond_t *)(void *)ev->cv.raw);
#endif
    ev->magic = 0;
    ev->signaled = 0;
    ev->waiters = 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Guest VM region registry (heaps, VirtualAlloc, thread stacks)        */
/*                                                                      */
/* One process-global table of shim-placed sub-ranges, keyed by owner   */
/* arena, is the allocation authority for everything the shims put in   */
/* the linear space that is not the PE image: it keeps ranges disjoint  */
/* and backs VirtualQuery's MEMORY_BASIC_INFORMATION. Bands (LOADER.md  */
/* §2): heaps [0x00C00000, 0x10000000) growing upward; free-arena       */
/* allocations (VirtualAlloc + thread stacks) top-down from 0x7F000000. */
/* Committed sub-ranges of each region are tracked as "pieces" so       */
/* VirtualQuery can answer State/Protect without touching the arena     */
/* shadow (address_space exposes no per-page query).                    */
/* All helpers REQUIRE the shim lock to be held.                        */
/* ------------------------------------------------------------------ */

#define D2R_VM_KIND_HEAP  1
#define D2R_VM_KIND_ALLOC 2
#define D2R_VM_KIND_STACK 3

#define D2R_PAGE            0x1000u     /* semantic page (shadow granularity) */
#define D2R_QUERY_LIMIT     0xFFF00000u /* IAT thunk region: stop MBI runs there */

#define D2R_HEAP_BAND_LOW  0x00C00000u /* process heap default base       */
#define D2R_HEAP_BAND_HIGH 0x10000000u /* exclusive end of heap territory */
#define D2R_VM_TOP         0x7F000000u /* free-arena allocations from here */
#define D2R_VM_FLOOR       0x10000000u /* ...down to this floor            */
#define D2R_TEB_FIRST      0x7FFD4000u /* first worker TEB (LOADER.md §2)  */
#define D2R_TEB_SLOTS      512u        /* 0x7FFD4000 descending            */

typedef struct {
    d2r_memory *owner;
    uint32_t    start;
    uint32_t    size;
    int         kind;
    int         alloc_prot; /* D2R_PROT_* of the allocation (Win32 view) */
} vm_region;

typedef struct {
    d2r_memory *owner;
    uint32_t    allocation; /* allocation base: adjacent regions stay distinct */
    uint32_t    start;
    uint32_t    size;
    int         prot; /* D2R_PROT_* of the committed pages */
} vm_piece;

static vm_region *g_vm;
static uint32_t   g_vm_count, g_vm_cap;
static vm_piece  *g_pieces;
static uint32_t   g_piece_count, g_piece_cap;

static int vm_overlap(d2r_memory *mem, uint32_t start, uint32_t size) {
    for (uint32_t i = 0; i < g_vm_count; i++) {
        if (g_vm[i].owner != mem) continue;
        if ((uint64_t)start < (uint64_t)g_vm[i].start + g_vm[i].size &&
            (uint64_t)g_vm[i].start < (uint64_t)start + size)
            return 1;
    }
    return 0;
}

/* Range must dodge every tracked region AND be untouched arena guard. */
static int vm_range_usable(d2r_memory *mem, uint32_t start, uint32_t size) {
    return !vm_overlap(mem, start, size) && d2r_mem_is_free(mem, start, size);
}

static int vm_reserve(void) {
    if (g_vm_count == UINT32_MAX) return -1;
    if (g_vm_count == g_vm_cap) {
        uint32_t cap = g_vm_cap ? g_vm_cap : 64;
        if (cap <= g_vm_count) {
            if (cap > UINT32_MAX / 2) return -1;
            cap *= 2;
        }
        if ((uint64_t)cap * sizeof *g_vm > SIZE_MAX) return -1;
        vm_region *nv = realloc(g_vm, cap * sizeof *nv);
        if (!nv) return -1;
        g_vm = nv;
        g_vm_cap = cap;
    }
    return 0;
}

static int vm_insert(d2r_memory *mem, uint32_t start, uint32_t size, int kind,
                     int alloc_prot) {
    if (vm_reserve() != 0) return -1;
    g_vm[g_vm_count].owner = mem;
    g_vm[g_vm_count].start = start;
    g_vm[g_vm_count].size = size;
    g_vm[g_vm_count].kind = kind;
    g_vm[g_vm_count].alloc_prot = alloc_prot;
    g_vm_count++;
    return 0;
}

static void vm_remove(d2r_memory *mem, uint32_t start) {
    for (uint32_t i = 0; i < g_vm_count; i++) {
        if (g_vm[i].owner == mem && g_vm[i].start == start) {
            g_vm[i] = g_vm[g_vm_count - 1];
            g_vm_count--;
            return;
        }
    }
}

static void vm_resize(d2r_memory *mem, uint32_t start, uint32_t new_size) {
    for (uint32_t i = 0; i < g_vm_count; i++)
        if (g_vm[i].owner == mem && g_vm[i].start == start) {
            g_vm[i].size = new_size;
            return;
        }
}

static vm_region *vm_find(d2r_memory *mem, uint32_t addr) {
    for (uint32_t i = 0; i < g_vm_count; i++)
        if (g_vm[i].owner == mem && addr >= g_vm[i].start &&
            (uint64_t)addr < (uint64_t)g_vm[i].start + g_vm[i].size)
            return &g_vm[i];
    return NULL;
}

/* First-fit ascending inside [low, high). Returns the base or 0. */
static uint32_t vm_carve_up(d2r_memory *mem, uint32_t low, uint32_t high,
                            uint32_t size, int kind) {
    uint32_t need = (size + 0xFFFFu) & ~0xFFFFu;
    if (need < size) return 0;
    for (uint32_t cand = low;
         cand < high && (uint64_t)cand + need <= high; cand += 0x10000u) {
        if (!vm_range_usable(mem, cand, need)) continue;
        if (vm_insert(mem, cand, need, kind, D2R_PROT_READ | D2R_PROT_WRITE))
            return 0;
        return cand;
    }
    return 0;
}

/* Top-down inside [floor, top). Higher addresses first (LOADER.md §2). */
static uint32_t vm_carve_down(d2r_memory *mem, uint32_t floor, uint32_t top,
                              uint32_t size, int kind) {
    uint32_t need = (size + 0xFFFFu) & ~0xFFFFu;
    if (!need || need < size || need > (uint64_t)top - floor) return 0;
    for (uint32_t cand = (top - need) & ~0xFFFFu;; cand -= 0x10000u) {
        if (vm_range_usable(mem, cand, need)) {
            if (vm_insert(mem, cand, need, kind,
                          D2R_PROT_READ | D2R_PROT_WRITE) == 0)
                return cand;
            return 0;
        }
        if (cand == floor) break;
    }
    return 0;
}

/* Commit a managed span (arena backend only; flat arenas are always
 * fully committed). */
static int vm_commit_span(d2r_memory *mem, uint32_t start, uint32_t size,
                          int prot) {
    if (!d2r_mem_is_arena(mem)) return 0;
    return d2r_mem_map(mem, start, size, prot);
}

/* Reserve before changing arena mappings or table contents. */
static int piece_reserve(uint32_t extra) {
    if (extra > UINT32_MAX - g_piece_count) return -1;
    uint32_t need = g_piece_count + extra;
    if (need > g_piece_cap) {
        uint32_t cap = g_piece_cap ? g_piece_cap : 64;
        while (cap < need) {
            if (cap > UINT32_MAX / 2) {
                cap = need;
                break;
            }
            cap *= 2;
        }
        if ((uint64_t)cap * sizeof *g_pieces > SIZE_MAX) return -1;
        vm_piece *np = realloc(g_pieces, cap * sizeof *np);
        if (!np) return -1;
        g_pieces = np;
        g_piece_cap = cap;
    }
    return 0;
}

/* No allocation after the caller has reserved an insertion slot. Merge
 * both neighbors, but only within this allocation, so query runs are
 * maximal without ever spanning two VirtualAlloc/heap/stack identities. */
static void piece_insert_reserved(d2r_memory *mem, uint32_t start,
                                   uint32_t size, int prot) {
    uint32_t allocation = vm_find(mem, start)->start;
    for (uint32_t i = 0; i < g_piece_count;) {
        vm_piece *p = &g_pieces[i];
        if (p->owner == mem && p->allocation == allocation &&
            p->prot == prot &&
            ((uint64_t)p->start + p->size == start ||
             (uint64_t)start + size == p->start)) {
            if (p->start < start) start = p->start;
            size += p->size;
            g_pieces[i] = g_pieces[--g_piece_count];
            i = 0; /* the expanded span may now touch the other neighbor */
        } else {
            i++;
        }
    }
    g_pieces[g_piece_count].owner = mem;
    g_pieces[g_piece_count].allocation = allocation;
    g_pieces[g_piece_count].start = start;
    g_pieces[g_piece_count].size = size;
    g_pieces[g_piece_count].prot = prot;
    g_piece_count++;
}

static int piece_find(d2r_memory *mem, uint32_t addr, uint32_t *idx) {
    for (uint32_t i = 0; i < g_piece_count; i++)
        if (g_pieces[i].owner == mem && addr >= g_pieces[i].start &&
            (uint64_t)addr < (uint64_t)g_pieces[i].start + g_pieces[i].size) {
            *idx = i;
            return 1;
        }
    return 0;
}

/* A clear can split a containing piece into head and tail. Count every
 * required tail before touching any entry; insertion needs another slot. */
static int piece_prepare_range(d2r_memory *mem, uint32_t start,
                               uint32_t size, uint32_t insertions) {
    uint64_t end = (uint64_t)start + size;
    for (uint32_t i = 0; i < g_piece_count; i++) {
        vm_piece *p = &g_pieces[i];
        if (p->owner == mem && p->start < start &&
            (uint64_t)p->start + p->size > end) {
            if (insertions == UINT32_MAX) return -1;
            insertions++;
        }
    }
    return piece_reserve(insertions);
}

/* Drop/split every overlapping piece. Caller reserves tail capacity. */
static void piece_clear_range_reserved(d2r_memory *mem, uint32_t start,
                                       uint32_t size) {
    for (uint32_t i = 0; i < g_piece_count; i++) {
        vm_piece *p = &g_pieces[i];
        if (p->owner != mem ||
            (uint64_t)p->start + p->size <= start ||
            (uint64_t)start + size <= p->start)
            continue;
        uint32_t lo = p->start > start ? p->start : start;
        uint64_t pend = (uint64_t)p->start + p->size;
        uint64_t cend = (uint64_t)start + size < pend
                            ? (uint64_t)start + size : pend;
        uint32_t head = lo - p->start;
        if (head) {
            /* keep the part above the cleared range as a tail piece */
            vm_piece tail;
            tail.owner = mem;
            tail.allocation = p->allocation;
            tail.start = (uint32_t)cend;
            tail.size = (uint32_t)(pend - cend);
            tail.prot = p->prot;
            p->size = head;
            if (tail.size) g_pieces[g_piece_count++] = tail;
        } else {
            p->start = (uint32_t)cend;
            p->size = (uint32_t)(pend - cend);
            if (p->size == 0) {
                g_pieces[i] = g_pieces[g_piece_count - 1];
                g_piece_count--;
                i--; /* re-examine the swapped-in entry */
            }
        }
    }
}

static void piece_set_range_reserved(d2r_memory *mem, uint32_t start,
                                     uint32_t size, int prot) {
    piece_clear_range_reserved(mem, start, size);
    piece_insert_reserved(mem, start, size, prot);
}

/* Whole allocation removal cannot split another allocation or allocate. */
static void pieces_release_region(d2r_memory *mem, uint32_t start) {
    for (uint32_t i = 0; i < g_piece_count;) {
        if (g_pieces[i].owner == mem && g_pieces[i].allocation == start)
            g_pieces[i] = g_pieces[--g_piece_count];
        else
            i++;
    }
}

/* Arena-resident worker TEBs: 0x7FFD4000 descending (LOADER.md §2). */
static uint8_t g_teb_used[D2R_TEB_SLOTS];

static uint32_t teb_slot_take(void) {
    for (uint32_t i = 0; i < D2R_TEB_SLOTS; i++)
        if (!g_teb_used[i]) {
            g_teb_used[i] = 1;
            return D2R_TEB_FIRST - i * 0x1000u;
        }
    return 0;
}

static void teb_slot_free(uint32_t linear) {
    if (linear > D2R_TEB_FIRST) return;
    uint32_t i = (D2R_TEB_FIRST - linear) / 0x1000u;
    if (i < D2R_TEB_SLOTS) g_teb_used[i] = 0;
}

/* ------------------------------------------------------------------ */
/* Heaps over the emulated arena                                        */
/*                                                                      */
/* Region layout (offsets from `heap`, i.e. from the handle):           */
/*   +0  magic   "HEP2"   +4  region_bytes  +8  free list head (offset) */
/*   +12 top (first untouched byte)       +16 alloc_count               */
/*   +20 live_bytes (payload sum)         +24 flags                     */
/*   +28 reserved. Flags: bit0 = the shim mapped the span (HeapDestroy  */
/* unmaps it); bit1 = growable into the extra-heap band.                */
/* Blocks are contiguous from offset 32 to `top`; each block header is  */
/* 16 bytes: [+0 magic "BLK1"] [+4 payload size] [+8 next-free offset]  */
/* [+12 flags (bit0 = free)]. Payload is 16-byte aligned, sizes round   */
/* up to a multiple of 16. Free coalescing walks the contiguous chain.  */
/* All *_impl helpers below REQUIRE the shim lock to be held.           */
/*                                                                      */
/* Placement (LOADER.md §2): the process heap lives at 0x00C00000 and   */
/* grows into the [0x01000000, 0x10000000) extra-heap band; heaps       */
/* created with base 0 are carved 64 KiB-aligned from that band. The    */
/* whole span is d2r_mem_map'd BEFORE the heap magic is written — on    */
/* the production arena every page starts unmapped and a stray write    */
/* traps. Explicit bases are honored verbatim (and mapped too).         */
/* ------------------------------------------------------------------ */

#define D2R_HEAP_MAGIC 0x48455032u /* "HEP2" */
#define D2R_BLK_MAGIC  0x424C4B31u /* "BLK1" */
#define D2R_HEAP_CB    32u
#define D2R_BLK_HDR    16u
#define D2R_HEAP_FLAG_MAPPED   0x1u /* span committed by us: unmap on free */
#define D2R_HEAP_FLAG_GROWABLE 0x2u /* may extend into the extra band      */
#define D2R_HEAP_DEFAULT_BASE    D2R_HEAP_BAND_LOW  /* 0x00C00000          */
#define D2R_HEAP_DEFAULT_RESERVE 0x00400000u /* 4 MiB process heap         */

static void heap_cache_forget(d2r_memory *mem, uint32_t heap);

static int heap_ok(d2r_memory *mem, uint32_t heap) {
    /* mappedness is checked BEFORE the guarded magic read: a stale
     * handle (heap already destroyed → span unmapped) must fail cleanly,
     * never trap */
    return heap != 0 && (heap & 15u) == 0 &&
           (uint64_t)heap + D2R_HEAP_CB <= d2r_mem_size(mem) &&
           d2r_mem_is_mapped(mem, heap, D2R_HEAP_CB) &&
           rd(mem, heap) == D2R_HEAP_MAGIC;
}

static uint32_t heap_init_region(d2r_memory *mem, uint32_t base,
                                 uint32_t reserve, uint32_t flags) {
    if ((base & 15u) != 0) return 0;
    reserve &= ~15u;
    if (reserve < D2R_HEAP_CB + D2R_BLK_HDR + 16u) return 0;
    if ((uint64_t)base + reserve > d2r_mem_size(mem)) return 0;
    if (vm_overlap(mem, base, reserve)) return 0;
    if (vm_reserve() != 0 || piece_reserve(1) != 0) return 0;
    int mapped_by_us = 0;
    if (d2r_mem_is_arena(mem)) {
        /* Commit before the first metadata write. A fully free span is
         * mapped here (production path); a fully committed span is
         * accepted as-is (legacy d2r_mem_create arenas commit [0,size));
         * a PARTIALLY mapped span is a collision and is refused. */
        int free_here = d2r_mem_is_free(mem, base, reserve);
        int mapped_here = d2r_mem_is_mapped(mem, base, reserve);
        if (!free_here && !mapped_here) return 0;
        if (free_here) {
            if (d2r_mem_map(mem, base, reserve,
                            D2R_PROT_READ | D2R_PROT_WRITE) != 0)
                return 0;
            mapped_by_us = 1;
        }
    }
    if (vm_insert(mem, base, reserve, D2R_VM_KIND_HEAP,
                  D2R_PROT_READ | D2R_PROT_WRITE) != 0)
        return 0;
    wr(mem, base + 0, D2R_HEAP_MAGIC);
    wr(mem, base + 4, reserve);
    wr(mem, base + 8, 0);            /* free_head   */
    wr(mem, base + 12, D2R_HEAP_CB); /* top         */
    wr(mem, base + 16, 0);           /* alloc_count */
    wr(mem, base + 20, 0);           /* live_bytes  */
    wr(mem, base + 24,
       (flags & D2R_HEAP_FLAG_GROWABLE) |
           (uint32_t)(mapped_by_us ? D2R_HEAP_FLAG_MAPPED : 0));
    wr(mem, base + 28, 0);
    piece_insert_reserved(mem, base, reserve, D2R_PROT_READ | D2R_PROT_WRITE);
    return base;
}

uint32_t d2r_HeapCreate(d2r_memory *mem, uint32_t base, uint32_t reserve) {
    if (!mem) return 0;
    shim_lock();
    uint32_t rc;
    if (base == 0) {
        uint32_t span = reserve ? reserve : 0x00040000u /* 256 KiB */;
        uint32_t rounded = (span + 0xFFFFu) & ~0xFFFFu;
        rc = rounded >= span
                 ? vm_carve_up(mem, 0x01000000u, D2R_HEAP_BAND_HIGH,
                                rounded, D2R_VM_KIND_HEAP)
                 : 0;
        if (rc) {
            vm_remove(mem, rc); /* re-inserted with flags below */
            rc = heap_init_region(mem, rc, rounded, D2R_HEAP_FLAG_GROWABLE);
        }
    } else {
        rc = heap_init_region(mem, base, reserve, 0);
    }
    if (!rc) d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
    shim_unlock();
    return rc;
}

/* Grow a growable heap into the extra-heap band when an allocation does
 * not fit (Win32's default heap grows too). Returns 1 when it grew. */
static int heap_try_grow(d2r_memory *mem, uint32_t heap, uint32_t need) {
    if (!d2r_mem_is_arena(mem)) return 0;
    if (!(rd(mem, heap + 24) & D2R_HEAP_FLAG_GROWABLE)) return 0;
    uint32_t region = rd(mem, heap + 4);
    if ((uint64_t)rd(mem, heap + 12) + D2R_BLK_HDR + need >
        (uint64_t)D2R_HEAP_BAND_HIGH - heap)
        return 0; /* impossible request: do not commit the whole band */
    uint64_t want = (uint64_t)region + D2R_BLK_HDR + need;
    if (want > (uint64_t)D2R_HEAP_BAND_HIGH - heap)
        want = (uint64_t)D2R_HEAP_BAND_HIGH - heap;
    uint32_t new_region = (uint32_t)((want + 0xFFFFu) & ~0xFFFFull);
    if (new_region <= region) return 0;
    uint32_t ext_start = heap + region;
    uint32_t ext = new_region - region;
    if (!vm_range_usable(mem, ext_start, ext)) return 0;
    if (piece_prepare_range(mem, heap, new_region, 1) != 0) return 0;
    if (d2r_mem_map(mem, ext_start, ext,
                    D2R_PROT_READ | D2R_PROT_WRITE) != 0)
        return 0;
    wr(mem, heap + 4, new_region);
    vm_resize(mem, heap, new_region);
    piece_set_range_reserved(mem, heap, new_region,
                             D2R_PROT_READ | D2R_PROT_WRITE);
    return 1;
}

int d2r_HeapDestroy(d2r_memory *mem, uint32_t heap) {
    shim_lock();
    int rc = 0;
    if (heap_ok(mem, heap)) {
        uint32_t flags = rd(mem, heap + 24);
        uint32_t region = rd(mem, heap + 4);
        if ((flags & D2R_HEAP_FLAG_MAPPED) && d2r_mem_is_arena(mem)) {
            if (d2r_mem_unmap(mem, heap, region) != 0) {
                d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                shim_unlock();
                return 0;
            }
        } else {
            for (uint32_t w = 0; w < D2R_HEAP_CB; w += 4)
                wr(mem, heap + w, 0);
        }
        pieces_release_region(mem, heap);
        vm_remove(mem, heap);
        heap_cache_forget(mem, heap);
        rc = 1;
    }
    shim_unlock();
    return rc;
}

static d2r_memory *g_proc_heap_mem;
static uint32_t    g_proc_heap;

static uint32_t get_process_heap_impl(d2r_memory *mem) {
    if (g_proc_heap && g_proc_heap_mem == mem) return g_proc_heap;
    if (!mem) return 0;
    if ((uint64_t)D2R_HEAP_DEFAULT_BASE + D2R_HEAP_DEFAULT_RESERVE >
        d2r_mem_size(mem))
        return 0;
    g_proc_heap = heap_init_region(
        mem, D2R_HEAP_DEFAULT_BASE, D2R_HEAP_DEFAULT_RESERVE,
        D2R_HEAP_FLAG_GROWABLE);
    g_proc_heap_mem = g_proc_heap ? mem : NULL;
    return g_proc_heap;
}

static void heap_cache_forget(d2r_memory *mem, uint32_t heap) {
    if (g_proc_heap_mem == mem && g_proc_heap == heap) {
        g_proc_heap_mem = NULL;
        g_proc_heap = 0;
    }
}

uint32_t d2r_GetProcessHeap(d2r_memory *mem) {
    shim_lock();
    uint32_t rc = get_process_heap_impl(mem);
    if (!rc) d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
    shim_unlock();
    return rc;
}

static int blk_live(d2r_memory *mem, uint32_t heap, uint32_t hdr_off) {
    return rd(mem, heap + hdr_off) == D2R_BLK_MAGIC &&
           (rd(mem, heap + hdr_off + 12) & 1u) == 0;
}

static uint32_t heap_alloc_impl(d2r_memory *mem, uint32_t heap, uint32_t flags,
                                uint32_t bytes) {
    if (!heap_ok(mem, heap)) return 0;
    uint32_t region  = rd(mem, heap + 4);
    uint32_t size16  = (bytes + 15u) & ~15u;
    if (size16 < bytes) return 0;               /* overflow              */
    if (size16 == 0) size16 = 16;               /* Win32: 0-byte allocs  */

    /* first fit through the free list */
    uint32_t prev = 0;
    uint32_t cur  = rd(mem, heap + 8);
    while (cur) {
        uint32_t psz   = rd(mem, heap + cur + 4);
        uint32_t cflag = rd(mem, heap + cur + 12);
        if ((cflag & 1u) == 0) return 0;        /* corrupted free list   */
        if (psz >= size16) {
            if (psz >= size16 + D2R_BLK_HDR + 16u) {
                /* split: the remainder becomes a free block at `rem`;
                 * relink the list so prev/head points at rem, not at the
                 * (now live) block itself */
                uint32_t rem = cur + D2R_BLK_HDR + size16;
                wr(mem, heap + rem + 0, D2R_BLK_MAGIC);
                wr(mem, heap + rem + 4, psz - size16 - D2R_BLK_HDR);
                wr(mem, heap + rem + 8, rd(mem, heap + cur + 8));
                wr(mem, heap + rem + 12, 1);
                wr(mem, heap + cur + 4, size16);
                if (prev) wr(mem, heap + prev + 8, rem);
                else      wr(mem, heap + 8, rem);
            } else {
                uint32_t nxt = rd(mem, heap + cur + 8);
                if (prev) wr(mem, heap + prev + 8, nxt);
                else      wr(mem, heap + 8, nxt);
            }
            wr(mem, heap + cur + 12, 0);
            wr(mem, heap + 16, rd(mem, heap + 16) + 1);
            wr(mem, heap + 20, rd(mem, heap + 20) + rd(mem, heap + cur + 4));
            goto done;
        }
        prev = cur;
        cur  = rd(mem, heap + cur + 8);
    }

    { /* carve from the untouched frontier (grow first if it does not fit) */
        if ((uint64_t)rd(mem, heap + 12) + D2R_BLK_HDR + size16 > region) {
            if (!heap_try_grow(mem, heap, size16)) return 0;
            region = rd(mem, heap + 4); /* grew: re-read the span */
        }
        uint32_t top = rd(mem, heap + 12);
        if ((uint64_t)top + D2R_BLK_HDR + size16 > region) return 0;
        wr(mem, heap + top + 0, D2R_BLK_MAGIC);
        wr(mem, heap + top + 4, size16);
        wr(mem, heap + top + 8, 0);
        wr(mem, heap + top + 12, 0);
        wr(mem, heap + 12, top + D2R_BLK_HDR + size16);
        wr(mem, heap + 16, rd(mem, heap + 16) + 1);
        wr(mem, heap + 20, rd(mem, heap + 20) + size16);
        cur = top;
    }

done:
    if (flags & D2R_HEAP_ZERO_MEMORY) {
        uint32_t ptr  = heap + cur + D2R_BLK_HDR;
        static const uint8_t zeros[256];
        uint32_t left = rd(mem, heap + cur + 4);
        while (left) {
            uint32_t chunk = left > sizeof zeros ? (uint32_t)sizeof zeros : left;
            guest_write(mem, ptr, zeros, chunk);
            ptr += chunk;
            left -= chunk;
        }
    }
    return heap + cur + D2R_BLK_HDR;
}

uint32_t d2r_HeapAlloc(d2r_memory *mem, uint32_t heap, uint32_t flags,
                       uint32_t bytes) {
    shim_lock();
    uint32_t rc = heap_alloc_impl(mem, heap, flags, bytes);
    if (!rc) d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
    shim_unlock();
    return rc;
}

static int heap_free_impl(d2r_memory *mem, uint32_t heap, uint32_t ptr) {
    if (!heap_ok(mem, heap) || ptr < heap + D2R_HEAP_CB + D2R_BLK_HDR)
        return 0;
    uint32_t hdr = ptr - heap - D2R_BLK_HDR;
    if (hdr + D2R_BLK_HDR > rd(mem, heap + 12)) return 0; /* past frontier */
    if (!blk_live(mem, heap, hdr)) return 0;    /* double/bogus free     */
    wr(mem, heap + hdr + 12, 1);
    wr(mem, heap + 16, rd(mem, heap + 16) - 1);
    wr(mem, heap + 20, rd(mem, heap + 20) - rd(mem, heap + hdr + 4));

    /* rebuild the free list with adjacent-free coalescing */
    uint32_t top = rd(mem, heap + 12);
    uint32_t new_head = 0;
    uint32_t off = D2R_HEAP_CB;
    while (off < top) {
        uint32_t psz = rd(mem, heap + off + 4);
        if (rd(mem, heap + off + 12) & 1u) {
            uint32_t end = off + D2R_BLK_HDR + psz;
            while (end < top && (rd(mem, heap + end + 12) & 1u)) {
                psz += D2R_BLK_HDR + rd(mem, heap + end + 4);
                end += D2R_BLK_HDR + rd(mem, heap + end + 4);
            }
            wr(mem, heap + off + 4, psz);
            wr(mem, heap + off + 8, new_head);
            new_head = off;
        }
        off += D2R_BLK_HDR + psz;
    }
    wr(mem, heap + 8, new_head);
    return 1;
}

int d2r_HeapFree(d2r_memory *mem, uint32_t heap, uint32_t flags,
                 uint32_t ptr) {
    (void)flags;
    shim_lock();
    int rc = heap_free_impl(mem, heap, ptr);
    shim_unlock();
    return rc;
}

static uint32_t heap_size_impl(d2r_memory *mem, uint32_t heap, uint32_t ptr) {
    if (!heap_ok(mem, heap) || ptr < heap + D2R_HEAP_CB + D2R_BLK_HDR)
        return 0xFFFFFFFFu;
    uint32_t hdr = ptr - heap - D2R_BLK_HDR;
    if (!blk_live(mem, heap, hdr)) return 0xFFFFFFFFu;
    return rd(mem, heap + hdr + 4);
}

uint32_t d2r_HeapSize(d2r_memory *mem, uint32_t heap, uint32_t flags,
                      uint32_t ptr) {
    (void)flags;
    shim_lock();
    uint32_t rc = heap_size_impl(mem, heap, ptr);
    shim_unlock();
    return rc;
}

static uint32_t heap_realloc_impl(d2r_memory *mem, uint32_t heap,
                                  uint32_t flags, uint32_t ptr,
                                  uint32_t bytes) {
    if (!heap_ok(mem, heap)) return 0;
    uint32_t old_size = heap_size_impl(mem, heap, ptr);
    if (old_size == 0xFFFFFFFFu) return 0;
    uint32_t fresh = heap_alloc_impl(mem, heap, flags & D2R_HEAP_ZERO_MEMORY,
                                     bytes);
    if (!fresh) return 0;
    uint32_t keep = old_size < bytes ? old_size : bytes;
    if (keep) d2r_copy(mem, fresh, ptr, keep, D2R_SHIM_PC);
    heap_free_impl(mem, heap, ptr);
    return fresh;
}

uint32_t d2r_HeapReAlloc(d2r_memory *mem, uint32_t heap, uint32_t flags,
                         uint32_t ptr, uint32_t bytes) {
    shim_lock();
    uint32_t rc = heap_realloc_impl(mem, heap, flags, ptr, bytes);
    shim_unlock();
    return rc;
}

/* Global* on the process heap; every block is GMEM_FIXED (handle == addr). */
static uint32_t global_alloc_impl(d2r_memory *mem, uint32_t flags,
                                  uint32_t bytes) {
    uint32_t heap = get_process_heap_impl(mem);
    if (!heap) return 0;
    return heap_alloc_impl(mem, heap,
                           (flags & D2R_GMEM_ZEROINIT) ? D2R_HEAP_ZERO_MEMORY
                                                       : 0,
                           bytes);
}

uint32_t d2r_GlobalAlloc(d2r_memory *mem, uint32_t flags, uint32_t bytes) {
    shim_lock();
    uint32_t rc = global_alloc_impl(mem, flags, bytes);
    shim_unlock();
    return rc;
}

uint32_t d2r_GlobalReAlloc(d2r_memory *mem, uint32_t hmem, uint32_t bytes,
                           uint32_t flags) {
    shim_lock();
    uint32_t heap = get_process_heap_impl(mem);
    uint32_t rc = 0;
    if (heap)
        rc = heap_realloc_impl(mem, heap,
                               (flags & D2R_GMEM_ZEROINIT)
                                   ? D2R_HEAP_ZERO_MEMORY : 0,
                               hmem, bytes);
    shim_unlock();
    return rc;
}

uint32_t d2r_GlobalFree(d2r_memory *mem, uint32_t hmem) {
    shim_lock();
    uint32_t heap = get_process_heap_impl(mem);
    uint32_t rc = hmem;
    if (heap && heap_free_impl(mem, heap, hmem)) rc = 0;
    shim_unlock();
    return rc;
}

uint32_t d2r_GlobalLock(d2r_memory *mem, uint32_t hmem) {
    (void)mem;
    return hmem; /* GMEM_FIXED: handle is the pointer */
}

int d2r_GlobalUnlock(d2r_memory *mem, uint32_t hmem) {
    (void)mem;
    return hmem != 0; /* GMEM_FIXED: always "still locked" = nonzero */
}

uint32_t d2r_GlobalSize(d2r_memory *mem, uint32_t hmem) {
    shim_lock();
    uint32_t heap = get_process_heap_impl(mem);
    uint32_t rc = heap ? heap_size_impl(mem, heap, hmem) : 0;
    shim_unlock();
    return rc;
}

/* ------------------------------------------------------------------ */
/* VirtualAlloc / VirtualFree / VirtualProtect / VirtualQuery           */
/*                                                                      */
/* Mapped straight onto the arena: MEM_RESERVE claims a region in the   */
/* shim VM registry (and commits nothing), MEM_COMMIT maps pages with   */
/* d2r_mem_map, MEM_DECOMMIT unmaps them, MEM_RELEASE removes the       */
/* region. Committed sub-ranges are tracked as pieces (see the VM       */
/* registry block) so VirtualQuery can report State/Protect.            */
/* All *_impl helpers REQUIRE the shim lock to be held.                 */
/* ------------------------------------------------------------------ */

static int prot_from_win32(uint32_t protect, int *out) {
    switch (protect) {
    case D2R_PAGE_NOACCESS: *out = D2R_PROT_NONE; return 1;
    case D2R_PAGE_READONLY: *out = D2R_PROT_READ; return 1;
    case D2R_PAGE_READWRITE:
    case D2R_PAGE_WRITECOPY:
        *out = D2R_PROT_READ | D2R_PROT_WRITE; return 1;
    case D2R_PAGE_EXECUTE: *out = D2R_PROT_EXEC; return 1;
    case D2R_PAGE_EXECUTE_READ: *out = D2R_PROT_READ | D2R_PROT_EXEC; return 1;
    case D2R_PAGE_EXECUTE_READWRITE:
    case D2R_PAGE_EXECUTE_WRITECOPY:
        *out = D2R_PROT_READ | D2R_PROT_WRITE | D2R_PROT_EXEC; return 1;
    default: return 0;
    }
}

static uint32_t prot_to_win32(int prot) {
    int r = prot & D2R_PROT_READ, w = prot & D2R_PROT_WRITE,
        x = prot & D2R_PROT_EXEC;
    if (x && w) return D2R_PAGE_EXECUTE_READWRITE;
    if (x && r) return D2R_PAGE_EXECUTE_READ;
    if (x) return D2R_PAGE_EXECUTE;
    if (r && w) return D2R_PAGE_READWRITE;
    if (r) return D2R_PAGE_READONLY;
    return D2R_PAGE_NOACCESS;
}

static void write_mbi(d2r_memory *mem, uint32_t addr, uint32_t base,
                      uint32_t alloc_base, uint32_t alloc_prot,
                      uint32_t region_size, uint32_t state, uint32_t protect,
                      uint32_t type) {
    static const uint8_t zeros[D2R_MBI_SIZE];
    guest_write(mem, addr, zeros, sizeof zeros);
    wr(mem, addr + 0, base);
    wr(mem, addr + 4, alloc_base);
    wr(mem, addr + 8, alloc_prot);
    wr(mem, addr + 12, region_size);
    wr(mem, addr + 16, state);
    wr(mem, addr + 20, protect);
    wr(mem, addr + 24, type);
}

/* Snapshot the original page runs before a multi-call backend operation.
 * Registry metadata is changed only after success, or to reflect an
 * exceptional rollback failure. Holes carry prot=0. */
typedef struct {
    uint32_t start, size;
    int prot;
    size_t saved_offset;
} vm_run;

static int vm_snapshot_runs(d2r_memory *mem, uint32_t base, uint32_t span,
                             vm_run **out, uint32_t *count) {
    uint64_t end = (uint64_t)base + span;
    uint32_t n = 0;
    vm_run *runs = NULL;
    for (int pass = 0; pass < 2; pass++) {
        uint64_t cursor = base;
        n = 0;
        while (cursor < end) {
            uint64_t stop = end;
            uint32_t idx;
            int prot = 0;
            if (piece_find(mem, (uint32_t)cursor, &idx)) {
                vm_piece *p = &g_pieces[idx];
                uint64_t pend = (uint64_t)p->start + p->size;
                if (pend < stop) stop = pend;
                prot = p->prot;
            } else {
                for (uint32_t i = 0; i < g_piece_count; i++)
                    if (g_pieces[i].owner == mem &&
                        g_pieces[i].start > cursor &&
                        g_pieces[i].start < stop)
                        stop = g_pieces[i].start;
            }
            if (runs) {
                runs[n].start = (uint32_t)cursor;
                runs[n].size = (uint32_t)(stop - cursor);
                runs[n].prot = prot;
                runs[n].saved_offset = 0;
            }
            n++;
            cursor = stop;
        }
        if (!runs) {
            if ((uint64_t)n * sizeof *runs > SIZE_MAX) return -1;
            runs = malloc((size_t)n * sizeof *runs);
            if (!runs) return -1;
        }
    }
    *out = runs;
    *count = n;
    return 0;
}

/* Existing committed pages keep their bytes; virgin pages map zeroed.
 * On one failed backend call, undo every earlier run before returning. */
static int vm_commit_pages(d2r_memory *mem, uint32_t base, uint32_t span,
                           int prot) {
    vm_run *runs;
    uint32_t count;
    if (vm_snapshot_runs(mem, base, span, &runs, &count) != 0) return -1;
    if (count > UINT32_MAX - 2 || piece_reserve(count + 2) != 0) {
        free(runs);
        return -1;
    }
    uint32_t done = 0;
    for (; done < count; done++) {
        vm_run *r = &runs[done];
        if (!d2r_mem_is_arena(mem)) continue;
        int rc = r->prot ? d2r_mem_protect(mem, r->start, r->size, prot)
                         : vm_commit_span(mem, r->start, r->size, prot);
        if (rc != 0) break;
    }
    if (done == count) {
        piece_set_range_reserved(mem, base, span, prot);
        free(runs);
        return 0;
    }
    while (done) {
        vm_run *r = &runs[--done];
        int rc = r->prot ? d2r_mem_protect(mem, r->start, r->size, r->prot)
                         : d2r_mem_unmap(mem, r->start, r->size);
        if (rc != 0) {
            /* Repeated backend failure: retain authority for pages that
             * still carry the new mapping/protection. */
            piece_set_range_reserved(mem, r->start, r->size, prot);
        }
    }
    free(runs);
    return -1;
}

/* Decommit may involve several separately committed runs. Save bytes
 * only for that case, so a failed later unmap can restore earlier runs
 * without turning their contents into zero-filled recommits. */
static int vm_decommit_pages(d2r_memory *mem, uint32_t base, uint32_t span) {
    if (!d2r_mem_is_arena(mem)) {
        if (piece_prepare_range(mem, base, span, 0) != 0) return -1;
        piece_clear_range_reserved(mem, base, span);
        return 0;
    }
    vm_run *runs;
    uint32_t count;
    if (vm_snapshot_runs(mem, base, span, &runs, &count) != 0) return -1;
    if (count > UINT32_MAX - 2 || piece_reserve(count + 2) != 0) {
        free(runs);
        return -1;
    }
    size_t saved_size = 0;
    uint32_t committed = 0;
    for (uint32_t i = 0; i < count; i++) {
        runs[i].saved_offset = saved_size;
        if (runs[i].prot) {
            committed++;
            if (runs[i].size > SIZE_MAX - saved_size) {
                free(runs);
                return -1;
            }
            saved_size += runs[i].size;
        }
    }
    uint8_t *saved = NULL;
    if (committed > 1) {
        saved = malloc(saved_size);
        if (!saved) {
            free(runs);
            return -1;
        }
        for (uint32_t i = 0; i < count; i++)
            if (runs[i].prot)
                memcpy(saved + runs[i].saved_offset,
                       d2r_mem_host_ptr(mem, runs[i].start, runs[i].size),
                       runs[i].size);
    }
    uint32_t done = 0;
    for (; done < count; done++) {
        vm_run *r = &runs[done];
        if (r->prot && d2r_mem_unmap(mem, r->start, r->size) != 0) break;
    }
    if (done == count) {
        piece_clear_range_reserved(mem, base, span);
        free(saved);
        free(runs);
        return 0;
    }
    while (done) {
        vm_run *r = &runs[--done];
        if (!r->prot) continue;
        int writable = D2R_PROT_READ | D2R_PROT_WRITE;
        if (d2r_mem_map(mem, r->start, r->size, writable) != 0) {
            piece_clear_range_reserved(mem, r->start, r->size);
            continue;
        }
        memcpy(d2r_mem_host_ptr(mem, r->start, r->size),
               saved + r->saved_offset, r->size);
        if (r->prot != writable &&
            d2r_mem_protect(mem, r->start, r->size, r->prot) != 0)
            piece_set_range_reserved(mem, r->start, r->size, writable);
    }
    free(saved);
    free(runs);
    return -1;
}

static uint32_t virtual_alloc_impl(d2r_memory *mem, uint32_t address,
                                   uint32_t size, uint32_t type,
                                   uint32_t protect) {
    if (d2r_mem_failed(mem)) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    int prot;
    if (!size || !type ||
        (type & ~(D2R_MEM_COMMIT | D2R_MEM_RESERVE)) ||
        protect == D2R_PAGE_WRITECOPY ||
        protect == D2R_PAGE_EXECUTE_WRITECOPY ||
        !prot_from_win32(protect, &prot) ||
        ((type & D2R_MEM_COMMIT) && !(prot & D2R_PROT_READ))) {
        /* Reservations only record protection; they map no pages.
         * Committed arena pages still require READ: do not silently grant
         * it for NOACCESS or execute-only requests. */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if (address == 0) {
        /* Pick a 64 KiB-aligned base, but reserve/commit only the
         * requested page-rounded extent. A NULL-address MEM_COMMIT without
         * MEM_RESERVE reserves implicitly (Win32; Fog's pool allocator at
         * 0x404DD2 relies on it). type is nonzero, so it holds at least
         * one of the two bits here. */
        uint32_t span = (size + 0xFFFu) & ~0xFFFu;
        if (span < size) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        uint32_t base = vm_carve_down(mem, D2R_VM_FLOOR, D2R_VM_TOP, span,
                                      D2R_VM_KIND_ALLOC);
        if (!base) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        vm_resize(mem, base, span);
        vm_find(mem, base)->alloc_prot = prot;
        if (type & D2R_MEM_COMMIT) {
            if (piece_reserve(1) != 0 ||
                vm_commit_span(mem, base, span, prot) != 0) {
                if (!d2r_mem_failed(mem)) vm_remove(mem, base);
                d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
                return 0;
            }
            piece_insert_reserved(mem, base, span, prot);
        }
        return base;
    }

    vm_region *reg = vm_find(mem, address);
    if (reg && reg->kind == D2R_VM_KIND_ALLOC &&
        (type & D2R_MEM_COMMIT)) {
        /* commit (or re-commit) at page granularity inside a reservation */
        uint32_t base = address & ~0xFFFu;
        uint64_t end = ((uint64_t)address + size + 0xFFFu) & ~0xFFFull;
        uint64_t rend = (uint64_t)reg->start + reg->size;
        if (base < reg->start || end > rend) {
            d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
            return 0;
        }
        if (vm_commit_pages(mem, base, (uint32_t)(end - base), prot) != 0) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        return base;
    }
    if (reg) { /* re-reserving inside a live allocation */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }

    if (!(type & D2R_MEM_RESERVE)) {
        d2r_SetLastError(D2R_ERROR_INVALID_ADDRESS);
        return 0;
    }

    /* new allocation at an explicit address: allocation granularity is
     * 64 KiB, the base rounds down to it like Win32 */
    uint32_t base = address & ~0xFFFFu;
    uint64_t span64 = (((uint64_t)address - base) + size + 0xFFFu) &
                      ~0xFFFull;
    if (span64 > 0xFFFFFFFFull) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    uint32_t span = (uint32_t)span64;
    if (!vm_range_usable(mem, base, span)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (vm_insert(mem, base, span, D2R_VM_KIND_ALLOC, prot) != 0) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (type & D2R_MEM_COMMIT) {
        if (piece_reserve(1) != 0 ||
            vm_commit_span(mem, base, span, prot) != 0) {
            if (!d2r_mem_failed(mem)) vm_remove(mem, base);
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        piece_insert_reserved(mem, base, span, prot);
    }
    return base;
}

uint32_t d2r_VirtualAlloc(d2r_memory *mem, uint32_t address, uint32_t size,
                          uint32_t type, uint32_t protect) {
    if (!mem) return 0;
    shim_lock();
    uint32_t rc = virtual_alloc_impl(mem, address, size, type, protect);
    shim_unlock();
    return rc;
}

static int virtual_free_impl(d2r_memory *mem, uint32_t address, uint32_t size,
                             uint32_t type) {
    /* Even a metadata-only release must retain ownership after terminal
     * backend failure; only quiescent arena teardown can retire it. */
    if (d2r_mem_failed(mem)) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (type == D2R_MEM_RELEASE) {
        if (size != 0) { /* Win32: release takes the allocation base + 0 */
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        vm_region *reg = vm_find(mem, address);
        if (!reg || reg->start != address || reg->kind != D2R_VM_KIND_ALLOC) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (vm_decommit_pages(mem, reg->start, reg->size) != 0) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        vm_remove(mem, address);
        return 1;
    }
    if (type == D2R_MEM_DECOMMIT) {
        vm_region *reg = vm_find(mem, address);
        if (!reg) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        uint32_t base = address & ~0xFFFu;
        uint64_t end = ((uint64_t)address + size + 0xFFFu) & ~0xFFFull;
        uint64_t rend = (uint64_t)reg->start + reg->size;
        if (!size && address == reg->start) end = rend;
        if (base < reg->start || end > rend || (!size && address != reg->start)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (end > base &&
            vm_decommit_pages(mem, base, (uint32_t)(end - base)) != 0) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        return 1;
    }
    d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    return 0;
}

int d2r_VirtualFree(d2r_memory *mem, uint32_t address, uint32_t size,
                    uint32_t type) {
    if (!mem) return 0;
    shim_lock();
    int rc = virtual_free_impl(mem, address, size, type);
    shim_unlock();
    return rc;
}

static int virtual_protect_impl(d2r_memory *mem, uint32_t address,
                                uint32_t size, uint32_t new_protect,
                                uint32_t old_protect_addr) {
    if (d2r_mem_failed(mem)) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    int prot;
    if (!size || !prot_from_win32(new_protect, &prot) ||
        !(prot & D2R_PROT_READ)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    vm_region *reg = vm_find(mem, address);
    if (!reg) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t base = address & ~0xFFFu;
    uint64_t end = ((uint64_t)address + size + 0xFFFu) & ~0xFFFull;
    uint64_t rend = (uint64_t)reg->start + reg->size;
    if (base < reg->start || end > rend || end <= base) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t span = (uint32_t)(end - base);
    /* Win32 requires every page in the range to be committed */
    for (uint32_t off = 0; off < span; off += D2R_PAGE) {
        uint32_t idx;
        if (!piece_find(mem, base + off, &idx)) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
    }
    uint32_t idx;
    uint32_t old_w32 =
        piece_find(mem, base, &idx) ? prot_to_win32(g_pieces[idx].prot)
                                    : prot_to_win32(reg->alloc_prot);
    if (piece_prepare_range(mem, base, span, 1) != 0) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (d2r_mem_is_arena(mem) &&
        d2r_mem_protect(mem, base, span, prot) != 0) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    piece_set_range_reserved(mem, base, span, prot);
    if (old_protect_addr) wr(mem, old_protect_addr, old_w32);
    return 1;
}

int d2r_VirtualProtect(d2r_memory *mem, uint32_t address, uint32_t size,
                       uint32_t new_protect, uint32_t old_protect_addr) {
    if (!mem) return 0;
    shim_lock();
    int rc = virtual_protect_impl(mem, address, size, new_protect,
                                  old_protect_addr);
    shim_unlock();
    return rc;
}

/* Foreign pages the runtime maps as their own one-page allocations, each
 * with a separate d2r_mem_map call: the main TEB and the PEB
 * (dispatch.c d2r_thread_setup_main), the CPUID result page (cpu.c) and
 * every worker TEB slot (teb_slot_take, D2R_TEB_FIRST descending). Main
 * TEB and PEB are adjacent and worker TEBs are adjacent to each other, so
 * a contiguous mapped run must not be merged across them. The values
 * mirror dispatch.h D2R_MAIN_TEB / D2R_PEB and cpu.h D2R_CPUID_PAGE
 * (not included here: cpu.h needs unsigned __int128). */
#define D2R_SYS_MAIN_TEB   0x7FFDE000u
#define D2R_SYS_PEB        0x7FFDF000u
#define D2R_SYS_CPUID_PAGE 0x7FFE1000u
static int foreign_single_page(uint32_t page) {
    if (page == D2R_SYS_MAIN_TEB || page == D2R_SYS_PEB ||
        page == D2R_SYS_CPUID_PAGE)
        return 1;
    return page <= D2R_TEB_FIRST &&
           page >= D2R_TEB_FIRST - (D2R_TEB_SLOTS - 1u) * D2R_PAGE;
}

static int virtual_query_impl(d2r_memory *mem, uint32_t address,
                              uint32_t mbi, uint32_t len) {
    if (d2r_mem_failed(mem)) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    if (!mbi || len < D2R_MBI_SIZE) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    vm_region *reg = vm_find(mem, address);
    if (reg) {
        uint32_t idx;
        if (piece_find(mem, address, &idx)) {
            vm_piece *p = &g_pieces[idx];
            write_mbi(mem, mbi, p->start, reg->start,
                      prot_to_win32(reg->alloc_prot), p->size,
                      D2R_MEM_COMMIT, prot_to_win32(p->prot),
                      D2R_MEM_PRIVATE);
        } else {
            /* a reserved hole inside the allocation */
            uint64_t rstart = reg->start, rend = (uint64_t)reg->start + reg->size;
            uint64_t hole_start = rstart, hole_end = rend;
            for (uint32_t i = 0; i < g_piece_count; i++) {
                vm_piece *p = &g_pieces[i];
                if (p->owner != mem || p->allocation != reg->start) continue;
                uint64_t pend = (uint64_t)p->start + p->size;
                if (pend <= address && pend > hole_start) hole_start = pend;
                if (p->start >= address && p->start < hole_end)
                    hole_end = p->start;
            }
            write_mbi(mem, mbi, (uint32_t)hole_start, reg->start,
                      prot_to_win32(reg->alloc_prot),
                      (uint32_t)(hole_end - hole_start), D2R_MEM_RESERVE,
                      prot_to_win32(reg->alloc_prot), D2R_MEM_PRIVATE);
        }
        return (int)D2R_MBI_SIZE;
    }

    /* not shim-managed: free guard space, or a foreign mapping (the PE
     * image, main stack, TEB/PEB, IAT thunk pages) — reported committed
     * RW/PRIVATE whatever the real page protection (the arena keeps no
     * per-page protection query). VirtualQuery rounds the queried address
     * down to the next PAGE boundary (memoryapi; the shim's GetSystemInfo
     * answers 4 KiB), so BaseAddress is the page containing the address,
     * not the 64 KiB allocation-granularity block. Foreign mappings carry
     * no allocation record, so AllocationBase is INFERRED: the start of
     * the contiguous mapped run below the page, stopping at an unmapped
     * page, a shim-managed region or a known one-page system allocation
     * (foreign_single_page). Arbitrary adjacent foreign mappings are
     * otherwise indistinguishable and are merged; RegionSize runs stop at
     * the same boundaries. */
    uint32_t base = address & ~(D2R_PAGE - 1u);
    int is_arena = d2r_mem_is_arena(mem);
    /* flat fallback: every in-bounds page is committed (calloc backend);
     * only pages past mem_size answer "free" */
    int free_run = is_arena ? d2r_mem_is_free(mem, base, D2R_PAGE)
                            : (int)((uint64_t)base + D2R_PAGE >
                                    d2r_mem_size(mem));
    uint32_t allocation = free_run ? 0u : base;
    if (!free_run) {
        if (is_arena) {
            while (allocation > 0 && !foreign_single_page(allocation)) {
                if (foreign_single_page(allocation - D2R_PAGE)) break;
                if (vm_find(mem, allocation - D2R_PAGE)) break;
                if (!d2r_mem_is_mapped(mem, allocation - D2R_PAGE,
                                       D2R_PAGE))
                    break;
                allocation -= D2R_PAGE;
            }
        } else {
            allocation = address & ~0xFFFFu; /* flat: granularity guess */
        }
    }
    uint64_t limit = d2r_mem_size(mem);
    if (limit > D2R_QUERY_LIMIT) limit = D2R_QUERY_LIMIT;
    for (uint32_t i = 0; i < g_vm_count; i++)
        if (g_vm[i].owner == mem && g_vm[i].start > base &&
            g_vm[i].start < limit)
            limit = g_vm[i].start;
    uint32_t run = D2R_PAGE;
    while ((uint64_t)base + run + D2R_PAGE <= limit) {
        int next = is_arena
                       ? d2r_mem_is_free(mem, base + run, D2R_PAGE)
                       : (int)((uint64_t)base + run + D2R_PAGE >
                               d2r_mem_size(mem));
        if (next != free_run) break;
        if (!free_run && is_arena &&
            (foreign_single_page(base) || foreign_single_page(base + run)))
            break; /* allocation boundary between adjacent mappings */
        run += D2R_PAGE;
    }
    if (free_run) {
        write_mbi(mem, mbi, base, 0, 0, run, D2R_MEM_FREE,
                  D2R_PAGE_NOACCESS, 0);
    } else {
        write_mbi(mem, mbi, base, allocation, D2R_PAGE_READWRITE, run,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE, D2R_MEM_PRIVATE);
    }
    return (int)D2R_MBI_SIZE;
}

int d2r_VirtualQuery(d2r_memory *mem, uint32_t address, uint32_t mbi,
                     uint32_t len) {
    if (!mem) return 0;
    shim_lock();
    int rc = virtual_query_impl(mem, address, mbi, len);
    shim_unlock();
    return rc;
}

int d2r_vm_allocation_bounds(d2r_memory *mem, uint32_t addr,
                             uint32_t *out_base, uint32_t *out_size) {
    if (!mem) return -1;
    shim_lock();
    vm_region *reg = vm_find(mem, addr);
    int rc = -1;
    if (reg) {
        if (out_base) *out_base = reg->start;
        if (out_size) *out_size = reg->size;
        rc = 0;
    }
    shim_unlock();
    return rc;
}

/* ------------------------------------------------------------------ */
/* Threads: one native pthread per guest thread                         */
/*                                                                      */
/* The guest stack is a committed region in the free arena (top-down    */
/* from 0x7F000000, like VirtualAlloc); each thread gets an             */
/* arena-resident TEB (d2r/teb.h mode 2) at 0x7FFD4000 descending,      */
/* installed on entry so FS-relative lifted code sees Win32 values.     */
/* Guest start routines run through d2r_thread_entry_hook, which the    */
/* dispatcher supplies; tests link a native replacement.                */
/* Lock order: shim lock → thread->mtx (never the reverse).             */
/* ------------------------------------------------------------------ */

#define D2R_MAX_THREADS 32
#define D2R_THREAD_DEFAULT_STACK 0x00100000u /* 1 MiB, like Win32      */
#define D2R_THREAD_MIN_STACK     0x00010000u /* 64 KiB                 */

typedef struct d2r_thread {
    pthread_mutex_t mtx;
    pthread_cond_t  cv;          /* gate + exit signal                   */
    uint32_t        monotonic;   /* clock chosen by cond_init            */
    d2r_memory     *mem;
    uint32_t        id;
    uint32_t        start;       /* guest start routine (linear address) */
    uint32_t        param;
    d2r_thread_stop_binding stop_binding; /* immutable before native launch */
    uint32_t        stack_limit; /* low edge of the guest stack          */
    uint32_t        stack_span;
    uint32_t        teb_linear;  /* arena TEB address, 0 on flat arenas  */
    int             refs;        /* table + trampoline + optional group */
    struct d2r_thread *group_next;
    int             grouped;     /* shim lock: execution/cleanup member */
    int             joining;     /* shim lock: unique native join owner */
    int             resume_pending; /* CREATE_SUSPENDED gate released?   */
    int             suspend_count;
    int             cancel;      /* handle closed before the gate opened */
    int             exited;
    int             native_valid;
    int             worker_counted;
    pthread_t       native;
    uint32_t        exit_code;
    int             priority;
} d2r_thread;

static d2r_thread *g_threads[D2R_MAX_THREADS];
static _Thread_local d2r_thread *g_cur_thread;
static uint32_t g_thread_id_counter = 1;
/* Opt-in only. The host binds before any guest execution and retains its
 * arena/dispatch until a closed group reaches COMPLETE. Never reset tokens. */
static uint64_t g_group_serial, g_group_owner;
static d2r_memory *g_group_mem;
static d2r_thread *g_group_members;
static int g_group_closed;
static d2r_thread_stop_binding g_group_stop;

static int thread_group_begin(d2r_memory *mem,
        const d2r_thread_stop_binding *binding, uint64_t *owner) {
    if (!mem || !owner) return D2R_THREAD_GROUP_INVALID;
    shim_lock();
    int busy = g_group_owner != 0;
    for (int i = 0; i < D2R_MAX_THREADS; i++) busy |= g_threads[i] != NULL;
    if (busy || g_group_serial == UINT64_MAX) {
        shim_unlock();
        return D2R_THREAD_GROUP_BUSY;
    }
    g_group_owner = ++g_group_serial;
    g_group_mem = mem;
    g_group_closed = 0;
    if (binding) g_group_stop = *binding;
    else memset(&g_group_stop, 0, sizeof g_group_stop);
    *owner = g_group_owner;
    shim_unlock();
    return D2R_THREAD_GROUP_COMPLETE;
}

int d2r_thread_group_begin(d2r_memory *mem, uint64_t *owner) {
    return thread_group_begin(mem, NULL, owner);
}

int d2r_thread_group_begin_stop(d2r_memory *mem,
        const d2r_thread_stop_binding *binding, uint64_t *owner) {
    if (!binding || binding->abi != D2R_THREAD_STOP_ABI ||
        !binding->session || !binding->stopped || !binding->entry)
        return D2R_THREAD_GROUP_INVALID;
    return thread_group_begin(mem, binding, owner);
}

int d2r_thread_group_close_admission(uint64_t owner) {
    shim_lock();
    int valid = owner && owner == g_group_owner;
    if (valid) g_group_closed = 1;
    shim_unlock();
    return valid ? D2R_THREAD_GROUP_COMPLETE : D2R_THREAD_GROUP_INVALID;
}

int d2r_thread_group_end(uint64_t owner) {
    shim_lock();
    int rc = D2R_THREAD_GROUP_INVALID;
    if (owner && owner == g_group_owner) {
        rc = D2R_THREAD_GROUP_BUSY;
        if (g_group_closed && !g_group_members) {
            g_group_owner = 0;
            g_group_mem = NULL;
            memset(&g_group_stop, 0, sizeof g_group_stop);
            rc = D2R_THREAD_GROUP_COMPLETE;
        }
    }
    shim_unlock();
    return rc;
}

static int thread_handle_is_thread(uint32_t handle) {
    return handle != D2R_CURRENT_THREAD &&
           (handle & ~0xFFFFu) == D2R_THREAD_HANDLE_BASE;
}

/* Callers must hold the shim lock. */
static d2r_thread *thread_from_handle(uint32_t handle) {
    if (handle == D2R_CURRENT_THREAD) return g_cur_thread;
    if (!thread_handle_is_thread(handle)) return NULL;
    uint32_t slot = handle & 0xFFFFu;
    if (slot >= D2R_MAX_THREADS) return NULL;
    return g_threads[slot];
}

static void thread_unref(d2r_thread *t) {
    pthread_mutex_lock(&t->mtx);
    int last = --t->refs == 0;
    pthread_mutex_unlock(&t->mtx);
    if (last) {
        pthread_mutex_destroy(&t->mtx);
        pthread_cond_destroy(&t->cv);
        free(t);
    }
}

/* Cleanup has no caller able to retry a detached worker. Recover from
 * one transient backend failure; persistent failure retains authority. */
static int thread_unmap(d2r_memory *mem, uint32_t start, uint32_t span) {
    if (!d2r_mem_is_arena(mem)) return 0;
    if (d2r_mem_unmap(mem, start, span) == 0) return 0;
    return d2r_mem_unmap(mem, start, span);
}

/* Release the guest stack + TEB back to the VM registry. Runs on the
 * exiting thread with the shim lock NOT held by the caller. */
static void thread_release_resources(d2r_thread *t) {
    shim_lock();
    if (t->stack_span) {
        /* A failed backend unmap retains its allocation authority. */
        if (thread_unmap(t->mem, t->stack_limit, t->stack_span) == 0) {
            pieces_release_region(t->mem, t->stack_limit);
            vm_remove(t->mem, t->stack_limit);
            t->stack_span = 0;
        }
    }
    if (t->teb_linear) {
        if (thread_unmap(t->mem, t->teb_linear, D2R_PAGE) == 0) {
            teb_slot_free(t->teb_linear);
            t->teb_linear = 0;
        }
    }
    shim_unlock();
}

/* Called with a retained reference and joining claimed under shim lock.
 * Native join includes TLS destructors. No runtime locks span the join. */
static int thread_group_join(d2r_thread *t) {
    int rc = t->native_valid ? pthread_join(t->native, NULL) : 0;
    if (!rc) thread_release_resources(t);
    shim_lock();
    if (!rc) t->native_valid = 0;
    t->joining = 0;
    shim_unlock();
    return rc;
}

int d2r_thread_group_join_barrier(uint64_t owner) {
    shim_lock();
    if (!owner || owner != g_group_owner) {
        shim_unlock();
        return D2R_THREAD_GROUP_INVALID;
    }
    if (!g_group_closed) {
        shim_unlock();
        return D2R_THREAD_GROUP_BUSY;
    }
    /* First reserve all members. Concurrent barriers/closers return busy;
     * nothing can remove a member while this barrier owns its joins. */
    for (d2r_thread *t = g_group_members; t; t = t->group_next) {
        pthread_mutex_lock(&t->mtx);
        int busy = !t->exited || t->joining ||
                   (t->native_valid && pthread_equal(t->native, pthread_self()));
        pthread_mutex_unlock(&t->mtx);
        if (busy) {
            shim_unlock();
            return D2R_THREAD_GROUP_BUSY;
        }
    }
    d2r_thread *members = g_group_members;
    if (!members) {
        /* Keep empty completion atomic with end/begin of the next owner. */
        shim_unlock();
        return D2R_THREAD_GROUP_COMPLETE;
    }
    for (d2r_thread *t = members; t; t = t->group_next) t->joining = 1;
    shim_unlock();
    /* Keep the entire list reserved until joins AND cleanup retries finish. */
    int failed = 0;
    for (d2r_thread *t = members; t; t = t->group_next) {
        int rc = t->native_valid ? pthread_join(t->native, NULL) : 0;
        if (!rc) thread_release_resources(t);
        shim_lock();
        if (!rc) t->native_valid = 0;
        failed |= rc != 0 || t->stack_span != 0 || t->teb_linear != 0;
        shim_unlock();
    }
    shim_lock();
    for (d2r_thread *t = members; t; t = t->group_next) t->joining = 0;
    if (!failed) {
        g_group_members = NULL;
        while (members) {
            d2r_thread *next = members->group_next;
            members->grouped = 0;
            members->group_next = NULL;
            thread_unref(members);
            members = next;
        }
    }
    shim_unlock();
    return failed ? D2R_THREAD_GROUP_INCOMPLETE : D2R_THREAD_GROUP_COMPLETE;
}

/* Mark the handle exited/signaled, release resources, drop the
 * trampoline reference. Last call on the guest-thread path. */
static void thread_finish(d2r_thread *t, uint32_t code) {
    /* Unbind the arena TEB before unmapping it. Waiters observe exit only
     * after the guest resources have been released. */
    d2r_teb_install(NULL);
    g_cur_thread = NULL;
    g_rt_in_worker = 0;
    thread_release_resources(t);
    pthread_mutex_lock(&t->mtx);
    t->exited = 1;
    t->exit_code = code;
    int counted = t->worker_counted;
    t->worker_counted = 0;
    pthread_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&t->mtx);
    if (counted) {
        pause_lock();
        atomic_fetch_sub(&g_rt_active_workers, 1u);
        pthread_cond_broadcast(&g_pause_cv);
        pause_unlock();
    }
    thread_unref(t);
}

static void *thread_trampoline(void *arg) {
    d2r_thread *t = arg;
    if (t->teb_linear) {
        /* CreateThread committed and initialized this before launching
         * the pthread, so an allocation failure cannot reach the hook
         * with a fallback TEB lacking the guest stack. */
        d2r_teb_install(d2r_mem_host_ptr(t->mem, t->teb_linear,
                                        sizeof(d2r_teb)));
    }
    pthread_mutex_lock(&t->mtx);
    while (!t->resume_pending && !t->cancel)
        pthread_cond_wait(&t->cv, &t->mtx);
    int cancelled = t->cancel;
    if (!cancelled) {
        t->worker_counted = 1;
        atomic_fetch_add(&g_rt_active_workers, 1u);
    }
    pthread_mutex_unlock(&t->mtx);
    if (!cancelled) {
        g_cur_thread = t;
        g_rt_in_worker = 1;
        /* The dispatcher runs lifted guest code at t->start and returns
         * the ThreadProc's exit code; ExitThread inside guest code never
         * returns here (it goes straight to thread_finish). */
        uint32_t code = 0;
        if (t->stop_binding.session) {
            d2r_thread_stop_binding *b = &t->stop_binding;
            if (!b->stopped(b->session, &code)) {
                int outcome = b->entry(b->session, t->mem, t->start,
                                       t->param, &code);
                if (outcome == D2R_THREAD_ENTRY_STOPPED) {
                    if (!b->stopped(b->session, &code)) abort();
                } else if (outcome != D2R_THREAD_ENTRY_RETURNED) {
                    /* An invalid capability must never manufacture completion. */
                    abort();
                }
            }
        } else {
            code = d2r_thread_entry_hook(t->start, t->param);
        }
        thread_finish(t, code);
    } else {
        /* closed before it ever ran: release what CreateThread made */
        thread_finish(t, 0);
    }
    return NULL;
}

uint32_t d2r_CreateThread(d2r_memory *mem, uint32_t thread_attributes,
                          uint32_t stack_size, uint32_t start_address,
                          uint32_t parameter, uint32_t creation_flags,
                          uint32_t thread_id_addr) {
    (void)thread_attributes; /* security descriptor dropped at the marshal */
    if (!mem || !start_address) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (stack_size > UINT32_MAX - 0xFFFFu) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    shim_lock();
    if (g_group_owner && (g_group_closed || mem != g_group_mem ||
        (g_group_stop.session &&
         g_group_stop.stopped(g_group_stop.session, NULL)))) {
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    d2r_thread *t = calloc(1, sizeof *t);
    int slot = -1;
    for (int i = 0; i < D2R_MAX_THREADS; i++)
        if (!g_threads[i]) {
            slot = i;
            break;
        }
    if (!t || slot < 0) {
        free(t);
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    t->mem = mem;
    t->id = ++g_thread_id_counter;
    t->start = start_address;
    t->param = parameter;
    t->stop_binding = g_group_stop;
    t->refs = 2; /* table + trampoline */
    int suspended = (creation_flags & D2R_CREATE_SUSPENDED) != 0;
    t->resume_pending = !suspended;
    t->suspend_count = suspended ? 1 : 0;
    int mutex_rc = pthread_mutex_init(&t->mtx, NULL);
    if (mutex_rc != 0 || cond_init(&t->cv, &t->monotonic) != 0) {
        if (mutex_rc == 0) pthread_mutex_destroy(&t->mtx);
        free(t);
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }

    uint32_t span = stack_size ? (stack_size + 0xFFFFu) & ~0xFFFFu
                               : D2R_THREAD_DEFAULT_STACK;
    if (span < D2R_THREAD_MIN_STACK) span = D2R_THREAD_MIN_STACK;
    int ok = 0;
    int teb_committed = 0;
    t->stack_limit = vm_carve_down(mem, D2R_VM_FLOOR, D2R_VM_TOP, span,
                                   D2R_VM_KIND_STACK);
    if (t->stack_limit) {
        t->stack_span = span;
        if (piece_reserve(1) == 0 &&
            vm_commit_span(mem, t->stack_limit, span,
                           D2R_PROT_READ | D2R_PROT_WRITE) == 0) {
            piece_insert_reserved(mem, t->stack_limit, span,
                                  D2R_PROT_READ | D2R_PROT_WRITE);
            ok = 1;
        }
    }
    if (ok && d2r_mem_is_arena(mem)) {
        t->teb_linear = teb_slot_take();
        if (!t->teb_linear || !d2r_mem_is_free(mem, t->teb_linear, D2R_PAGE) ||
            d2r_mem_map(mem, t->teb_linear, D2R_PAGE,
                        D2R_PROT_READ | D2R_PROT_WRITE) != 0) {
            ok = 0;
        } else {
            teb_committed = 1;
            d2r_teb *teb = d2r_mem_host_ptr(mem, t->teb_linear, sizeof *teb);
            memset(teb, 0, sizeof *teb);
            teb->exception_list = 0xFFFFFFFFu;
            teb->stack_base = t->stack_limit + t->stack_span;
            teb->stack_limit = t->stack_limit;
            teb->self = t->teb_linear;
        }
    }
    if (ok && g_group_owner) {
        t->grouped = 1;
        t->refs++;
        t->group_next = g_group_members;
        g_group_members = t;
    }
    if (ok) {
        if (pthread_create(&t->native, NULL, thread_trampoline, t) != 0)
            ok = 0;
        else
            t->native_valid = 1;
    }
    if (!ok) {
        if (t->stack_span) {
            uint32_t idx;
            int committed = piece_find(mem, t->stack_limit, &idx);
            if (!committed ||
                thread_unmap(mem, t->stack_limit, t->stack_span) == 0) {
                pieces_release_region(mem, t->stack_limit);
                vm_remove(mem, t->stack_limit);
                t->stack_span = 0;
            }
        }
        if (t->teb_linear &&
            (!teb_committed || thread_unmap(mem, t->teb_linear, D2R_PAGE) == 0)) {
            teb_slot_free(t->teb_linear);
            t->teb_linear = 0;
        }
        if (t->grouped && (t->stack_span || t->teb_linear)) {
            /* Native launch failed after admission. No handle or trampoline
             * owns a reference, but the group must retain cleanup authority.
             * native_valid stays false: the barrier retries only unmaps. */
            t->refs = 1;
            t->exited = 1;
        } else {
            if (t->grouped) g_group_members = t->group_next;
            pthread_mutex_destroy(&t->mtx);
            pthread_cond_destroy(&t->cv);
            free(t);
        }
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    g_threads[slot] = t;
    if (thread_id_addr) wr(mem, thread_id_addr, t->id);
    shim_unlock();
    return D2R_THREAD_HANDLE_BASE | (uint32_t)slot;
}

void d2r_ExitThread(uint32_t exit_code) {
    d2r_thread *t = g_cur_thread;
    if (t) {
        thread_finish(t, exit_code);
    } else {
        /* not a shim thread (CRT/main): nothing to clean up here */
        fprintf(stderr, "d2r: ExitThread outside a shim thread\n");
    }
    pthread_exit(NULL);
}

int d2r_GetExitCodeThread(d2r_memory *mem, uint32_t thread,
                          uint32_t exit_code_addr) {
    shim_lock();
    d2r_thread *t = thread_from_handle(thread);
    int rc = 0;
    if (t) {
        pthread_mutex_lock(&t->mtx);
        uint32_t code = t->exited ? t->exit_code : D2R_STILL_ACTIVE;
        pthread_mutex_unlock(&t->mtx);
        if (exit_code_addr) wr(mem, exit_code_addr, code);
        rc = 1;
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    }
    shim_unlock();
    return rc;
}

uint32_t d2r_SuspendThread(uint32_t thread) {
    shim_lock();
    d2r_thread *t = thread_from_handle(thread);
    uint32_t rc = 0xFFFFFFFFu;
    if (t) {
        pthread_mutex_lock(&t->mtx);
        rc = (uint32_t)t->suspend_count;
        t->suspend_count++; /* enforced at the gate; cooperative once the
                             * guest code is running (see SHIMS.md) */
        pthread_mutex_unlock(&t->mtx);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    }
    shim_unlock();
    return rc;
}

uint32_t d2r_ResumeThread(uint32_t thread) {
    shim_lock();
    d2r_thread *t = thread_from_handle(thread);
    uint32_t rc = 0xFFFFFFFFu;
    if (t) {
        pthread_mutex_lock(&t->mtx);
        rc = (uint32_t)t->suspend_count;
        if (t->suspend_count > 0) {
            t->suspend_count--;
            if (t->suspend_count == 0) {
                t->resume_pending = 1;
                pthread_cond_broadcast(&t->cv);
            }
        }
        pthread_mutex_unlock(&t->mtx);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    }
    shim_unlock();
    return rc;
}

int d2r_SetThreadPriority(uint32_t thread, int priority) {
    shim_lock();
    d2r_thread *t = thread_from_handle(thread);
    int rc = 0;
    if (t) {
        t->priority = priority; /* recorded, never enforced (SHIMS.md) */
        rc = 1;
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    }
    shim_unlock();
    return rc;
}

/* Wait for a thread to exit. Use its condvar's selected clock and a
 * deadline computed once (same scheme as events). */
static uint32_t thread_wait(d2r_thread *t, uint32_t timeout_ms) {
    if (d2r_runtime_worker_checkpoint()) {
        d2r_runtime_worker_exit_if_stopping();
        return D2R_WAIT_FAILED;
    }
    pthread_mutex_lock(&t->mtx);
    if (t == g_cur_thread) {
        /* Win32 self-wait deadlocks; fail fast instead (SHIMS.md) */
        pthread_mutex_unlock(&t->mtx);
        return D2R_WAIT_TIMEOUT;
    }
#ifdef D2R_HAVE_PTHREADS
    int timed = timeout_ms != D2R_WAIT_INFINITE;
    int64_t end_ns = timed ? now_ns_monotonic() + (int64_t)timeout_ms * 1000000 : 0;
    while (!t->exited) {
        int64_t rem_ms = 20;
        if (timed) {
            int64_t rem_ns = end_ns - now_ns_monotonic();
            if (rem_ns <= 0) {
                pthread_mutex_unlock(&t->mtx);
                return D2R_WAIT_TIMEOUT;
            }
            rem_ms = (rem_ns + 999999) / 1000000;
            if (rem_ms > 20) rem_ms = 20;
        }
        struct timespec slice_due;
        deadline_after((uint32_t)rem_ms, t->monotonic, &slice_due);
        int rc = pthread_cond_timedwait(&t->cv, &t->mtx, &slice_due);
        if (t->exited) break;
        if (rc != 0 && rc != ETIMEDOUT) {
            pthread_mutex_unlock(&t->mtx);
            return D2R_WAIT_FAILED;
        }
        if (timed && now_ns_monotonic() >= end_ns) {
            pthread_mutex_unlock(&t->mtx);
            return D2R_WAIT_TIMEOUT;
        }
        if (atomic_load(&g_rt_stopping) || (g_rt_in_worker && atomic_load(&g_rt_paused))) {
            pthread_mutex_unlock(&t->mtx);
            if (d2r_runtime_worker_checkpoint()) {
                d2r_runtime_worker_exit_if_stopping();
                return D2R_WAIT_FAILED;
            }
            pthread_mutex_lock(&t->mtx);
        }
    }
    pthread_mutex_unlock(&t->mtx);
    return D2R_WAIT_OBJECT_0;
#else
    uint32_t rc = t->exited ? D2R_WAIT_OBJECT_0 : D2R_WAIT_TIMEOUT;
    pthread_mutex_unlock(&t->mtx);
    return rc;
#endif
}

/* CloseHandle side: reap a finished thread, or cancel and join a worker
 * still gated by CREATE_SUSPENDED. Never joins under the shim lock (a finishing
 * trampoline needs it to release its stack/TEB). */
static int thread_close_public(uint32_t handle) {
    shim_lock();
    d2r_thread *t = thread_from_handle(handle);
    if (!t || handle == D2R_CURRENT_THREAD) {
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&t->mtx);
    int join = t->exited || !t->resume_pending;
    int grouped = t->grouped;
    int native_valid = t->native_valid;
    pthread_t native = t->native;
    if (grouped) {
        join = join && !t->joining && native_valid &&
               !pthread_equal(native, pthread_self());
        if (join) t->joining = 1;
    }
    if (!t->resume_pending) t->cancel = 1; /* closed before first resume */
    pthread_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&t->mtx);
    g_threads[handle & 0xFFFFu] = NULL;
    shim_unlock();
    if (grouped) {
        if (join) (void)thread_group_join(t);
    } else if (native_valid) {
        if (join) {
            pthread_join(native, NULL);
            thread_release_resources(t); /* retry a failed exit unmap */
        }
        else
            pthread_detach(native); /* keep running, like Win32 */
    }
    thread_unref(t);
    return 1;
}

/* Wait on any guest handle: threads, arena-resident events, else fail. */
uint32_t d2r_WaitForObject(d2r_memory *mem, uint32_t handle,
                           uint32_t timeout_ms) {
    if (thread_handle_is_thread(handle) || handle == D2R_CURRENT_THREAD) {
        shim_lock();
        d2r_thread *t = thread_from_handle(handle);
        if (t) {
            pthread_mutex_lock(&t->mtx);
            t->refs++; /* keep the control block alive across CloseHandle */
            pthread_mutex_unlock(&t->mtx);
        }
        shim_unlock();
        if (!t) return D2R_WAIT_FAILED;
        uint32_t rc = thread_wait(t, timeout_ms);
        thread_unref(t);
        return rc;
    }
    if (mem && rd(mem, handle) == D2R_EVENT_MAGIC) {
        d2r_event *ev = d2r_mem_host_ptr(mem, handle, (uint32_t)sizeof *ev);
        if (ev) return d2r_WaitForSingleObject(ev, timeout_ms);
    }
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return D2R_WAIT_FAILED;
}


uint32_t d2r_GetCurrentProcessId(void) {
#ifdef D2R_HAVE_PTHREADS
    return (uint32_t)getpid();
#else
    return 1;
#endif
}

uint32_t d2r_GetCurrentThreadId(void) {
    d2r_thread *t = g_cur_thread;
    if (t) return t->id; /* stable per-shim-thread id, like Win32 */
#ifdef D2R_HAVE_PTHREADS
    return (uint32_t)(uintptr_t)pthread_self();
#else
    return 1;
#endif
}

uint32_t d2r_GetCurrentProcess(void)  { return D2R_CURRENT_PROCESS; }
uint32_t d2r_GetCurrentThread(void)   { return D2R_CURRENT_THREAD; }

uint32_t d2r_GetVersion(void) {
    /* Claims Windows XP SP3 (5.1 build 2600): below D2 1.14d's floor is
     * risky, above may enable paths we have not shimmed. See SHIMS.md. */
    return 0x0A280105u;
}

/* ------------------------------------------------------------------ */
/* Process / module / command line (CRT startup surface)                */
/*                                                                      */
/* Marshaling: LPCSTR inputs are host copies (the import thunk          */
/* marshals guest bytes); caller OUTPUT buffers stay in the arena as    */
/* uint32_t linear addresses; APIs that RETURN a pointer the guest      */
/* reads directly give back an arena-resident block address.            */
/* ------------------------------------------------------------------ */

#define D2R_CMDLINE_MAX 1024

static char        g_cmdline_host[D2R_CMDLINE_MAX] = "Game.exe";
static d2r_memory *g_cmdline_mem;
static uint32_t    g_cmdline_guest;

/* Win32 always reports the fully qualified image path. Game.exe derives its
 * install directory (D2.ini, MPQs) by cutting at the last backslash, so a
 * bare "Game.exe" yields "Game.exeD2.ini". Default: the sandbox root is the
 * C: drive root and the install directory. */
static char g_module_path[512] = "C:\\Game.exe";

static const char *module_base_name(const char *path) {
    const char *b = path;
    for (const char *p = path; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    return b;
}

void d2r_shim_set_command_line(d2r_memory *mem, const char *cmdline) {
    (void)mem; /* the arena is captured when the guest block is made */
    if (!cmdline) return;
    shim_lock();
    snprintf(g_cmdline_host, sizeof g_cmdline_host, "%s", cmdline);
    g_cmdline_mem = NULL;   /* force re-materialization in the arena */
    g_cmdline_guest = 0;
    shim_unlock();
}

void d2r_shim_set_module_path(const char *path) {
    if (!path) return;
    shim_lock();
    snprintf(g_module_path, sizeof g_module_path, "%s", path);
    shim_unlock();
}

size_t d2r_shim_get_module_path(char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    shim_lock();
    int n = snprintf(out, cap, "%s", g_module_path);
    shim_unlock();
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1u;
}

uint32_t d2r_GetCommandLineA(d2r_memory *mem) {
    shim_lock();
    if (!g_cmdline_guest || g_cmdline_mem != mem) {
        uint32_t heap = get_process_heap_impl(mem);
        if (heap) {
            size_t n = strlen(g_cmdline_host) + 1;
            uint32_t block = heap_alloc_impl(mem, heap, D2R_HEAP_ZERO_MEMORY,
                                             (uint32_t)n);
            if (block) {
                guest_write(mem, block, g_cmdline_host, (uint32_t)n);
                g_cmdline_mem = mem;
                g_cmdline_guest = block;
            }
        }
    }
    uint32_t rc = g_cmdline_guest;
    shim_unlock();
    return rc;
}

uint32_t d2r_GetModuleHandleA(d2r_memory *mem, const char *name) {
    (void)mem;
    if (!name) return D2R_MODULE_HANDLE;
    if (strcasecmp(name, "game.exe") == 0 ||
        strcasecmp(name, g_module_path) == 0 ||
        strcasecmp(name, module_base_name(g_module_path)) == 0)
        return D2R_MODULE_HANDLE;
    d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
    return 0;
}

uint32_t d2r_GetModuleFileNameA(d2r_memory *mem, uint32_t module,
                                uint32_t filename, uint32_t size) {
    if ((module != 0 && module != D2R_MODULE_HANDLE) || !filename) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (size == 0) return 0;
    size_t len = strlen(g_module_path);
    if (len > size - 1u) {
        /* Truncation contract (libloaderapi docs): the path is truncated
         * to nSize characters including the terminating NUL, the return
         * value is nSize, and the last error is ERROR_INSUFFICIENT_BUFFER
         * (on XP the last error stays ERROR_SUCCESS; callers must not
         * rely on it for the truncated case). */
        len = size - 1u;
        guest_write(mem, filename, g_module_path, (uint32_t)len);
        wr8(mem, filename + (uint32_t)len, 0);
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return size;
    }
    guest_write(mem, filename, g_module_path, (uint32_t)len);
    wr8(mem, filename + (uint32_t)len, 0);
    return (uint32_t)len;
}

void d2r_GetStartupInfoA(d2r_memory *mem, uint32_t startup_info) {
    /* STARTUPINFOA, x86 layout, 68 bytes. CRT startup reads cb and
     * dwFlags; everything stays zero so no STARTF_* use is implied. */
    static const uint8_t zeros[68];
    guest_write(mem, startup_info, zeros, sizeof zeros);
    wr(mem, startup_info + 0, 68); /* cb */
}

int d2r_GetVersionExA(d2r_memory *mem, uint32_t version_info) {
    /* OSVERSIONINFOA: cb, major, minor, build, platform, szCSDVersion[128] */
    if (rd(mem, version_info) < 148u) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    static const uint8_t zeros[148];
    guest_write(mem, version_info, zeros, sizeof zeros);
    wr(mem, version_info + 0, 148);
    wr(mem, version_info + 4, 5);     /* dwMajorVersion */
    wr(mem, version_info + 8, 1);     /* dwMinorVersion */
    wr(mem, version_info + 12, 2600); /* dwBuildNumber  */
    wr(mem, version_info + 16, 2);    /* VER_PLATFORM_WIN32_NT */
    guest_write(mem, version_info + 20, "Service Pack 3", 15);
    return 1;
}

void d2r_GetSystemInfo(d2r_memory *mem, uint32_t system_info) {
    /* x86 SYSTEM_INFO (36 bytes). One processor: deterministic and
     * matches the single-threaded bring-up; revisit when the platform
     * shell schedules real worker threads (SHIMS.md). */
    static const uint8_t zeros[36];
    guest_write(mem, system_info, zeros, sizeof zeros);
    wr(mem, system_info + 0, 0);           /* PROCESSOR_ARCHITECTURE_INTEL */
    wr(mem, system_info + 4, 4096);        /* dwPageSize */
    wr(mem, system_info + 8, 0x00010000);  /* lpMinimumApplicationAddress */
    wr(mem, system_info + 12, 0x7FFEFFFF); /* lpMaximumApplicationAddress */
    wr(mem, system_info + 16, 1);          /* dwActiveProcessorMask */
    wr(mem, system_info + 20, 1);          /* dwNumberOfProcessors */
    wr(mem, system_info + 24, 586);        /* dwProcessorType: PENTIUM */
    wr(mem, system_info + 28, 65536);      /* dwAllocationGranularity */
    wr16(mem, system_info + 32, 5);        /* wProcessorLevel: family 5 */
    wr16(mem, system_info + 34, 0);        /* wProcessorRevision */
}

static uint32_t g_exception_filter;
uint32_t d2r_SetUnhandledExceptionFilter(uint32_t filter) {
    shim_lock();
    uint32_t prev = g_exception_filter;
    g_exception_filter = filter; /* stored only; no SEH delivery */
    shim_unlock();
    return prev;
}

uint32_t d2r_SetHandleCount(uint32_t count) {
    return count; /* CRT bookkeeping: no real handle-table limit */
}

void d2r_OutputDebugStringA(const char *text) {
    fprintf(stderr, "d2r: OutputDebugString: %s\n", text ? text : "(null)");
}

/* ------------------------------------------------------------------ */
/* IsBad*Ptr — in-arena range validation (no permission model at M1)    */
/* ------------------------------------------------------------------ */

int d2r_IsBadReadPtr(d2r_memory *mem, uint32_t ptr, uint32_t bytes) {
    if (!mem) return 1;
    if (bytes == 0) return ptr >= d2r_mem_size(mem);
    return !range_ok(mem, ptr, bytes);
}

int d2r_IsBadWritePtr(d2r_memory *mem, uint32_t ptr, uint32_t bytes) {
    return d2r_IsBadReadPtr(mem, ptr, bytes); /* arena RW is uniform */
}

int d2r_IsBadCodePtr(d2r_memory *mem, uint32_t ptr) {
    if (!mem) return 1;
    return ptr >= d2r_mem_size(mem);
}

int d2r_IsBadStringPtrA(d2r_memory *mem, uint32_t ptr, uint32_t max) {
    if (!mem || ptr >= d2r_mem_size(mem)) return 1;
    uint32_t room = d2r_mem_size(mem) - ptr;
    uint32_t scan = max < room ? max : room;
    /* a NUL must appear within `scan` bytes (scan 0 → bad, like Win32) */
    if (scan == 0) return 1;
    for (uint32_t i = 0; i < scan; i++)
        if (rd8(mem, ptr + i) == 0) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Environment                                                          */
/*                                                                      */
/* Host-side table of NAME/VALUE pairs (name compares case-             */
/* insensitively like Win32). The guest-visible block is materialized   */
/* in the arena on demand; FreeEnvironmentStringsA releases that exact  */
/* block back to the process heap.                                      */
/* ------------------------------------------------------------------ */

#define D2R_ENV_MAX 64

static struct {
    char *name;
    char *value; /* NULL = deleted placeholder (kept for casing order) */
} g_env[D2R_ENV_MAX];
static uint32_t      g_env_count;
static d2r_memory   *g_env_block_mem;
static uint32_t      g_env_block_addr;

void d2r_shim_setenv(const char *name, const char *value) {
    if (!name || !*name) return;
    shim_lock();
    uint32_t i;
    for (i = 0; i < g_env_count; i++)
        if (strcasecmp(g_env[i].name, name) == 0) break;
    if (i == g_env_count && g_env_count < D2R_ENV_MAX) {
        g_env[i].name = strdup(name);
        g_env[i].value = NULL;
        if (g_env[i].name) g_env_count++;
    }
    if (i == g_env_count) { shim_unlock(); return; } /* table full */
    free(g_env[i].value);
    g_env[i].value = value ? strdup(value) : NULL;
    shim_unlock();
}

static int env_find(const char *name, uint32_t *out) {
    for (uint32_t i = 0; i < g_env_count; i++) {
        if (g_env[i].value && strcasecmp(g_env[i].name, name) == 0) {
            *out = i;
            return 1;
        }
    }
    return 0;
}

uint32_t d2r_GetEnvironmentVariableA(d2r_memory *mem, const char *name,
                                     uint32_t buffer, uint32_t size) {
    shim_lock();
    uint32_t rc = 0;
    uint32_t idx;
    if (env_find(name, &idx)) {
        size_t len = strlen(g_env[idx].value);
        if (size > len) {
            guest_write(mem, buffer, g_env[idx].value, (uint32_t)len + 1);
            rc = (uint32_t)len;
        } else {
            rc = (uint32_t)len + 1; /* required size incl NUL, like Win32 */
            if (size > 0 && buffer) wr8(mem, buffer, 0);
        }
    } else {
        if (size > 0 && buffer) wr8(mem, buffer, 0);
        rc = 0;
    }
    shim_unlock();
    return rc;
}

int d2r_SetEnvironmentVariableA(d2r_memory *mem, const char *name,
                                const char *value) {
    (void)mem;
    shim_lock();
    d2r_shim_setenv(name, value); /* recursive lock: safe */
    shim_unlock();
    return 1;
}

uint32_t d2r_GetEnvironmentStringsA(d2r_memory *mem) {
    shim_lock();
    if (!g_env_block_addr || g_env_block_mem != mem) {
        size_t total = 1; /* final NUL */
        for (uint32_t i = 0; i < g_env_count; i++) {
            if (!g_env[i].value) continue;
            total += strlen(g_env[i].name) + 1 + strlen(g_env[i].value) + 1;
        }
        uint32_t heap = get_process_heap_impl(mem);
        uint32_t block = 0;
        if (heap && total <= D2R_GUEST_STR_MAX)
            block = heap_alloc_impl(mem, heap, D2R_HEAP_ZERO_MEMORY,
                                    (uint32_t)total);
        if (block) {
            uint32_t p = block;
            for (uint32_t i = 0; i < g_env_count; i++) {
                if (!g_env[i].value) continue;
                size_t nl = strlen(g_env[i].name);
                size_t vl = strlen(g_env[i].value);
                guest_write(mem, p, g_env[i].name, (uint32_t)nl);
                p += (uint32_t)nl;
                wr8(mem, p++, '=');
                guest_write(mem, p, g_env[i].value, (uint32_t)vl);
                p += (uint32_t)vl;
                wr8(mem, p++, 0);
            }
            wr8(mem, p, 0); /* double NUL terminator */
            g_env_block_mem = mem;
            g_env_block_addr = block;
        }
    }
    uint32_t rc = g_env_block_addr;
    shim_unlock();
    return rc;
}

int d2r_FreeEnvironmentStringsA(d2r_memory *mem, uint32_t block) {
    shim_lock();
    int rc = 0;
    if (block && block == g_env_block_addr && g_env_block_mem == mem) {
        uint32_t heap = get_process_heap_impl(mem);
        rc = heap ? heap_free_impl(mem, heap, block) : 0;
        g_env_block_mem = NULL;
        g_env_block_addr = 0;
    }
    shim_unlock();
    return rc;
}

/* ------------------------------------------------------------------ */
/* Interlocked* — atomic under the shim lock                            */
/* ------------------------------------------------------------------ */

uint32_t d2r_InterlockedIncrement(d2r_memory *mem, uint32_t target) {
    shim_lock();
    uint32_t v = rd(mem, target) + 1;
    wr(mem, target, v);
    shim_unlock();
    return v;
}

uint32_t d2r_InterlockedDecrement(d2r_memory *mem, uint32_t target) {
    shim_lock();
    uint32_t v = rd(mem, target) - 1;
    wr(mem, target, v);
    shim_unlock();
    return v;
}

uint32_t d2r_InterlockedExchange(d2r_memory *mem, uint32_t target,
                                 uint32_t value) {
    shim_lock();
    uint32_t old = rd(mem, target);
    wr(mem, target, value);
    shim_unlock();
    return old;
}

uint32_t d2r_InterlockedExchangeAdd(d2r_memory *mem, uint32_t target,
                                    uint32_t value) {
    shim_lock();
    uint32_t old = rd(mem, target);
    wr(mem, target, old + value);
    shim_unlock();
    return old;
}

uint32_t d2r_InterlockedCompareExchange(d2r_memory *mem, uint32_t target,
                                        uint32_t exchange,
                                        uint32_t comperand) {
    shim_lock();
    uint32_t old = rd(mem, target);
    if (old == comperand) wr(mem, target, exchange);
    shim_unlock();
    return old;
}

/* ------------------------------------------------------------------ */
/* NLS: GetACP / GetCPInfo / MultiByteToWideChar / WideCharToMultiByte  */
/* LCMapStringA / GetStringTypeA — ASCII + Latin-1/CP1252 only          */
/* ------------------------------------------------------------------ */

static const uint16_t cp1252_hi[32] = {
    /* bytes 0x80..0x9F; 0x0081/0x008D/0x008F/0x0090/0x009D are the
     * undefined slots, kept as identity controls like Windows does. */
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

static int cp_known(uint32_t code_page) {
    /* 0 = CP_ACP, 1 = CP_OEMCP, 1252 = Windows Latin-1,
     * 28591 = ISO-8859-1 (same mapping for our purposes; SHIMS.md). */
    return code_page == 0 || code_page == 1 || code_page == 1252 ||
           code_page == 28591;
}

uint32_t d2r_GetACP(void) { return 1252; }

int d2r_GetCPInfo(d2r_memory *mem, uint32_t code_page, uint32_t cpinfo) {
    if (!cp_known(code_page)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    /* x86 CPINFO: UINT MaxCharSize; BYTE DefaultChar[2]; BYTE LeadByte[12] */
    static const uint8_t zeros[20];
    guest_write(mem, cpinfo, zeros, sizeof zeros);
    wr(mem, cpinfo + 0, 1);     /* MaxCharSize: single-byte code page */
    wr8(mem, cpinfo + 4, 0x3F); /* DefaultChar[0] = '?' */
    return 1;
}

static uint16_t mb_to_wc(uint8_t b) {
    if (b >= 0x80u && b <= 0x9Fu) return cp1252_hi[b - 0x80u];
    return b; /* 0x00-0x7F and 0xA0-0xFF are identity (Latin-1) */
}

static int wc_to_mb(uint16_t wc, uint8_t *out) {
    if (wc <= 0x00FFu) {
        *out = (uint8_t)wc; /* Latin-1 identity incl. controls 0x80-0x9F */
        return 1;
    }
    for (int i = 0; i < 32; i++) {
        if (cp1252_hi[i] == wc) {
            *out = (uint8_t)(0x80u + i);
            return 1;
        }
    }
    return 0; /* unmappable: caller uses the default char */
}

int d2r_MultiByteToWideChar(d2r_memory *mem, uint32_t code_page,
                            uint32_t flags, const uint8_t *mbs,
                            int32_t cb_mbs, uint32_t wcs, int32_t cch_wcs) {
    (void)flags; /* MB_PRECOMPOSED et al: no-ops for single-byte input */
    if (!cp_known(code_page) || !mbs || cb_mbs == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    /* count pass: source is a host buffer, no guest reads needed */
    int32_t need = 0;
    if (cb_mbs < 0) {
        while (mbs[need] != 0) {
            need++;
            if (need >= (int32_t)D2R_GUEST_STR_MAX) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                return 0;
            }
        }
        need++; /* include the NUL, like Win32 with -1 */
    } else {
        need = cb_mbs;
    }
    if (cch_wcs == 0) return need;
    if (!wcs || cch_wcs < need) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    for (int32_t i = 0; i < need; i++)
        wr16(mem, wcs + 2u * (uint32_t)i, mb_to_wc(mbs[i]));
    return need;
}

int d2r_WideCharToMultiByte(d2r_memory *mem, uint32_t code_page,
                            uint32_t flags, const uint16_t *wcs,
                            int32_t cch_wcs, uint32_t mbs, int32_t cb_mbs,
                            const uint8_t *default_char,
                            int *used_default_char) {
    (void)flags;
    if (!cp_known(code_page) || !wcs || cch_wcs == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    int32_t need = 0;
    if (cch_wcs < 0) {
        while (wcs[need] != 0) {
            need++;
            if (need >= (int32_t)D2R_GUEST_STR_MAX) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                return 0;
            }
        }
        need++; /* include the NUL */
    } else {
        need = cch_wcs;
    }
    if (cb_mbs == 0) return need;
    if (cb_mbs > 0 && cb_mbs < need) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    uint8_t fallback = default_char ? *default_char : (uint8_t)'?';
    int used = 0;
    for (int32_t i = 0; i < need; i++) {
        uint8_t b;
        if (wc_to_mb(wcs[i], &b)) {
            wr8(mem, mbs + (uint32_t)i, b);
        } else {
            wr8(mem, mbs + (uint32_t)i, fallback);
            used = 1;
        }
    }
    if (used_default_char) *used_default_char = used;
    return need;
}

int d2r_LCMapStringA(d2r_memory *mem, uint32_t locale, uint32_t flags,
                     const char *src, int32_t src_len, uint32_t dst,
                     int32_t dst_len) {
    /* locale 0 = LOCALE_SYSTEM_DEFAULT, 0x400 = LOCALE_USER_DEFAULT */
    if (!src || (locale != 0 && locale != 0x400) || flags == 0 ||
        (flags & ~(D2R_LCMAP_LOWERCASE | D2R_LCMAP_UPPERCASE))) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    int32_t need = 0;
    if (src_len < 0) {
        need = (int32_t)strlen(src) + 1;
    } else {
        need = src_len;
    }
    if (dst_len == 0) return need;
    if (!dst || dst_len < need) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    for (int32_t i = 0; i < need; i++) {
        char c = src[i];
        if (flags & D2R_LCMAP_LOWERCASE) c = (char)tolower((unsigned char)c);
        else if (flags & D2R_LCMAP_UPPERCASE)
            c = (char)toupper((unsigned char)c);
        wr8(mem, dst + (uint32_t)i, (uint8_t)c);
    }
    return need;
}

/* CT_CTYPE1 bits (winnls.h) */
#define C1_UPPER 0x0001
#define C1_LOWER 0x0002
#define C1_DIGIT 0x0004
#define C1_SPACE 0x0008
#define C1_PUNCT 0x0010
#define C1_CNTRL 0x0020
#define C1_BLANK 0x0040
#define C1_XDIGIT 0x0080
#define C1_ALPHA 0x0100

static uint16_t ctype1_of(unsigned char c) {
    uint16_t t = 0;
    if (isupper(c)) t |= C1_UPPER;
    if (islower(c)) t |= C1_LOWER;
    if (isdigit(c)) t |= C1_DIGIT;
    if (isspace(c)) t |= C1_SPACE;
    if (ispunct(c)) t |= C1_PUNCT;
    if (iscntrl(c)) t |= C1_CNTRL;
    if (c == ' ' || c == '\t') t |= C1_BLANK;
    if (isxdigit(c)) t |= C1_XDIGIT;
    if (isalpha(c)) t |= C1_ALPHA;
    return t;
}

int d2r_GetStringTypeA(d2r_memory *mem, uint32_t locale, const char *src,
                       int32_t src_len, uint32_t wtypes) {
    if (!src || (locale != 0 && locale != 0x400) || !wtypes) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    int32_t n = src_len < 0 ? (int32_t)strlen(src) + 1 : src_len;
    for (int32_t i = 0; i < n; i++) {
        uint16_t t = src[i] ? ctype1_of((unsigned char)src[i]) : 0;
        wr16(mem, wtypes + 2u * (uint32_t)i, t);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Files: sandbox root + case-insensitive guest path resolution         */
/*                                                                      */
/* Guest paths are normalized ('\'→'/', drive prefixes dropped, UNC     */
/* rejected, "//" folded, "." dropped, ".." rejected) and resolved      */
/* component-by-component against the sandbox root with case-           */
/* insensitive matching, so "Data\Global\foo.txt" finds                 */
/* data/global/foo.txt on a case-sensitive host FS. Components that do  */
/* not exist yet keep the requested casing (they are about to be        */
/* created). Without a root, paths pass through relative to the host    */
/* CWD (tests/dev only).                                                */
/* ------------------------------------------------------------------ */

#define D2R_NATIVE_MAX 1152
#define D2R_MAX_COMPONENTS 64

static char g_fs_root[512];

void d2r_file_set_root(const char *root) {
    if (!root) {
        g_fs_root[0] = '\0';
        return;
    }
    snprintf(g_fs_root, sizeof g_fs_root, "%s", root);
    size_t n = strlen(g_fs_root);
    while (n > 1 && (g_fs_root[n - 1] == '/' || g_fs_root[n - 1] == '\\'))
        g_fs_root[--n] = '\0';
}

/* Normalize a guest path. Returns 0, or -1 on rejection (UNC, "..",
 * too long, empty). Output uses '/' separators, no leading slash. */
static int fs_normalize(const char *in, char *out, size_t cap) {
    if (!in) return -1;
    char norm[1024];
    size_t o = 0;
    const char *p = in;
    if (((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) &&
        p[1] == ':')
        p += 2;                                   /* drive letter: dropped */
    if (p[0] == '\\' && p[1] == '\\') return -1;  /* UNC: unsupported      */
    int prev_sep = 1; /* start acts as a separator: kills leading slashes */
    int components = 0;
    for (; *p; p++) {
        char c = (*p == '\\') ? '/' : *p;
        if (c == '/') {
            prev_sep = 1;
            continue;
        }
        if (prev_sep) {
            /* component boundary: screen "." and ".." */
            if (c == '.') {
                char n1 = p[1];
                if (n1 == '\0' || n1 == '\\' || n1 == '/')
                    continue; /* "." component: dropped */
                if (n1 == '.' &&
                    (p[2] == '\0' || p[2] == '\\' || p[2] == '/'))
                    return -1; /* "..": sandbox escape attempt */
            }
            if (components >= D2R_MAX_COMPONENTS) return -1;
            components++;
            if (o) norm[o++] = '/';
            prev_sep = 0;
        }
        if (o + 1 >= sizeof norm) return -1;
        norm[o++] = c;
    }
    norm[o] = '\0';
    if (cap < o + 1) return -1;
    memcpy(out, norm, o + 1);
    return 0;
}

#ifdef D2R_HAVE_POSIX
/* Resolve `guest` under the sandbox root. allow_missing_tail keeps the
 * requested casing for components that do not exist yet (creation).
 * Returns 0 ok, -1 not found, -2 malformed. */
static int fs_resolve(const char *guest, int allow_missing_tail,
                      char *native, size_t cap) {
    char norm[1024];
    char cur[1024];
    char tmp[1024];
    if (fs_normalize(guest, norm, sizeof norm) != 0) return -2;
    if (!g_fs_root[0]) { /* passthrough mode (dev/tests, no sandboxing) */
        if (cap < strlen(norm) + 1) return -2;
        memcpy(native, norm, strlen(norm) + 1);
        return 0;
    }
    snprintf(cur, sizeof cur, "%s", g_fs_root);
    const char *p = norm;
    while (*p) {
        char comp[256];
        const char *slash = strchr(p, '/');
        size_t len = slash ? (size_t)(slash - p) : strlen(p);
        if (len == 0 || len >= sizeof comp) return -2;
        memcpy(comp, p, len);
        comp[len] = '\0';
        p = slash ? slash + 1 : p + len;

        int n = snprintf(tmp, sizeof tmp, "%s/%s", cur, comp);
        if (n < 0 || n >= (int)sizeof tmp) return -2;
        struct stat st;
        if (stat(tmp, &st) == 0) {
            snprintf(cur, sizeof cur, "%s", tmp);
            continue;
        }
        /* exact miss: scan the directory for a case-insensitive match */
        DIR *d = opendir(cur);
        int matched = 0;
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcasecmp(ent->d_name, comp) != 0) continue;
                int m = snprintf(tmp, sizeof tmp, "%s/%s", cur,
                                 ent->d_name);
                if (m < 0 || m >= (int)sizeof tmp) continue;
                if (stat(tmp, &st) == 0) {
                    snprintf(cur, sizeof cur, "%s", tmp);
                    matched = 1;
                    break;
                }
            }
            closedir(d);
        }
        if (matched) continue;
        if (!allow_missing_tail) return -1;
        /* tail (this component onward) keeps the requested casing */
        int t = snprintf(tmp, sizeof tmp, "%s/%s%s%s", cur, comp,
                         *p ? "/" : "", p);
        if (t < 0 || t >= (int)sizeof tmp) return -2;
        snprintf(cur, sizeof cur, "%s", tmp);
        break;
    }
    if (cap < strlen(cur) + 1) return -2;
    memcpy(native, cur, strlen(cur) + 1);
    return 0;
}
#else
static int fs_resolve(const char *guest, int allow_missing_tail,
                      char *native, size_t cap) {
    char norm[1024];
    (void)allow_missing_tail;
    if (fs_normalize(guest, norm, sizeof norm) != 0) return -2;
    if (cap < strlen(norm) + 1) return -2;
    memcpy(native, norm, strlen(norm) + 1);
    return 0;
}
#endif

/* ------------------------------------------------------------------ */
/* Files: handle table over stdio                                       */
/* ------------------------------------------------------------------ */

#define D2R_MAX_FILES 64

static struct {
    FILE  *f;
    int    used;
    uint32_t access;
    char   path[D2R_NATIVE_MAX + 8]; /* diagnostics; not used for lookup */
} g_files[D2R_MAX_FILES];

static void utf16_to_utf8(const uint16_t *in, char *out, size_t cap) {
    size_t o = 0;
    if (cap == 0) return;
    for (size_t i = 0; in[i] != 0 && o + 4 < cap; i++) {
        uint32_t c = in[i];
        if (c >= 0xD800u && c <= 0xDBFFu && in[i + 1] >= 0xDC00u &&
            in[i + 1] <= 0xDFFFu) {
            c = 0x10000u + ((c - 0xD800u) << 10) + (in[i + 1] - 0xDC00u);
            i++;
        }
        if (c < 0x80u) {
            out[o++] = (char)c;
        } else if (c < 0x800u) {
            out[o++] = (char)(0xC0u | (c >> 6));
            out[o++] = (char)(0x80u | (c & 0x3Fu));
        } else if (c < 0x10000u) {
            out[o++] = (char)(0xE0u | (c >> 12));
            out[o++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[o++] = (char)(0x80u | (c & 0x3Fu));
        } else {
            out[o++] = (char)(0xF0u | (c >> 18));
            out[o++] = (char)(0x80u | ((c >> 12) & 0x3Fu));
            out[o++] = (char)(0x80u | ((c >> 6) & 0x3Fu));
            out[o++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    out[o] = '\0';
}

static int access_ok(uint32_t desired_access) {
    return (desired_access & (D2R_GENERIC_READ | D2R_GENERIC_WRITE)) != 0;
}

static int open_mode(uint32_t desired_access, uint32_t disposition,
                     const char *path, int exists, FILE **out) {
    int rd_ = (desired_access & D2R_GENERIC_READ) != 0;
    int wr_ = (desired_access & D2R_GENERIC_WRITE) != 0;
    *out = NULL;
    const char *mode;
    switch (disposition) {
    case D2R_CREATE_NEW:
        if (!wr_) return D2R_ERROR_INVALID_PARAMETER;
        if (exists) return D2R_ERROR_FILE_EXISTS;
        mode = rd_ ? "w+bx" : "wbx";
        break;
    case D2R_CREATE_ALWAYS:
        if (!wr_) return D2R_ERROR_ACCESS_DENIED;
        mode = rd_ ? "wb+" : "wb";
        break;
    case D2R_OPEN_EXISTING:
        if (!exists) return D2R_ERROR_FILE_NOT_FOUND;
        mode = wr_ ? "r+b" : "rb";
        break;
    case D2R_OPEN_ALWAYS:
        if (exists) {
            mode = wr_ ? "r+b" : "rb";
        } else {
            if (!wr_) return D2R_ERROR_FILE_NOT_FOUND;
            mode = rd_ ? "wb+" : "wb"; /* did not exist: create */
        }
        break;
    case D2R_TRUNCATE_EXISTING:
        if (!exists) return D2R_ERROR_FILE_NOT_FOUND;
        if (!wr_) return D2R_ERROR_ACCESS_DENIED;
        mode = rd_ ? "wb+" : "wb";
        break;
    default:
        return D2R_ERROR_INVALID_PARAMETER;
    }
    *out = fopen(path, mode);
    if (!*out) return D2R_ERROR_ACCESS_DENIED;
    return D2R_ERROR_SUCCESS;
}

static uint32_t file_register(FILE *f, const char *path, uint32_t access) {
    shim_lock();
    for (int i = 0; i < D2R_MAX_FILES; i++) {
        if (!g_files[i].used) {
            g_files[i].f = f;
            g_files[i].used = 1;
            g_files[i].access = access;
            snprintf(g_files[i].path, sizeof g_files[i].path, "%s", path);
            shim_unlock();
            return (uint32_t)(i + 1); /* handles start at 1 */
        }
    }
    fclose(f);
    d2r_SetLastError(D2R_ERROR_TOO_MANY_OPEN_FILES);
    shim_unlock();
    return D2R_INVALID_HANDLE;
}

static FILE *file_lookup(uint32_t handle) {
    if (handle == 0 || handle == D2R_INVALID_HANDLE ||
        handle > D2R_MAX_FILES)
        return NULL;
    return g_files[handle - 1].used ? g_files[handle - 1].f : NULL;
}

uint32_t d2r_CreateFileA(const char *name, uint32_t desired_access,
                         uint32_t share_mode, uint32_t creation_disposition,
                         uint32_t flags_and_attributes) {
    (void)share_mode;
    (void)flags_and_attributes;
    if (!name || !access_ok(desired_access)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_HANDLE;
    }
    char native[D2R_NATIVE_MAX];
    int allow_tail = creation_disposition == D2R_CREATE_NEW ||
                     creation_disposition == D2R_CREATE_ALWAYS ||
                     creation_disposition == D2R_OPEN_ALWAYS;
    int rc = fs_resolve(name, allow_tail, native, sizeof native);
    if (rc == -1) rc = (int)D2R_ERROR_FILE_NOT_FOUND;
    if (rc == -2) rc = (int)D2R_ERROR_INVALID_PARAMETER;
    int exists = 0;
    if (rc == 0) {
        struct stat st;
        exists = stat(native, &st) == 0;
    }
    if (rc == 0 && !exists) {
        /* the tail is about to be created: like Win32, intermediate
         * directories must already exist (ERROR_PATH_NOT_FOUND). */
        char *slash = strrchr(native, '/');
        if (slash && slash != native) {
            struct stat pst;
            *slash = '\0';
            if (!(stat(native, &pst) == 0 && S_ISDIR(pst.st_mode)))
                rc = (int)D2R_ERROR_PATH_NOT_FOUND;
            *slash = '/';
        }
    }
    FILE *f = NULL;
    if (rc == 0) rc = open_mode(desired_access, creation_disposition, native,
                                exists, &f);
    if (rc != (int)D2R_ERROR_SUCCESS) {
        d2r_SetLastError((uint32_t)rc);
        return D2R_INVALID_HANDLE;
    }
    return file_register(f, native, desired_access);
}

uint32_t d2r_CreateFileW(const uint16_t *name, uint32_t desired_access,
                         uint32_t share_mode, uint32_t creation_disposition,
                         uint32_t flags_and_attributes) {
    char path[1024];
    if (!name) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_HANDLE;
    }
    utf16_to_utf8(name, path, sizeof path);
    return d2r_CreateFileA(path, desired_access, share_mode,
                           creation_disposition, flags_and_attributes);
}

int d2r_ReadFile(uint32_t handle, void *buffer, uint32_t bytes,
                 uint32_t *bytes_read) {
    shim_lock();
    if (bytes_read) *bytes_read = 0;
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (!f) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    } else if (!(g_files[handle - 1].access & D2R_GENERIC_READ)) {
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    } else if (!buffer && bytes) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    } else {
        clearerr(f);
        size_t got = bytes ? fread(buffer, 1, bytes, f) : 0;
        if (bytes_read) *bytes_read = (uint32_t)got;
        rc = !ferror(f);
        if (!rc) d2r_SetLastError(D2R_ERROR_READ_FAULT);
        /* Synchronous EOF succeeds with a zero byte count. */
    }
    shim_unlock();
    return rc;
}

int d2r_WriteFile(uint32_t handle, const void *buffer, uint32_t bytes,
                  uint32_t *bytes_written) {
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (f && (buffer || bytes == 0)) {
        size_t put = fwrite(buffer, 1, bytes, f);
        if (bytes_written) *bytes_written = (uint32_t)put;
        rc = put == bytes;
        if (!rc) d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    return rc;
}

/* POSIX off_t is requested at 64 bits above. These wrappers keep the
 * existing non-POSIX stdio fallback bounded by its native long width. */
#ifdef D2R_HAVE_POSIX
#define file_tell ftello
#define file_seek fseeko
#else
#define file_tell ftell
#define file_seek fseek
#endif

int d2r_file_copy_borrowed_tail(uint32_t handle, size_t max_bytes,
                                uint8_t **bytes, size_t *length) {
    if (bytes) *bytes = NULL;
    if (length) *length = 0;
    if (!bytes || !length || !max_bytes) return 0;
    int ok = 0;
    uint8_t *copy = NULL;
    shim_lock();
    FILE *f = file_lookup(handle);
    if (!f || !(g_files[handle - 1].access & D2R_GENERIC_READ)) goto done;
    int64_t origin = file_tell(f);
    if (origin < 0 || file_seek(f, 0, SEEK_END) != 0) goto done;
    int64_t end = file_tell(f);
    if (file_seek(f, origin, SEEK_SET) != 0 || end <= origin) goto done;
    uint64_t count = (uint64_t)(end - origin);
    if (count > max_bytes || count > SIZE_MAX) goto done;
    copy = malloc((size_t)count);
    if (!copy) goto done;
    clearerr(f);
    if (fread(copy, 1, (size_t)count, f) != count || ferror(f)) goto done;
    *bytes = copy;
    *length = (size_t)count;
    copy = NULL;
    ok = 1;
 done:
    free(copy);
    shim_unlock();
    return ok;
}

int d2r_file_dup_slice(uint32_t handle, int *fd_out,
                       int64_t *offset_out, int64_t *size_out) {
    if (fd_out) *fd_out = -1;
    if (offset_out) *offset_out = 0;
    if (size_out) *size_out = 0;
    if (!fd_out || !offset_out || !size_out) return 0;
#ifdef D2R_HAVE_POSIX
    int ok = 0;
    shim_lock();
    FILE *f = file_lookup(handle);
    if (f && (g_files[handle - 1].access & D2R_GENERIC_READ)) {
        int raw_fd = fileno(f);
        struct stat st;
        int64_t origin = file_tell(f);
        if (raw_fd >= 0 && origin >= 0 && fstat(raw_fd, &st) == 0 &&
            (int64_t)st.st_size > origin) {
            int dup_fd = fcntl(raw_fd, F_DUPFD_CLOEXEC, 0);
            if (dup_fd < 0) {
                dup_fd = dup(raw_fd);
                if (dup_fd >= 0) (void)fcntl(dup_fd, F_SETFD, FD_CLOEXEC);
            }
            if (dup_fd >= 0) {
                *fd_out = dup_fd;
                *offset_out = origin;
                *size_out = (int64_t)st.st_size - origin;
                ok = 1;
            }
        }
    }
    shim_unlock();
    return ok;
#else
    (void)handle;
    return 0;
#endif
}

uint32_t d2r_SetFilePointer(uint32_t handle, int32_t distance_lo,
                            const int32_t *distance_hi, uint32_t method) {
    shim_lock();
    FILE *f = file_lookup(handle);
    uint32_t rc = D2R_INVALID_HANDLE;
    if (!f || method > D2R_FILE_END) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    } else {
        /* Legacy raw ABI: the low half is signed and high is input-only.
         * Adapter callers currently compensate for that convention. */
        int64_t dist = distance_hi
            ? (int64_t)*distance_hi * INT64_C(4294967296) : 0;
        int64_t save = file_tell(f), base = 0;
        if ((distance_lo > 0 && dist > INT64_MAX - distance_lo) ||
            (distance_lo < 0 && dist < INT64_MIN - distance_lo)) goto bad;
        dist += distance_lo;
        if (save < 0) goto bad;
        if (method == D2R_FILE_CURRENT) base = save;
        if (method == D2R_FILE_END) {
            if (file_seek(f, 0, SEEK_END) != 0) goto bad;
            base = file_tell(f);
            if (file_seek(f, save, SEEK_SET) != 0 || base < 0) goto bad;
        }
        if (dist > INT64_MAX - base) goto bad;
        int64_t target = base + dist;
        /* No high position output exists in this ABI. Fail before moving
         * instead of reporting a successful truncated position. */
        if (target < 0 || target > UINT32_MAX) goto bad;
        if (file_seek(f, target, SEEK_SET) != 0) goto bad;
        rc = (uint32_t)target;
        if (rc == UINT32_MAX) d2r_SetLastError(D2R_ERROR_SUCCESS);
        goto done;
    bad:
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    }
 done:
    shim_unlock();
    return rc;
}

uint32_t d2r_GetFileSize(uint32_t handle, uint32_t *size_high) {
    shim_lock();
    FILE *f = file_lookup(handle);
    uint32_t rc = D2R_INVALID_HANDLE;
    if (f) {
        int64_t save = file_tell(f);
        if (save < 0 || file_seek(f, 0, SEEK_END) != 0) goto bad;
        int64_t size = file_tell(f);
        if (file_seek(f, save, SEEK_SET) != 0 || size < 0) goto bad;
        if (size_high) *size_high = (uint32_t)((uint64_t)size >> 32);
        rc = (uint32_t)size;
        if (rc == UINT32_MAX) d2r_SetLastError(D2R_ERROR_SUCCESS);
        goto done;
    bad:
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
 done:
    shim_unlock();
    return rc;
}

/* GetFileTime(hFile, lpCreation, lpLastAccess, lpLastWrite) — full
 * host-side body over the stdio file table. The out pointers are host
 * addresses of FILETIME-sized {low, high} dword pairs; NULL leaves that
 * timestamp out, exactly like Win32. Deviation (documented in
 * docs/fleet/status/impl-seams.md): a POSIX filesystem has no creation
 * time, so lpCreationTime receives the same value as the write time;
 * access and write come from fstat(). Returns 1 on success, 0 with
 * ERROR_INVALID_HANDLE for an unknown handle. */
static void unix_time_to_filetime(int64_t seconds, uint32_t out[2]) {
    /* 100 ns ticks between 1601-01-01 and 1970-01-01. */
    uint64_t ticks = (uint64_t)seconds * 10000000ull +
                     116444736000000000ull;
    out[0] = (uint32_t)ticks;
    out[1] = (uint32_t)(ticks >> 32);
}

int d2r_GetFileTime(uint32_t handle, uint32_t creation[2],
                    uint32_t access[2], uint32_t write_[2]) {
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (f) {
        struct stat st;
        memset(&st, 0, sizeof st);
        if (fstat(fileno(f), &st) == 0) {
            uint32_t ft[2];
            unix_time_to_filetime((int64_t)st.st_mtime, ft);
            if (creation) memcpy(creation, ft, sizeof ft);
            if (access) unix_time_to_filetime((int64_t)st.st_atime, access);
            if (write_) unix_time_to_filetime((int64_t)st.st_mtime, write_);
            rc = 1;
        } else {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        }
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    return rc;
}

/* SetFileTime(hFile, ...) — validated success: the handle must be an
 * open file; the timestamps are NOT persisted (no portable C11 way to
 * set file times; the guest's timestamp writes are not load-bearing on
 * this runtime). NULL timestamps stay ignored like Win32. */
int d2r_SetFileTime(uint32_t handle, const uint32_t creation[2],
                    const uint32_t access[2], const uint32_t write_[2]) {
    (void)creation;
    (void)access;
    (void)write_;
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (f) {
        rc = 1;
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    return rc;
}

int d2r_CloseHandle(uint32_t handle) {
    if (thread_handle_is_thread(handle)) return thread_close_public(handle);
    if (d2r_iocp_close_port(handle)) return 1;
    if (find_handle_valid(handle)) {
        shim_lock();
        int rc = d2r_FindClose(handle); /* recursive lock: safe */
        shim_unlock();
        return rc;
    }
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (f) {
        int idx = (int)handle - 1;
        rc = fclose(g_files[idx].f) == 0;
        g_files[idx].f = NULL;
        g_files[idx].used = 0;
        g_files[idx].path[0] = '\0';
        if (!rc) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    if (f) iocp_forget_handle(handle); /* the slot may be reused */
    return rc;
}

int d2r_FlushFileBuffers(uint32_t handle) {
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = f ? fflush(f) == 0 : 0;
    if (!rc) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    shim_unlock();
    return rc;
}

void d2r_file_flush_all(void) {
    shim_lock();
    for (int i = 0; i < D2R_MAX_FILES; i++) {
        if (!g_files[i].used || !g_files[i].f) continue;
        if (!(g_files[i].access & D2R_GENERIC_WRITE)) continue;
        (void)fflush(g_files[i].f);
#ifdef D2R_HAVE_POSIX
        int fd = fileno(g_files[i].f);
        if (fd >= 0) (void)fsync(fd);
#endif
    }
    shim_unlock();
}

uint32_t d2r_GetFileType(uint32_t handle) {
    shim_lock();
    uint32_t rc = file_lookup(handle) ? 1 /* FILE_TYPE_DISK */ : 0;
    shim_unlock();
    return rc;
}

/* ------------------------------------------------------------------ */
/* Registry: in-memory tree with persistence hooks                      */
/*                                                                      */
/* Persisted path format: "<ROOT>\<subkey path>\<value name>", where    */
/* ROOT is one of HKCU HKLM HKCR HKU HKCC and the final component is    */
/* the value name (so root values are "HKCU\<name>").                   */
/* All registry entry points hold the shim lock (the persistence load   */
/* hook may legally call back into d2r_registry_import; the lock is     */
/* recursive).                                                          */
/* ------------------------------------------------------------------ */

#define REG_MAX_KEYS   128
#define REG_MAX_VALUES 512
#define REG_ROOT_TAG   0x40000000u /* subkey handle tag; roots are 0x8000000x */

typedef struct {
    int      used;
    uint32_t parent; /* parent handle (root or subkey), 0 for none */
    char     name[128];
} reg_key;

typedef struct {
    int      used;
    uint32_t key;
    char     name[128];
    uint32_t type;
    uint8_t *data;
    uint32_t len;
} reg_value;

static reg_key   g_keys[REG_MAX_KEYS];
static reg_value g_values[REG_MAX_VALUES];
static d2r_reg_save_fn g_reg_save;
static d2r_reg_load_fn g_reg_load;
static void *g_reg_user;

static int is_root(uint32_t h) {
    return (h & 0xFFFFFFF0u) == 0x80000000u && (h & 0xFu) <= 5u;
}

static const char *root_name(uint32_t h) {
    switch (h) {
    case D2R_HKEY_CLASSES_ROOT:   return "HKCR";
    case D2R_HKEY_CURRENT_USER:   return "HKCU";
    case D2R_HKEY_LOCAL_MACHINE:  return "HKLM";
    case D2R_HKEY_USERS:          return "HKU";
    case D2R_HKEY_CURRENT_CONFIG: return "HKCC";
    default:                      return NULL;
    }
}

static uint32_t root_from_name(const char *s) {
    if (!strcmp(s, "HKCR")) return D2R_HKEY_CLASSES_ROOT;
    if (!strcmp(s, "HKCU")) return D2R_HKEY_CURRENT_USER;
    if (!strcmp(s, "HKLM")) return D2R_HKEY_LOCAL_MACHINE;
    if (!strcmp(s, "HKU")) return D2R_HKEY_USERS;
    if (!strcmp(s, "HKCC")) return D2R_HKEY_CURRENT_CONFIG;
    return 0;
}

static int valid_key(uint32_t h) {
    if (is_root(h)) return root_name(h) != NULL;
    if ((h & REG_ROOT_TAG) != REG_ROOT_TAG) return 0;
    uint32_t idx = h & ~REG_ROOT_TAG;
    return idx < REG_MAX_KEYS && g_keys[idx].used;
}

/* Return failure rather than persisting a truncated path under another key. */
static int key_full_path(uint32_t h, char *buf, size_t cap) {
    if (!cap || !valid_key(h)) return 0;
    if (is_root(h)) {
        const char *name = root_name(h);
        size_t len = strlen(name);
        if (len >= cap) return 0;
        memcpy(buf, name, len + 1);
        return 1;
    }
    uint32_t idx = h & ~REG_ROOT_TAG;
    /* depth is bounded by REG_MAX_KEYS; recurse via parent handles */
    if (!key_full_path(g_keys[idx].parent, buf, cap)) return 0;
    size_t plen = strlen(buf), nlen = strlen(g_keys[idx].name);
    if (cap - plen <= nlen + 1) return 0;
    buf[plen] = '\\';
    memcpy(buf + plen + 1, g_keys[idx].name, nlen + 1);
    return 1;
}

static uint32_t find_child(uint32_t parent, const char *name) {
    for (uint32_t i = 0; i < REG_MAX_KEYS; i++) {
        if (g_keys[i].used && g_keys[i].parent == parent &&
            strcasecmp(g_keys[i].name, name) == 0)
            return REG_ROOT_TAG | i;
    }
    return 0;
}

static uint32_t create_child(uint32_t parent, const char *name) {
    uint32_t existing = find_child(parent, name);
    if (existing) return existing;
    for (uint32_t i = 0; i < REG_MAX_KEYS; i++) {
        if (!g_keys[i].used) {
            g_keys[i].used = 1;
            g_keys[i].parent = parent;
            snprintf(g_keys[i].name, sizeof g_keys[i].name, "%s", name);
            return REG_ROOT_TAG | i;
        }
    }
    return 0;
}

/* Local representation limits, not Windows registry name limits. Reject
 * the complete input before creating any prefix or truncating a name. */
static int reg_path_fits(const char *path) {
    if (!path || strlen(path) >= 512) return 0;
    size_t component = 0;
    for (const char *p = path; *p; p++) {
        if (*p == '\\') component = 0;
        else if (++component >= sizeof g_keys[0].name) return 0;
    }
    return 1;
}

static int reg_subkey_fits(uint32_t key, const char *subkey) {
    char path[520];
    if (!reg_path_fits(subkey) || !key_full_path(key, path, sizeof path))
        return 0;
    if (!*subkey) return 1;
    /* Import also has a 512-byte root-relative key-path buffer. Apply that
     * limit across relative opens/creates, not just each individual input. */
    const char *relative = strchr(path, '\\');
    size_t prefix = relative ? strlen(relative + 1) + 1 : 0;
    return prefix + strlen(subkey) < 512 &&
           sizeof path - strlen(path) > strlen(subkey) + 1;
}

static uint32_t resolve_path(uint32_t root, const char *path, int create) {
    if (!reg_path_fits(path)) return 0;
    char buf[512];
    memcpy(buf, path, strlen(path) + 1);
    uint32_t cur = root;
    char *save = NULL;
    char *tok = buf;
    for (;;) {
        /* strtok_r(NULL, ...) continues the previous tokenization */
        char *next = strtok_r(tok, "\\", &save);
        if (!next) break;
        cur = create ? create_child(cur, next) : find_child(cur, next);
        if (!cur) return 0;
        tok = NULL;
    }
    return cur;
}

static reg_value *find_value(uint32_t key, const char *name) {
    for (uint32_t i = 0; i < REG_MAX_VALUES; i++) {
        reg_value *v = &g_values[i];
        if (!v->used || v->key != key) continue;
        if (strcasecmp(v->name, name) == 0) return v;
    }
    return NULL;
}

/* Set while d2r_registry_import replays persisted values, so loading does
 * not re-trigger the save hook (import bypasses persistence). */
static int g_reg_importing;

static void reg_notify(uint32_t key, const char *name, uint32_t type,
                       const uint8_t *data, uint32_t len) {
    if (!g_reg_save || g_reg_importing) return;
    char path[520];
    if (!key_full_path(key, path, sizeof path)) return;
    size_t plen = strlen(path);
    size_t nlen = strlen(name);
    if (sizeof path - plen <= nlen + 1) return;
    path[plen] = '\\';
    memcpy(path + plen + 1, name, nlen + 1);
    g_reg_save(path, type, data, len, g_reg_user);
}

static int32_t reg_set_value_impl(uint32_t key, const char *name,
                                  uint32_t type, const uint8_t *data,
                                  uint32_t len) {
    if (!valid_key(key) || !name || strlen(name) >= sizeof g_values[0].name ||
        (!data && len))
        return (int32_t)D2R_ERROR_INVALID_PARAMETER;
    /* Validate even without a save hook: a later save/load must be able to
     * represent this value. Reject before allocating or changing its data. */
    char path[520];
    if (!key_full_path(key, path, sizeof path) ||
        sizeof path - strlen(path) <= strlen(name) + 1)
        return (int32_t)D2R_ERROR_INVALID_PARAMETER;
    reg_value *v = find_value(key, name);
    if (!v) {
        for (uint32_t i = 0; i < REG_MAX_VALUES; i++) {
            if (!g_values[i].used) { v = &g_values[i]; break; }
        }
        if (!v) return (int32_t)D2R_ERROR_MORE_DATA; /* table full */
        v->used = 1;
        v->key = key;
        snprintf(v->name, sizeof v->name, "%s", name);
        v->data = NULL;
        v->len = 0;
    }
    uint8_t *fresh = realloc(v->data, len ? len : 1);
    if (!fresh) return (int32_t)D2R_ERROR_MORE_DATA;
    if (len) memcpy(fresh, data, len);
    v->data = fresh;
    v->len = len;
    v->type = type;
    reg_notify(key, name, type, fresh, len);
    return (int32_t)D2R_ERROR_SUCCESS;
}

int32_t d2r_RegOpenKeyExA(uint32_t key, const char *subkey, uint32_t options,
                          uint32_t sam_desired, uint32_t *result) {
    (void)options;
    (void)sam_desired;
    shim_lock();
    int32_t rc = (int32_t)D2R_ERROR_INVALID_PARAMETER;
    if (valid_key(key) && reg_subkey_fits(key, subkey) && result) {
        uint32_t found = resolve_path(key, subkey, 0);
        if (found) {
            *result = found;
            rc = (int32_t)D2R_ERROR_SUCCESS;
        } else {
            rc = (int32_t)D2R_ERROR_FILE_NOT_FOUND;
        }
    }
    shim_unlock();
    return rc;
}

int32_t d2r_RegCreateKeyExA(uint32_t key, const char *subkey,
                            uint32_t reserved, const char *class_,
                            uint32_t options, uint32_t sam_desired,
                            const void *security_attributes,
                            uint32_t *result, uint32_t *disposition) {
    (void)reserved;
    (void)class_;
    (void)options;
    (void)sam_desired;
    (void)security_attributes;
    shim_lock();
    int32_t rc = (int32_t)D2R_ERROR_INVALID_PARAMETER;
    if (valid_key(key) && reg_subkey_fits(key, subkey) && result) {
        uint32_t existed = resolve_path(key, subkey, 0);
        uint32_t made = resolve_path(key, subkey, 1);
        if (made) {
            *result = made;
            if (disposition)
                *disposition = existed ? 2u /* OPENED_EXISTING */
                                       : 1u /* CREATED_NEW */;
            rc = (int32_t)D2R_ERROR_SUCCESS;
        } else {
            rc = (int32_t)D2R_ERROR_FILE_NOT_FOUND;
        }
    }
    shim_unlock();
    return rc;
}

int32_t d2r_RegQueryValueExA(uint32_t key, const char *name,
                             uint32_t *reserved, uint32_t *type, void *buffer,
                             uint32_t *len) {
    (void)reserved;
    shim_lock();
    int32_t rc = (int32_t)D2R_ERROR_INVALID_PARAMETER;
    if (valid_key(key) && name && len) {
        reg_value *v = find_value(key, name);
        if (!v) {
            rc = (int32_t)D2R_ERROR_FILE_NOT_FOUND;
        } else {
            if (type) *type = v->type;
            if (!buffer) { /* size query */
                *len = v->len;
                rc = (int32_t)D2R_ERROR_SUCCESS;
            } else if (*len < v->len) {
                *len = v->len;
                rc = (int32_t)D2R_ERROR_MORE_DATA;
            } else {
                memcpy(buffer, v->data, v->len);
                *len = v->len;
                rc = (int32_t)D2R_ERROR_SUCCESS;
            }
        }
    }
    shim_unlock();
    return rc;
}

int32_t d2r_RegSetValueExA(uint32_t key, const char *name, uint32_t reserved,
                           uint32_t type, const uint8_t *data, uint32_t len) {
    (void)reserved;
    shim_lock();
    int32_t rc = reg_set_value_impl(key, name, type, data, len);
    shim_unlock();
    return rc;
}

int32_t d2r_RegCloseKey(uint32_t key) {
    shim_lock();
    int32_t rc = valid_key(key) ? (int32_t)D2R_ERROR_SUCCESS
                                : (int32_t)D2R_ERROR_INVALID_PARAMETER;
    shim_unlock();
    return rc;
}

void d2r_registry_set_persist(d2r_reg_save_fn save, d2r_reg_load_fn load,
                              void *user) {
    shim_lock();
    g_reg_save = save;
    g_reg_load = load;
    g_reg_user = user;
    shim_unlock();
}

void d2r_registry_load(void) {
    shim_lock();
    if (g_reg_load) g_reg_load(g_reg_user);
    shim_unlock();
}

int d2r_registry_import(const char *path, uint32_t type, const uint8_t *data,
                        uint32_t len) {
    if (!path || strlen(path) >= 520 || (!data && len)) return 0;
    shim_lock();
    int rc = 0;
    char buf[520];
    snprintf(buf, sizeof buf, "%s", path);
    char *sep = strchr(buf, '\\');
    if (sep) {
        *sep = '\0';
        uint32_t root = root_from_name(buf);
        if (root) {
            char *rest = sep + 1;
            /* last component of `rest` is the value name, the rest the
             * subkey path */
            char *last = strrchr(rest, '\\');
            const char *valname;
            char sub[512];
            if (last) {
                *last = '\0';
                valname = last + 1;
                if (strlen(rest) >= sizeof sub) {
                    shim_unlock();
                    return 0;
                }
                memcpy(sub, rest, strlen(rest) + 1);
            } else {
                valname = rest;
                sub[0] = '\0';
            }
            if (!reg_path_fits(sub) ||
                strlen(valname) >= sizeof g_values[0].name) {
                shim_unlock();
                return 0;
            }
            uint32_t key = sub[0] ? resolve_path(root, sub, 1) : root;
            if (key) {
                g_reg_importing = 1; /* never re-notify during replay */
                rc = reg_set_value_impl(key, valname, type, data, len) ==
                     (int32_t)D2R_ERROR_SUCCESS;
                g_reg_importing = 0;
            }
        }
    }
    shim_unlock();
    return rc;
}

void d2r_registry_reset(void) {
    /* Test/shell hygiene: called by the host after guest work is done.
     * Join tracked workers before forgetting allocation authority. A
     * finishing trampoline needs the shim lock, so join outside it. */
    d2r_thread *reap[D2R_MAX_THREADS];
    int n_reap = 0;
    shim_lock();
    /* Opt-in hosts must complete/end the group before post-work hygiene.
     * A void reset cannot report a barrier result; retain all authority. */
    if (g_group_owner) {
        shim_unlock();
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        return;
    }
    for (int i = 0; i < D2R_MAX_THREADS; i++) {
        d2r_thread *t = g_threads[i];
        if (!t) continue;
        g_threads[i] = NULL;
        pthread_mutex_lock(&t->mtx);
        t->cancel = 1; /* pre-start gate: exit without running */
        pthread_cond_broadcast(&t->cv);
        pthread_mutex_unlock(&t->mtx);
        reap[n_reap++] = t;
    }
    shim_unlock();
    for (int i = 0; i < n_reap; i++) {
        d2r_thread *t = reap[i];
        if (t->native_valid) pthread_join(t->native, NULL);
        thread_release_resources(t); /* retry a failed exit unmap */
        thread_unref(t);
    }
    shim_lock();
    g_thread_id_counter = 1;
    tls_slot_used = 0;
    g_exception_filter = 0;
    for (uint32_t i = 0; i < REG_MAX_VALUES; i++) {
        free(g_values[i].data);
        memset(&g_values[i], 0, sizeof g_values[i]);
    }
    memset(g_keys, 0, sizeof g_keys);
    g_reg_save = NULL;
    g_reg_load = NULL;
    g_reg_user = NULL;
    free(g_vm);
    g_vm = NULL;
    g_vm_count = 0;
    g_vm_cap = 0;
    free(g_pieces);
    g_pieces = NULL;
    g_piece_count = 0;
    g_piece_cap = 0;
    memset(g_teb_used, 0, sizeof g_teb_used);
    g_proc_heap_mem = NULL;
    g_proc_heap = 0;
    for (int i = 0; i < D2R_MAX_FILES; i++) {
        if (g_files[i].used) fclose(g_files[i].f);
        g_files[i].f = NULL;
        g_files[i].used = 0;
        g_files[i].path[0] = '\0';
    }
#ifdef D2R_HAVE_POSIX
    find_close_all();
#endif
    for (uint32_t i = 0; i < g_env_count; i++) {
        free(g_env[i].name);
        free(g_env[i].value);
    }
    g_env_count = 0;
    g_env_block_mem = NULL;
    g_env_block_addr = 0;
    g_cmdline_mem = NULL;
    g_cmdline_guest = 0;
    shim_unlock();
}


/* ------------------------------------------------------------------ */
/* Console / diagnostics / debugger (accepted no-ops + stderr echoes)   */
/* ------------------------------------------------------------------ */

int d2r_IsDebuggerPresent(void) { return 0; }

uint32_t d2r_GetConsoleCP(void)       { return 437; /* OEM console */ }
uint32_t d2r_GetConsoleOutputCP(void) { return 437; }

int d2r_GetConsoleMode(d2r_memory *mem, uint32_t handle,
                       uint32_t mode_addr) {
    (void)handle;
    if (mode_addr) wr(mem, mode_addr, 0);
    return 0; /* no console */
}

int d2r_WriteConsoleA(uint32_t handle, const void *buffer, uint32_t chars,
                      uint32_t *written, void *reserved) {
    (void)handle;
    (void)reserved;
    fwrite(buffer, 1, chars, stderr);
    if (written) *written = chars;
    return 1;
}

int d2r_WriteConsoleW(uint32_t handle, const uint16_t *buffer, uint32_t chars,
                      uint32_t *written, void *reserved) {
    (void)handle;
    (void)reserved;
    for (uint32_t i = 0; i < chars; i++)
        fputc(buffer[i] < 0x100 ? (int)buffer[i] : '?', stderr);
    if (written) *written = chars;
    return 1;
}

uint32_t d2r_GetStdHandle(int32_t which) {
    switch (which) {
    case -10: return D2R_STD_INPUT_HANDLE;
    case -11: return D2R_STD_OUTPUT_HANDLE;
    case -12: return D2R_STD_ERROR_HANDLE;
    default:  return 0;
    }
}

int d2r_SetStdHandle(int32_t which, uint32_t handle) {
    (void)which;
    (void)handle;
    return 1; /* accepted; std streams stay on stderr/stdin */
}

int d2r_SetConsoleCtrlHandler(void *handler, int add) {
    (void)handler;
    (void)add;
    return 1; /* accepted; no ctrl events are generated */
}

void d2r_FatalAppExitA(uint32_t action, const char *message) {
    (void)action;
    fprintf(stderr, "d2r: FatalAppExit: %s\n", message ? message : "");
    abort();
}

int d2r_FlushInstructionCache(uint32_t process, const void *base,
                              uint32_t size) {
    (void)process;
    (void)base;
    (void)size;
    return 1; /* nothing to flush: code is native */
}

uint32_t d2r_UnhandledExceptionFilter(uint32_t exception_pointers) {
    fprintf(stderr, "d2r: UnhandledExceptionFilter hit at %08x\n",
            exception_pointers);
    return 0; /* EXCEPTION_CONTINUE_SEARCH */
}

void d2r_RtlUnwind(uint32_t target_frame, uint32_t unwind_ip,
                   uint32_t exception_record, uint32_t retval) {
    /* SEH unwinding does not exist in the lifted model; reaching this
     * means the guest ran an unwind path we have not modeled. */
    (void)target_frame; (void)unwind_ip;
    (void)exception_record; (void)retval;
}

uint32_t d2r_SetErrorMode(uint32_t mode) {
    (void)mode;
    return 0; /* previous mode */
}

/* ------------------------------------------------------------------ */
/* Time of day (SYSTEMTIME: 8 WORDs = 16 bytes, minwinbase.h)           */
/* ------------------------------------------------------------------ */

/* SYSTEMTIME layout (primary documentation, minwinbase.h): wYear,
 * wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds —
 * eight WORD members, identical on every architecture. The shim writes
 * exactly those 16 bytes and never the 32 the old code emitted. */
static void write_systemtime(d2r_memory *mem, uint32_t addr, int local) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    time_t sec = (time_t)ts.tv_sec;
    struct tm tmv;
    if (local) localtime_r(&sec, &tmv);
    else       gmtime_r(&sec, &tmv);
    uint16_t st[8];
    st[0] = (uint16_t)(tmv.tm_year + 1900); /* wYear          */
    st[1] = (uint16_t)(tmv.tm_mon + 1);     /* wMonth         */
    st[2] = (uint16_t)tmv.tm_wday;          /* wDayOfWeek     */
    st[3] = (uint16_t)tmv.tm_mday;          /* wDay           */
    st[4] = (uint16_t)tmv.tm_hour;          /* wHour          */
    st[5] = (uint16_t)tmv.tm_min;           /* wMinute        */
    st[6] = (uint16_t)tmv.tm_sec;           /* wSecond        */
    st[7] = (uint16_t)(ts.tv_nsec / 1000000); /* wMilliseconds */
    for (int i = 0; i < 8; i++)
        wr16(mem, addr + 2u * (uint32_t)i, st[i]);
}

void d2r_GetSystemTime(d2r_memory *mem, uint32_t systemtime) {
    write_systemtime(mem, systemtime, 0);
}

void d2r_GetLocalTime(d2r_memory *mem, uint32_t systemtime) {
    write_systemtime(mem, systemtime, 1);
}

/* ------------------------------------------------------------------ */
/* Locale / code pages (minimal)                                        */
/* ------------------------------------------------------------------ */

uint32_t d2r_GetOEMCP(void) { return 437; }

int d2r_IsValidCodePage(uint32_t code_page) {
    return cp_known(code_page) || code_page == 437 ? 1 : 0;
}

int32_t d2r_CompareStringA(uint32_t locale, uint32_t flags, const char *s1,
                           int32_t len1, const char *s2, int32_t len2) {
    if (!s1 || !s2 || (locale != 0 && locale != 0x400)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    size_t n1 = len1 < 0 ? strlen(s1) + 1 : (size_t)len1;
    size_t n2 = len2 < 0 ? strlen(s2) + 1 : (size_t)len2;
    size_t n = n1 < n2 ? n1 : n2;
    int ci = (flags & D2R_NORM_IGNORECASE) != 0;
    for (size_t i = 0; i < n; i++) {
        int a = (unsigned char)s1[i];
        int b = (unsigned char)s2[i];
        if (ci) { a = tolower(a); b = tolower(b); }
        if (a != b) return a < b ? 1 : 3; /* CSTR_LESS / CSTR_GREATER */
    }
    if (n1 != n2) return n1 < n2 ? 1 : 3;
    return 2; /* CSTR_EQUAL */
}

/* ------------------------------------------------------------------ */
/* System-ish queries (deterministic fake answers)                      */
/* ------------------------------------------------------------------ */

uint32_t d2r_GetDriveTypeA(const char *root) {
    (void)root;
    return D2R_DRIVE_FIXED; /* everything looks like a fixed disk */
}

int d2r_GetDiskFreeSpaceA(d2r_memory *mem, const char *root,
                          uint32_t sectors_per_cluster,
                          uint32_t bytes_per_sector, uint32_t free_clusters,
                          uint32_t total_clusters) {
    (void)root;
    if (sectors_per_cluster) wr(mem, sectors_per_cluster, 32);
    if (bytes_per_sector)    wr(mem, bytes_per_sector, 512);
    if (free_clusters)       wr(mem, free_clusters, 0x00020000u); /* 2 GiB */
    if (total_clusters)      wr(mem, total_clusters, 0x00040000u); /* 4 GiB */
    return 1;
}

uint32_t d2r_GetComputerNameA(d2r_memory *mem, uint32_t buffer,
                              uint32_t size_addr) {
    static const char name[] = "D2RECOMP";
    uint32_t size = size_addr ? rd(mem, size_addr) : 0;
    uint32_t len = (uint32_t)sizeof name - 1; /* chars excl NUL, Win32 */
    if (size < len + 1u) {
        if (size_addr) wr(mem, size_addr, len + 1);
        return 0;
    }
    guest_write(mem, buffer, name, len + 1);
    if (size_addr) wr(mem, size_addr, len);
    return 1;
}

uint32_t d2r_GetWindowsDirectoryA(d2r_memory *mem, uint32_t buffer,
                                  uint32_t size) {
    static const char dir[] = "C:\\Windows";
    uint32_t len = (uint32_t)sizeof dir - 1;
    if (size == 0) return 0;
    uint32_t copied = len < size - 1u ? len : size - 1u;
    guest_write(mem, buffer, dir, copied);
    wr8(mem, buffer + copied, 0);
    return copied;
}

uint32_t d2r_GetTempPathA(d2r_memory *mem, uint32_t buffer, uint32_t size) {
    static const char dir[] = "C:\\Temp\\";
    uint32_t len = (uint32_t)sizeof dir - 1; /* incl trailing NUL, Win32 */
    if (size == 0 || !buffer) return 0;
    if (size < len) return len + 1; /* required size incl NUL */
    guest_write(mem, buffer, dir, len);
    return len; /* chars copied excl NUL */
}

uint32_t d2r_GetTempFileNameA(d2r_memory *mem, const char *path,
                              const char *prefix, uint32_t unique,
                              uint32_t buffer) {
    if (!path || !buffer) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    static uint32_t counter;
    char native[D2R_NATIVE_MAX];
    char tail[64];
    uint32_t id;
    if (unique) {
        id = unique & 0xFFFF;
    } else {
        shim_lock();
        counter++;
        id = counter & 0xFFFF;
        shim_unlock();
    }
    snprintf(tail, sizeof tail, "%s%u.tmp", prefix ? prefix : "d2r", id);
    /* route through the sandbox so the guest cannot escape the root */
    char joined[600];
    snprintf(joined, sizeof joined, "%s/%s", path, tail);
    int rc = fs_resolve(joined, 1, native, sizeof native);
    if (rc != 0) {
        d2r_SetLastError(rc == -1 ? D2R_ERROR_PATH_NOT_FOUND
                                  : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    FILE *f = fopen(native, "wb");
    if (!f) {
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    fclose(f);
    guest_write(mem, buffer, native, (uint32_t)strlen(native) + 1);
    return id;
}

/* ------------------------------------------------------------------ */
/* Profile (win.ini = the same INI store)                               */
/* ------------------------------------------------------------------ */

uint32_t d2r_GetProfileIntA(d2r_memory *mem, const char *section,
                            const char *key, int32_t default_value) {
    return d2r_GetPrivateProfileIntA(mem, section, key, default_value,
                                     "win.ini");
}

uint32_t d2r_GetProfileStringA(d2r_memory *mem, const char *section,
                               const char *key, const char *default_value,
                               uint32_t buffer, uint32_t size) {
    return d2r_GetPrivateProfileStringA(mem, section, key, default_value,
                                        buffer, size, "win.ini");
}

/* ------------------------------------------------------------------ */
/* File management (same sandbox + case-insensitive resolution)         */
/* ------------------------------------------------------------------ */

int d2r_DeleteFileA(const char *name) {
    char native[D2R_NATIVE_MAX];
    int rc = fs_resolve(name, 0, native, sizeof native);
    if (rc != 0) {
        d2r_SetLastError(rc == -1 ? D2R_ERROR_FILE_NOT_FOUND
                                  : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (unlink(native) != 0) {
        d2r_SetLastError(errno == EACCES ? D2R_ERROR_ACCESS_DENIED
                                         : D2R_ERROR_FILE_NOT_FOUND);
        return 0;
    }
    return 1;
}

int d2r_SetEndOfFile(uint32_t handle) {
    shim_lock();
    FILE *f = file_lookup(handle);
    int rc = 0;
    if (f) {
        long pos = ftell(f);
        rc = (ftruncate(fileno(f), pos) == 0);
        if (!rc) d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        fseek(f, pos, SEEK_SET);
    } else {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    return rc;
}

int d2r_CreateDirectoryA(const char *name) {
    char native[D2R_NATIVE_MAX];
    int rc = fs_resolve(name, 1, native, sizeof native);
    if (rc != 0) {
        d2r_SetLastError(rc == -1 ? D2R_ERROR_FILE_NOT_FOUND
                                  : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    /* Win32: an existing file or directory is ERROR_ALREADY_EXISTS (183),
     * not ERROR_FILE_EXISTS (80, CreateFile CREATE_NEW only). Game.exe's
     * mkdir-p loop (0x4023F9) continues only on 183 or 5. */
    if (mkdir(native, 0755) != 0) {
        d2r_SetLastError(errno == EEXIST ? D2R_ERROR_ALREADY_EXISTS
                         : errno == ENOENT ? D2R_ERROR_PATH_NOT_FOUND
                                           : D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    return 1;
}

int d2r_RemoveDirectoryA(const char *name) {
    char native[D2R_NATIVE_MAX];
    int rc = fs_resolve(name, 0, native, sizeof native);
    if (rc != 0) {
        d2r_SetLastError(rc == -1 ? D2R_ERROR_FILE_NOT_FOUND
                                  : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (rmdir(native) != 0) {
        d2r_SetLastError(errno == ENOENT ? D2R_ERROR_FILE_NOT_FOUND
                                         : D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    return 1;
}

int d2r_MoveFileA(const char *from, const char *to) {
    char src[D2R_NATIVE_MAX];
    char dst[D2R_NATIVE_MAX];
    if (!from || !to) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    int rc = fs_resolve(from, 0, src, sizeof src);
    if (rc == 0) rc = fs_resolve(to, 1, dst, sizeof dst);
    if (rc != 0) {
        d2r_SetLastError(rc == -1 ? D2R_ERROR_FILE_NOT_FOUND
                                  : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    /* MoveFileA never replaces an existing target (that is MoveFileExA
     * with MOVEFILE_REPLACE_EXISTING); POSIX rename() would clobber it. */
    struct stat dst_st;
    if (lstat(dst, &dst_st) == 0) {
        d2r_SetLastError(D2R_ERROR_ALREADY_EXISTS);
        return 0;
    }
    if (rename(src, dst) != 0) {
        d2r_SetLastError(errno == ENOENT ? D2R_ERROR_FILE_NOT_FOUND
                                         : D2R_ERROR_ACCESS_DENIED);
        return 0;
    }
    return 1;
}

uint32_t d2r_GetFileAttributesA(const char *name) {
    char native[D2R_NATIVE_MAX];
    int rc = fs_resolve(name, 0, native, sizeof native);
    struct stat st;
    if (rc != 0 || stat(native, &st) != 0) {
        d2r_SetLastError(D2R_ERROR_FILE_NOT_FOUND);
        return 0xFFFFFFFFu; /* INVALID_FILE_ATTRIBUTES */
    }
    if (S_ISDIR(st.st_mode)) return D2R_FILE_ATTRIBUTE_DIRECTORY;
    return D2R_FILE_ATTRIBUTE_NORMAL;
}

/* ------------------------------------------------------------------ */
/* FindFirstFileA / FindNextFileA / FindClose                           */
/*                                                                      */
/* Wildcards '*' and '?', case-insensitive compares; the directory part */
/* resolves through the same sandboxed/case-insensitive layer as files. */
/* Search handles sit just above the file-handle range so CloseHandle   */
/* can route them. WIN32_FIND_DATAA (320 bytes, x86 layout) is written  */
/* to guest memory through the guarded store.                           */
/* ------------------------------------------------------------------ */

#define D2R_FIND_HANDLE_BASE (D2R_MAX_FILES + 1)
#define D2R_MAX_FINDS 16

#if defined(__APPLE__)
#define D2R_ST_NSEC(st) ((st)->st_mtimespec.tv_nsec)
#else
#define D2R_ST_NSEC(st) ((st)->st_mtim.tv_nsec)
#endif

typedef struct {
    int  used;
    int  single;     /* non-wildcard path: exactly one result, no DIR */
    int  single_done;
#ifdef D2R_HAVE_POSIX
    DIR *dir;
#endif
    char dir_path[D2R_NATIVE_MAX + 300]; /* native dir + '/' + entry */
    char pattern[256];
} find_state;

static find_state g_finds[D2R_MAX_FINDS];

static int find_handle_valid(uint32_t h) {
    return h >= D2R_FIND_HANDLE_BASE &&
           h < D2R_FIND_HANDLE_BASE + D2R_MAX_FINDS;
}

/* Recursive wildcard match: '*' any run, '?' any one char, ASCII
 * case-insensitive. Bounded by the name length (no backtracking blowup
 * at D2's pattern sizes). */
static int find_match(const char *pat, const char *s) {
    if (!*pat) return *s == '\0';
    if (*pat == '*') {
        for (const char *c = s;; c++) {
            if (find_match(pat + 1, c)) return 1;
            if (!*c) return 0;
        }
    }
    if (!*s) return 0;
    if (*pat != '?' &&
        tolower((unsigned char)*pat) != tolower((unsigned char)*s))
        return 0;
    return find_match(pat + 1, s + 1);
}

/* 100 ns ticks since 1601-01-01 from a struct stat's mtime. */
static void write_filetime(d2r_memory *mem, uint32_t addr,
                           const struct stat *st) {
    uint64_t ft = (uint64_t)st->st_mtime * 10000000ull +
                  116444736000000000ull + (uint64_t)D2R_ST_NSEC(st) / 100ull;
    for (int i = 0; i < 8; i++)
        wr8(mem, addr + (uint32_t)i, (uint8_t)(ft >> (8 * i)));
}

static void fill_find_data(d2r_memory *mem, uint32_t fd, const char *name,
                           const struct stat *st) {
    static const uint8_t zeros[D2R_FIND_DATA_SIZE];
    guest_write(mem, fd, zeros, sizeof zeros);
    wr(mem, fd + 0, S_ISDIR(st->st_mode) ? D2R_FILE_ATTRIBUTE_DIRECTORY
                                         : D2R_FILE_ATTRIBUTE_ARCHIVE);
    write_filetime(mem, fd + 4, st);   /* ftCreationTime    */
    write_filetime(mem, fd + 12, st);  /* ftLastAccessTime  */
    write_filetime(mem, fd + 20, st);  /* ftLastWriteTime   */
    wr(mem, fd + 28, (uint32_t)((uint64_t)st->st_size >> 32));
    wr(mem, fd + 32, (uint32_t)st->st_size);
    char name8[260];
    snprintf(name8, sizeof name8, "%s", name);
    guest_write(mem, fd + 44, name8, (uint32_t)strlen(name8) + 1);
    /* cAlternateFileName (offset 304, 14 bytes) stays empty */
}

/* Split "dir\leaf" into the directory part and the leaf pattern. */
static void find_split(const char *pattern, char *dir, size_t dcap,
                       const char **leaf) {
    const char *slash = strrchr(pattern, '/');
    const char *back = strrchr(pattern, '\\');
    if (back > slash) slash = back;
    if (!slash) {
        snprintf(dir, dcap, ".");
        *leaf = pattern;
        return;
    }
    size_t n = (size_t)(slash - pattern);
    if (n == 0) n = 1; /* keep "/" roots as "/" */
    snprintf(dir, dcap, "%.*s", (int)n, pattern);
    *leaf = slash + 1;
}

#ifdef D2R_HAVE_POSIX
static find_state *find_slot(void) {
    for (int i = 0; i < D2R_MAX_FINDS; i++)
        if (!g_finds[i].used) return &g_finds[i];
    return NULL;
}

static find_state *find_lookup(uint32_t handle) {
    if (!find_handle_valid(handle)) return NULL;
    find_state *f = &g_finds[handle - D2R_FIND_HANDLE_BASE];
    return f->used ? f : NULL;
}

/* Test/shell hygiene: close every open search (registry_reset). */
static void find_close_all(void) {
#ifdef D2R_HAVE_POSIX
    for (int i = 0; i < D2R_MAX_FINDS; i++) {
        if (g_finds[i].used && g_finds[i].dir) closedir(g_finds[i].dir);
        memset(&g_finds[i], 0, sizeof g_finds[i]);
    }
#endif
}

/* Enumerate: emit the first match from `d`. 0 when none. */
static int find_emit_next(d2r_memory *mem, find_state *f, DIR *d,
                          uint32_t fd) {
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!find_match(f->pattern, ent->d_name)) continue;
        char path[D2R_NATIVE_MAX + 300];
        int n = snprintf(path, sizeof path, "%s/%s", f->dir_path,
                         ent->d_name);
        if (n < 0 || n >= (int)sizeof path) continue;
        struct stat st;
        if (stat(path, &st) != 0) continue;
        fill_find_data(mem, fd, ent->d_name, &st);
        return 1;
    }
    return 0;
}
#endif

uint32_t d2r_FindFirstFileA(d2r_memory *mem, const char *pattern,
                            uint32_t find_data) {
    if (!mem || !pattern || !find_data) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_HANDLE;
    }
#ifndef D2R_HAVE_POSIX
    (void)pattern;
    (void)find_data;
    d2r_SetLastError(D2R_ERROR_FILE_NOT_FOUND);
    return D2R_INVALID_HANDLE;
#else
    shim_lock();
    uint32_t rc = D2R_INVALID_HANDLE;
    char dirpart[512];
    const char *leaf;
    find_split(pattern, dirpart, sizeof dirpart, &leaf);
    if (!*leaf) leaf = "*";
    int has_wild = strpbrk(leaf, "*?") != NULL;

    if (!has_wild) {
        /* a plain path: Win32 reports the file itself as the one match */
        char native[D2R_NATIVE_MAX];
        int r = fs_resolve(pattern, 0, native, sizeof native);
        struct stat st;
        if (r != 0 || stat(native, &st) != 0) {
            d2r_SetLastError(r == -2 ? D2R_ERROR_INVALID_PARAMETER
                                     : D2R_ERROR_FILE_NOT_FOUND);
            goto out;
        }
        find_state *f = find_slot();
        if (!f) {
            d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
            goto out;
        }
        memset(f, 0, sizeof *f);
        f->used = 1;
        f->single = 1;
        /* Win32 reports the on-disk casing of the final component */
        const char *base = strrchr(native, '/');
        base = base ? base + 1 : native;
        fill_find_data(mem, find_data, base, &st);
        rc = D2R_FIND_HANDLE_BASE + (uint32_t)(f - g_finds);
        goto out;
    }

    char native[D2R_NATIVE_MAX];
    int r = fs_resolve(dirpart, 0, native, sizeof native);
    struct stat st;
    if (r != 0 || stat(native, &st) != 0 || !S_ISDIR(st.st_mode)) {
        d2r_SetLastError(D2R_ERROR_PATH_NOT_FOUND);
        goto out;
    }
    DIR *d = opendir(native);
    if (!d) {
        d2r_SetLastError(D2R_ERROR_PATH_NOT_FOUND);
        goto out;
    }
    find_state *f = find_slot();
    if (!f) {
        closedir(d);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto out;
    }
    memset(f, 0, sizeof *f);
    f->used = 1;
    snprintf(f->dir_path, sizeof f->dir_path, "%s", native);
    snprintf(f->pattern, sizeof f->pattern, "%s", leaf);
    if (find_emit_next(mem, f, d, find_data)) {
        f->dir = d;
        rc = D2R_FIND_HANDLE_BASE + (uint32_t)(f - g_finds);
    } else {
        closedir(d);
        f->used = 0;
        d2r_SetLastError(D2R_ERROR_FILE_NOT_FOUND);
    }
out:
    shim_unlock();
    return rc;
#endif
}

int d2r_FindNextFileA(d2r_memory *mem, uint32_t handle, uint32_t find_data) {
    shim_lock();
    int rc = 0;
#ifdef D2R_HAVE_POSIX
    find_state *f = find_lookup(handle);
    if (!f || !find_data) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    } else if (f->single) {
        f->single_done = 1; /* the one match was already returned */
        d2r_SetLastError(D2R_ERROR_NO_MORE_FILES);
    } else if (find_emit_next(mem, f, f->dir, find_data)) {
        rc = 1;
    } else {
        d2r_SetLastError(D2R_ERROR_NO_MORE_FILES);
    }
#else
    (void)mem; (void)handle; (void)find_data;
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
#endif
    shim_unlock();
    return rc;
}

int d2r_FindClose(uint32_t handle) {
    shim_lock();
    int rc = 0;
#ifdef D2R_HAVE_POSIX
    find_state *f = find_lookup(handle);
    if (f) {
        if (f->dir) closedir(f->dir);
        f->used = 0;
        f->dir = NULL;
        rc = 1;
    } else
#endif
    {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    }
    shim_unlock();
    return rc;
}

/* ------------------------------------------------------------------ */
/* GetPrivateProfile* — real INI files under the sandbox root           */
/* ------------------------------------------------------------------ */

static char *ini_read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long size = ftell(f);
    if (size < 0 || size > (long)D2R_GUEST_STR_MAX) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)size + 2);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    buf[got] = '\0';
    buf[got + 1] = '\0';
    *out_len = got;
    return buf;
}

static void trim_in_place(char **s, size_t *len) {
    while (*len && ((*s)[0] == ' ' || (*s)[0] == '\t' || (*s)[0] == '\r')) {
        (*s)++;
        (*len)--;
    }
    while (*len && ((*s)[*len - 1] == ' ' || (*s)[*len - 1] == '\t' ||
                    (*s)[*len - 1] == '\r'))
        (*len)--;
}

/* Strip one layer of surrounding double quotes (Win32 INI behavior). */
static void unquote(char *s, size_t *len) {
    if (*len >= 2 && s[0] == '"' && s[*len - 1] == '"') {
        s++;
        *len -= 2;
    }
}

/* Walk lines of a NUL-terminated body. Returns the next line start or
 * NULL at the end; each line is NUL-terminated in place (CR stripped).
 * Idempotent: a second walk over the same body yields the same lines. */
static char *ini_next_line(char **cursor) {
    if (!*cursor || **cursor == '\0') return NULL;
    char *line = *cursor;
    char *nl = strchr(line, '\n');
    if (nl) {
        *nl = '\0';
        *cursor = nl + 1;
    } else {
        *cursor = NULL;
    }
    size_t len = strlen(line);
    if (len && line[len - 1] == '\r') line[len - 1] = '\0';
    return line;
}

static int line_is_section(const char *line, const char *section) {
    size_t len = strlen(line);
    if (len < 2 || line[0] != '[' || line[len - 1] != ']') return 0;
    size_t n = len - 2;
    return n == strlen(section) && strncasecmp(line + 1, section, n) == 0;
}

static int line_is_key(const char *line, const char *key, char **value_out,
                       size_t *value_len_out) {
    const char *eq = strchr(line, '=');
    if (!eq) return 0;
    size_t klen = (size_t)(eq - line);
    char kbuf[256];
    if (klen >= sizeof kbuf) return 0;
    memcpy(kbuf, line, klen);
    kbuf[klen] = '\0';
    char *ks = kbuf;
    size_t kslen = strlen(ks);
    trim_in_place(&ks, &kslen);
    if (kslen != strlen(key) || strcasecmp(ks, key) != 0) return 0;
    char *v = (char *)eq + 1;
    size_t vl = strlen(v);
    trim_in_place(&v, &vl);
    unquote(v, &vl);
    v[vl] = '\0'; /* body buffer is ours; safe to terminate here */
    *value_out = v;
    *value_len_out = vl;
    return 1;
}

static int ini_query(const char *native, const char *section, const char *key,
                     char *out, size_t cap) {
    size_t body_len = 0;
    char *body = ini_read_file(native, &body_len);
    if (!body) return -1;
    int found = -1;
    int in_section = (section == NULL);
    char *cursor = body;
    char *line;
    while ((line = ini_next_line(&cursor)) != NULL) {
        char *s = line;
        size_t sl = strlen(s);
        trim_in_place(&s, &sl);
        if (sl == 0 || s[0] == ';' || s[0] == '#') continue;
        if (s[0] == '[') {
            in_section = section && line_is_section(s, section);
            continue;
        }
        if (!in_section) continue;
        char *value;
        size_t vlen;
        if (line_is_key(s, key, &value, &vlen)) {
            if (vlen + 1 > cap) {
                if (cap) {
                    memcpy(out, value, cap - 1);
                    out[cap - 1] = '\0';
                }
            } else {
                memcpy(out, value, vlen + 1);
            }
            found = 0;
            break;
        }
    }
    free(body);
    return found;
}

/* Bounded append: fmt takes at most two %s string arguments. Returns the
 * new offset, clamped to cap so out+o never runs past the buffer. */
static size_t ini_append(char *out, size_t cap, size_t o, const char *fmt,
                         const char *a, const char *b) {
    if (o >= cap) return o;
    int n = snprintf(out + o, cap - o, fmt, a, b);
    if (n < 0) return o;
    o += (size_t)n;
    return o > cap ? cap : o;
}

static int ini_write_value(const char *native, const char *section,
                           const char *key, const char *value) {
    size_t body_len = 0;
    char *body = ini_read_file(native, &body_len);
    size_t cap = (body ? body_len : 0) + 512;
    char *out = malloc(cap);
    if (!out) {
        free(body);
        return 0;
    }
    size_t o = 0;

    /* pass 1: locate the section range and the key line */
    int sec_start = -1, sec_end = -1, key_line = -1;
    {
        char *cursor = body;
        char *line;
        int idx = 0, in_section = 0;
        while ((line = ini_next_line(&cursor)) != NULL) {
            char *s = line;
            size_t sl = strlen(s);
            trim_in_place(&s, &sl);
            if (sl > 1 && s[0] == '[') {
                /* a header closes the previous section ... */
                if (in_section) sec_end = idx;
                /* ... and opens this one only if it matches */
                in_section = section && line_is_section(s, section);
                if (in_section) sec_start = idx;
            } else if (in_section && key) {
                char *v;
                size_t vl;
                if (line_is_key(s, key, &v, &vl)) key_line = idx;
            }
            idx++;
        }
        if (in_section && sec_end < 0) sec_end = idx; /* section to EOF */
    }

    /* pass 2: rewrite. NOTE: pass 1's line walk NUL-terminated the body
     * in place (destroying the '\n' separators), so re-read the file for
     * a fresh, unmutated body. */
    free(body);
    body = ini_read_file(native, &body_len);
    {
        char *cursor = body;
        char *line;
        int idx = 0;
        int inserted = 0;
        while ((line = ini_next_line(&cursor)) != NULL) {
            int skip = 0;
            if (key == NULL) {
                /* delete the whole section */
                if (sec_start >= 0 && idx >= sec_start &&
                    (sec_end < 0 || idx < sec_end))
                    skip = 1;
            } else if (value == NULL) {
                if (idx == key_line) skip = 1;
            } else {
                if (idx == key_line) {
                    /* replace in place; drop the old line */
                    o = ini_append(out, cap, o, "%s=%s\n", key, value);
                    inserted = 1;
                    skip = 1;
                } else if (!inserted && key_line < 0 && sec_start >= 0 &&
                           idx == sec_end) {
                    /* append at the end of an existing section */
                    o = ini_append(out, cap, o, "%s=%s\n", key, value);
                    inserted = 1;
                }
            }
            if (!skip) o = ini_append(out, cap, o, "%s\n", line, "");
            idx++;
        }
        if (key != NULL && value != NULL && !inserted) {
            if (sec_start >= 0) {
                /* section ran to EOF without a trailing insertion point */
                o = ini_append(out, cap, o, "%s=%s\n", key, value);
            } else {
                o = ini_append(out, cap, o, "\n[%s]\n", section, "");
                o = ini_append(out, cap, o, "%s=%s\n", key, value);
            }
        }
    }

    FILE *f = fopen(native, "wb");
    int rc = 0;
    if (f) {
        rc = (fwrite(out, 1, o, f) == o && fflush(f) == 0) ? 1 : 0;
        fclose(f);
    }
    free(out);
    free(body);
    return rc;
}

static int profile_resolve(const char *filename, char *native, size_t cap) {
    /* INI files live in the sandbox root; "allow missing tail" so a new
     * file can be created. */
    return fs_resolve(filename, 1, native, cap);
}

uint32_t d2r_GetPrivateProfileIntA(d2r_memory *mem, const char *section,
                                   const char *key, int32_t default_value,
                                   const char *filename) {
    (void)mem;
    char native[D2R_NATIVE_MAX];
    char value[256];
    if (!section || !key || !filename ||
        profile_resolve(filename, native, sizeof native) != 0 ||
        ini_query(native, section, key, value, sizeof value) != 0)
        return (uint32_t)default_value;
    char *end = NULL;
    long v = strtol(value, &end, 10);
    if (end == value) return (uint32_t)default_value;
    return (uint32_t)(int32_t)v;
}

uint32_t d2r_GetPrivateProfileStringA(d2r_memory *mem, const char *section,
                                      const char *key,
                                      const char *default_value,
                                      uint32_t buffer, uint32_t size,
                                      const char *filename) {
    if (!default_value) default_value = "";
    char native[D2R_NATIVE_MAX];
    char value[1024];
    uint32_t copied;
    if (!section || !key || !filename || size == 0 || !buffer) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (profile_resolve(filename, native, sizeof native) != 0 ||
        ini_query(native, section, key, value, sizeof value) != 0) {
        /* not found: copy the default (Win32 always terminates) */
        copied = (uint32_t)strlen(default_value);
        if (copied > size - 1u) copied = size - 1u;
        guest_write(mem, buffer, default_value, copied);
        wr8(mem, buffer + copied, 0);
        return copied;
    }
    copied = (uint32_t)strlen(value);
    if (copied > size - 1u) copied = size - 1u;
    guest_write(mem, buffer, value, copied);
    wr8(mem, buffer + copied, 0);
    return copied;
}

int d2r_WritePrivateProfileStringA(d2r_memory *mem, const char *section,
                                   const char *key, const char *value,
                                   const char *filename) {
    (void)mem;
    char native[D2R_NATIVE_MAX];
    if (!section || !filename) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (profile_resolve(filename, native, sizeof native) != 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    return ini_write_value(native, section, key, value);
}

/* ------------------------------------------------------------------ */
/* I/O completion ports + overlapped socket I/O (see winshim.h)         */
/*                                                                      */
/* One mutex (g_io_mu) guards ports, associations and pending ops. The  */
/* I/O thread polls without the lock and performs every recv/send with  */
/* it held (MSG_DONTWAIT), so once d2r_overlapped_cancel_handle has     */
/* removed a handle's ops no further I/O touches its fd. Guest writes   */
/* (buffer, OVERLAPPED) are made with the lock held, before the packet  */
/* is queued, so a GetQueuedCompletionStatus caller always sees the     */
/* finished OVERLAPPED. Event signals run after the lock is dropped.    */
/* ------------------------------------------------------------------ */

#define D2R_IOCP_MAX_PORTS 16u
#define D2R_IOCP_MAX_ASSOC 512u
/* x86 OVERLAPPED */
#define OV_INTERNAL      0u
#define OV_INTERNAL_HIGH 4u
#define OV_HEVENT        16u
#define OV_SIZE          20u

#ifdef D2R_HAVE_POSIX
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 /* Apple: the socket lane sets SO_NOSIGPIPE */
#endif

typedef struct iocp_packet {
    struct iocp_packet *next;
    uint32_t bytes, key, ov, error;
} iocp_packet;

typedef struct {
    int             used;
    int             closed;   /* CloseHandle ran while waiters remained */
    uint32_t        waiters;
    uint32_t        monotonic;
    pthread_cond_t  cv;
    iocp_packet    *head, *tail;
} iocp_port;

typedef struct ov_op {
    struct ov_op *next;
    d2r_memory   *mem;
    uint32_t      handle, ov, buffer, length, done, event;
    int           write, fd;
    uint8_t      *data; /* write: bytes copied at start */
    iocp_packet *packet; /* reserved before acceptance; transferred or freed */
} ov_op;

static pthread_mutex_t g_io_mu = PTHREAD_MUTEX_INITIALIZER;
static iocp_port g_ports[D2R_IOCP_MAX_PORTS];
static struct { uint32_t handle, port, key; } g_assoc[D2R_IOCP_MAX_ASSOC];
static uint32_t g_nassoc;
static ov_op *g_ops; /* FIFO: issue order */
static int (*g_sock_fd)(uint32_t);
static int (*g_set_event)(uint32_t);
static pthread_t g_io_thread;
static int g_io_running;
static atomic_int g_io_stop;
static int g_wake[2] = {-1, -1};

static iocp_port *port_of(uint32_t h) { /* g_io_mu held */
    if ((h & 0xFFFF0000u) != D2R_IOCP_HANDLE_BASE) return NULL;
    uint32_t i = h & 0xFFFFu;
    if (i >= D2R_IOCP_MAX_PORTS || !g_ports[i].used || g_ports[i].closed)
        return NULL;
    return &g_ports[i];
}

static int assoc_find(uint32_t handle) { /* g_io_mu held */
    for (uint32_t i = 0; i < g_nassoc; i++)
        if (g_assoc[i].handle == handle) return (int)i;
    return -1;
}

static void assoc_drop(uint32_t handle) { /* g_io_mu held */
    int i = assoc_find(handle);
    if (i >= 0) g_assoc[i] = g_assoc[--g_nassoc];
}

static void port_queue(iocp_port *p, iocp_packet *k, uint32_t bytes,
                       uint32_t key, uint32_t ov, uint32_t error) {
    /* g_io_mu held; caller owns an already allocated packet. */
    k->next = NULL;
    k->bytes = bytes;
    k->key = key;
    k->ov = ov;
    k->error = error;
    if (p->tail) p->tail->next = k; else p->head = k;
    p->tail = k;
    pthread_cond_signal(&p->cv);
}

uint32_t d2r_CreateIoCompletionPort(uint32_t file, uint32_t existing_port,
                                    uint32_t key, uint32_t threads) {
    (void)threads; /* concurrency limit: advisory, not modelled */
    pthread_mutex_lock(&g_io_mu);
    uint32_t rc = 0, err = D2R_ERROR_INVALID_PARAMETER;
    iocp_port *p = NULL;
    if (existing_port) {
        p = port_of(existing_port);
        if (!p || file == D2R_INVALID_HANDLE) goto out;
    }
    if (file != D2R_INVALID_HANDLE &&
        (file == 0 || assoc_find(file) >= 0 ||
         g_nassoc >= D2R_IOCP_MAX_ASSOC)) {
        if (file == 0) err = D2R_ERROR_INVALID_HANDLE;
        goto out;
    }
    if (!p) {
        uint32_t i = 0;
        while (i < D2R_IOCP_MAX_PORTS && g_ports[i].used) i++;
        if (i == D2R_IOCP_MAX_PORTS) {
            err = D2R_ERROR_NOT_ENOUGH_MEMORY;
            goto out;
        }
        memset(&g_ports[i], 0, sizeof g_ports[i]);
        if (cond_init(&g_ports[i].cv, &g_ports[i].monotonic) != 0) {
            err = D2R_ERROR_NOT_ENOUGH_MEMORY;
            goto out;
        }
        g_ports[i].used = 1;
        p = &g_ports[i];
    }
    if (file != D2R_INVALID_HANDLE) {
        g_assoc[g_nassoc].handle = file;
        g_assoc[g_nassoc].port = D2R_IOCP_HANDLE_BASE | (uint32_t)(p - g_ports);
        g_assoc[g_nassoc].key = key;
        g_nassoc++;
    }
    rc = D2R_IOCP_HANDLE_BASE | (uint32_t)(p - g_ports);
out:
    pthread_mutex_unlock(&g_io_mu);
    if (!rc) d2r_SetLastError(err);
    return rc;
}

int d2r_GetQueuedCompletionStatus(uint32_t port, uint32_t *bytes,
                                  uint32_t *key, uint32_t *ov,
                                  uint32_t timeout_ms) {
    if (ov) *ov = 0;
    if (d2r_runtime_worker_checkpoint()) {
        d2r_SetLastError(D2R_ERROR_OPERATION_ABORTED);
        d2r_runtime_worker_exit_if_stopping();
        return 0;
    }
    int timed = timeout_ms != D2R_WAIT_INFINITE;
    int64_t end_ns = timed ? now_ns_monotonic() + (int64_t)timeout_ms * 1000000 : 0;
    pthread_mutex_lock(&g_io_mu);
    iocp_port *p = port_of(port);
    if (!p) {
        pthread_mutex_unlock(&g_io_mu);
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    while (!p->head && !p->closed) {
        if (timed && timeout_ms == 0) break;
        int64_t rem_ms = 20;
        if (timed) {
            int64_t rem_ns = end_ns - now_ns_monotonic();
            if (rem_ns <= 0) break;
            rem_ms = (rem_ns + 999999) / 1000000;
            if (rem_ms > 20) rem_ms = 20;
        }
        struct timespec slice_due;
        deadline_after((uint32_t)rem_ms, p->monotonic, &slice_due);
        p->waiters++;
        (void)pthread_cond_timedwait(&p->cv, &g_io_mu, &slice_due);
        p->waiters--;
        if (p->head || p->closed) break;
        if (timed && now_ns_monotonic() >= end_ns) break;
        if (atomic_load(&g_rt_stopping) || (g_rt_in_worker && atomic_load(&g_rt_paused))) {
            pthread_mutex_unlock(&g_io_mu);
            if (d2r_runtime_worker_checkpoint()) {
                d2r_SetLastError(D2R_ERROR_OPERATION_ABORTED);
                d2r_runtime_worker_exit_if_stopping();
                return 0;
            }
            pthread_mutex_lock(&g_io_mu);
            p = port_of(port);
            if (!p) {
                pthread_mutex_unlock(&g_io_mu);
                d2r_SetLastError(D2R_ERROR_ABANDONED_WAIT_0);
                return 0;
            }
        }
    }
    if (p->closed) {
        /* the closer left the slot to the last waiter */
        if (p->waiters == 0) {
            pthread_cond_destroy(&p->cv);
            p->used = 0;
            p->closed = 0;
        }
        pthread_mutex_unlock(&g_io_mu);
        d2r_SetLastError(D2R_ERROR_ABANDONED_WAIT_0);
        return 0;
    }
    iocp_packet *k = p->head;
    if (!k) {
        pthread_mutex_unlock(&g_io_mu);
        d2r_SetLastError(D2R_WAIT_TIMEOUT);
        return 0;
    }
    p->head = k->next;
    if (!p->head) p->tail = NULL;
    pthread_mutex_unlock(&g_io_mu);
    if (bytes) *bytes = k->bytes;
    if (key) *key = k->key;
    if (ov) *ov = k->ov;
    uint32_t error = k->error;
    free(k);
    if (error) {
        d2r_SetLastError(error);
        return 0;
    }
    return 1;
}

int d2r_PostQueuedCompletionStatus(uint32_t port, uint32_t bytes,
                                   uint32_t key, uint32_t ov) {
    pthread_mutex_lock(&g_io_mu);
    iocp_port *p = port_of(port);
    iocp_packet *k = p ? malloc(sizeof *k) : NULL;
    int ok = k != NULL;
    if (ok) port_queue(p, k, bytes, key, ov, 0);
    pthread_mutex_unlock(&g_io_mu);
    if (!ok) d2r_SetLastError(p ? D2R_ERROR_NOT_ENOUGH_MEMORY
                                : D2R_ERROR_INVALID_HANDLE);
    return ok;
}

int d2r_iocp_is_port(uint32_t handle) {
    pthread_mutex_lock(&g_io_mu);
    int r = port_of(handle) != NULL;
    pthread_mutex_unlock(&g_io_mu);
    return r;
}

int d2r_iocp_close_port(uint32_t handle) {
    pthread_mutex_lock(&g_io_mu);
    iocp_port *p = port_of(handle);
    if (!p) {
        pthread_mutex_unlock(&g_io_mu);
        return 0;
    }
    while (p->head) {
        iocp_packet *k = p->head;
        p->head = k->next;
        free(k);
    }
    p->tail = NULL;
    for (uint32_t i = 0; i < g_nassoc;)
        if (g_assoc[i].port == handle) g_assoc[i] = g_assoc[--g_nassoc];
        else i++;
    if (p->waiters) {
        p->closed = 1; /* last waiter out frees the slot */
        pthread_cond_broadcast(&p->cv);
    } else {
        pthread_cond_destroy(&p->cv);
        p->used = 0;
    }
    pthread_mutex_unlock(&g_io_mu);
    return 1;
}

void d2r_overlapped_set_socket_resolver(int (*host_fd)(uint32_t handle)) {
    pthread_mutex_lock(&g_io_mu);
    g_sock_fd = host_fd;
    pthread_mutex_unlock(&g_io_mu);
}

void d2r_overlapped_set_event_hook(int (*set_event)(uint32_t handle)) {
    pthread_mutex_lock(&g_io_mu);
    g_set_event = set_event;
    pthread_mutex_unlock(&g_io_mu);
}

static void io_wake(void) {
    if (g_wake[1] >= 0) {
        char b = 1;
        ssize_t w = write(g_wake[1], &b, 1);
        (void)w; /* a full pipe already guarantees a wakeup */
    }
}

static void io_wake_if_running(void) {
    pthread_mutex_lock(&g_io_mu);
    if (g_io_running) io_wake();
    pthread_mutex_unlock(&g_io_mu);
}

static uint32_t errno_to_win32(int e) {
    switch (e) {
    case EBADF:
    case ENOTSOCK: return D2R_ERROR_INVALID_HANDLE;
    case ENOMEM:
    case ENOBUFS:  return D2R_ERROR_NOT_ENOUGH_MEMORY;
    default:       return D2R_ERROR_NETNAME_DELETED; /* reset/abort/pipe */
    }
}

/* Finish `o` (already unlinked): OVERLAPPED status, packet. g_io_mu held.
 * Retain the operation as an allocation-free event delivery node. */
static void op_finish(ov_op *o, uint32_t error) {
    uint32_t ev = 0;
    if (d2r_mem_is_mapped(o->mem, o->ov, OV_SIZE)) {
        uint32_t status = !error ? D2R_STATUS_SUCCESS
            : error == D2R_ERROR_OPERATION_ABORTED ? D2R_STATUS_CANCELLED
            : D2R_STATUS_CONNECTION_RESET;
        wr(o->mem, o->ov + OV_INTERNAL_HIGH, o->done);
        wr(o->mem, o->ov + OV_INTERNAL, status);
        ev = rd(o->mem, o->ov + OV_HEVENT);
    }
    /* hEvent with the low bit set: no completion packet (Win32 rule) */
    int a = (ev & 1u) ? -1 : assoc_find(o->handle);
    if (a >= 0) {
        iocp_port *p = port_of(g_assoc[a].port);
        if (p) {
            port_queue(p, o->packet, o->done, g_assoc[a].key, o->ov, error);
            o->packet = NULL; /* the queue owns it now */
        }
    }
    free(o->packet); /* no port, closed port, or low-bit suppression */
    o->packet = NULL;
    free(o->data);
    o->data = NULL;
    o->event = ev & ~1u;
}

/* Try the head op of each handle/direction. g_io_mu held. Signals are
 * collected in a list, with no fixed event-count limit. */
static ov_op *io_progress(void) {
    ov_op *finished_ops = NULL, **tail = &finished_ops;
    for (ov_op **pp = &g_ops; *pp;) {
        ov_op *o = *pp;
        /* only the oldest op per (handle, direction) may run */
        int head = 1;
        for (ov_op *q = g_ops; q != o; q = q->next)
            if (q->handle == o->handle && q->write == o->write) head = 0;
        uint32_t error = 0;
        int finished = 0;
        if (head && o->write) {
            while (o->done < o->length) {
                ssize_t s = send(o->fd, o->data + o->done,
                                 o->length - o->done,
                                 MSG_DONTWAIT | MSG_NOSIGNAL);
                if (s > 0) { o->done += (uint32_t)s; continue; }
                if (s < 0 && errno == EINTR) continue;
                if (s < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
                error = errno_to_win32(s < 0 ? errno : EPIPE);
                break;
            }
            finished = error || o->done == o->length;
        } else if (head) {
            uint8_t tmp[16384];
            uint32_t want = o->length < sizeof tmp ? o->length
                                                   : (uint32_t)sizeof tmp;
            ssize_t r;
            do r = recv(o->fd, tmp, want, MSG_DONTWAIT);
            while (r < 0 && errno == EINTR);
            if (r >= 0) {
                if (r > 0 && d2r_mem_is_mapped(o->mem, o->buffer, (uint32_t)r))
                    guest_write(o->mem, o->buffer, tmp, (uint32_t)r);
                o->done = (uint32_t)r;
                finished = 1;
            } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
                error = errno_to_win32(errno);
                finished = 1;
            }
        }
        if (!finished) {
            pp = &o->next;
            continue;
        }
        *pp = o->next;
        op_finish(o, error);
        o->next = NULL;
        *tail = o;
        tail = &o->next;
    }
    return finished_ops;
}

static void signal_events(ov_op *ops) {
    int (*set_event)(uint32_t);
    pthread_mutex_lock(&g_io_mu);
    set_event = g_set_event;
    pthread_mutex_unlock(&g_io_mu);
    while (ops) {
        ov_op *next = ops->next;
        if (set_event && ops->event) set_event(ops->event);
        free(ops);
        ops = next;
    }
}

static void *io_thread_main(void *arg) {
    (void)arg;
    struct pollfd fds[129];
    pthread_mutex_lock(&g_io_mu);
    while (!atomic_load(&g_io_stop)) {
        ov_op *finished_ops = io_progress();
        nfds_t n = 1;
        fds[0].fd = g_wake[0];
        fds[0].events = POLLIN;
        for (ov_op *o = g_ops; o && n < 129; o = o->next) {
            short want = o->write ? POLLOUT : POLLIN;
            nfds_t j = 1;
            while (j < n && fds[j].fd != o->fd) j++;
            if (j == n) {
                fds[n].fd = o->fd;
                fds[n].events = 0;
                n++;
            }
            fds[j].events |= want;
        }
        pthread_mutex_unlock(&g_io_mu);
        signal_events(finished_ops);
        if (atomic_load(&g_rt_paused) && !atomic_load(&g_rt_stopping) &&
            !atomic_load(&g_io_stop)) {
            pause_lock();
            while (atomic_load(&g_rt_paused) && !atomic_load(&g_rt_stopping) &&
                   !atomic_load(&g_io_stop))
                pthread_cond_wait(&g_pause_cv, &g_pause_mu);
            pause_unlock();
        }
        if (atomic_load(&g_io_stop) || atomic_load(&g_rt_stopping)) {
            pthread_mutex_lock(&g_io_mu);
            continue;
        }
        int pr = poll(fds, n, 50);
        if (pr > 0 && (fds[0].revents & POLLIN)) {
            char drain[64];
            while (read(g_wake[0], drain, sizeof drain) > 0) {}
        }
        pthread_mutex_lock(&g_io_mu);
    }
    pthread_mutex_unlock(&g_io_mu);
    return NULL;
}

static int io_thread_ensure(void) { /* g_io_mu held */
    if (g_io_running) return 1;
    if (g_wake[0] < 0) {
        if (pipe(g_wake) != 0) return 0;
        for (int i = 0; i < 2; i++) {
            fcntl(g_wake[i], F_SETFL, fcntl(g_wake[i], F_GETFL) | O_NONBLOCK);
            fcntl(g_wake[i], F_SETFD, FD_CLOEXEC);
        }
    }
    atomic_store(&g_io_stop, 0);
    if (pthread_create(&g_io_thread, NULL, io_thread_main, NULL) != 0)
        return 0;
    g_io_running = 1;
    return 1;
}

uint32_t d2r_overlapped_start(d2r_memory *mem, uint32_t handle, int write,
                              uint32_t buffer, uint32_t length, uint32_t ov) {
    pthread_mutex_lock(&g_io_mu);
    int fd = g_sock_fd ? g_sock_fd(handle) : -1;
    if (fd < 0) {
        pthread_mutex_unlock(&g_io_mu);
        return D2R_ERROR_NOT_SUPPORTED_IO;
    }
    if (!mem || !ov || !d2r_mem_is_mapped(mem, ov, OV_SIZE) ||
        /* Check read destinations and write sources before allocation or I/O.
         * The caller keeps mappings stable until completion/cancellation. */
        (length && (!buffer || !d2r_mem_can_access(mem, buffer, length,
                                  write ? D2R_PROT_READ : D2R_PROT_WRITE)))) {
        pthread_mutex_unlock(&g_io_mu);
        return D2R_ERROR_INVALID_PARAMETER;
    }
    ov_op *o = calloc(1, sizeof *o);
    /* Reserve even without a port: association may precede completion. */
    if (o) o->packet = malloc(sizeof *o->packet);
    if (o && o->packet && write && length) {
        o->data = malloc(length);
        const uint8_t *src = d2r_mem_host_ptr(mem, buffer, length);
        if (o->data && src) memcpy(o->data, src, length);
        else if (o->data)
            for (uint32_t i = 0; i < length; i++)
                o->data[i] = rd8(mem, buffer + i);
    }
    if (!o || !o->packet || (write && length && !o->data) ||
        !io_thread_ensure()) {
        if (o) {
            free(o->packet);
            free(o->data);
        }
        free(o);
        pthread_mutex_unlock(&g_io_mu);
        return D2R_ERROR_NOT_ENOUGH_MEMORY;
    }
    o->mem = mem;
    o->handle = handle;
    o->ov = ov;
    o->buffer = buffer;
    o->length = length;
    o->write = write;
    o->fd = fd;
    wr(mem, ov + OV_INTERNAL, D2R_STATUS_PENDING);
    wr(mem, ov + OV_INTERNAL_HIGH, 0);
    ov_op **pp = &g_ops;
    while (*pp) pp = &(*pp)->next;
    *pp = o;
    io_wake();
    pthread_mutex_unlock(&g_io_mu);
    return D2R_ERROR_IO_PENDING;
}

void d2r_overlapped_cancel_handle(uint32_t handle) {
    ov_op *finished_ops = NULL, **tail = &finished_ops;
    pthread_mutex_lock(&g_io_mu);
    for (ov_op **pp = &g_ops; *pp;) {
        ov_op *o = *pp;
        if (o->handle != handle) {
            pp = &o->next;
            continue;
        }
        *pp = o->next;
        op_finish(o, D2R_ERROR_OPERATION_ABORTED);
        o->next = NULL;
        *tail = o;
        tail = &o->next;
    }
    assoc_drop(handle);
    io_wake(); /* rebuild the poll set without this fd */
    pthread_mutex_unlock(&g_io_mu);
    signal_events(finished_ops);
}

uint32_t d2r_overlapped_pending(void) {
    uint32_t n = 0;
    pthread_mutex_lock(&g_io_mu);
    for (ov_op *o = g_ops; o; o = o->next) n++;
    pthread_mutex_unlock(&g_io_mu);
    return n;
}

static void iocp_forget_handle(uint32_t handle) {
    pthread_mutex_lock(&g_io_mu);
    assoc_drop(handle);
    pthread_mutex_unlock(&g_io_mu);
}

void d2r_iocp_reset(void) {
    pthread_mutex_lock(&g_io_mu);
    while (g_ops) {
        ov_op *o = g_ops;
        g_ops = o->next;
        free(o->packet);
        free(o->data);
        free(o);
    }
    g_nassoc = 0;
    int running = g_io_running;
    atomic_store(&g_io_stop, 1);
    io_wake();
    pthread_mutex_unlock(&g_io_mu);
    pause_lock();
    pthread_cond_broadcast(&g_pause_cv);
    pause_unlock();
    if (running) pthread_join(g_io_thread, NULL);
    pthread_mutex_lock(&g_io_mu);
    g_io_running = 0;
    atomic_store(&g_io_stop, 0);
    pthread_mutex_unlock(&g_io_mu);
    for (uint32_t i = 0; i < D2R_IOCP_MAX_PORTS; i++)
        d2r_iocp_close_port(D2R_IOCP_HANDLE_BASE | i);
}
#else /* !D2R_HAVE_POSIX: no ports, no async I/O */
uint32_t d2r_CreateIoCompletionPort(uint32_t file, uint32_t existing_port,
                                    uint32_t key, uint32_t threads) {
    (void)file; (void)existing_port; (void)key; (void)threads;
    d2r_SetLastError(D2R_ERROR_NOT_SUPPORTED_IO);
    return 0;
}
int d2r_GetQueuedCompletionStatus(uint32_t port, uint32_t *bytes,
                                  uint32_t *key, uint32_t *ov,
                                  uint32_t timeout_ms) {
    (void)port; (void)bytes; (void)key; (void)timeout_ms;
    if (ov) *ov = 0;
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}
int d2r_PostQueuedCompletionStatus(uint32_t port, uint32_t bytes,
                                   uint32_t key, uint32_t ov) {
    (void)port; (void)bytes; (void)key; (void)ov;
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}
int d2r_iocp_is_port(uint32_t handle) { (void)handle; return 0; }
int d2r_iocp_close_port(uint32_t handle) { (void)handle; return 0; }
uint32_t d2r_overlapped_start(d2r_memory *mem, uint32_t handle, int write,
                              uint32_t buffer, uint32_t length, uint32_t ov) {
    (void)mem; (void)handle; (void)write; (void)buffer; (void)length; (void)ov;
    return D2R_ERROR_NOT_SUPPORTED_IO;
}
void d2r_overlapped_set_socket_resolver(int (*host_fd)(uint32_t handle)) {
    (void)host_fd;
}
void d2r_overlapped_set_event_hook(int (*set_event)(uint32_t handle)) {
    (void)set_event;
}
void d2r_overlapped_cancel_handle(uint32_t handle) { (void)handle; }
uint32_t d2r_overlapped_pending(void) { return 0; }
static void iocp_forget_handle(uint32_t handle) { (void)handle; }
void d2r_iocp_reset(void) {}
static void io_wake_if_running(void) {}
#endif
