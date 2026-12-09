/* kernel32_sync_adapters.c — guest-ABI adapters for KERNEL32 critical
 * sections, events, waits, threads, TLS and Sleep.
 *
 * See include/d2r/kernel32_sync_adapters.h for the contract and
 * docs/reversing/adapters/KERNEL32_SYNC.md for semantics and deviations.
 * Native bodies live in winshim.c; this file only marshals guest dwords,
 * validates guest handles/addresses before turning them into host
 * pointers, and keeps the host-side object tables guest memory cannot
 * hold (critical-section entries, event handle registry, named events).
 *
 * Locking: one module mutex (g_mu) guards both tables, the priority
 * record and the event signal-state mirrors. Lock order is g_mu ->
 * winshim's shim lock (HeapAlloc/HeapFree under g_mu) and g_mu ->
 * event internal mutexes (ascending handles for a wait-all commit).
 * No blocking event wait or critical-section Enter runs with g_mu held.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/kernel32_sync_adapters.h"

#include "d2r/teb.h"
#include "d2r/winshim.h"

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define K32S_PC             0xFFFFFFFCu /* "inside a shim" pc for traps */
#define K32S_BUCKETS        1024u
#define K32S_MAX_HELD       64u         /* distinct CSs held per thread */
#define K32S_MAX_PRIORITIES 256u
#define D2R_ERROR_NOACCESS  998u

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

static _Atomic uint64_t st_cs_live, st_cs_lazy, st_cs_reinit_held,
    st_cs_leave_unowned, st_events_live, st_wait_polls, st_wait_restarts;

static uint32_t bucket_of(const d2r_memory *mem, uint32_t key) {
    uint64_t h = ((uint64_t)(uintptr_t)mem >> 4) ^ ((uint64_t)key >> 2);
    h *= 0x9E3779B97F4A7C15ull;
    return (uint32_t)(h >> 54) & (K32S_BUCKETS - 1u);
}

static int is_thread_handle(uint32_t h) {
    return h == D2R_CURRENT_THREAD ||
           (h & 0xFFFF0000u) == D2R_THREAD_HANDLE_BASE;
}

/* ------------------------------------------------------------------ */
/* Critical sections: guest address -> host entry                       */
/* ------------------------------------------------------------------ */

/* x86 RTL_CRITICAL_SECTION field offsets (guest struct). */
#define CS_DEBUG_INFO      0u
#define CS_LOCK_COUNT      4u
#define CS_RECURSION_COUNT 8u
#define CS_OWNING_THREAD   12u
#define CS_LOCK_SEMAPHORE  16u
#define CS_SPIN_COUNT      20u

typedef struct cs_entry {
    struct cs_entry     *next;
    d2r_memory          *mem;
    uint32_t             addr;
    int                  refs;     /* table + one per in-flight Enter    */
    _Atomic uint32_t     owner;    /* owner thread id, 0 when free       */
    uint32_t             depth;    /* touched only by the owner          */
    d2r_critical_section cs;       /* winshim recursive mutex            */
} cs_entry;

static cs_entry *g_cs[K32S_BUCKETS];

typedef struct held_ref {
    cs_entry *e;
    uint32_t  addr;
    d2r_memory *mem;
} held_ref;
static _Thread_local held_ref t_held[K32S_MAX_HELD];
static _Thread_local uint32_t t_nheld;

/* g_mu held. */
static cs_entry *cs_find(d2r_memory *mem, uint32_t addr) {
    for (cs_entry *e = g_cs[bucket_of(mem, addr)]; e; e = e->next)
        if (e->mem == mem && e->addr == addr) return e;
    return NULL;
}

/* g_mu held. */
static void cs_unlink(cs_entry *e) {
    cs_entry **pp = &g_cs[bucket_of(e->mem, e->addr)];
    while (*pp && *pp != e) pp = &(*pp)->next;
    if (*pp) *pp = e->next;
    e->next = NULL;
}

/* g_mu held. Returns a new entry already linked with refs == 1. */
static cs_entry *cs_create(d2r_memory *mem, uint32_t addr) {
    cs_entry *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->mem = mem;
    e->addr = addr;
    e->refs = 1;
    d2r_InitializeCriticalSection(&e->cs);
    uint32_t b = bucket_of(mem, addr);
    e->next = g_cs[b];
    g_cs[b] = e;
    atomic_fetch_add(&st_cs_live, 1);
    return e;
}

static void cs_destroy(cs_entry *e) {
    d2r_DeleteCriticalSection(&e->cs);
    free(e);
    atomic_fetch_sub(&st_cs_live, 1);
}

static void cs_unref(cs_entry *e) {
    pthread_mutex_lock(&g_mu);
    int last = --e->refs == 0;
    pthread_mutex_unlock(&g_mu);
    if (last) cs_destroy(e);
}

/* The guest struct must be mapped; Win32 would fault, we trap loudly. */
static int cs_guest_ok(d2r_memory *mem, uint32_t addr, const char *api) {
    if (addr && addr <= UINT32_MAX - D2R_RTL_CRITICAL_SECTION_SIZE &&
        d2r_mem_is_mapped(mem, addr, D2R_RTL_CRITICAL_SECTION_SIZE))
        return 1;
    char msg[128];
    snprintf(msg, sizeof msg, "KERNEL32!%s: CRITICAL_SECTION 0x%08x is not "
             "mapped guest memory", api, addr);
    d2r_trap(msg, K32S_PC);
    return 0;
}

/* XP-style mirror: LockCount = -1 free, else outstanding enters - 1. */
static void cs_mirror(cs_entry *e) {
    d2r_store32(e->mem, e->addr + CS_LOCK_COUNT, e->depth - 1u, K32S_PC);
    d2r_store32(e->mem, e->addr + CS_RECURSION_COUNT, e->depth, K32S_PC);
    d2r_store32(e->mem, e->addr + CS_OWNING_THREAD,
                atomic_load(&e->owner), K32S_PC);
}

static void cs_write_fresh(d2r_memory *mem, uint32_t addr) {
    d2r_store32(mem, addr + CS_DEBUG_INFO, 0, K32S_PC);
    d2r_store32(mem, addr + CS_LOCK_COUNT, 0xFFFFFFFFu, K32S_PC);
    d2r_store32(mem, addr + CS_RECURSION_COUNT, 0, K32S_PC);
    d2r_store32(mem, addr + CS_OWNING_THREAD, 0, K32S_PC);
    d2r_store32(mem, addr + CS_LOCK_SEMAPHORE, 0, K32S_PC);
    d2r_store32(mem, addr + CS_SPIN_COUNT, 0, K32S_PC);
}

static uint32_t a_InitializeCriticalSection(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t addr = a[0];
    if (!cs_guest_ok(mem, addr, "InitializeCriticalSection")) return 0;
    cs_entry *dead = NULL;
    pthread_mutex_lock(&g_mu);
    cs_entry *e = cs_find(mem, addr);
    if (e && e->refs > 1) {
        /* Re-initialized while held or contended (Win32: undefined).
         * Detach the old entry: its holders/waiters keep it alive and
         * release it through their own references. */
        atomic_fetch_add(&st_cs_reinit_held, 1);
        cs_unlink(e);
        if (--e->refs == 0) dead = e;
        e = NULL;
    }
    if (!e && !cs_create(mem, addr)) {
        pthread_mutex_unlock(&g_mu);
        d2r_trap("KERNEL32!InitializeCriticalSection: out of host memory",
                 K32S_PC);
        return 0;
    }
    pthread_mutex_unlock(&g_mu);
    if (dead) cs_destroy(dead);
    cs_write_fresh(mem, addr);
    return 0;
}

uint32_t d2r_kernel32_sync_init_cs_spin(d2r_cpu *c, const uint32_t *a) {
    a_InitializeCriticalSection(c, a);
    d2r_store32(c->mem, a[0] + CS_SPIN_COUNT, a[1], K32S_PC);
    return 1u;
}

static uint32_t a_DeleteCriticalSection(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t addr = a[0];
    if (!cs_guest_ok(mem, addr, "DeleteCriticalSection")) return 0;
    cs_entry *dead = NULL;
    pthread_mutex_lock(&g_mu);
    cs_entry *e = cs_find(mem, addr);
    if (e) {
        cs_unlink(e);
        if (--e->refs == 0) dead = e;
    }
    pthread_mutex_unlock(&g_mu);
    if (dead) cs_destroy(dead);
    return 0;
}

static uint32_t a_EnterCriticalSection(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t addr = a[0];
    if (!cs_guest_ok(mem, addr, "EnterCriticalSection")) return 0;
    int lazy = 0;
    pthread_mutex_lock(&g_mu);
    cs_entry *e = cs_find(mem, addr);
    if (!e) {
        /* Never initialized (or deleted): Win32 is undefined here; keep
         * the guest running with a fresh section and count it. */
        e = cs_create(mem, addr);
        lazy = 1;
    }
    if (e) e->refs++;  /* this Enter's reference, dropped by its Leave */
    pthread_mutex_unlock(&g_mu);
    if (!e) {
        d2r_trap("KERNEL32!EnterCriticalSection: out of host memory",
                 K32S_PC);
        return 0;
    }
    if (lazy) {
        atomic_fetch_add(&st_cs_lazy, 1);
        cs_write_fresh(mem, addr);
    }
    d2r_EnterCriticalSection(&e->cs); /* recursive; blocks without g_mu */
    if (++e->depth == 1) {
        if (t_nheld == K32S_MAX_HELD) {
            d2r_trap("KERNEL32!EnterCriticalSection: more than 64 distinct "
                     "critical sections held by one thread", K32S_PC);
        } else {
            t_held[t_nheld].e = e;
            t_held[t_nheld].addr = addr;
            t_held[t_nheld].mem = mem;
            t_nheld++;
        }
        atomic_store(&e->owner, d2r_GetCurrentThreadId());
    }
    cs_mirror(e);
    return 0;
}

static uint32_t a_LeaveCriticalSection(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t addr = a[0];
    uint32_t i = t_nheld;
    while (i-- > 0)
        if (t_held[i].addr == addr && t_held[i].mem == mem) break;
    if (i == UINT32_MAX) {
        /* not owned by this thread (Win32: undefined) */
        atomic_fetch_add(&st_cs_leave_unowned, 1);
        return 0;
    }
    cs_entry *e = t_held[i].e;
    if (--e->depth == 0) {
        atomic_store(&e->owner, 0);
        t_held[i] = t_held[--t_nheld];
    }
    cs_mirror(e);
    d2r_LeaveCriticalSection(&e->cs);
    cs_unref(e);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Events: arena-resident d2r_event, handle = linear address            */
/* ------------------------------------------------------------------ */

typedef struct ev_entry {
    struct ev_entry *next;
    d2r_memory      *mem;
    uint32_t         handle;   /* linear address of the d2r_event       */
    d2r_event       *ev;       /* checked host view of that storage     */
    int              opens;    /* open handles (Create/Open - Close)    */
    int              refs;     /* table + in-flight operations          */
    char            *name;     /* NULL for anonymous events             */
    uint32_t         signaled; /* g_mu-held mirror of ev->signaled      */
} ev_entry;

static ev_entry *g_ev[K32S_BUCKETS];

/* g_mu held. Handles are unique per arena; match any arena when the
 * caller has none (CloseHandle cooperation). */
static ev_entry *ev_find(d2r_memory *mem, uint32_t handle) {
    if (mem) {
        for (ev_entry *e = g_ev[bucket_of(mem, handle)]; e; e = e->next)
            if (e->mem == mem && e->handle == handle) return e;
        return NULL;
    }
    for (uint32_t b = 0; b < K32S_BUCKETS; b++)
        for (ev_entry *e = g_ev[b]; e; e = e->next)
            if (e->handle == handle) return e;
    return NULL;
}

/* g_mu held. */
static ev_entry *ev_find_name(d2r_memory *mem, const char *name) {
    for (uint32_t b = 0; b < K32S_BUCKETS; b++)
        for (ev_entry *e = g_ev[b]; e; e = e->next)
            if (e->mem == mem && e->name && strcmp(e->name, name) == 0)
                return e;
    return NULL;
}

/* g_mu held. */
static void ev_unlink(ev_entry *e) {
    ev_entry **pp = &g_ev[bucket_of(e->mem, e->handle)];
    while (*pp && *pp != e) pp = &(*pp)->next;
    if (*pp) *pp = e->next;
    e->next = NULL;
}

/* g_mu NOT held (HeapFree takes the shim lock; fine either way). */
static void ev_destroy(ev_entry *e) {
    d2r_CloseEvent(e->ev);
    d2r_HeapFree(e->mem, d2r_GetProcessHeap(e->mem), 0, e->handle);
    free(e->name);
    free(e);
    atomic_fetch_sub(&st_events_live, 1);
}

static ev_entry *ev_ref(d2r_memory *mem, uint32_t handle) {
    pthread_mutex_lock(&g_mu);
    ev_entry *e = handle ? ev_find(mem, handle) : NULL;
    if (e) e->refs++;
    pthread_mutex_unlock(&g_mu);
    return e;
}

static void ev_unref(ev_entry *e) {
    pthread_mutex_lock(&g_mu);
    int last = --e->refs == 0;
    pthread_mutex_unlock(&g_mu);
    if (last) ev_destroy(e);
}

/* Lock order: g_mu -> event mutex(es). Raw waits release the event
 * mutex before returning to ev_note_consumed; never take g_mu while
 * holding a raw event mutex. The mirror is advisory until refreshed:
 * a raw wait may consume between SetEvent and its post-wait update. */
static pthread_mutex_t *ev_mutex(ev_entry *e) {
    return (pthread_mutex_t *)(void *)e->ev->mtx.raw;
}

/* g_mu held; no event mutex held by caller. Non-consuming real-state
 * snapshot, also repairing the advisory mirror. */
static uint32_t ev_refresh(ev_entry *e) {
    pthread_mutex_lock(ev_mutex(e));
    e->signaled = e->ev->signaled != 0;
    pthread_mutex_unlock(ev_mutex(e));
    return e->signaled;
}

/* g_mu held. Set: mirror first, then the real event, so a scan can see
 * the state early (retry-on-consume-miss) but never late forever. */
static void ev_set_pair(ev_entry *e) {
    e->signaled = 1;
    d2r_SetEvent(e->ev);
}

/* g_mu held. */
static void ev_reset_pair(ev_entry *e) {
    d2r_ResetEvent(e->ev);
    e->signaled = 0;
}

/* Record that a wait consumed an auto-reset registry event (the real
 * consumption already happened inside winshim when the wait returned). */
static void ev_note_consumed(ev_entry *e) {
    if (!e->ev->manual_reset) {
        pthread_mutex_lock(&g_mu);
        (void)ev_refresh(e);
        pthread_mutex_unlock(&g_mu);
    }
}

/* Read a guest NUL-terminated name. Returns 0 and sets LastError when the
 * string is unmapped or longer than MAX_PATH. "Global\" / "Local\" map to
 * the single session namespace. */
static int read_name(d2r_memory *mem, uint32_t p, char *out) {
    uint32_t i = 0;
    for (;; i++) {
        if (i == D2R_EVENT_NAME_MAX) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
        if (p + i < p || !d2r_mem_is_mapped(mem, p + i, 1)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        out[i] = (char)d2r_load8(mem, p + i, K32S_PC);
        if (!out[i]) break;
    }
    const char *prefixes[2] = {"Global\\", "Local\\"};
    for (int k = 0; k < 2; k++) {
        size_t n = strlen(prefixes[k]);
        if (strncmp(out, prefixes[k], n) == 0) {
            memmove(out, out + n, strlen(out + n) + 1);
            break;
        }
    }
    return 1;
}

/* CreateEventA(lpEventAttributes, bManualReset, bInitialState, lpName) */
static uint32_t a_CreateEventA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    char name[D2R_EVENT_NAME_MAX];
    int named = a[3] != 0;
    if (named && !read_name(mem, a[3], name)) return 0;
    pthread_mutex_lock(&g_mu);
    if (named) {
        ev_entry *old = ev_find_name(mem, name);
        if (old) {
            old->opens++;
            uint32_t h = old->handle;
            pthread_mutex_unlock(&g_mu);
            d2r_SetLastError(D2R_ERROR_ALREADY_EXISTS);
            return h;
        }
    }
    ev_entry *e = calloc(1, sizeof *e);
    uint32_t lin = 0;
    d2r_event *host = NULL;
    if (e && (!named || (e->name = strdup(name)) != NULL)) {
        lin = d2r_HeapAlloc(mem, d2r_GetProcessHeap(mem), D2R_HEAP_ZERO_MEMORY,
                            (uint32_t)sizeof(d2r_event));
        host = lin ? d2r_mem_host_ptr(mem, lin, (uint32_t)sizeof *host) : NULL;
        if (host && !d2r_CreateEventA(host, a[1] != 0, a[2] != 0, NULL))
            host = NULL;
    }
    if (!host) {
        pthread_mutex_unlock(&g_mu);
        if (lin) d2r_HeapFree(mem, d2r_GetProcessHeap(mem), 0, lin);
        if (e) free(e->name);
        free(e);
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    e->mem = mem;
    e->handle = lin;
    e->ev = host;
    e->opens = 1;
    e->refs = 1;
    e->signaled = a[2] != 0;
    uint32_t b = bucket_of(mem, lin);
    e->next = g_ev[b];
    g_ev[b] = e;
    atomic_fetch_add(&st_events_live, 1);
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(D2R_ERROR_SUCCESS);
    return lin;
}

/* OpenEventA(dwDesiredAccess, bInheritHandle, lpName) */
static uint32_t a_OpenEventA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    char name[D2R_EVENT_NAME_MAX];
    if (!a[2]) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!read_name(mem, a[2], name)) return 0;
    pthread_mutex_lock(&g_mu);
    ev_entry *e = ev_find_name(mem, name);
    uint32_t h = 0;
    if (e) {
        e->opens++;
        h = e->handle;
    }
    pthread_mutex_unlock(&g_mu);
    if (!h) d2r_SetLastError(D2R_ERROR_FILE_NOT_FOUND);
    return h;
}

static uint32_t a_SetEvent(d2r_cpu *c, const uint32_t *a) {
    ev_entry *e = ev_ref(c->mem, a[0]);
    if (!e) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    ev_set_pair(e);
    pthread_mutex_unlock(&g_mu);
    ev_unref(e);
    return 1u;
}

static uint32_t a_ResetEvent(d2r_cpu *c, const uint32_t *a) {
    ev_entry *e = ev_ref(c->mem, a[0]);
    if (!e) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    ev_reset_pair(e);
    pthread_mutex_unlock(&g_mu);
    ev_unref(e);
    return 1u;
}

int d2r_kernel32_sync_event_signaled(uint32_t handle) {
    pthread_mutex_lock(&g_mu);
    ev_entry *e = handle ? ev_find(NULL, handle) : NULL;
    int state = e ? (int)ev_refresh(e) : -1;
    pthread_mutex_unlock(&g_mu);
    return state;
}

int d2r_kernel32_sync_owns_handle(uint32_t handle) {
    pthread_mutex_lock(&g_mu);
    int own = handle && ev_find(NULL, handle) != NULL;
    pthread_mutex_unlock(&g_mu);
    return own;
}

int d2r_kernel32_sync_close_handle(uint32_t handle) {
    ev_entry *dead = NULL;
    pthread_mutex_lock(&g_mu);
    ev_entry *e = handle ? ev_find(NULL, handle) : NULL;
    if (!e) {
        pthread_mutex_unlock(&g_mu);
        return -1;
    }
    if (--e->opens == 0) {
        /* last handle: leave the namespace; in-flight waits keep the
         * object alive until they return */
        ev_unlink(e);
        if (--e->refs == 0) dead = e;
    }
    pthread_mutex_unlock(&g_mu);
    if (dead) ev_destroy(dead);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Waits                                                                */
/* ------------------------------------------------------------------ */

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static uint32_t wait_thread(d2r_memory *mem, uint32_t h, uint32_t ms) {
    uint32_t rc = d2r_WaitForObject(mem, h, ms);
    if (rc == D2R_WAIT_FAILED) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return rc;
}

/* Only registered event handles and thread handles reach winshim; any
 * other value is rejected here, never dereferenced as guest memory. */
static uint32_t a_WaitForSingleObject(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    ev_entry *e = ev_ref(mem, a[0]);
    if (e) {
        uint32_t rc = d2r_WaitForSingleObject(e->ev, a[1]);
        if (rc == D2R_WAIT_OBJECT_0) ev_note_consumed(e);
        ev_unref(e);
        return rc;
    }
    if (is_thread_handle(a[0])) return wait_thread(mem, a[0], a[1]);
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return D2R_WAIT_FAILED;
}

typedef struct wait_obj {
    uint32_t  handle;
    ev_entry *ev;     /* NULL for thread handles */
} wait_obj;

static uint32_t poll_obj(d2r_memory *mem, const wait_obj *o) {
    if (o->ev) return d2r_WaitForSingleObject(o->ev->ev, 0);
    return wait_thread(mem, o->handle, 0);
}

/* Side-effect-free readiness scan for wait-all: event state comes from
 * a locked real-state refresh (never from a consuming 0 ms wait, so
 * an unsatisfiable wait-all cannot flicker or hand out another waiter's
 * signal), thread state from a poll (threads are never consumed).
 * Returns 1 when every object is ready, 0 when some object is not, -1
 * when a thread-handle probe failed (caller returns WAIT_FAILED). */
static int scan_all_ready(d2r_memory *mem, const wait_obj *objs, uint32_t n) {
    int all_ready = 1;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < n; i++)
        if (objs[i].ev && !ev_refresh(objs[i].ev)) {
            all_ready = 0;
            break;
        }
    pthread_mutex_unlock(&g_mu);
    if (!all_ready) return 0;
    for (uint32_t i = 0; i < n; i++) {
        if (objs[i].ev) continue;
        uint32_t r = wait_thread(mem, objs[i].handle, 0);
        if (r != D2R_WAIT_OBJECT_0) return r == D2R_WAIT_FAILED ? -1 : 0;
    }
    return 1;
}

/* Event-only commit after the advisory scan. Hold g_mu and every event
 * mutex in ascending handle order, then recheck manual AND auto events
 * before consuming any. A failed recheck changes no real state: there
 * is no rollback that could resurrect a concurrent ResetEvent.
 * Thread readiness was polled separately; this is not a general Windows
 * wait transaction (no mutexes, semaphores, close-during-wait contract or
 * scheduler fairness). */
static int wait_all_acquire(wait_obj *objs, uint32_t n) {
    ev_entry *events[D2R_MAXIMUM_WAIT_OBJECTS];
    uint32_t nevents = 0;
    for (uint32_t i = 0; i < n; i++) {
        ev_entry *e = objs[i].ev;
        if (!e) continue;
        uint32_t j = nevents++;
        while (j && events[j - 1]->handle > e->handle) {
            events[j] = events[j - 1];
            j--;
        }
        events[j] = e;
    }
    /* Duplicate event handles are rejected by the public entry point. */
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < nevents; i++)
        pthread_mutex_lock(ev_mutex(events[i]));
    int ready = 1;
    for (uint32_t i = 0; i < nevents; i++) {
        events[i]->signaled = events[i]->ev->signaled != 0;
        if (!events[i]->signaled) ready = 0;
    }
    if (ready) {
        for (uint32_t i = 0; i < nevents; i++) {
            ev_entry *e = events[i];
            if (!e->ev->manual_reset) e->ev->signaled = e->signaled = 0;
        }
    }
    for (uint32_t i = nevents; i-- > 0;)
        pthread_mutex_unlock(ev_mutex(events[i]));
    pthread_mutex_unlock(&g_mu);
    if (!ready) atomic_fetch_add(&st_wait_restarts, 1);
    return ready;
}

/* WaitForMultipleObjects(nCount, lpHandles, bWaitAll, dwMilliseconds).
 * Single objects block natively; several objects are polled at 1 ms
 * granularity. Wait-any consumes only the lowest signaled object it
 * reports. Wait-all does not touch any object until a scan finds every
 * one of them ready; then it consumes the auto-reset events in one
 * locked acquisition pass, rescanning without consumption if a concurrent
 * waiter or ResetEvent changed readiness (see KERNEL32_SYNC.md). */
static uint32_t a_WaitForMultipleObjects(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t n = a[0], arr = a[1], all = a[2] != 0, ms = a[3];
    if (n == 0 || n > D2R_MAXIMUM_WAIT_OBJECTS || !arr ||
        arr > UINT32_MAX - 4u * n || !d2r_mem_is_mapped(mem, arr, 4u * n)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_WAIT_FAILED;
    }
    wait_obj objs[D2R_MAXIMUM_WAIT_OBJECTS];
    uint32_t rc = D2R_WAIT_FAILED, err = 0;
    uint32_t got = 0;
    for (; got < n; got++) {
        objs[got].handle = d2r_load32(mem, arr + 4u * got, K32S_PC);
        objs[got].ev = ev_ref(mem, objs[got].handle);
        if (!objs[got].ev && !is_thread_handle(objs[got].handle)) {
            err = D2R_ERROR_INVALID_HANDLE;
            break;
        }
        for (uint32_t j = 0; all && j < got; j++)
            if (objs[j].handle == objs[got].handle)
                err = D2R_ERROR_INVALID_PARAMETER;
        if (err) {
            got++;
            break;
        }
    }
    if (err) goto out;
    if (n == 1) {
        rc = objs[0].ev ? d2r_WaitForSingleObject(objs[0].ev->ev, ms)
                        : wait_thread(mem, objs[0].handle, ms);
        if (objs[0].ev && rc == D2R_WAIT_OBJECT_0)
            ev_note_consumed(objs[0].ev);
        goto out;
    }
    int64_t due = ms == D2R_WAIT_INFINITE ? 0 : now_ms() + (int64_t)ms;
    for (;;) {
        if (!all) {
            for (uint32_t i = 0; i < n; i++) {
                uint32_t r = poll_obj(mem, &objs[i]);
                if (r == D2R_WAIT_OBJECT_0) {
                    if (objs[i].ev) ev_note_consumed(objs[i].ev);
                    rc = D2R_WAIT_OBJECT_0 + i;
                    goto out;
                }
                if (r == D2R_WAIT_FAILED) goto out;
            }
        } else {
            int ready = scan_all_ready(mem, objs, n);
            if (ready < 0) goto out;
            if (ready && wait_all_acquire(objs, n)) {
                rc = D2R_WAIT_OBJECT_0;
                goto out;
            }
        }
        if (ms != D2R_WAIT_INFINITE && now_ms() >= due) {
            rc = D2R_WAIT_TIMEOUT;
            goto out;
        }
        atomic_fetch_add(&st_wait_polls, 1);
        struct timespec ts = {0, 1000000L};
        nanosleep(&ts, NULL);
        if (d2r_runtime_worker_checkpoint()) {
            rc = D2R_WAIT_FAILED;
            goto out;
        }
    }
out:
    for (uint32_t i = 0; i < got; i++)
        if (objs[i].ev) ev_unref(objs[i].ev);
    if (rc == D2R_WAIT_FAILED && d2r_runtime_is_stopping())
        d2r_runtime_worker_exit_if_stopping();
    if (err) d2r_SetLastError(err);
    return rc;
}

/* ------------------------------------------------------------------ */
/* Threads                                                              */
/* ------------------------------------------------------------------ */

/* Recorded priorities (never enforced): key = thread handle, or the
 * caller's thread id (pseudo = 1) for the current-thread pseudo handle. */
typedef struct prio_rec {
    uint32_t key;
    uint32_t pseudo;
    int32_t  prio;
    int      used;
} prio_rec;
static prio_rec g_prio[K32S_MAX_PRIORITIES];

static uint32_t prio_key(uint32_t h, uint32_t *pseudo) {
    *pseudo = h == D2R_CURRENT_THREAD;
    return *pseudo ? d2r_GetCurrentThreadId() : h;
}

/* g_mu held. */
static prio_rec *prio_find(uint32_t key, uint32_t pseudo, int create) {
    prio_rec *free_slot = NULL;
    for (uint32_t i = 0; i < K32S_MAX_PRIORITIES; i++) {
        if (g_prio[i].used && g_prio[i].key == key &&
            g_prio[i].pseudo == pseudo)
            return &g_prio[i];
        if (!g_prio[i].used && !free_slot) free_slot = &g_prio[i];
    }
    if (!create || !free_slot) return NULL;
    free_slot->used = 1;
    free_slot->key = key;
    free_slot->pseudo = pseudo;
    free_slot->prio = 0;
    return free_slot;
}

/* Valid THREAD_PRIORITY_* values (XP: no background mode). */
static int prio_valid(int32_t p) {
    return p == -15 || p == 15 || (p >= -2 && p <= 2);
}

/* A thread handle winshim still knows (no side effects). */
static int thread_handle_live(d2r_memory *mem, uint32_t h) {
    if (h == D2R_CURRENT_THREAD) return 1;
    if (!is_thread_handle(h)) return 0;
    return d2r_GetExitCodeThread(mem, h, 0) != 0;
}

/* CreateThread(lpThreadAttributes, dwStackSize, lpStartAddress,
 *              lpParameter, dwCreationFlags, lpThreadId) */
static uint32_t a_CreateThread(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = d2r_CreateThread(c->mem, a[0], a[1], a[2], a[3], a[4], a[5]);
    if (h) {
        /* winshim recycles handle slots: forget a stale priority */
        pthread_mutex_lock(&g_mu);
        prio_rec *r = prio_find(h, 0, 0);
        if (r) r->used = 0;
        pthread_mutex_unlock(&g_mu);
    }
    return h;
}

static uint32_t a_ExitThread(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    d2r_ExitThread(a[0]); /* never returns */
    return 0;
}

static uint32_t a_ResumeThread(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t rc = d2r_ResumeThread(a[0]);
    if (rc == 0xFFFFFFFFu) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return rc;
}

static uint32_t a_SuspendThread(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t rc = d2r_SuspendThread(a[0]);
    if (rc == 0xFFFFFFFFu) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return rc;
}

/* SetThreadPriority(hThread, nPriority): validated and recorded, never
 * enforced. The current-thread pseudo handle is accepted on any thread
 * (winshim rejects it outside its own workers). */
static uint32_t a_SetThreadPriority(d2r_cpu *c, const uint32_t *a) {
    int32_t prio = (int32_t)a[1];
    if (!prio_valid(prio)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!thread_handle_live(c->mem, a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    (void)d2r_SetThreadPriority(a[0], prio); /* winshim's own record */
    uint32_t pseudo, key = prio_key(a[0], &pseudo);
    pthread_mutex_lock(&g_mu);
    prio_rec *r = prio_find(key, pseudo, 1);
    if (r) r->prio = prio;
    pthread_mutex_unlock(&g_mu);
    return 1;
}

static uint32_t a_GetThreadPriority(d2r_cpu *c, const uint32_t *a) {
    if (!thread_handle_live(c->mem, a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return D2R_THREAD_PRIORITY_ERROR_RETURN;
    }
    uint32_t pseudo, key = prio_key(a[0], &pseudo);
    pthread_mutex_lock(&g_mu);
    prio_rec *r = prio_find(key, pseudo, 0);
    int32_t prio = r ? r->prio : 0; /* THREAD_PRIORITY_NORMAL */
    pthread_mutex_unlock(&g_mu);
    return (uint32_t)prio;
}

static uint32_t a_GetCurrentThread(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return d2r_GetCurrentThread();
}

static uint32_t a_GetCurrentThreadId(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return d2r_GetCurrentThreadId();
}

/* ------------------------------------------------------------------ */
/* TLS (TEB slots of the calling thread's installed TEB) and Sleep      */
/* ------------------------------------------------------------------ */

static uint32_t a_TlsAlloc(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return d2r_TlsAlloc();
}

static uint32_t a_TlsFree(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (d2r_TlsFree(a[0])) return 1;
    d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
    return 0;
}

static uint32_t a_TlsGetValue(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (a[0] >= D2R_TEB_TLS_SLOT_COUNT) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t v = (uint32_t)(uintptr_t)d2r_TlsGetValue(a[0]);
    d2r_SetLastError(D2R_ERROR_SUCCESS); /* Win32 clears it on success */
    return v;
}

static uint32_t a_TlsSetValue(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_TlsSetValue(a[0], (void *)(uintptr_t)a[1]) ? 1u : 0u;
}

static uint32_t a_Sleep(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (a[0] == 0)
        sched_yield(); /* Sleep(0): give up the rest of the time slice */
    else
        d2r_Sleep(a[0]);
    return 0;
}

/* ------------------------------------------------------------------ */
/* I/O completion ports (native engine in winshim.c)                    */
/* ------------------------------------------------------------------ */

/* CreateIoCompletionPort(FileHandle, ExistingCompletionPort,
 *                        CompletionKey, NumberOfConcurrentThreads) */
static uint32_t a_CreateIoCompletionPort(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_CreateIoCompletionPort(a[0], a[1], a[2], a[3]);
}

/* GetQueuedCompletionStatus(CompletionPort, lpNumberOfBytesTransferred,
 *                           lpCompletionKey, lpOverlapped, dwMilliseconds)
 * All three outputs are required by the API; an unmapped one would fault
 * on Windows and is ERROR_NOACCESS here, checked before dequeuing so no
 * packet is lost. */
static uint32_t a_GetQueuedCompletionStatus(d2r_cpu *c, const uint32_t *a) {
    for (int i = 1; i <= 3; i++)
        if (!a[i] || !d2r_mem_is_mapped(c->mem, a[i], 4)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
    uint32_t bytes = 0, key = 0, ov = 0;
    int ok = d2r_GetQueuedCompletionStatus(a[0], &bytes, &key, &ov, a[4]);
    uint32_t err = d2r_GetLastError();
    d2r_store32(c->mem, a[3], ov, K32S_PC);
    if (ov || ok) { /* a dequeued packet (success or failed I/O) */
        d2r_store32(c->mem, a[1], bytes, K32S_PC);
        d2r_store32(c->mem, a[2], key, K32S_PC);
    }
    if (!ok) d2r_SetLastError(err);
    return ok ? 1u : 0u;
}

/* OVERLAPPED.hEvent completion signal from winshim's I/O thread. */
static int iocp_set_event(uint32_t handle) {
    pthread_mutex_lock(&g_mu);
    ev_entry *e = handle ? ev_find(NULL, handle) : NULL;
    if (e) ev_set_pair(e);
    pthread_mutex_unlock(&g_mu);
    return e != NULL;
}

/* ------------------------------------------------------------------ */
/* Interlocked bodies (verified legacy x86 stdcall exports)              */
/* ------------------------------------------------------------------ */

uint32_t d2r_k32sync_InterlockedIncrement(d2r_cpu *c, const uint32_t *a) {
    d2r_lock_begin();
    uint32_t v = d2r_load32(c->mem, a[0], K32S_PC) + 1u;
    d2r_store32(c->mem, a[0], v, K32S_PC);
    d2r_lock_end();
    return v;
}

uint32_t d2r_k32sync_InterlockedDecrement(d2r_cpu *c, const uint32_t *a) {
    d2r_lock_begin();
    uint32_t v = d2r_load32(c->mem, a[0], K32S_PC) - 1u;
    d2r_store32(c->mem, a[0], v, K32S_PC);
    d2r_lock_end();
    return v;
}

uint32_t d2r_k32sync_InterlockedExchange(d2r_cpu *c, const uint32_t *a) {
    d2r_lock_begin();
    uint32_t old = d2r_load32(c->mem, a[0], K32S_PC);
    d2r_store32(c->mem, a[0], a[1], K32S_PC);
    d2r_lock_end();
    return old;
}

/* (Destination, Exchange, Comperand) */
uint32_t d2r_k32sync_InterlockedCompareExchange(d2r_cpu *c,
                                                const uint32_t *a) {
    d2r_lock_begin();
    uint32_t old = d2r_load32(c->mem, a[0], K32S_PC);
    if (old == a[2]) d2r_store32(c->mem, a[0], a[1], K32S_PC);
    d2r_lock_end();
    return old;
}

/* ------------------------------------------------------------------ */
/* Registration                                                         */
/* ------------------------------------------------------------------ */

/* nargs = catalogue stack_bytes / 4; every entry is a verified stdcall
 * contract in metadata/win32-import-contracts.json. */
static const d2r_kernel32_sync_entry k_table[] = {
    {"InitializeCriticalSection", a_InitializeCriticalSection, 1, D2R_CONV_STDCALL},
    {"DeleteCriticalSection",     a_DeleteCriticalSection,     1, D2R_CONV_STDCALL},
    {"EnterCriticalSection",      a_EnterCriticalSection,      1, D2R_CONV_STDCALL},
    {"LeaveCriticalSection",      a_LeaveCriticalSection,      1, D2R_CONV_STDCALL},
    {"CreateEventA",              a_CreateEventA,              4, D2R_CONV_STDCALL},
    {"OpenEventA",                a_OpenEventA,                3, D2R_CONV_STDCALL},
    {"SetEvent",                  a_SetEvent,                  1, D2R_CONV_STDCALL},
    {"ResetEvent",                a_ResetEvent,                1, D2R_CONV_STDCALL},
    {"WaitForSingleObject",       a_WaitForSingleObject,       2, D2R_CONV_STDCALL},
    {"WaitForMultipleObjects",    a_WaitForMultipleObjects,    4, D2R_CONV_STDCALL},
    {"CreateThread",              a_CreateThread,              6, D2R_CONV_STDCALL},
    {"ExitThread",                a_ExitThread,                1, D2R_CONV_STDCALL},
    {"ResumeThread",              a_ResumeThread,              1, D2R_CONV_STDCALL},
    {"SuspendThread",             a_SuspendThread,             1, D2R_CONV_STDCALL},
    {"SetThreadPriority",         a_SetThreadPriority,         2, D2R_CONV_STDCALL},
    {"GetThreadPriority",         a_GetThreadPriority,         1, D2R_CONV_STDCALL},
    {"GetCurrentThread",          a_GetCurrentThread,          0, D2R_CONV_STDCALL},
    {"GetCurrentThreadId",        a_GetCurrentThreadId,        0, D2R_CONV_STDCALL},
    {"TlsAlloc",                  a_TlsAlloc,                  0, D2R_CONV_STDCALL},
    {"TlsFree",                   a_TlsFree,                   1, D2R_CONV_STDCALL},
    {"TlsGetValue",               a_TlsGetValue,               1, D2R_CONV_STDCALL},
    {"TlsSetValue",               a_TlsSetValue,               2, D2R_CONV_STDCALL},
    {"Sleep",                     a_Sleep,                     1, D2R_CONV_STDCALL},
    {"CreateIoCompletionPort",    a_CreateIoCompletionPort,    4, D2R_CONV_STDCALL},
    {"GetQueuedCompletionStatus", a_GetQueuedCompletionStatus, 5, D2R_CONV_STDCALL},
    {"InterlockedIncrement", d2r_k32sync_InterlockedIncrement, 1, D2R_CONV_STDCALL},
    {"InterlockedDecrement", d2r_k32sync_InterlockedDecrement, 1, D2R_CONV_STDCALL},
    {"InterlockedExchange", d2r_k32sync_InterlockedExchange, 2, D2R_CONV_STDCALL},
    {"InterlockedCompareExchange", d2r_k32sync_InterlockedCompareExchange, 3, D2R_CONV_STDCALL},
};

const d2r_kernel32_sync_entry *d2r_kernel32_sync_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof k_table / sizeof k_table[0]);
    return k_table;
}

int d2r_k32sync_thread_holds_cs(void) {
    return t_nheld > 0;
}

int d2r_register_kernel32_sync(void) {
    uint32_t n;
    const d2r_kernel32_sync_entry *t = d2r_kernel32_sync_table(&n);
    d2r_overlapped_set_event_hook(iocp_set_event);
    d2r_runtime_set_holds_cs_hook(d2r_k32sync_thread_holds_cs);
    for (uint32_t i = 0; i < n; i++)
        if (d2r_register_shim_ex("KERNEL32.dll", t[i].name, t[i].fn,
                                 t[i].nargs, t[i].conv, "kernel32_sync",
                                 "arena-backed CRITICAL_SECTION/event/mutex/"
                                 "TLS/Sleep seams, including the owned "
                                 "Interlocked* pair (catalogue-verified "
                                 "stdcall/4)",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    return (int)n;
}

d2r_kernel32_sync_stats d2r_kernel32_sync_get_stats(void) {
    d2r_kernel32_sync_stats s = {
        atomic_load(&st_cs_live),       atomic_load(&st_cs_lazy),
        atomic_load(&st_cs_reinit_held), atomic_load(&st_cs_leave_unowned),
        atomic_load(&st_events_live),   atomic_load(&st_wait_polls),
        atomic_load(&st_wait_restarts)};
    return s;
}

void d2r_kernel32_sync_reset(void) {
    pthread_mutex_lock(&g_mu);
    cs_entry *cs_dead = NULL;
    ev_entry *ev_dead = NULL;
    for (uint32_t b = 0; b < K32S_BUCKETS; b++) {
        while (g_cs[b]) {
            cs_entry *e = g_cs[b];
            g_cs[b] = e->next;
            e->next = cs_dead;
            cs_dead = e;
        }
        while (g_ev[b]) {
            ev_entry *e = g_ev[b];
            g_ev[b] = e->next;
            e->next = ev_dead;
            ev_dead = e;
        }
    }
    memset(g_prio, 0, sizeof g_prio);
    pthread_mutex_unlock(&g_mu);
    while (cs_dead) {
        cs_entry *e = cs_dead;
        cs_dead = e->next;
        cs_destroy(e);
    }
    while (ev_dead) {
        ev_entry *e = ev_dead;
        ev_dead = e->next;
        ev_destroy(e);
    }
    t_nheld = 0;
    atomic_store(&st_cs_lazy, 0);
    atomic_store(&st_cs_reinit_held, 0);
    atomic_store(&st_cs_leave_unowned, 0);
    atomic_store(&st_wait_polls, 0);
    atomic_store(&st_wait_restarts, 0);
}
