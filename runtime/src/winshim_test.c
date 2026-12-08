/* d2r/winshim_test.c — self-test for the Win32 shim surface.
 * Standalone main, linked against address_space.c + winshim.c by `make
 * runtime`. Covers: heap alloc/free/realloc patterns over the emulated
 * arena (incl. zero-size, shrink/grow, double-free trap), critical-section
 * recursion + cross-thread contention, event state machines (incl.
 * auto-reset waking exactly one of two waiters), TEB/TLS slots, registry
 * tree + persistence round-trip, the sandboxed/case-insensitive file
 * layer in a mkdtemp root, and the CRT-startup surface (command line,
 * env, Interlocked*, NLS, INI profiles). Passes clean under
 * -fsanitize=address,undefined. VM regressions cover allocation identity,
 * repeated interior splits, table growth, and coalescing both neighbors.
 */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
/* strict -std=c11 hides POSIX declarations (mkdtemp, strdup) */
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/winshim.h"

#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define TEST_HAVE_PTHREADS 1
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <strings.h> /* strcasecmp */
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef D2R_SHIM_FAULT_TESTS
/* Opt-in GNU linker wrappers: no production fault hooks or altered ABI.
 * One selected host call fails, then the backend resumes normally. */
enum fault_kind {
    FAULT_NONE, FAULT_MALLOC, FAULT_REALLOC, FAULT_CALLOC,
    FAULT_MAP, FAULT_PROTECT, FAULT_UNMAP, FAULT_THREAD_CREATE,
    FAULT_MUTEX_INIT, FAULT_COND_INIT, FAULT_COND_CLOCK
};
static _Atomic int g_fault_kind, g_fault_after, g_fault_hits;
static _Atomic int g_watch_thread_wait, g_thread_wait_entered;

static int injected(enum fault_kind kind) {
    if (atomic_load(&g_fault_kind) != (int)kind) return 0;
    if (atomic_fetch_sub(&g_fault_after, 1) != 0) return 0;
    atomic_store(&g_fault_kind, FAULT_NONE);
    atomic_fetch_add(&g_fault_hits, 1);
    return 1;
}
static void inject(enum fault_kind kind, int after) {
    atomic_store(&g_fault_after, after);
    atomic_store(&g_fault_kind, kind);
}

void *__real_malloc(size_t size);
void *__real_realloc(void *ptr, size_t size);
void *__real_calloc(size_t n, size_t size);
void *__wrap_malloc(size_t size) {
    return injected(FAULT_MALLOC) ? NULL : __real_malloc(size);
}
void *__wrap_realloc(void *ptr, size_t size) {
    return injected(FAULT_REALLOC) ? NULL : __real_realloc(ptr, size);
}
void *__wrap_calloc(size_t n, size_t size) {
    return injected(FAULT_CALLOC) ? NULL : __real_calloc(n, size);
}

int __real_d2r_mem_map(d2r_memory *, uint32_t, uint32_t, int);
int __real_d2r_mem_protect(d2r_memory *, uint32_t, uint32_t, int);
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_map(d2r_memory *mem, uint32_t addr, uint32_t n, int prot) {
    return injected(FAULT_MAP) ? -1 : __real_d2r_mem_map(mem, addr, n, prot);
}
int __wrap_d2r_mem_protect(d2r_memory *mem, uint32_t addr, uint32_t n,
                           int prot) {
    return injected(FAULT_PROTECT) ? -1
                                  : __real_d2r_mem_protect(mem, addr, n, prot);
}
int __wrap_d2r_mem_unmap(d2r_memory *mem, uint32_t addr, uint32_t n) {
    return injected(FAULT_UNMAP) ? -1 : __real_d2r_mem_unmap(mem, addr, n);
}

int __real_pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *tid, const pthread_attr_t *attr,
                          void *(*entry)(void *), void *arg) {
    return injected(FAULT_THREAD_CREATE) ? EAGAIN
                                         : __real_pthread_create(tid, attr,
                                                                  entry, arg);
}
int __real_pthread_mutex_init(pthread_mutex_t *, const pthread_mutexattr_t *);
int __wrap_pthread_mutex_init(pthread_mutex_t *mtx,
                              const pthread_mutexattr_t *attr) {
    return injected(FAULT_MUTEX_INIT) ? ENOMEM
                                      : __real_pthread_mutex_init(mtx, attr);
}
int __real_pthread_cond_init(pthread_cond_t *, const pthread_condattr_t *);
int __wrap_pthread_cond_init(pthread_cond_t *cv,
                             const pthread_condattr_t *attr) {
    return injected(FAULT_COND_INIT) ? ENOMEM : __real_pthread_cond_init(cv, attr);
}
int __real_pthread_condattr_setclock(pthread_condattr_t *, clockid_t);
int __wrap_pthread_condattr_setclock(pthread_condattr_t *attr, clockid_t clock) {
    return injected(FAULT_COND_CLOCK) ? ENOTSUP
                                      : __real_pthread_condattr_setclock(attr,
                                                                       clock);
}
int __real_pthread_cond_timedwait(pthread_cond_t *, pthread_mutex_t *,
                                 const struct timespec *);
int __wrap_pthread_cond_timedwait(pthread_cond_t *cv, pthread_mutex_t *mtx,
                                 const struct timespec *due) {
    if (atomic_load(&g_watch_thread_wait))
        atomic_store(&g_thread_wait_entered, 1);
    return __real_pthread_cond_timedwait(cv, mtx, due);
}
#endif

static int failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* Scratch guest region for the process-level shims (arena is 16 MiB). */
#define SCRATCH 0x00100000u

static d2r_memory *g_mem; /* shared 8 MiB arena for guest-pointer tests */

/* read a NUL-terminated guest string into a host buffer */
static void guest_read_str(d2r_memory *mem, uint32_t addr, char *out,
                           size_t cap) {
    size_t i = 0;
    while (i + 1 < cap) {
        uint8_t c = d2r_load8(mem, addr + (uint32_t)i, 0);
        out[i++] = (char)c;
        if (c == 0) break;
    }
    out[i < cap ? i : cap - 1] = '\0';
}

/* ------------------------------------------------------------------ */
/* Heaps over the emulated arena                                        */
/* ------------------------------------------------------------------ */

static void test_heap(void) {
    d2r_memory *mem = d2r_mem_create(0x02000000u); /* 32 MiB */
    CHECK(mem != NULL);

    /* bad handles / alignment */
    CHECK(d2r_HeapCreate(mem, 0x00100004u, 0x10000u) == 0); /* misaligned */
    CHECK(d2r_HeapAlloc(mem, 0, 0, 16) == 0);

    uint32_t heap = d2r_HeapCreate(mem, 0x00100000u, 0x00200000u); /* 2 MiB */
    CHECK(heap == 0x00100000u);

    /* basic allocation + zeroing */
    uint32_t a = d2r_HeapAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, 100);
    CHECK(a != 0);
    CHECK(d2r_HeapSize(mem, heap, 0, a) >= 100);
    int zeroed = 1;
    for (uint32_t i = 0; i < 100; i++)
        if (d2r_load8(mem, a + i, 0) != 0) zeroed = 0;
    CHECK(zeroed);

    /* write payload through the guarded API, read it back */
    d2r_store32(mem, a, 0xDEADBEEFu, 0);
    CHECK(d2r_load32(mem, a, 0) == 0xDEADBEEFu);

    /* zero-size allocation: legal, distinct, 16-byte payload (documented
     * deviation from Win32's HeapSize==0), writable, freeable */
    uint32_t z1 = d2r_HeapAlloc(mem, heap, 0, 0);
    uint32_t z2 = d2r_HeapAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, 0);
    CHECK(z1 != 0 && z2 != 0 && z1 != z2);
    CHECK(d2r_HeapSize(mem, heap, 0, z1) == 16);
    d2r_store32(mem, z1, 1, 0);
    d2r_store32(mem, z2, 2, 0);
    CHECK(d2r_load32(mem, z1, 0) == 1 && d2r_load32(mem, z2, 0) == 2);
    CHECK(d2r_HeapFree(mem, heap, 0, z1) != 0);
    CHECK(d2r_HeapFree(mem, heap, 0, z2) != 0);

    /* allocation churn: 64 blocks of varying size, free every other */
    uint32_t blocks[64];
    for (int i = 0; i < 64; i++) {
        blocks[i] = d2r_HeapAlloc(mem, heap, 0, (uint32_t)(8 * (i + 1)));
        CHECK(blocks[i] != 0);
        d2r_store32(mem, blocks[i], (uint32_t)(0xC0DE0000u + i), 0);
    }
    for (int i = 1; i < 64; i += 2)
        CHECK(d2r_HeapFree(mem, heap, 0, blocks[i]) != 0);
    /* survivors intact */
    for (int i = 0; i < 64; i += 2)
        CHECK(d2r_load32(mem, blocks[i], 0) == 0xC0DE0000u + i);
    /* refilling freed slots of DIFFERENT sizes exercises the free-list
     * split path (this is where the original shim corrupted its list) */
    for (int i = 1; i < 64; i += 2) {
        blocks[i] = d2r_HeapAlloc(mem, heap, 0, (uint32_t)(8 * (64 - i)));
        CHECK(blocks[i] != 0);
    }

    /* realloc grow: data preserved, growth zeroed with HEAP_ZERO_MEMORY */
    uint32_t r = d2r_HeapAlloc(mem, heap, 0, 64);
    CHECK(r != 0);
    for (uint32_t i = 0; i < 64; i++) d2r_store8(mem, r + i, (uint8_t)i, 0);
    uint32_t r2 = d2r_HeapReAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, r, 4096);
    CHECK(r2 != 0);
    CHECK(d2r_HeapSize(mem, heap, 0, r2) >= 4096);
    int prefix_ok = 1, growth_zero = 1;
    for (uint32_t i = 0; i < 64; i++)
        if (d2r_load8(mem, r2 + i, 0) != (uint8_t)i) prefix_ok = 0;
    for (uint32_t i = 64; i < 4096; i++)
        if (d2r_load8(mem, r2 + i, 0) != 0) growth_zero = 0;
    CHECK(prefix_ok);
    CHECK(growth_zero);

    /* realloc shrink: keeps the head of the data */
    uint32_t r3 = d2r_HeapReAlloc(mem, heap, 0, r2, 32);
    CHECK(r3 != 0);
    CHECK(d2r_HeapSize(mem, heap, 0, r3) >= 32);
    prefix_ok = 1;
    for (uint32_t i = 0; i < 32; i++)
        if (d2r_load8(mem, r3 + i, 0) != (uint8_t)i) prefix_ok = 0;
    CHECK(prefix_ok);
    CHECK(d2r_HeapFree(mem, heap, 0, r3) != 0);

    /* realloc of a bogus pointer fails cleanly */
    CHECK(d2r_HeapReAlloc(mem, heap, 0, heap + 0x1234u, 32) == 0);

    /* double free must be rejected (the "trap") */
    CHECK(d2r_HeapFree(mem, heap, 0, blocks[0]) != 0);
    CHECK(d2r_HeapFree(mem, heap, 0, blocks[0]) == 0);
    /* bogus pointer rejected */
    CHECK(d2r_HeapFree(mem, heap, 0, heap + 0x1FFFF0u) == 0);
    CHECK(d2r_HeapSize(mem, heap, 0, heap + 0x1FFFF0u) == 0xFFFFFFFFu);

    /* exhaustion: bigger than the whole region fails cleanly */
    CHECK(d2r_HeapAlloc(mem, heap, 0, 0x00300000u) == 0);

    /* heap metadata lives in emulated RAM: magic readable via load32 */
    CHECK(d2r_load32(mem, heap, 0) == 0x48455032u); /* "HEP2" */
    CHECK(d2r_HeapDestroy(mem, heap) != 0);
    CHECK(d2r_HeapFree(mem, heap, 0, blocks[0]) == 0); /* heap gone */
    CHECK(d2r_HeapDestroy(mem, heap) == 0);            /* double destroy */

    /* process heap: lazy, cached, Global* behave as GMEM_FIXED */
    uint32_t ph1 = d2r_GetProcessHeap(mem);
    uint32_t ph2 = d2r_GetProcessHeap(mem);
    CHECK(ph1 != 0 && ph1 == ph2);
    uint32_t g = d2r_GlobalAlloc(mem, D2R_GPTR, 77);
    CHECK(g != 0);
    CHECK(d2r_GlobalLock(mem, g) == g);
    CHECK(d2r_GlobalSize(mem, g) >= 77);
    uint32_t g2 = d2r_GlobalReAlloc(mem, g, 4096, D2R_GMEM_ZEROINIT);
    CHECK(g2 != 0); /* moves */
    CHECK(d2r_GlobalFree(mem, g2) == 0);
    /* smaller arenas cannot host the default heap */
    d2r_memory *tiny = d2r_mem_create(0x00100000u);
    CHECK(d2r_GetProcessHeap(tiny) == 0);
    d2r_mem_destroy(tiny);

    d2r_mem_destroy(mem);
}

/* ------------------------------------------------------------------ */
/* Critical sections                                                    */
/* ------------------------------------------------------------------ */

#ifdef TEST_HAVE_PTHREADS
static d2r_critical_section g_cs_contention;
static void *cs_bumper(void *arg) {
    (void)arg;
    for (int i = 0; i < 5000; i++) {
        d2r_EnterCriticalSection(&g_cs_contention);
        uint32_t v = d2r_load32(g_mem, SCRATCH, 0);
        d2r_store32(g_mem, SCRATCH, v + 1, 0);
        d2r_LeaveCriticalSection(&g_cs_contention);
    }
    return NULL;
}
#endif

static void test_critical_sections(void) {
    static d2r_critical_section cs; /* static storage, like D2's .data */
    memset(&cs, 0, sizeof cs);
    d2r_InitializeCriticalSection(&cs);

    d2r_EnterCriticalSection(&cs);
    d2r_EnterCriticalSection(&cs); /* recursion */
    CHECK(cs.depth == 2);
    CHECK(d2r_TryEnterCriticalSection(&cs) != 0); /* owner re-enters */
    CHECK(cs.depth == 3);
    d2r_LeaveCriticalSection(&cs);
    d2r_LeaveCriticalSection(&cs);
    d2r_LeaveCriticalSection(&cs);
    CHECK(cs.depth == 0);
    CHECK(cs.owner == 0);
    d2r_DeleteCriticalSection(&cs);
    CHECK(cs.magic == 0);

    /* InitializeCriticalSectionAndSpinCount: same semantics, rc 1 */
    memset(&cs, 0xFF, sizeof cs);
    CHECK(d2r_InitializeCriticalSectionAndSpinCount(&cs, 0x1000) == 1);
    d2r_EnterCriticalSection(&cs);
    d2r_LeaveCriticalSection(&cs);
    d2r_DeleteCriticalSection(&cs);
    CHECK(d2r_SetCriticalSectionSpinCount(&cs, 8) == 0); /* never spins */

#ifdef TEST_HAVE_PTHREADS
    /* cross-thread contention: the CS actually serializes guarded stores */
    memset(&g_cs_contention, 0, sizeof g_cs_contention);
    d2r_InitializeCriticalSection(&g_cs_contention);
    d2r_store32(g_mem, SCRATCH, 0, 0);
    pthread_t th[2];
    CHECK(pthread_create(&th[0], NULL, cs_bumper, NULL) == 0);
    CHECK(pthread_create(&th[1], NULL, cs_bumper, NULL) == 0);
    pthread_join(th[0], NULL);
    pthread_join(th[1], NULL);
    CHECK(d2r_load32(g_mem, SCRATCH, 0) == 10000);
    d2r_DeleteCriticalSection(&g_cs_contention);
#endif
}

/* ------------------------------------------------------------------ */
/* Events: state machine + cross-thread wake semantics                  */
/* ------------------------------------------------------------------ */

static d2r_event g_pong;  /* static storage event (D2 style) */
static d2r_event g_auto2; /* two-waiter auto-reset race       */
static d2r_event g_man2;  /* two-waiter manual-reset broadcast */
static uint32_t   g_wake[4];

#ifdef TEST_HAVE_PTHREADS
static void *pong_thread(void *arg) {
    (void)arg;
    return (void *)(uintptr_t)(d2r_WaitForSingleObject(&g_pong, 4000) ==
                               D2R_WAIT_OBJECT_0);
}

static void *waiter_thread(void *arg) {
    uintptr_t slot = (uintptr_t)arg;
    d2r_event *ev = (slot & 1) ? &g_man2 : &g_auto2;
    /* long timeout: the driver always signals well before it fires; a
       thread that never parked still times out instead of stealing the
       signal, so the wake-count assertions hold either way */
    g_wake[slot] = d2r_WaitForSingleObject(ev, 4000);
    return NULL;
}
#endif

static void test_events(void) {
    static d2r_event manual, autoreset;
    memset(&manual, 0, sizeof manual);
    memset(&autoreset, 0, sizeof autoreset);

    CHECK(d2r_CreateEventW(&manual, 1, 1, NULL) == &manual); /* manual, set */
    CHECK(d2r_CreateEventW(&autoreset, 0, 0, NULL) == &autoreset);
    {
        /* named events are rejected (NULL), both A and W forms */
        const uint16_t wname[] = {'x', 0};
        CHECK(d2r_CreateEventW(&autoreset, 0, 0, wname) == NULL);
        CHECK(d2r_CreateEventA(&autoreset, 0, 0, "x") == NULL);
        CHECK(d2r_CreateEventW(NULL, 0, 0, NULL) == NULL);
    }

    /* manual reset: wait does not consume the signal */
    CHECK(d2r_WaitForSingleObject(&manual, 0) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_WaitForSingleObject(&manual, 0) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_ResetEvent(&manual) != 0);
    CHECK(d2r_WaitForSingleObject(&manual, 0) == D2R_WAIT_TIMEOUT);

    /* auto reset: the first wait consumes */
    CHECK(d2r_SetEvent(&autoreset) != 0);
    CHECK(d2r_WaitForSingleObject(&autoreset, 0) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_WaitForSingleObject(&autoreset, 0) == D2R_WAIT_TIMEOUT);

    /* timeout path actually waits (monotonic deadline: wall-clock
     * adjustments cannot shorten/lengthen it) */
    uint32_t t0 = d2r_GetTickCount();
    CHECK(d2r_WaitForSingleObject(&autoreset, 40) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_GetTickCount() - t0 >= 40);

    /* closed events are dead */
    CHECK(d2r_CloseEvent(&manual) != 0);
    CHECK(d2r_SetEvent(&manual) == 0);
    CHECK(d2r_WaitForSingleObject(&manual, 0) == D2R_WAIT_TIMEOUT);

#ifdef TEST_HAVE_PTHREADS
    /* cross-thread ping-pong: one parked waiter, woken exactly once */
    CHECK(d2r_CreateEventW(&g_pong, 0, 0, NULL) == &g_pong);
    pthread_t pth;
    CHECK(pthread_create(&pth, NULL, pong_thread, NULL) == 0);
    for (int i = 0; i < 5000 && g_pong.waiters < 1; i++)
        d2r_Sleep(2); /* benign racy read, parking hint only */
    CHECK(g_pong.waiters == 1);
    CHECK(d2r_SetEvent(&g_pong) != 0);
    void *pret = NULL;
    pthread_join(pth, &pret);
    CHECK(pret == (void *)1);
    CHECK(g_pong.waiters == 0);
    CHECK(d2r_WaitForSingleObject(&g_pong, 0) == D2R_WAIT_TIMEOUT); /* eaten */
    CHECK(d2r_CloseEvent(&g_pong) != 0);

    /* auto-reset with TWO waiters: SetEvent wakes exactly ONE */
    memset(&g_auto2, 0, sizeof g_auto2);
    CHECK(d2r_CreateEventW(&g_auto2, 0, 0, NULL) == &g_auto2);
    pthread_t w0, w1;
    CHECK(pthread_create(&w0, NULL, waiter_thread, (void *)(uintptr_t)0) == 0);
    CHECK(pthread_create(&w1, NULL, waiter_thread, (void *)(uintptr_t)2) == 0);
    for (int i = 0; i < 5000 && g_auto2.waiters < 2; i++)
        d2r_Sleep(2);
    CHECK(g_auto2.waiters == 2);
    CHECK(d2r_SetEvent(&g_auto2) != 0);
    pthread_join(w0, NULL);
    pthread_join(w1, NULL);
    /* exactly ONE of the two waiters consumes the signal (which one is
     * up to the scheduler) */
    int woke = (g_wake[0] == D2R_WAIT_OBJECT_0) +
               (g_wake[2] == D2R_WAIT_OBJECT_0);
    CHECK(woke == 1);
    CHECK(g_wake[0] == D2R_WAIT_TIMEOUT || g_wake[2] == D2R_WAIT_TIMEOUT);

    /* manual-reset with TWO waiters: SetEvent wakes BOTH, state stays */
    memset(&g_man2, 0, sizeof g_man2);
    CHECK(d2r_CreateEventW(&g_man2, 1, 0, NULL) == &g_man2);
    CHECK(pthread_create(&w0, NULL, waiter_thread, (void *)(uintptr_t)1) == 0);
    CHECK(pthread_create(&w1, NULL, waiter_thread, (void *)(uintptr_t)3) == 0);
    for (int i = 0; i < 5000 && g_man2.waiters < 2; i++)
        d2r_Sleep(2);
    CHECK(g_man2.waiters == 2);
    CHECK(d2r_SetEvent(&g_man2) != 0);
    pthread_join(w0, NULL);
    pthread_join(w1, NULL);
    CHECK(g_wake[1] == D2R_WAIT_OBJECT_0);
    CHECK(g_wake[3] == D2R_WAIT_OBJECT_0);
    CHECK(d2r_WaitForSingleObject(&g_man2, 0) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_CloseEvent(&g_man2) != 0);
    CHECK(d2r_CloseEvent(&g_auto2) != 0);
#endif
}

/* ------------------------------------------------------------------ */
/* TEB / TLS / LastError                                                */
/* ------------------------------------------------------------------ */

#ifdef TEST_HAVE_PTHREADS
static void *tls_probe(void *arg) {
    (void)arg;
    d2r_teb *teb = d2r_teb_current();
    /* fresh thread: a distinct TEB, so the main thread's slot value is
     * not visible here */
    return (void *)(uintptr_t)(d2r_TlsGetValue(0) == NULL && teb != NULL);
}
#endif

static void test_teb_tls(void) {
    d2r_SetLastError(0); /* earlier API-failure tests legitimately set it */
    d2r_teb *teb = d2r_teb_current();
    CHECK(teb != NULL);
    CHECK(d2r_teb_current() == teb);         /* stable per thread */
    CHECK(teb->self == (uint32_t)(uintptr_t)teb);
    CHECK(teb->last_error_value == 0);

    /* arena-resident mode: install overrides, self must be set by us */
    static d2r_teb arena_teb;
    memset(&arena_teb, 0, sizeof arena_teb);
    arena_teb.self = 0x7FFE0000u; /* magic linear address, lifter-chosen */
    arena_teb.stack_base = 0x00110000u;
    arena_teb.stack_limit = 0x00010000u;
    d2r_teb *prev = d2r_teb_install(&arena_teb);
    CHECK(prev == teb);
    CHECK(d2r_teb_current() == &arena_teb);
    d2r_SetLastError(0xC0000005u);
    CHECK(arena_teb.last_error_value == 0xC0000005u);
    CHECK(d2r_GetLastError() == 0xC0000005u);
    CHECK(d2r_teb_install(prev) == &arena_teb);
    CHECK(d2r_GetLastError() == 0); /* back to the default (fresh) TEB */

    /* TLS slots: alloc, set, get, free; slots are process-global grants */
    uint32_t i0 = d2r_TlsAlloc();
    uint32_t i1 = d2r_TlsAlloc();
    CHECK(i0 != i1 && i0 < 64 && i1 < 64);
    CHECK(d2r_TlsGetValue(i0) == NULL); /* fresh slot reads 0 */
    CHECK(d2r_TlsSetValue(i0, (void *)0xBEEF) != 0);
    CHECK(d2r_TlsGetValue(i0) == (void *)0xBEEF);
    CHECK(d2r_TlsGetValue(i1) == NULL);
    CHECK(d2r_TlsSetValue(64, NULL) == 0);
    CHECK(d2r_TlsGetValue(64) == NULL);
    CHECK(d2r_TlsFree(64) == 0);   /* out of range */
    CHECK(d2r_TlsFree(i1) != 0);
    CHECK(d2r_TlsFree(i1) == 0);   /* double free rejected */
    /* exhaustion: all 64 slots */
    d2r_TlsFree(i0);
    unsigned count = 0;
    uint32_t idx;
    uint32_t first = D2R_TEB_OUT_OF_INDEXES;
    while ((idx = d2r_TlsAlloc()) != D2R_TEB_OUT_OF_INDEXES) {
        if (first == D2R_TEB_OUT_OF_INDEXES) first = idx;
        count++;
    }
    CHECK(count == 64);
    CHECK(d2r_TlsAlloc() == D2R_TEB_OUT_OF_INDEXES);
    CHECK(d2r_TlsFree(first) != 0);
    CHECK(d2r_TlsAlloc() == first); /* freed slot is reused */
    d2r_TlsFree(first);

#ifdef TEST_HAVE_PTHREADS
    /* per-thread isolation */
    uint32_t slot = d2r_TlsAlloc();
    CHECK(slot != D2R_TEB_OUT_OF_INDEXES);
    d2r_TlsSetValue(slot, (void *)0x1234);
    pthread_t th;
    void *ret = (void *)(uintptr_t)1;
    CHECK(pthread_create(&th, NULL, tls_probe, NULL) == 0);
    pthread_join(th, &ret);
    CHECK(ret == (void *)1); /* other thread: fresh TEB, NULL slot, alive */
    d2r_TlsFree(slot);
#endif
}

/* ------------------------------------------------------------------ */
/* Registry tree + persistence                                          */
/* ------------------------------------------------------------------ */

static char   g_save_log[16][256];
static uint32_t g_save_count;

static void save_hook(const char *path, uint32_t type, const uint8_t *data,
                      uint32_t len, void *user) {
    (void)type;
    (void)len;
    CHECK(user == (void *)0x5A5A);
    if (g_save_count < 16)
        snprintf(g_save_log[g_save_count], sizeof g_save_log[0], "%s=%s",
                 path, (const char *)data);
    g_save_count++;
}

static void load_hook(void *user) {
    CHECK(user == (void *)0x5A5A);
    const char *cfg = "Blizzard Entertainment";
    d2r_registry_import("HKCU\\Software\\Blizzard Entertainment\\Diablo II\\Installed",
                        D2R_REG_SZ, (const uint8_t *)cfg,
                        (uint32_t)strlen(cfg) + 1);
}

static void test_registry(void) {
    d2r_registry_reset();

    /* open on an empty tree fails like Win32 */
    uint32_t key = 0;
    CHECK(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER,
                            "Software\\Blizzard Entertainment", 0, 0,
                            &key) == (int32_t)D2R_ERROR_FILE_NOT_FOUND);

    /* create the D2 key path and write values on it */
    uint32_t disp = 0;
    CHECK(d2r_RegCreateKeyExA(D2R_HKEY_CURRENT_USER,
                              "Software\\Blizzard Entertainment\\Diablo II",
                              0, NULL, 0, 0, NULL, &key, &disp) == 0);
    CHECK(disp == 1u); /* CREATED_NEW: REG_CREATED_NEW_KEY */
    CHECK(key != D2R_HKEY_CURRENT_USER); /* a real subkey, not the root */
    uint32_t disp2 = 0;
    CHECK(d2r_RegCreateKeyExA(D2R_HKEY_CURRENT_USER,
                              "Software\\Blizzard Entertainment\\Diablo II",
                              0, NULL, 0, 0, NULL, &key, &disp2) == 0);
    CHECK(disp2 == 2u); /* OPENED_EXISTING: REG_OPENED_EXISTING_KEY */
    CHECK(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER,
                            "Software\\Blizzard Entertainment", 0, 0,
                            &key) == 0);

    const char *ver = "1.14d";
    uint32_t dword = 0x00000102u;
    CHECK(d2r_RegSetValueExA(key, "Version", 0, D2R_REG_SZ,
                             (const uint8_t *)ver,
                             (uint32_t)strlen(ver) + 1) == 0);
    CHECK(d2r_RegSetValueExA(key, "Flags", 0, D2R_REG_DWORD,
                             (const uint8_t *)&dword, 4) == 0);

    /* query back both value kinds; the save hook fired for both */
    char buf[64];
    uint32_t type = 0, len = sizeof buf;
    CHECK(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER,
                            "software\\BLIZZARD ENTERTAINMENT", 0, 0,
                            &key) == 0); /* case-insensitive */
    CHECK(d2r_RegQueryValueExA(key, "version", NULL, &type, buf, &len) == 0);
    CHECK(type == D2R_REG_SZ && strcmp(buf, "1.14d") == 0 && len == 6);
    len = 2; /* too small → MORE_DATA + needed size */
    CHECK(d2r_RegQueryValueExA(key, "Version", NULL, &type, buf, &len) ==
          (int32_t)D2R_ERROR_MORE_DATA);
    CHECK(len == 6);
    uint32_t out_dword = 0;
    len = 4;
    CHECK(d2r_RegQueryValueExA(key, "Flags", NULL, &type,
                               (uint8_t *)&out_dword, &len) == 0);
    CHECK(out_dword == 0x00000102u && type == D2R_REG_DWORD);
    /* size query via NULL buffer */
    len = 0;
    CHECK(d2r_RegQueryValueExA(key, "Version", NULL, NULL, NULL, &len) == 0);
    CHECK(len == 6);
    /* misses */
    CHECK(d2r_RegQueryValueExA(key, "Nope", NULL, &type, buf, &len) ==
          (int32_t)D2R_ERROR_FILE_NOT_FOUND);
    uint32_t sub = 0;
    CHECK(d2r_RegOpenKeyExA(key, "BanList", 0, 0, &sub) ==
          (int32_t)D2R_ERROR_FILE_NOT_FOUND);

    /* persistence hooks: sets notify, import() does not re-notify */
    d2r_registry_set_persist(save_hook, load_hook, (void *)0x5A5A);
    g_save_count = 0;
    CHECK(d2r_RegSetValueExA(key, "Owner", 0, D2R_REG_SZ,
                             (const uint8_t *)"Anders", 7) == 0);
    CHECK(g_save_count == 1);
    CHECK(strstr(g_save_log[0], "HKCU\\Software\\Blizzard Entertainment\\"
                             "Owner=Anders") != NULL);

    /* wipe + reload through the load hook */
    d2r_registry_reset(); /* also clears hooks */
    CHECK(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER,
                            "Software\\Blizzard Entertainment\\Diablo II", 0,
                            0, &key) == (int32_t)D2R_ERROR_FILE_NOT_FOUND);
    /* reinstall hooks, then load */
    d2r_registry_set_persist(save_hook, load_hook, (void *)0x5A5A);
    g_save_count = 0;
    d2r_registry_load();
    CHECK(d2r_RegOpenKeyExA(D2R_HKEY_CURRENT_USER,
                            "Software\\Blizzard Entertainment\\Diablo II", 0,
                            0, &key) == 0);
    len = sizeof buf;
    CHECK(d2r_RegQueryValueExA(key, "Installed", NULL, &type, buf, &len) == 0);
    CHECK(strcmp(buf, "Blizzard Entertainment") == 0);
    CHECK(g_save_count == 0); /* import path never re-saves */
    CHECK(d2r_RegCloseKey(key) == 0);
    CHECK(d2r_RegCloseKey(0x12345678u) == (int32_t)D2R_ERROR_INVALID_PARAMETER);
    /* invalid arguments */
    CHECK(d2r_RegCreateKeyExA(0x1234, "x", 0, NULL, 0, 0, NULL, &key,
                              NULL) == (int32_t)D2R_ERROR_INVALID_PARAMETER);
    CHECK(d2r_RegSetValueExA(key, NULL, 0, D2R_REG_SZ, NULL, 0) ==
          (int32_t)D2R_ERROR_INVALID_PARAMETER);
    d2r_registry_reset();
}

/* ------------------------------------------------------------------ */
/* File handle table over the sandbox root                              */
/* ------------------------------------------------------------------ */

static char g_sandbox[256]; /* mkdtemp root, reused by the INI tests */

static void test_files(void) {
#if defined(TEST_HAVE_PTHREADS)
    /* make a fresh sandbox root per run */
    const char *tmp = getenv("TMPDIR");
    snprintf(g_sandbox, sizeof g_sandbox, "%s/d2shim-XXXXXX",
             tmp && *tmp ? tmp : "/tmp/opencode");
    CHECK(mkdtemp(g_sandbox) != NULL);
    d2r_file_set_root(g_sandbox);
    /* pre-existing lower-case directory tree for case folding checks */
    char p[512];
    snprintf(p, sizeof p, "%s/data", g_sandbox);
    CHECK(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/data/global", g_sandbox);
    CHECK(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/save", g_sandbox);
    CHECK(mkdir(p, 0700) == 0); /* like the installer-created save dir */

    /* create/read/write/seek/size with backslash guest paths */
    const char *msg = "sano diablo II file shim\n";
    uint32_t h = d2r_CreateFileA("save\\game1.sv", D2R_GENERIC_WRITE, 0,
                                 D2R_CREATE_ALWAYS, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_GetFileType(h) == 1); /* FILE_TYPE_DISK */
    uint32_t written = 0;
    CHECK(d2r_WriteFile(h, msg, (uint32_t)strlen(msg), &written) != 0);
    CHECK(written == strlen(msg));
    CHECK(d2r_FlushFileBuffers(h) != 0);
    CHECK(d2r_CloseHandle(h) != 0);

    /* the file landed inside the sandbox */
    snprintf(p, sizeof p, "%s/save/game1.sv", g_sandbox);
    struct stat st;
    CHECK(stat(p, &st) == 0 && (size_t)st.st_size == strlen(msg));

    /* reopen with forward slashes + mixed case, seek/read round-trip */
    h = d2r_CreateFileA("SAVE/Game1.SV", D2R_GENERIC_READ | D2R_GENERIC_WRITE,
                        0, D2R_OPEN_EXISTING, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_GetFileSize(h, NULL) == written);
    CHECK(d2r_SetFilePointer(h, 5, NULL, D2R_FILE_BEGIN) == 5);
    char back[64];
    uint32_t got = 0;
    memset(back, 0, sizeof back);
    CHECK(d2r_ReadFile(h, back, 4, &got) != 0 && got == 4);
    CHECK(memcmp(back, "diab", 4) == 0);
    /* relative seek + END seek */
    CHECK(d2r_SetFilePointer(h, -1, NULL, D2R_FILE_CURRENT) == 8);
    CHECK(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_END) == written);
    /* EOF: success with 0 bytes, like Win32 */
    CHECK(d2r_ReadFile(h, back, 4, &got) != 0 && got == 0);
    CHECK(d2r_CloseHandle(h) != 0);
    CHECK(d2r_CloseHandle(h) == 0); /* double close rejected */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    /* case-insensitive resolution hits the pre-existing lower-case tree */
    h = d2r_CreateFileA("DATA\\GLOBAL\\SETTINGS.TXT",
                        D2R_GENERIC_WRITE, 0, D2R_CREATE_ALWAYS, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_WriteFile(h, "x", 1, &got) != 0);
    CHECK(d2r_CloseHandle(h) != 0);
    snprintf(p, sizeof p, "%s/data/global/SETTINGS.TXT", g_sandbox);
    CHECK(stat(p, &st) == 0); /* created under the folded directories */
    /* ...and is found again through any casing */
    h = d2r_CreateFileA("data\\Global\\settings.txt", D2R_GENERIC_READ, 0,
                        D2R_OPEN_EXISTING, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_GetFileSize(h, NULL) == 1);
    CHECK(d2r_CloseHandle(h) != 0);

    /* CREATE_NEW refuses to clobber (ERROR_FILE_EXISTS) */
    CHECK(d2r_CreateFileA("data\\global\\settings.txt", D2R_GENERIC_WRITE, 0,
                          D2R_CREATE_NEW, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_EXISTS);

    /* OPEN_EXISTING on a missing file → FILE_NOT_FOUND */
    CHECK(d2r_CreateFileA("nope\\missing.bin", D2R_GENERIC_READ, 0,
                          D2R_OPEN_EXISTING, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);

    /* missing intermediate directory → PATH_NOT_FOUND (Win32 does not
     * create intermediate dirs in CreateFile either) */
    CHECK(d2r_CreateFileA("nodir\\new.bin", D2R_GENERIC_WRITE, 0,
                          D2R_CREATE_ALWAYS, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);

    /* OPEN_ALWAYS creates when missing, positioned at 0 */
    h = d2r_CreateFileA("save\\auto.cfg", D2R_GENERIC_READ | D2R_GENERIC_WRITE,
                        0, D2R_OPEN_ALWAYS, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 0);
    CHECK(d2r_CloseHandle(h) != 0);
    /* OPEN_ALWAYS + read-only on a missing file fails like Win32 */
    CHECK(d2r_CreateFileA("save\\never.cfg", D2R_GENERIC_READ, 0,
                          D2R_OPEN_ALWAYS, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);

    /* TRUNCATE_EXISTING requires the file to exist */
    CHECK(d2r_CreateFileA("save\\ghost.tmp", D2R_GENERIC_WRITE, 0,
                          D2R_TRUNCATE_EXISTING, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);

    /* ".." is rejected (sandbox escape attempt) */
    CHECK(d2r_CreateFileA("save\\..\\..\\etc\\passwd", D2R_GENERIC_READ, 0,
                          D2R_OPEN_EXISTING, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* UTF-16 name path reaches the same file */
    uint16_t wpath[64];
    const char *rel = "save\\game1.sv";
    size_t n = strlen(rel);
    for (size_t i = 0; i <= n; i++) wpath[i] = (uint16_t)(unsigned char)rel[i];
    h = d2r_CreateFileW(wpath, D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_GetFileSize(h, NULL) == written);
    CHECK(d2r_CloseHandle(h) != 0);

    /* no access bits → INVALID_PARAMETER */
    CHECK(d2r_CreateFileA("save\\game1.sv", 0, 0, D2R_OPEN_EXISTING, 0) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
#endif
}

/* ------------------------------------------------------------------ */
/* CRT-startup / process / NLS / profile surface                        */
/* ------------------------------------------------------------------ */

static void test_crt_shims(void) {
    d2r_memory *mem = g_mem;

    /* --- command line / module --- */
    d2r_shim_set_command_line(mem, "Game.exe -w -skip_bnet");
    uint32_t cl = d2r_GetCommandLineA(mem);
    CHECK(cl != 0);
    char clbuf[128];
    guest_read_str(mem, cl, clbuf, sizeof clbuf);
    CHECK(strcmp(clbuf, "Game.exe -w -skip_bnet") == 0);
    CHECK(d2r_GetCommandLineA(mem) == cl); /* cached in the same arena */

    /* default image path is fully qualified like Win32: Game.exe cuts it at
     * the last backslash to find D2.ini and the MPQs (bare "Game.exe" made
     * it open "Game.exeD2.ini" / "Game.exed2data.mpq") */
    {
        char defbuf[64];
        uint32_t n = d2r_GetModuleFileNameA(mem, 0, SCRATCH, sizeof defbuf);
        guest_read_str(mem, SCRATCH, defbuf, sizeof defbuf);
        CHECK(n == strlen("C:\\Game.exe"));
        CHECK(strcmp(defbuf, "C:\\Game.exe") == 0);
        CHECK(d2r_GetModuleHandleA(mem, "C:\\GAME.EXE") == D2R_MODULE_HANDLE);
    }
    d2r_shim_set_module_path("C:\\Diablo II\\D2.exe");
    CHECK(d2r_GetModuleHandleA(mem, "d2.EXE") == D2R_MODULE_HANDLE); /* basename */
    CHECK(d2r_GetModuleHandleA(mem, "Diablo II\\D2.exe") == 0);
    d2r_shim_set_module_path("/games/d2/Game.exe");
    CHECK(d2r_GetModuleHandleA(mem, NULL) == D2R_MODULE_HANDLE);
    CHECK(d2r_GetModuleHandleA(mem, "GAME.EXE") == D2R_MODULE_HANDLE);
    CHECK(d2r_GetModuleHandleA(mem, "storm.dll") == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    char modbuf[256];
    uint32_t copied = d2r_GetModuleFileNameA(mem, D2R_MODULE_HANDLE, SCRATCH,
                                             sizeof modbuf);
    CHECK(copied == strlen("/games/d2/Game.exe"));
    memset(modbuf, 0, sizeof modbuf);
    guest_read_str(mem, SCRATCH, modbuf, sizeof modbuf);
    CHECK(strcmp(modbuf, "/games/d2/Game.exe") == 0);
    /* Truncation returns nSize + ERROR_INSUFFICIENT_BUFFER, with the
     * current documented NUL-terminated policy (XP left it unterminated
     * and the last error at ERROR_SUCCESS). */
    d2r_SetLastError(0);
    CHECK(d2r_GetModuleFileNameA(mem, D2R_MODULE_HANDLE, SCRATCH, 4) == 4);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK(d2r_load8(mem, SCRATCH + 3, 0) == 0);
    CHECK(d2r_GetModuleFileNameA(mem, 0xDEAD, SCRATCH, 16) == 0);

    /* --- STARTUPINFO / OSVERSIONINFO / SYSTEM_INFO --- */
    d2r_GetStartupInfoA(mem, SCRATCH);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 68); /* cb */
    int all_zero = 1;
    for (uint32_t i = 4; i < 68; i++)
        if (d2r_load8(mem, SCRATCH + i, 0) != 0) all_zero = 0;
    CHECK(all_zero);

    d2r_store32(mem, SCRATCH, 148, 0);
    CHECK(d2r_GetVersionExA(mem, SCRATCH) == 1);
    CHECK(d2r_load32(mem, SCRATCH + 4, 0) == 5);     /* major */
    CHECK(d2r_load32(mem, SCRATCH + 8, 0) == 1);     /* minor */
    CHECK(d2r_load32(mem, SCRATCH + 12, 0) == 2600); /* build */
    CHECK(d2r_load32(mem, SCRATCH + 16, 0) == 2);    /* WIN32_NT */
    d2r_store32(mem, SCRATCH, 4, 0); /* too small */
    CHECK(d2r_GetVersionExA(mem, SCRATCH) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    d2r_GetSystemInfo(mem, SCRATCH);
    CHECK(d2r_load32(mem, SCRATCH + 0, 0) == 0);      /* ARCH_INTEL */
    CHECK(d2r_load32(mem, SCRATCH + 4, 0) == 4096);   /* page size */
    CHECK(d2r_load32(mem, SCRATCH + 20, 0) == 1);     /* processor count */
    CHECK(d2r_load32(mem, SCRATCH + 28, 0) == 65536); /* granularity */

    CHECK(d2r_GetCurrentProcess() == D2R_CURRENT_PROCESS);
    CHECK(d2r_GetCurrentThread() == D2R_CURRENT_THREAD);
    CHECK(d2r_SetHandleCount(32) == 32);
    CHECK(d2r_SetUnhandledExceptionFilter(0x00DEAD00u) == 0);
    CHECK(d2r_SetUnhandledExceptionFilter(0x00BEEF00u) == 0x00DEAD00u);

    /* FILETIME: a modern, sane timestamp */
    d2r_GetSystemTimeAsFileTime(mem, SCRATCH);
    uint64_t ft1 = 0;
    for (int i = 7; i >= 0; i--)
        ft1 = (ft1 << 8) | d2r_load8(mem, SCRATCH + (uint32_t)i, 0);
    CHECK(ft1 > 133000000000000000u); /* any time after ~2021 */

    /* --- environment --- */
    d2r_shim_setenv("D2TEST", "hello");
    char envbuf[64];
    CHECK(d2r_GetEnvironmentVariableA(mem, "d2test", SCRATCH,
                                      sizeof envbuf) == 5);
    memset(envbuf, 0, sizeof envbuf);
    guest_read_str(mem, SCRATCH, envbuf, sizeof envbuf);
    CHECK(strcmp(envbuf, "hello") == 0);
    /* too small: returns the required size INCLUDING the NUL, like Win32 */
    CHECK(d2r_GetEnvironmentVariableA(mem, "D2TEST", SCRATCH, 3) == 6);
    /* unset: 0, empty string written */
    CHECK(d2r_GetEnvironmentVariableA(mem, "NOPE", SCRATCH, 8) == 0);
    CHECK(d2r_load8(mem, SCRATCH, 0) == 0);
    /* delete via SetEnvironmentVariableA(NULL) */
    CHECK(d2r_SetEnvironmentVariableA(mem, "D2TEST", NULL) == 1);
    CHECK(d2r_GetEnvironmentVariableA(mem, "D2TEST", SCRATCH, 8) == 0);
    d2r_shim_setenv("PATH", "/games");
    d2r_shim_setenv("D2TEST2", "world");

    /* environment block: "NAME=VALUE\0" runs + double NUL, in the arena */
    uint32_t block = d2r_GetEnvironmentStringsA(mem);
    CHECK(block != 0);
    {
        char *snap = (char *)malloc(512);
        CHECK(snap != NULL);
        uint32_t p = block;
        int saw_path = 0, saw_d2test2 = 0, terminated = 0;
        for (;;) {
            guest_read_str(mem, p, snap, 512);
            if (snap[0] == '\0') {
                terminated = 1;
                break;
            }
            if (strcmp(snap, "PATH=/games") == 0) saw_path = 1;
            if (strcmp(snap, "D2TEST2=world") == 0) saw_d2test2 = 1;
            p += (uint32_t)strlen(snap) + 1;
        }
        CHECK(terminated);
        CHECK(saw_path);
        CHECK(saw_d2test2);
        free(snap);
    }
    CHECK(d2r_FreeEnvironmentStringsA(mem, block) == 1);
    CHECK(d2r_FreeEnvironmentStringsA(mem, block) == 0); /* double free */

    /* --- Interlocked* on a guest word --- */
    d2r_store32(mem, SCRATCH, 5, 0);
    CHECK(d2r_InterlockedIncrement(mem, SCRATCH) == 6);
    CHECK(d2r_InterlockedDecrement(mem, SCRATCH) == 5);
    CHECK(d2r_InterlockedExchangeAdd(mem, SCRATCH, 10) == 5);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 15);
    CHECK(d2r_InterlockedExchange(mem, SCRATCH, 99) == 15);
    CHECK(d2r_InterlockedCompareExchange(mem, SCRATCH, 42, 99) == 99);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 42);
    CHECK(d2r_InterlockedCompareExchange(mem, SCRATCH, 1, 99) == 42);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 42); /* comperand miss: unchanged */

    /* --- NLS --- */
    CHECK(d2r_GetACP() == 1252);
    CHECK(d2r_GetCPInfo(mem, 0, SCRATCH) == 1);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 1);      /* MaxCharSize */
    CHECK(d2r_load8(mem, SCRATCH + 4, 0) == 0x3F);/* default char '?' */
    CHECK(d2r_GetCPInfo(mem, 65001, SCRATCH) == 0); /* UTF-8 unsupported */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* MB2WC: "ab\x80" + NUL → 'a','b',€,NUL */
    {
        const uint8_t mbs[] = {'a', 'b', 0x80, 0}; /* NUL-terminated for cb=-1 */
        CHECK(d2r_MultiByteToWideChar(mem, 1252, 0, mbs, -1, SCRATCH, 64) ==
              4);
        CHECK(d2r_load16(mem, SCRATCH + 0, 0) == 'a');
        CHECK(d2r_load16(mem, SCRATCH + 2, 0) == 'b');
        CHECK(d2r_load16(mem, SCRATCH + 4, 0) == 0x20AC); /* euro sign */
        CHECK(d2r_load16(mem, SCRATCH + 6, 0) == 0);
        /* size query + insufficient buffer */
        CHECK(d2r_MultiByteToWideChar(mem, 0, 0, mbs, 3, SCRATCH, 0) == 3);
        CHECK(d2r_MultiByteToWideChar(mem, 0, 0, mbs, 3, SCRATCH, 2) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
        /* WC2MB: € → 0x80; U+263A unmappable → '?' + used_default */
        const uint16_t wcs[] = {'a', 0x20AC, 0x263A};
        int used = 0;
        CHECK(d2r_WideCharToMultiByte(mem, 1252, 0, wcs, 3, SCRATCH, 64,
                                      NULL, &used) == 3);
        CHECK(d2r_load8(mem, SCRATCH + 0, 0) == 'a');
        CHECK(d2r_load8(mem, SCRATCH + 1, 0) == 0x80);
        CHECK(d2r_load8(mem, SCRATCH + 2, 0) == '?');
        CHECK(used == 1);
        /* round trip of full Latin-1 */
        int ok = 1;
        for (int b = 0xA0; b <= 0xFF && ok; b++) {
            uint16_t w = (uint16_t)b;
            uint8_t bb = (uint8_t)b;
            CHECK(d2r_WideCharToMultiByte(mem, 28591, 0, &w, 1, SCRATCH, 8,
                                          NULL, NULL) == 1);
            if (d2r_load8(mem, SCRATCH, 0) != bb) ok = 0;
            CHECK(d2r_MultiByteToWideChar(mem, 28591, 0, &bb, 1, SCRATCH,
                                          8) == 1);
            if (d2r_load16(mem, SCRATCH, 0) != w) ok = 0;
        }
        CHECK(ok);
    }

    /* LCMapString: ASCII case folding; sort keys unsupported */
    {
        CHECK(d2r_LCMapStringA(mem, 0, D2R_LCMAP_UPPERCASE, "DiAbLo2", -1,
                               SCRATCH, 32) == 8);
        char up[32];
        guest_read_str(mem, SCRATCH, up, sizeof up);
        CHECK(strcmp(up, "DIABLO2") == 0);
        CHECK(d2r_LCMapStringA(mem, 0x400, D2R_LCMAP_LOWERCASE, "DiAbLo2", 7,
                               SCRATCH, 32) == 7);
        char lo[32];
        guest_read_str(mem, SCRATCH, lo, sizeof lo);
        CHECK(strncmp(lo, "diablo2", 7) == 0);
        CHECK(d2r_LCMapStringA(mem, 0, D2R_LCMAP_SORTKEY, "x", -1, SCRATCH,
                               32) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    }

    /* GetStringTypeA: CT_CTYPE1 words */
    {
        const char *s = "Az9 "; /* + NUL when len -1 */
        CHECK(d2r_GetStringTypeA(mem, 0, s, -1, SCRATCH) == 1);
        uint16_t t0 = d2r_load16(mem, SCRATCH + 0, 0);
        uint16_t t1 = d2r_load16(mem, SCRATCH + 2, 0);
        uint16_t t2 = d2r_load16(mem, SCRATCH + 4, 0);
        uint16_t t3 = d2r_load16(mem, SCRATCH + 6, 0);
        CHECK((t0 & 0x0181) == 0x0181); /* UPPER | ALPHA | XDIGIT */
        CHECK((t1 & 0x0102) == 0x0102); /* LOWER | ALPHA */
        CHECK((t2 & 0x0084) == 0x0084); /* DIGIT | XDIGIT */
        CHECK((t3 & 0x0048) == 0x0048); /* SPACE | BLANK */
        CHECK(d2r_load16(mem, SCRATCH + 8, 0) == 0); /* the NUL types 0 */
    }

    /* --- IsBad*Ptr (arena is 16 MiB: [0, 0x01000000)) --- */
    CHECK(d2r_IsBadReadPtr(mem, 0, 4) == 0);
    CHECK(d2r_IsBadReadPtr(mem, 0x00FFFFFCu, 4) == 0); /* last word */
    CHECK(d2r_IsBadReadPtr(mem, 0x01000000u, 1) == 1); /* one past end */
    CHECK(d2r_IsBadReadPtr(mem, 0x00FFFFFEu, 4) == 1); /* range overrun */
    CHECK(d2r_IsBadWritePtr(mem, SCRATCH, 16) == 0);
    CHECK(d2r_IsBadCodePtr(mem, 0x00401000u) == 0);
    CHECK(d2r_IsBadCodePtr(mem, 0x7FFFFFFFu) == 1);
    {
        const char ok_str[] = "ok";
        d2r_mem_write_proto_seed(mem, SCRATCH, ok_str, 3, 0);
    }
    CHECK(d2r_IsBadStringPtrA(mem, SCRATCH, 16) == 0);
    d2r_store32(mem, SCRATCH + 32, 0x2E2E2E2Eu, 0); /* "....", no NUL */
    CHECK(d2r_IsBadStringPtrA(mem, SCRATCH + 32, 4) == 1);

    /* --- console / diagnostics / time of day --- */
    CHECK(d2r_IsDebuggerPresent() == 0);
    CHECK(d2r_GetConsoleOutputCP() == 437);
    CHECK(d2r_GetStdHandle(-11) == D2R_STD_OUTPUT_HANDLE);
    CHECK(d2r_GetStdHandle(-42) == 0);
    CHECK(d2r_SetStdHandle(-11, 1) == 1);
    CHECK(d2r_SetConsoleCtrlHandler(NULL, 1) == 1);
    CHECK(d2r_FlushInstructionCache(0, NULL, 0) == 1);
    CHECK(d2r_SetErrorMode(0) == 0);
    CHECK(d2r_UnhandledExceptionFilter(0x1234) == 0); /* continue search */
    CHECK(d2r_GetConsoleMode(mem, 0, SCRATCH) == 0);
    CHECK(d2r_load32(mem, SCRATCH, 0) == 0);

    d2r_GetLocalTime(mem, SCRATCH);
    uint16_t year = d2r_load16(mem, SCRATCH + 0, 0);
    uint16_t month = d2r_load16(mem, SCRATCH + 2, 0);
    CHECK(year >= 2026 && year <= 2100);
    CHECK(month >= 1 && month <= 12);
    d2r_GetSystemTime(mem, SCRATCH);
    year = d2r_load16(mem, SCRATCH + 0, 0);
    CHECK(year >= 2026); /* UTC is also modern */

    CHECK(d2r_CompareStringA(0, 0, "abc", -1, "abd", -1) == 1); /* less */
    CHECK(d2r_CompareStringA(0, 0, "abd", -1, "abc", -1) == 3);
    CHECK(d2r_CompareStringA(0, 0, "abc", -1, "abc", -1) == 2);
    CHECK(d2r_CompareStringA(0x400, D2R_NORM_IGNORECASE, "ABC", -1,
                             "abc", -1) == 2);
    CHECK(d2r_CompareStringA(0, 0, "ab", -1, "abc", -1) == 1); /* length */

    CHECK(d2r_GetOEMCP() == 437);
    CHECK(d2r_IsValidCodePage(1252) == 1);
    CHECK(d2r_IsValidCodePage(70000) == 0);

    /* --- system-ish queries --- */
    CHECK(d2r_GetDriveTypeA("C:\\") == D2R_DRIVE_FIXED);
    CHECK(d2r_GetDiskFreeSpaceA(mem, "C:\\", SCRATCH, SCRATCH + 4,
                                SCRATCH + 8, SCRATCH + 12) == 1);
    CHECK(d2r_load32(mem, SCRATCH + 4, 0) == 512);  /* bytes per sector */
    CHECK(d2r_load32(mem, SCRATCH + 8, 0) > 0);     /* free clusters */
    d2r_store32(mem, SCRATCH + 64, 64, 0); /* lpnSize in/out */
    CHECK(d2r_GetComputerNameA(mem, SCRATCH, SCRATCH + 64) == 1);
    char namebuf[32];
    guest_read_str(mem, SCRATCH, namebuf, sizeof namebuf);
    CHECK(strcmp(namebuf, "D2RECOMP") == 0);
    CHECK(d2r_GetWindowsDirectoryA(mem, SCRATCH, 64) == 10); /* C:\Windows */
    CHECK(d2r_GetTempPathA(mem, SCRATCH, 64) == 8);         /* C:\Temp\ */

    /* --- GetPrivateProfile* over the sandbox (root comes from
     * test_files; only meaningful in the POSIX build) --- */
#if defined(TEST_HAVE_PTHREADS)
    CHECK(g_sandbox[0] != 0); /* test_files set the root */
    CHECK(d2r_WritePrivateProfileStringA(mem, "Diablo II", "MpqPath",
                                         "\"C:\\Games\\D2\"",
                                         "settings.ini") == 1);
    /* write again + a second key: replace-in-place must not duplicate */
    CHECK(d2r_WritePrivateProfileStringA(mem, "Diablo II", "MpqPath",
                                         "/games/d2", "settings.ini") == 1);
    CHECK(d2r_WritePrivateProfileStringA(mem, "Diablo II", "Windowed", "1",
                                         "settings.ini") == 1);
    CHECK(d2r_WritePrivateProfileStringA(mem, "Audio", "Volume", "75",
                                         "settings.ini") == 1);
    char ini_val[256];
    CHECK(d2r_GetPrivateProfileStringA(mem, "diablo ii", "MPQPATH", "x",
                                       SCRATCH, sizeof ini_val,
                                       "SETTINGS.INI") == strlen("/games/d2"));
    memset(ini_val, 0, sizeof ini_val);
    guest_read_str(mem, SCRATCH, ini_val, sizeof ini_val);
    CHECK(strcmp(ini_val, "/games/d2") == 0);
    /* missing key → default copied, default length returned */
    CHECK(d2r_GetPrivateProfileStringA(mem, "Diablo II", "Missing", "dflt",
                                       SCRATCH, sizeof ini_val,
                                       "settings.ini") == 4);
    guest_read_str(mem, SCRATCH, ini_val, sizeof ini_val);
    CHECK(strcmp(ini_val, "dflt") == 0);
    /* too-small buffer truncates and NUL-terminates */
    CHECK(d2r_GetPrivateProfileStringA(mem, "Diablo II", "MpqPath", "x",
                                       SCRATCH, 4, "settings.ini") == 3);
    CHECK(d2r_load8(mem, SCRATCH + 3, 0) == 0);
    /* ints */
    CHECK(d2r_GetPrivateProfileIntA(mem, "Audio", "Volume", 0,
                                    "settings.ini") == 75);
    CHECK(d2r_GetPrivateProfileIntA(mem, "Audio", "Missing", 42,
                                    "settings.ini") == 42);
    /* key deletion */
    CHECK(d2r_WritePrivateProfileStringA(mem, "Audio", "Volume", NULL,
                                         "settings.ini") == 1);
    CHECK(d2r_GetPrivateProfileIntA(mem, "Audio", "Volume", 9,
                                    "settings.ini") == 9);
    /* file management: delete/move/attributes/dirs (sandboxed) */
    {
        CHECK(d2r_CreateDirectoryA("mgr") == 1); /* parent must exist */
        CHECK(d2r_CreateFileA("mgr\\a.txt", D2R_GENERIC_WRITE, 0,
                              D2R_CREATE_ALWAYS, 0) != D2R_INVALID_HANDLE);
        CHECK(d2r_CreateDirectoryA("mgr\\sub") == 1);
        CHECK(d2r_CreateDirectoryA("mgr\\sub") == 0); /* exists */
        CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);
        CHECK(d2r_CreateDirectoryA("MGR\\A.TXT") == 0); /* file exists */
        CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);
        CHECK(d2r_GetFileAttributesA("mgr") == D2R_FILE_ATTRIBUTE_DIRECTORY);
        CHECK(d2r_GetFileAttributesA("MGR\\A.TXT") ==
              D2R_FILE_ATTRIBUTE_NORMAL);
        CHECK(d2r_MoveFileA("mgr\\a.txt", "mgr\\sub\\b.txt") == 1);
        CHECK(d2r_GetFileAttributesA("mgr\\a.txt") == 0xFFFFFFFFu);
        /* MoveFileA never clobbers: target exists → ALREADY_EXISTS, the
         * source survives (POSIX rename would have replaced the target) */
        CHECK(d2r_CreateFileA("mgr\\c.txt", D2R_GENERIC_WRITE, 0,
                              D2R_CREATE_ALWAYS, 0) != D2R_INVALID_HANDLE);
        CHECK(d2r_MoveFileA("mgr\\c.txt", "mgr\\sub\\b.txt") == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);
        CHECK(d2r_GetFileAttributesA("mgr\\c.txt") ==
              D2R_FILE_ATTRIBUTE_NORMAL);
        CHECK(d2r_DeleteFileA("mgr\\c.txt") == 1);
        /* Game.exe's mkdir-p walk (0x4023F9): each prefix, drive first;
         * an existing prefix must report 183 and still be a directory */
        CHECK(d2r_CreateDirectoryA("C:") == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);
        CHECK(d2r_GetFileAttributesA("C:") == D2R_FILE_ATTRIBUTE_DIRECTORY);
        CHECK(d2r_CreateDirectoryA("C:\\mgr") == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);
        CHECK(d2r_CreateDirectoryA("C:\\mgr\\deep") == 1);
        CHECK(d2r_CreateDirectoryA("C:\\mgr\\x\\y") == 0); /* no mkdir -p */
        CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);
        CHECK(d2r_RemoveDirectoryA("C:\\mgr\\deep") == 1);
        CHECK(d2r_DeleteFileA("mgr\\sub\\b.txt") == 1);
        CHECK(d2r_DeleteFileA("mgr\\sub\\b.txt") == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
        CHECK(d2r_RemoveDirectoryA("mgr\\sub") == 1);
        CHECK(d2r_RemoveDirectoryA("mgr") == 1);
        /* temp file: created inside the sandbox, name returned */
        uint32_t id = d2r_GetTempFileNameA(mem, ".", "dt", 0, SCRATCH);
        CHECK(id != 0);
        char tmppath[512];
        guest_read_str(mem, SCRATCH, tmppath, sizeof tmppath);
        /* the returned name is a sandbox-native path; the file exists */
        CHECK(strncmp(tmppath, g_sandbox, strlen(g_sandbox)) == 0);
        struct stat st;
        CHECK(stat(tmppath, &st) == 0); /* the shim created it */
        unlink(tmppath);
    }

    /* the surviving file stays parseable and holds the remaining keys */
    {
        char path[512];
        snprintf(path, sizeof path, "%s/settings.ini", g_sandbox);
        FILE *f = fopen(path, "rb");
        CHECK(f != NULL);
        char body[1024];
        size_t got2 = fread(body, 1, sizeof body - 1, f);
        fclose(f);
        body[got2] = '\0';
        CHECK(strstr(body, "[Diablo II]") != NULL);
        CHECK(strstr(body, "Windowed=1") != NULL);
        CHECK(strstr(body, "Volume") == NULL);
        CHECK(strstr(body, "MpqPath=/games/d2") != NULL);
        CHECK(strstr(body, "[Audio]") != NULL);
    }
#endif /* TEST_HAVE_PTHREADS */
}

/* ------------------------------------------------------------------ */
/* Time                                                                 */
/* ------------------------------------------------------------------ */

static void test_time(void) {
    uint32_t t1 = d2r_GetTickCount();
    CHECK(d2r_GetTickCount() >= t1); /* monotonic */
    uint32_t tg = d2r_timeGetTime();
    CHECK(tg >= t1 && tg - t1 < 1000); /* same clock */

    d2r_Sleep(35);
    CHECK(d2r_GetTickCount() - t1 >= 35);

    int64_t qpc1 = 0, qpc2 = 0, freq = 0;
    CHECK(d2r_QueryPerformanceCounter(&qpc1) != 0);
    d2r_Sleep(2);
    CHECK(d2r_QueryPerformanceCounter(&qpc2) != 0);
    CHECK(d2r_QueryPerformanceFrequency(&freq) != 0);
    CHECK(qpc2 > qpc1);            /* strictly increasing */
    CHECK(freq == 1000000000);     /* ns ticks */
    CHECK(qpc2 - qpc1 >= 1000000); /* >= 1 ms elapsed */
    CHECK(d2r_QueryPerformanceCounter(NULL) == 0);
    CHECK(d2r_QueryPerformanceFrequency(NULL) == 0);
}

/* ------------------------------------------------------------------ */
/* Virtual memory: VirtualAlloc family + the heap/image bug regression  */
/* ------------------------------------------------------------------ */

static int g_traps;

static void counting_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    int *count = user;
    (*count)++;
}

static uint32_t mbi_field(d2r_memory *mem, uint32_t mbi, uint32_t off) {
    return d2r_load32(mem, mbi + off, 0);
}

static void test_vm(void) {
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) {
        fprintf(stderr, "note: arena unavailable, VM test skipped\n");
        return;
    }
    d2r_mem_set_trap(mem, counting_trap, &g_traps);
    uint32_t mbi = 0x00180000u; /* guest scratch for MEMORY_BASIC_INFORMATION */
    CHECK(d2r_mem_map(mem, 0x00180000u, 0x1000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    /* --- system-picked reserve+commit lands in the free arena band --- */
    uint32_t a = d2r_VirtualAlloc(mem, 0, 0x30000u,
                                  D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                  D2R_PAGE_READWRITE);
    CHECK(a != 0);
    CHECK(a % 0x10000u == 0);
    CHECK(a >= 0x10000000u && a + 0x30000u <= 0x7F000000u);
    d2r_store32(mem, a, 42, 0); /* committed pages are writable */
    CHECK(d2r_load32(mem, a, 0) == 42);

    CHECK(d2r_VirtualQuery(mem, a + 0x1234u, mbi, 28) == 28);
    /* KNOWN DEVIATION (WINSHIM_FIXES.md): Win32 answers the queried page
     * a+0x1000; the managed branch reports the committed piece start. */
    CHECK(mbi_field(mem, mbi, 0) == a);              /* BaseAddress       */
    CHECK(mbi_field(mem, mbi, 4) == a);              /* AllocationBase    */
    CHECK(mbi_field(mem, mbi, 8) == D2R_PAGE_READWRITE);
    CHECK(mbi_field(mem, mbi, 12) >= 0x1000u);       /* RegionSize        */
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_COMMIT); /* State            */
    CHECK(mbi_field(mem, mbi, 20) == D2R_PAGE_READWRITE);
    CHECK(mbi_field(mem, mbi, 24) == D2R_MEM_PRIVATE);

    /* --- VirtualProtect: read-only page traps on write, data survives -- */
    uint32_t oldp = 0x00180040u;
    CHECK(d2r_VirtualProtect(mem, a, 0x1000u, D2R_PAGE_READONLY, oldp) == 1);
    CHECK(d2r_load32(mem, oldp, 0) == D2R_PAGE_READWRITE);
    CHECK(d2r_load32(mem, a, 0) == 42);              /* still readable    */
    int before = g_traps;
    d2r_store32(mem, a, 43, 0);                      /* must trap         */
    CHECK(g_traps == before + 1);
    CHECK(d2r_VirtualProtect(mem, a, 0x1000u, D2R_PAGE_READWRITE, oldp) == 1);
    d2r_store32(mem, a, 43, 0);                      /* writable again    */
    CHECK(d2r_load32(mem, a, 0) == 43);

    /* --- decommit: page returns to reserved, traps on access --- */
    CHECK(d2r_VirtualFree(mem, a + 0x10000u, 0x1000u, D2R_MEM_DECOMMIT) == 1);
    before = g_traps;
    (void)d2r_load32(mem, a + 0x10000u, 0);
    CHECK(g_traps == before + 1);
    CHECK(d2r_VirtualQuery(mem, a + 0x10000u, mbi, 28) == 28);
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_RESERVE);
    CHECK(mbi_field(mem, mbi, 20) == D2R_PAGE_READWRITE); /* alloc prot  */
    CHECK(d2r_VirtualQuery(mem, a + 0x20000u, mbi, 28) == 28);
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_COMMIT);

    /* --- release: whole allocation back to free space --- */
    CHECK(d2r_VirtualFree(mem, a, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_mem_is_free(mem, a, 0x30000u));
    CHECK(d2r_VirtualQuery(mem, a, mbi, 28) == 28);
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_FREE);
    CHECK(mbi_field(mem, mbi, 20) == D2R_PAGE_NOACCESS);
    CHECK(mbi_field(mem, mbi, 4) == 0);              /* no allocation     */

    /* --- release with a size is rejected, like Win32 --- */
    uint32_t b = d2r_VirtualAlloc(mem, 0, 0x10000u, D2R_MEM_RESERVE,
                                  D2R_PAGE_READWRITE);
    CHECK(b != 0);
    CHECK(d2r_VirtualFree(mem, b, 0x1000u, D2R_MEM_RELEASE) == 0);
    CHECK(d2r_VirtualFree(mem, b, 0, D2R_MEM_RELEASE) == 1);

    /* --- explicit address + overlap rejection --- */
    uint32_t c = d2r_VirtualAlloc(mem, 0x50000000u, 0x20000u,
                                  D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                  D2R_PAGE_READWRITE);
    CHECK(c == 0x50000000u);
    CHECK(d2r_VirtualAlloc(mem, 0x50010000u, 0x20000u,
                           D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                           D2R_PAGE_READWRITE) == 0);
    CHECK(d2r_VirtualFree(mem, c, 0, D2R_MEM_RELEASE) == 1);

    /* --- commit at page granularity inside a reservation --- */
    uint32_t r = d2r_VirtualAlloc(mem, 0, 0x10000u, D2R_MEM_RESERVE,
                                  D2R_PAGE_READWRITE);
    CHECK(r != 0);
    uint32_t p = d2r_VirtualAlloc(mem, r + 0x4000u, 0x2000u, D2R_MEM_COMMIT,
                                  D2R_PAGE_READWRITE);
    CHECK(p == r + 0x4000u);
    d2r_store32(mem, p, 7, 0);
    CHECK(d2r_VirtualQuery(mem, r + 0x4000u, mbi, 28) == 28);
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_COMMIT);
    CHECK(d2r_VirtualQuery(mem, r, mbi, 28) == 28);
    CHECK(mbi_field(mem, mbi, 16) == D2R_MEM_RESERVE);
    int before2 = g_traps;
    (void)d2r_load32(mem, r + 0x1000u, 0); /* reserved: traps */
    CHECK(g_traps == before2 + 1);
    CHECK(d2r_VirtualFree(mem, p, 0x2000u, D2R_MEM_DECOMMIT) == 1);
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 1);

    /* NULL-address MEM_COMMIT alone reserves implicitly (Win32), lands on
     * a 64 KiB boundary, is zeroed and RW, and releases as one region;
     * an explicit unreserved address with MEM_COMMIT alone still fails. */
    {
        uint32_t c1 = d2r_VirtualAlloc(mem, 0, 0x10000u, D2R_MEM_COMMIT,
                                       D2R_PAGE_READWRITE);
        CHECK(c1 != 0 && (c1 & 0xFFFFu) == 0);
        CHECK(d2r_mem_is_mapped(mem, c1, 0x10000u));
        CHECK(d2r_load32(mem, c1 + 0xFFFCu, 0) == 0);
        d2r_store32(mem, c1 + 0xFFFCu, 0xA5A5A5A5u, 0);
        CHECK(d2r_VirtualQuery(mem, c1, mbi, 28) == 28);
        CHECK(d2r_load32(mem, mbi + 4, 0) == c1);           /* AllocationBase */
        CHECK(d2r_load32(mem, mbi + 16, 0) == D2R_MEM_COMMIT); /* State */
        CHECK(d2r_VirtualFree(mem, c1, 0, D2R_MEM_RELEASE) == 1);
        d2r_SetLastError(0);
        CHECK(d2r_VirtualAlloc(mem, c1, 0x1000u, D2R_MEM_COMMIT,
                               D2R_PAGE_READWRITE) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_ADDRESS);
    }

    /* --- parameter errors --- */
    CHECK(d2r_VirtualAlloc(mem, 0, 0, D2R_MEM_COMMIT,
                           D2R_PAGE_READWRITE) == 0);
    CHECK(d2r_VirtualAlloc(mem, 0, 0x1000u, 0, D2R_PAGE_READWRITE) == 0);
    CHECK(d2r_VirtualAlloc(mem, 0, 0x1000u, D2R_MEM_COMMIT,
                           0xBADu) == 0);
    CHECK(d2r_VirtualQuery(mem, a, mbi, 4) == 0); /* buffer too small */
    CHECK(d2r_VirtualProtect(mem, a, 0x1000u, D2R_PAGE_READWRITE,
                             0) == 0); /* nothing allocated at a anymore */

    d2r_mem_destroy(mem);
}

static void check_vm_span(d2r_memory *mem, uint32_t mbi, uint32_t address,
                          uint32_t base, uint32_t allocation, uint32_t size,
                          uint32_t state, uint32_t protect) {
    CHECK(d2r_VirtualQuery(mem, address, mbi, D2R_MBI_SIZE) == D2R_MBI_SIZE);
    CHECK(mbi_field(mem, mbi, 0) == base);
    CHECK(mbi_field(mem, mbi, 4) == allocation);
    CHECK(mbi_field(mem, mbi, 8) == D2R_PAGE_READWRITE);
    CHECK(mbi_field(mem, mbi, 12) == size);
    CHECK(mbi_field(mem, mbi, 16) == state);
    CHECK(mbi_field(mem, mbi, 20) == protect);
    CHECK(mbi_field(mem, mbi, 24) == D2R_MEM_PRIVATE);
}

/* Ordinary allocations exercise table growth through decommit splits,
 * coalescing both neighbors on recommit, and protection splits. Adjacent
 * allocations must retain independent query and release boundaries. */
static void test_vm_registry(void) {
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) {
        fprintf(stderr, "note: arena unavailable, VM registry test skipped\n");
        return;
    }
    const uint32_t mbi = 0x00180000u, oldp = mbi + 0x40u;
    CHECK(d2r_mem_map(mem, mbi, 0x1000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    uint32_t a = d2r_VirtualAlloc(mem, 0, 0x10000u,
                                 D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                 D2R_PAGE_READWRITE);
    uint32_t b = d2r_VirtualAlloc(mem, 0, 0x10000u,
                                 D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                 D2R_PAGE_READWRITE);
    CHECK(a != 0 && b != 0 && b + 0x10000u == a);
    if (!a || !b) {
        if (a) CHECK(d2r_VirtualFree(mem, a, 0, D2R_MEM_RELEASE) == 1);
        if (b) CHECK(d2r_VirtualFree(mem, b, 0, D2R_MEM_RELEASE) == 1);
        d2r_mem_destroy(mem);
        return;
    }
    d2r_store32(mem, a, 42u, 0);
    d2r_store32(mem, b, 84u, 0);
    check_vm_span(mem, mbi, a, a, a, 0x10000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    check_vm_span(mem, mbi, b, b, b, 0x10000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    CHECK(d2r_VirtualProtect(mem, b + 0xF000u, 0x2000u,
                             D2R_PAGE_READONLY, oldp) == 0);
    CHECK(d2r_VirtualFree(mem, b + 0xF000u, 0x2000u, D2R_MEM_DECOMMIT) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(d2r_load32(mem, a, 0) == 42u);
    CHECK(d2r_load32(mem, b, 0) == 84u);
    CHECK(d2r_VirtualProtect(mem, a + 0x1000u, 0x1000u,
                             D2R_PAGE_READONLY, oldp) == 1);
    CHECK(d2r_VirtualProtect(mem, a + 0x1000u, 0x1000u,
                             D2R_PAGE_READWRITE, oldp) == 1);
    check_vm_span(mem, mbi, a, a, a, 0x10000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    CHECK(d2r_VirtualFree(mem, a, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_mem_is_free(mem, a, 0x10000u));
    CHECK(d2r_load32(mem, b, 0) == 84u);
    check_vm_span(mem, mbi, b, b, b, 0x10000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    CHECK(d2r_VirtualAlloc(mem, a, 0x10000u,
                          D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == a);
    CHECK(d2r_load32(mem, a, 0) == 0); /* released pages remap zeroed */
    CHECK(d2r_VirtualFree(mem, a, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_VirtualFree(mem, b, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_mem_is_free(mem, b, 0x20000u));

    /* Release the lower neighbor first as well: neither removal order
     * may absorb or unmap the other allocation. Check interior queries. */
    a = d2r_VirtualAlloc(mem, 0, 0x10000u,
                         D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                         D2R_PAGE_READWRITE);
    b = d2r_VirtualAlloc(mem, 0, 0x10000u,
                         D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                         D2R_PAGE_READWRITE);
    CHECK(a != 0 && b != 0 && b + 0x10000u == a);
    if (a && b) {
        d2r_store32(mem, a + 0xF000u, 123u, 0);
        check_vm_span(mem, mbi, a + 0xF123u, a, a, 0x10000u,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
        check_vm_span(mem, mbi, b + 0x1234u, b, b, 0x10000u,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
        CHECK(d2r_VirtualFree(mem, b, 0, D2R_MEM_RELEASE) == 1);
        CHECK(d2r_mem_is_free(mem, b, 0x10000u));
        CHECK(d2r_load32(mem, a + 0xF000u, 0) == 123u);
        check_vm_span(mem, mbi, a, a, a, 0x10000u,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    }
    if (a) CHECK(d2r_VirtualFree(mem, a, 0, D2R_MEM_RELEASE) == 1);
    if (b && d2r_mem_is_mapped(mem, b, 0x10000u))
        CHECK(d2r_VirtualFree(mem, b, 0, D2R_MEM_RELEASE) == 1);

    /* A 64 KiB rounding overflow must not create a zero-sized region. */
    CHECK(d2r_VirtualAlloc(mem, 0, UINT32_MAX,
                          D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);

    enum { SPLITS = 384 };
    const uint32_t span = 0x00400000u;
    uint32_t r = d2r_VirtualAlloc(mem, 0, span,
                                 D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                 D2R_PAGE_READWRITE);
    CHECK(r != 0);
    if (!r) {
        d2r_mem_destroy(mem);
        return;
    }
    for (uint32_t cycle = 0; cycle < 2; cycle++) {
        /* Every clear bisects a committed piece. This grows the piece
         * table past 64, 128, and 256 entries before any protect split. */
        for (uint32_t i = 0; i < SPLITS; i++) {
            uint32_t keep = r + i * 0x2000u;
            uint32_t hole = keep + 0x1000u;
            d2r_store32(mem, keep, 0xC0000000u + cycle * SPLITS + i, 0);
            d2r_store32(mem, hole, 0xBADu, 0);
            CHECK(d2r_VirtualFree(mem, hole, 0x1000u, D2R_MEM_DECOMMIT) == 1);
        }
        CHECK(d2r_VirtualProtect(mem, r, span, D2R_PAGE_READONLY, oldp) == 0);
        for (uint32_t i = 0; i < SPLITS; i++) {
            uint32_t keep = r + i * 0x2000u;
            uint32_t hole = keep + 0x1000u;
            check_vm_span(mem, mbi, keep, keep, r, 0x1000u,
                          D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
            check_vm_span(mem, mbi, hole, hole, r, 0x1000u,
                          D2R_MEM_RESERVE, D2R_PAGE_READWRITE);
            CHECK(d2r_mem_is_free(mem, hole, 0x1000u));
            CHECK(d2r_VirtualFree(mem, hole, 0x1000u, D2R_MEM_DECOMMIT) == 1);
            CHECK(d2r_load32(mem, keep, 0) == 0xC0000000u + cycle * SPLITS + i);
        }
        for (uint32_t i = 0; i < SPLITS; i++) {
            uint32_t hole = r + i * 0x2000u + 0x1000u;
            CHECK(d2r_VirtualAlloc(mem, hole, 0x1000u, D2R_MEM_COMMIT,
                                  D2R_PAGE_READWRITE) == hole);
            CHECK(d2r_load32(mem, hole, 0) == 0);
        }
        check_vm_span(mem, mbi, r, r, r, span,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
        for (uint32_t i = 0; i < SPLITS; i++) {
            uint32_t page = r + i * 0x2000u + 0x1000u;
            CHECK(d2r_VirtualProtect(mem, page, 0x1000u,
                                     D2R_PAGE_READONLY, oldp) == 1);
            CHECK(d2r_load32(mem, oldp, 0) == D2R_PAGE_READWRITE);
            check_vm_span(mem, mbi, page, page, r, 0x1000u,
                          D2R_MEM_COMMIT, D2R_PAGE_READONLY);
        }
        CHECK(d2r_VirtualAlloc(mem, r, span, D2R_MEM_COMMIT,
                              D2R_PAGE_READWRITE) == r);
        check_vm_span(mem, mbi, r, r, r, span,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
        for (uint32_t i = 0; i < SPLITS; i++)
            CHECK(d2r_load32(mem, r + i * 0x2000u, 0) ==
                  0xC0000000u + cycle * SPLITS + i);
    }
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_DECOMMIT) == 1);
    CHECK(d2r_mem_is_free(mem, r, span));
    check_vm_span(mem, mbi, r, r, r, span,
                  D2R_MEM_RESERVE, D2R_PAGE_READWRITE);
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_mem_is_free(mem, r, span));
    d2r_mem_destroy(mem);
}

/* Task 1 regression: the process heap used to default to 0x00800000,
 * INSIDE the loaded Game.exe image (0x400000-0x9A6000). With a synthetic
 * image at the preferred base, the heap must sit at 0x00C00000, a 64 MiB
 * allocation must grow cleanly through the extra-heap band, and the
 * image bytes must be untouched afterwards. */
static void test_heap_no_image_overlap(void) {
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) {
        fprintf(stderr, "note: arena unavailable, overlap test skipped\n");
        return;
    }
    d2r_mem_set_trap(mem, counting_trap, &g_traps);

    /* synthetic Game.exe: 0x5A6000 bytes at the preferred base, big .data */
    const uint32_t IMG = 0x00400000u, IMG_SZ = 0x5A6000u;
    CHECK(d2r_mem_map(mem, IMG, IMG_SZ, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    uint8_t *img = d2r_mem_host_ptr(mem, IMG, IMG_SZ);
    CHECK(img != NULL);
    for (uint32_t i = 0; i < IMG_SZ; i++) img[i] = (uint8_t)(i * 7u + 3u);

    uint32_t ph = d2r_GetProcessHeap(mem);
    CHECK(ph == 0x00C00000u);               /* moved OUT of the image   */
    CHECK(ph >= IMG + IMG_SZ);              /* no overlap, by address   */
    CHECK(d2r_mem_is_mapped(mem, ph, 0x1000u)); /* committed before use */
    CHECK(d2r_HeapCreate(mem, 0, UINT32_MAX) == 0);
    CHECK(d2r_HeapAlloc(mem, ph, 0, UINT32_MAX) == 0);
    CHECK(d2r_HeapAlloc(mem, ph, 0, 0x10000000u) == 0);
    CHECK(d2r_load32(mem, ph + 4u, 0) == 0x00400000u);
    CHECK(d2r_mem_is_free(mem, 0x01000000u, 0x10000u));

    /* 64 MiB allocation: the 4 MiB process heap grows through the
     * extra-heap band (LOADER.md §2) instead of failing */
    const uint32_t BIG = 64u * 1024u * 1024u;
    uint32_t big = d2r_HeapAlloc(mem, ph, 0, BIG);
    CHECK(big != 0);
    CHECK(d2r_HeapSize(mem, ph, 0, big) >= BIG);
    CHECK(big >= IMG + IMG_SZ);             /* never inside the image   */
    for (uint32_t off = 0; off < BIG; off += 0x10000u)
        d2r_store32(mem, big + off, 0xBEEF0000u + off, 0);
    for (uint32_t off = 0; off < BIG; off += 0x10000u)
        CHECK(d2r_load32(mem, big + off, 0) == 0xBEEF0000u + off);
    CHECK(d2r_HeapFree(mem, ph, 0, big) != 0);

    /* image bytes bit-identical after all that heap traffic */
    int image_ok = 1;
    for (uint32_t i = 0; i < IMG_SZ; i++)
        if (d2r_load8(mem, IMG + i, 0) != (uint8_t)(i * 7u + 3u)) {
            image_ok = 0;
            break;
        }
    CHECK(image_ok);

    /* base-0 HeapCreate carves the extra band, destroy releases it */
    uint32_t h1 = d2r_HeapCreate(mem, 0, 0x00100000u);
    CHECK(h1 >= 0x01000000u && h1 < 0x10000000u);
    uint32_t blk = d2r_HeapAlloc(mem, h1, D2R_HEAP_ZERO_MEMORY, 12345);
    CHECK(blk != 0);
    CHECK(d2r_HeapFree(mem, h1, 0, blk) != 0);
    CHECK(d2r_HeapDestroy(mem, h1) == 1);
    CHECK(d2r_mem_is_free(mem, h1, 0x00100000u)); /* unmapped again */

    /* stale handles after destroy must fail cleanly, never trap: the
     * span is unmapped arena space now */
    CHECK(d2r_HeapDestroy(mem, h1) == 0); /* repeat destroy */
    CHECK(d2r_HeapDestroy(mem, h1) == 0); /* and again */
    CHECK(d2r_HeapAlloc(mem, h1, 0, 16) == 0);
    CHECK(d2r_HeapFree(mem, h1, 0, blk) == 0);
    CHECK(d2r_HeapSize(mem, h1, 0, blk) == 0xFFFFFFFFu);
    CHECK(d2r_HeapReAlloc(mem, h1, 0, blk, 32) == 0);

    /* an explicit heap base colliding with a tracked region is refused */
    uint32_t va = d2r_VirtualAlloc(mem, 0, 0x00100000u, D2R_MEM_RESERVE,
                                   D2R_PAGE_READWRITE);
    CHECK(va != 0);
    CHECK(d2r_HeapCreate(mem, va, 0x10000u) == 0);
    CHECK(d2r_HeapCreate(mem, va + 0x80000u, 0x10000u) == 0);
    CHECK(d2r_VirtualFree(mem, va, 0, D2R_MEM_RELEASE) == 1);

    /* second base-0 heap does not collide with the first one */
    uint32_t h2 = d2r_HeapCreate(mem, 0, 0x00100000u);
    uint32_t h3 = d2r_HeapCreate(mem, 0, 0x00100000u);
    CHECK(h2 != 0 && h3 != 0 && h3 - h2 >= 0x00100000u);
    CHECK(d2r_HeapDestroy(mem, h2) == 1);
    CHECK(d2r_HeapDestroy(mem, h3) == 1);
    CHECK(d2r_HeapDestroy(mem, ph) == 1);

    d2r_mem_destroy(mem);
}

/* ------------------------------------------------------------------ */
/* Threads: guest-entry hook (native fake) + CreateThread family        */
/*                                                                      */
/* The production hook is the dispatcher's (runtime/src/dispatch.c): it */
/* runs lifted guest code at `start_address` on the calling thread with */
/* the current thread's TEB/stack. The test fake records what it saw    */
/* and answers a deterministic exit code; one mode exercises the        */
/* ExitThread-inside-guest path, another writes to guest memory like    */
/* real workers would.                                                  */
/* ------------------------------------------------------------------ */

#define HOOK_START_EXIT  0x00412340u /* param 0xDEAD0000 → ExitThread   */
#define HOOK_START_WRITE 0x00422000u /* writer: guest scratch [param]   */

static _Atomic uint32_t g_hook_start, g_hook_param, g_hook_tid;
static _Atomic uint32_t g_hook_teb_self, g_hook_stack_base;
static _Atomic uint32_t g_hook_stack_limit, g_hook_seh_head;
static _Atomic int      g_hook_runs;
static d2r_memory      *g_hook_mem;

uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter) {
    d2r_teb *teb = d2r_teb_current();
    atomic_store(&g_hook_start, start_address);
    atomic_store(&g_hook_param, parameter);
    atomic_store(&g_hook_teb_self, teb->self);
    atomic_store(&g_hook_stack_base, teb->stack_base);
    atomic_store(&g_hook_stack_limit, teb->stack_limit);
    atomic_store(&g_hook_seh_head, teb->exception_list);
    atomic_store(&g_hook_tid, d2r_GetCurrentThreadId());
    atomic_fetch_add(&g_hook_runs, 1);

    if (start_address == HOOK_START_EXIT && parameter == 0xDEAD0000u)
        d2r_ExitThread(0x12345678u); /* never returns */
    if (start_address == HOOK_START_WRITE && g_hook_mem)
        d2r_store32(g_hook_mem, 0x00121000u + parameter * 4u,
                    0xAA000000u + parameter, 0);
    return parameter * 3u;
}

static void test_threads(void) {
    d2r_memory *mem = d2r_mem_reserve(); /* real arena: TEBs + stacks */
    if (!mem) {
        fprintf(stderr, "note: arena unavailable, thread test skipped\n");
        return;
    }
    d2r_mem_set_trap(mem, counting_trap, &g_traps);
    /* guest scratch for out-params + writer targets */
    CHECK(d2r_mem_map(mem, 0x00100000u, 0x00030000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    g_hook_mem = mem;

    CHECK(d2r_CreateThread(mem, 0, UINT32_MAX, 0x00401000u, 0, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);

    uint32_t main_tid = d2r_GetCurrentThreadId();

    /* --- run to completion, exit code from the ThreadProc return --- */
    uint32_t tid_addr = 0x00100000u;
    uint32_t h = d2r_CreateThread(mem, 0, 128u * 1024u, 0x00401000u, 21, 0,
                                  tid_addr);
    CHECK(h != 0);
    CHECK((h & ~0xFFFFu) == D2R_THREAD_HANDLE_BASE);
    uint32_t tid = d2r_load32(mem, tid_addr, 0);
    CHECK(tid != 0);
    CHECK(tid != main_tid); /* distinct ids, like Win32 */

    CHECK(d2r_SetThreadPriority(h, -1) == 1);  /* recorded, not enforced */
    CHECK(d2r_SetThreadPriority(0x5448FFFFu, 0) == 0); /* bogus handle  */

    CHECK(d2r_WaitForObject(mem, h, 5000) == D2R_WAIT_OBJECT_0);
    uint32_t code_addr = 0x00100004u;
    CHECK(d2r_GetExitCodeThread(mem, h, code_addr) == 1);
    CHECK(d2r_load32(mem, code_addr, 0) == 63u); /* 21 * 3 */

    /* the hook saw a proper Win32 TEB and its own stack bounds */
    CHECK(atomic_load(&g_hook_start) == 0x00401000u);
    CHECK(atomic_load(&g_hook_param) == 21u);
    CHECK(atomic_load(&g_hook_tid) == tid);
    CHECK(atomic_load(&g_hook_seh_head) == 0xFFFFFFFFu); /* FS:[0] head */
    uint32_t teb_self = atomic_load(&g_hook_teb_self);
    CHECK(teb_self >= 0x7FF50000u && teb_self < 0x7FFEFFFFu);
    uint32_t sb = atomic_load(&g_hook_stack_base);
    uint32_t sl = atomic_load(&g_hook_stack_limit);
    CHECK(sb > sl && sb - sl == 128u * 1024u); /* honored dwStackSize */

    /* GetExitCodeThread with a bad handle fails cleanly */
    CHECK(d2r_GetExitCodeThread(mem, 0x5448FFFEu, code_addr) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* --- ExitThread inside guest code wins over the return value --- */
    uint32_t h_exit = d2r_CreateThread(mem, 0, 0 /* default 1 MiB */,
                                       HOOK_START_EXIT, 0xDEAD0000u, 0, 0);
    CHECK(h_exit != 0);
    CHECK(d2r_WaitForObject(mem, h_exit, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_GetExitCodeThread(mem, h_exit, code_addr) == 1);
    CHECK(d2r_load32(mem, code_addr, 0) == 0x12345678u);

    /* --- CREATE_SUSPENDED + suspend/resume gate arithmetic --- */
    uint32_t h_s = d2r_CreateThread(mem, 0, 64u * 1024u, 0x00401000u, 7,
                                    D2R_CREATE_SUSPENDED, 0);
    CHECK(h_s != 0);
    CHECK(d2r_GetExitCodeThread(mem, h_s, code_addr) == 1);
    CHECK(d2r_load32(mem, code_addr, 0) == D2R_STILL_ACTIVE);
    CHECK(d2r_WaitForObject(mem, h_s, 60) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_SuspendThread(h_s) == 1u);  /* was held by CREATE_SUSPENDED */
    CHECK(d2r_ResumeThread(h_s) == 2u);   /* count 2 → 1: still gated    */
    CHECK(d2r_WaitForObject(mem, h_s, 60) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_ResumeThread(h_s) == 1u);   /* count 1 → 0: released       */
    CHECK(d2r_WaitForObject(mem, h_s, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_GetExitCodeThread(mem, h_s, code_addr) == 1);
    CHECK(d2r_load32(mem, code_addr, 0) == 21u);
    CHECK(d2r_ResumeThread(h_s) == 0u);   /* not suspended anymore       */
    CHECK(d2r_SuspendThread(h_s) == 0u);  /* cooperative count only      */

    /* --- four workers writing guest memory concurrently --- */
    uint32_t handles[4];
    for (uint32_t i = 0; i < 4; i++) {
        handles[i] = d2r_CreateThread(mem, 0, 64u * 1024u,
                                      HOOK_START_WRITE, i, 0, 0);
        CHECK(handles[i] != 0);
    }
    for (int i = 0; i < 4; i++)
        CHECK(d2r_WaitForObject(mem, handles[i], 5000) == D2R_WAIT_OBJECT_0);
    for (uint32_t i = 0; i < 4; i++)
        CHECK(d2r_load32(mem, 0x00121000u + i * 4u, 0) ==
              0xAA000000u + i);

    /* --- handle lifecycle --- */
    CHECK(d2r_CloseHandle(handles[0]) == 1);   /* reaps the exited thread */
    CHECK(d2r_CloseHandle(handles[0]) == 0);   /* already gone            */
    CHECK(d2r_CloseHandle(0x5448FFFDu) == 0);  /* never existed           */
    /* waiting on a non-handle fails without killing anything */
    CHECK(d2r_WaitForObject(mem, 0x00100000u, 10) == D2R_WAIT_FAILED);

    /* Close every completed handle and join the native trampoline before
     * destroying the arena, including the ExitThread path. */
    CHECK(d2r_CloseHandle(h) == 1);
    CHECK(d2r_CloseHandle(h_exit) == 1);
    CHECK(d2r_CloseHandle(h_s) == 1);
    for (int i = 1; i < 4; i++) CHECK(d2r_CloseHandle(handles[i]) == 1);
    CHECK(d2r_mem_is_free(mem, sl, sb - sl));
    CHECK(d2r_mem_is_free(mem, teb_self, 0x1000u));

    /* Repeated pre-start cancellation must join cleanup and recycle the
     * stack, TEB slot, and thread slot without invoking the guest hook. */
    int before = atomic_load(&g_hook_runs);
    for (int i = 0; i < 64; i++) {
        uint32_t cancelled = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u,
                                            1, D2R_CREATE_SUSPENDED, 0);
        CHECK(cancelled != 0);
        CHECK(d2r_CloseHandle(cancelled) == 1);
        CHECK(d2r_mem_is_free(mem, 0x7EFF0000u, 0x10000u));
        CHECK(d2r_mem_is_free(mem, 0x7FFD4000u, 0x1000u));
    }
    CHECK(atomic_load(&g_hook_runs) == before);

    /* Worker TEBs from the real CreateThread path are adjacent one-page
     * mappings (slot 0 = 0x7FFD4000, slot 1 = 0x7FFD3000): VirtualQuery
     * must answer each as its own allocation, never merged with the
     * neighbouring slot. */
    uint32_t ht0 = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                                    D2R_CREATE_SUSPENDED, 0);
    uint32_t ht1 = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                                    D2R_CREATE_SUSPENDED, 0);
    CHECK(ht0 != 0 && ht1 != 0);
    const uint32_t vq = 0x00100100u;
    for (uint32_t teb = 0x7FFD3000u; teb <= 0x7FFD4000u; teb += 0x1000u) {
        CHECK(d2r_mem_is_mapped(mem, teb, 0x1000u));
        CHECK(d2r_VirtualQuery(mem, teb + 0x18u, vq, 28) == 28);
        CHECK(d2r_load32(mem, vq + 0, 0) == teb);       /* BaseAddress    */
        CHECK(d2r_load32(mem, vq + 4, 0) == teb);       /* AllocationBase */
        CHECK(d2r_load32(mem, vq + 12, 0) == 0x1000u);  /* RegionSize     */
        CHECK(d2r_load32(mem, vq + 16, 0) == D2R_MEM_COMMIT);
    }
    CHECK(d2r_CloseHandle(ht0) == 1);
    CHECK(d2r_CloseHandle(ht1) == 1);
    CHECK(d2r_mem_is_free(mem, 0x7FFD3000u, 0x2000u));

    d2r_mem_destroy(mem);
    g_hook_mem = NULL;
}

#ifdef D2R_SHIM_FAULT_TESTS
typedef struct {
    d2r_memory *mem;
    uint32_t handle;
    uint32_t result;
} thread_wait_case;

static void *wait_on_thread(void *arg) {
    thread_wait_case *c = arg;
    c->result = d2r_WaitForObject(c->mem, c->handle, 5000);
    return NULL;
}

static void check_fault_consumed(void) {
    CHECK(atomic_load(&g_fault_kind) == FAULT_NONE);
    atomic_store(&g_fault_kind, FAULT_NONE);
}

static void test_vm_failures(void) {
    d2r_registry_reset(); /* empty region and piece capacities */
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return;
    const uint32_t mbi = 0x00180000u, oldp = mbi + 0x40u;
    CHECK(d2r_mem_map(mem, mbi, 0x1000u,
                     D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    const uint32_t first = 0x7EFF0000u;
    inject(FAULT_REALLOC, 0); /* region table */
    CHECK(d2r_VirtualAlloc(mem, 0, 0x10000u, D2R_MEM_RESERVE,
                          D2R_PAGE_READWRITE) == 0);
    check_fault_consumed();
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    CHECK(d2r_mem_is_free(mem, first, 0x10000u));
    uint32_t r = d2r_VirtualAlloc(mem, 0, 0x10000u, D2R_MEM_RESERVE,
                                 D2R_PAGE_READWRITE);
    CHECK(r == first); /* failed insertion did not claim the candidate */

    inject(FAULT_REALLOC, 0); /* committed-piece table */
    CHECK(d2r_VirtualAlloc(mem, 0, 0x10000u,
                          D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == 0);
    check_fault_consumed();
    CHECK(d2r_mem_is_free(mem, r - 0x10000u, 0x10000u));
    uint32_t blocks[64];
    for (uint32_t i = 0; i < 64; i++) {
        blocks[i] = d2r_VirtualAlloc(mem, 0, 0x10000u,
                                    D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                    D2R_PAGE_READWRITE);
        CHECK(blocks[i] != 0);
    }
    /* With 64 committed pieces, a middle split needs table growth.
     * Metadata OOM must precede any arena protection or mapping change. */
    d2r_store32(mem, oldp, 0xFEEDu, 0);
    inject(FAULT_REALLOC, 0);
    CHECK(d2r_VirtualProtect(mem, blocks[0] + 0x1000u, 0x1000u,
                            D2R_PAGE_READONLY, oldp) == 0);
    check_fault_consumed();
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    CHECK(d2r_load32(mem, oldp, 0) == 0xFEEDu);
    inject(FAULT_REALLOC, 0);
    CHECK(d2r_VirtualFree(mem, blocks[0] + 0x1000u, 0x1000u,
                         D2R_MEM_DECOMMIT) == 0);
    check_fault_consumed();
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    check_vm_span(mem, mbi, blocks[0], blocks[0], blocks[0], 0x10000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    d2r_store32(mem, blocks[0] + 0x1000u, 99u, 0);
    CHECK(d2r_load32(mem, blocks[0] + 0x1000u, 0) == 99u);
    for (uint32_t i = 0; i < 64; i++)
        CHECK(d2r_VirtualFree(mem, blocks[i], 0, D2R_MEM_RELEASE) == 1);

    inject(FAULT_MALLOC, 0); /* snapshot of the original page runs */
    CHECK(d2r_VirtualAlloc(mem, r, 0x1000u, D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == 0);
    check_fault_consumed();
    CHECK(d2r_mem_is_free(mem, r, 0x10000u));
    CHECK(d2r_VirtualAlloc(mem, r, 0x1000u, D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == r);
    CHECK(d2r_VirtualAlloc(mem, r + 0x2000u, 0x1000u, D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == r + 0x2000u);
    d2r_store32(mem, r, 123u, 0);
    d2r_store32(mem, r + 0x2000u, 456u, 0);
    CHECK(d2r_VirtualProtect(mem, r + 0x2000u, 0x1000u,
                            D2R_PAGE_READONLY, oldp) == 1);
    for (int mode = 0; mode < 2; mode++) {
        inject(mode == 0 ? FAULT_MAP : FAULT_PROTECT, 1);
        CHECK(d2r_VirtualAlloc(mem, r, 0x10000u, D2R_MEM_COMMIT,
                              D2R_PAGE_READONLY) == 0);
        check_fault_consumed();
        CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
        check_vm_span(mem, mbi, r, r, r, 0x1000u,
                      D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
        check_vm_span(mem, mbi, r + 0x1000u, r + 0x1000u, r, 0x1000u,
                      D2R_MEM_RESERVE, D2R_PAGE_READWRITE);
        check_vm_span(mem, mbi, r + 0x2000u, r + 0x2000u, r, 0x1000u,
                      D2R_MEM_COMMIT, D2R_PAGE_READONLY);
        CHECK(d2r_mem_is_free(mem, r + 0x1000u, 0x1000u));
        CHECK(d2r_mem_is_free(mem, r + 0x3000u, 0xD000u));
        CHECK(d2r_load32(mem, r, 0) == 123u);
        CHECK(d2r_load32(mem, r + 0x2000u, 0) == 456u);
    }
    inject(FAULT_MALLOC, 1); /* byte backup after the run snapshot */
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 0);
    check_fault_consumed();
    CHECK(d2r_load32(mem, r, 0) == 123u);
    inject(FAULT_UNMAP, 1); /* restore the first run after the second fails */
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 0);
    check_fault_consumed();
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    CHECK(d2r_load32(mem, r, 0) == 123u);
    CHECK(d2r_load32(mem, r + 0x2000u, 0) == 456u);
    check_vm_span(mem, mbi, r, r, r, 0x1000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READWRITE);
    check_vm_span(mem, mbi, r + 0x2000u, r + 0x2000u, r, 0x1000u,
                  D2R_MEM_COMMIT, D2R_PAGE_READONLY);
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_mem_is_free(mem, r, 0x10000u));

    inject(FAULT_MAP, 0);
    CHECK(d2r_VirtualAlloc(mem, 0x51000000u, 0x10000u,
                          D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == 0);
    check_fault_consumed();
    CHECK(d2r_mem_is_free(mem, 0x51000000u, 0x10000u));
    CHECK(d2r_VirtualAlloc(mem, 0x51000000u, 0x10000u,
                          D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                          D2R_PAGE_READWRITE) == 0x51000000u);
    CHECK(d2r_VirtualFree(mem, 0x51000000u, 0, D2R_MEM_RELEASE) == 1);
    /* Heap creation cannot expose metadata before its backend map has
     * succeeded, and failed growth leaves the initial heap usable. */
    inject(FAULT_MAP, 0);
    CHECK(d2r_GetProcessHeap(mem) == 0);
    check_fault_consumed();
    CHECK(d2r_mem_is_free(mem, 0x00C00000u, 0x00400000u));
    uint32_t heap = d2r_GetProcessHeap(mem);
    CHECK(heap == 0x00C00000u);
    uint32_t small = d2r_HeapAlloc(mem, heap, 0, 32u);
    CHECK(small != 0);
    d2r_store32(mem, small, 0xABCDEFu, 0);
    inject(FAULT_MAP, 0);
    CHECK(d2r_HeapAlloc(mem, heap, 0, 0x00800000u) == 0);
    check_fault_consumed();
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
    CHECK(d2r_load32(mem, small, 0) == 0xABCDEFu);
    CHECK(d2r_load32(mem, heap + 4u, 0) == 0x00400000u);
    CHECK(d2r_mem_is_free(mem, 0x01000000u, 0x10000u));
    uint32_t large = d2r_HeapAlloc(mem, heap, 0, 0x00800000u);
    CHECK(large != 0);
    CHECK(d2r_HeapFree(mem, heap, 0, small) == 1);
    CHECK(d2r_HeapFree(mem, heap, 0, large) == 1);
    CHECK(d2r_HeapDestroy(mem, heap) == 1);
    d2r_mem_destroy(mem);
    d2r_registry_reset();
}

static void test_thread_failures(void) {
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return;
    const uint32_t stack = 0x7EFF0000u, teb = 0x7FFD4000u;
    const enum fault_kind cases[] = {
        FAULT_CALLOC, FAULT_MUTEX_INIT, FAULT_COND_INIT,
        FAULT_REALLOC, FAULT_REALLOC, FAULT_MAP, FAULT_MAP,
        FAULT_THREAD_CREATE
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        d2r_registry_reset();
        int after = (i == 4 || i == 6) ? 1 : 0;
        int before = atomic_load(&g_hook_runs);
        inject(cases[i], after);
        CHECK(d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                              D2R_CREATE_SUSPENDED, 0) == 0);
        check_fault_consumed();
        CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
        CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
        CHECK(d2r_mem_is_free(mem, teb, 0x1000u));
        CHECK(atomic_load(&g_hook_runs) == before);
        uint32_t h = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                                     D2R_CREATE_SUSPENDED, 0);
        CHECK(h != 0);
        CHECK(d2r_mem_is_mapped(mem, stack, 0x10000u));
        CHECK(d2r_mem_is_mapped(mem, teb, 0x1000u));
        CHECK(d2r_CloseHandle(h) == 1); /* cancellation joins cleanup */
        CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
        CHECK(d2r_mem_is_free(mem, teb, 0x1000u));
        CHECK(atomic_load(&g_hook_runs) == before);
    }
    /* One failed exit unmap is retried by cleanup. CloseHandle joins the
     * cancelled worker, and neither the stack nor TEB is leaked. */
    uint32_t h = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                                 D2R_CREATE_SUSPENDED, 0);
    CHECK(h != 0);
    inject(FAULT_UNMAP, 0);
    CHECK(d2r_CloseHandle(h) == 1);
    check_fault_consumed();
    CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
    CHECK(d2r_mem_is_free(mem, teb, 0x1000u));

    /* A waiter holds its own reference when CloseHandle removes the
     * table entry. Observe timedwait entry to make the overlap exact. */
    h = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                         D2R_CREATE_SUSPENDED, 0);
    CHECK(h != 0);
    thread_wait_case c = {mem, h, D2R_WAIT_FAILED};
    pthread_t waiter;
    atomic_store(&g_thread_wait_entered, 0);
    atomic_store(&g_watch_thread_wait, 1);
    int rc = pthread_create(&waiter, NULL, wait_on_thread, &c);
    CHECK(rc == 0);
    if (rc == 0) {
        for (int i = 0; i < 1000 && !atomic_load(&g_thread_wait_entered); i++)
            d2r_Sleep(1);
        CHECK(atomic_load(&g_thread_wait_entered));
        CHECK(d2r_CloseHandle(h) == 1);
        CHECK(pthread_join(waiter, NULL) == 0);
        CHECK(c.result == D2R_WAIT_OBJECT_0);
        CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
        CHECK(d2r_mem_is_free(mem, teb, 0x1000u));
    } else {
        CHECK(d2r_CloseHandle(h) == 1);
    }
    atomic_store(&g_watch_thread_wait, 0);

    /* A foreign mapping at the first TEB page is a collision. Failure
     * releases the stack without altering the page owned by the caller. */
    CHECK(d2r_mem_map(mem, teb, 0x1000u,
                     D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, teb, 0xAABBCCDDu, 0);
    CHECK(d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                          D2R_CREATE_SUSPENDED, 0) == 0);
    CHECK(d2r_load32(mem, teb, 0) == 0xAABBCCDDu);
    CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
    CHECK(d2r_mem_unmap(mem, teb, 0x1000u) == 0);

#if !defined(__APPLE__) && !defined(D2R_SHIM_REALTIME_CONDVARS)
    d2r_event ev = {0};
    inject(FAULT_COND_CLOCK, 0);
    CHECK(d2r_CreateEventA(&ev, 0, 0, NULL) == &ev);
    check_fault_consumed();
    CHECK(ev.monotonic == 0);
    uint32_t begin = d2r_GetTickCount();
    CHECK(d2r_WaitForSingleObject(&ev, 40) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_GetTickCount() - begin >= 30u);
    CHECK(d2r_CloseEvent(&ev) == 1);
#endif
    d2r_registry_reset(); /* joins a suspended worker before clearing VM */
    h = d2r_CreateThread(mem, 0, 0x10000u, 0x00401000u, 1,
                         D2R_CREATE_SUSPENDED, 0);
    CHECK(h != 0);
    d2r_registry_reset();
    CHECK(d2r_mem_is_free(mem, stack, 0x10000u));
    CHECK(d2r_mem_is_free(mem, teb, 0x1000u));
    d2r_mem_destroy(mem);
    printf("runtime winshim fault injection: %s (%d injected failures)\n",
           failures ? "FAIL" : "PASS", atomic_load(&g_fault_hits));
}
#endif

/* ------------------------------------------------------------------ */
/* FindFirstFileA / FindNextFileA / FindClose                           */
/* ------------------------------------------------------------------ */

static void test_find(void) {
    d2r_memory *mem = d2r_mem_create(0x01000000u); /* 16 MiB flat arena */
    CHECK(mem != NULL);
    uint32_t fd = 0x00100000u; /* WIN32_FIND_DATAA scratch */

    char root[256];
    const char *tmp = getenv("TMPDIR");
    snprintf(root, sizeof root, "%s/d2rfindXXXXXX",
             tmp && *tmp ? tmp : "/tmp/opencode");
    if (!mkdtemp(root)) {
        fprintf(stderr, "FAIL: mkdtemp\n");
        failures++;
        d2r_mem_destroy(mem);
        return;
    }
    d2r_file_set_root(root);

    char path[512];
    snprintf(path, sizeof path, "%s/data", root);
    CHECK(mkdir(path, 0755) == 0);
    snprintf(path, sizeof path, "%s/data/global", root);
    CHECK(mkdir(path, 0755) == 0);
    const char *files[] = {"data/a.txt", "data/B.TXT", "data/notes.log"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", root, files[i]);
        FILE *f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f) fputs("x", f), fclose(f);
    }

    /* collect a whole enumeration into a name list */
    char names[32][64];
    int count = 0;
    uint32_t h = d2r_FindFirstFileA(mem, "DATA\\*.TXT", fd);
    if (h == D2R_INVALID_HANDLE) {
        CHECK(0);
    } else {
        int more = 1;
        while (more && count < 32) {
            guest_read_str(mem, fd + 44, names[count], sizeof names[0]);
            count++;
            more = d2r_FindNextFileA(mem, h, fd);
        }
        CHECK(d2r_FindClose(h) == 1);
        CHECK(d2r_FindClose(h) == 0); /* double close: invalid */
    }
    /* case-insensitive pattern+name matching: a.txt + B.TXT, nothing else */
    CHECK(count == 2);
    int saw_a = 0, saw_b = 0;
    for (int i = 0; i < count; i++) {
        if (strcasecmp(names[i], "a.txt") == 0) saw_a = 1;
        if (strcasecmp(names[i], "B.TXT") == 0) saw_b = 1;
    }
    CHECK(saw_a && saw_b);

    /* '*' also returns the dot entries, like Win32 */
    h = d2r_FindFirstFileA(mem, "data\\*", fd);
    CHECK(h != D2R_INVALID_HANDLE);
    count = 0;
    int dots = 0, dirs = 0;
    for (;;) {
        guest_read_str(mem, fd + 44, names[count % 32], 64);
        if (strcmp(names[count % 32], ".") == 0 ||
            strcmp(names[count % 32], "..") == 0)
            dots++;
        if (d2r_load32(mem, fd, 0) & D2R_FILE_ATTRIBUTE_DIRECTORY) dirs++;
        count++;
        if (!d2r_FindNextFileA(mem, h, fd)) break;
        if (count > 32) break;
    }
    d2r_FindClose(h);
    CHECK(dots == 2);  /* "." and ".." */
    CHECK(dirs >= 3);  /* ".", "..", global */
    CHECK(count == 6); /* . .. a.txt B.TXT notes.log global */

    /* '?' wildcard: one char + ".???" */
    h = d2r_FindFirstFileA(mem, "data\\?.???", fd);
    CHECK(h != D2R_INVALID_HANDLE);
    count = 0;
    do count++; while (h != D2R_INVALID_HANDLE &&
                       d2r_FindNextFileA(mem, h, fd) && count < 16);
    d2r_FindClose(h);
    CHECK(count == 2); /* a.txt, b.txt only */

    /* a plain path reports the file itself, with the on-disk casing */
    h = d2r_FindFirstFileA(mem, "data\\b.txt", fd);
    CHECK(h != D2R_INVALID_HANDLE);
    guest_read_str(mem, fd + 44, names[0], sizeof names[0]);
    CHECK(strcasecmp(names[0], "B.TXT") == 0);
    CHECK(d2r_load32(mem, fd + 32, 0) == 1); /* size: "x" */
    CHECK(d2r_FindNextFileA(mem, h, fd) == 0); /* no second match */
    CHECK(d2r_GetLastError() == D2R_ERROR_NO_MORE_FILES);
    CHECK(d2r_FindClose(h) == 1);

    /* a directory matches too, with the DIRECTORY attribute */
    h = d2r_FindFirstFileA(mem, "data\\GLOBAL", fd);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(d2r_load32(mem, fd, 0) & D2R_FILE_ATTRIBUTE_DIRECTORY);
    d2r_FindClose(h);

    /* misses and bad paths */
    CHECK(d2r_FindFirstFileA(mem, "data\\*.xyz", fd) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(d2r_FindFirstFileA(mem, "nope\\*.txt", fd) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);
    CHECK(d2r_FindClose(D2R_INVALID_HANDLE) == 0);
    CHECK(d2r_FindNextFileA(mem, 0x1234u, fd) == 0);

    d2r_file_set_root(NULL);
    d2r_mem_destroy(mem);
}

/* ------------------------------------------------------------------ */

static void sandbox_cleanup(void) {
#if defined(TEST_HAVE_PTHREADS)
    if (!g_sandbox[0]) return;
    /* best-effort rm -rf of the mkdtemp tree (stdlib + POSIX only) */
    char path[512];
    static const char *entries[] = {"save", "data", "settings.ini"};
    for (size_t i = 0; i < sizeof entries / sizeof entries[0]; i++) {
        snprintf(path, sizeof path, "%s/%s", g_sandbox, entries[i]);
        DIR *d = opendir(path);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (ent->d_name[0] == '.') continue;
                char f[800];
                snprintf(f, sizeof f, "%s/%s", path, ent->d_name);
                unlink(f);
            }
            closedir(d);
            rmdir(path);
        } else {
            unlink(path);
        }
    }
    snprintf(path, sizeof path, "%s/data/global", g_sandbox);
    rmdir(path);
    rmdir(g_sandbox);
    g_sandbox[0] = '\0';
#endif
}


/* ------------------------------------------------------------------ */
/* I/O completion ports + overlapped socket I/O (QServerNT's model)     */
/* ------------------------------------------------------------------ */

#ifdef TEST_HAVE_PTHREADS
#include <sys/socket.h>
#include <time.h>

#define T_SOCK 0x534B0004u
static int g_t_fd = -1;
static int t_resolve(uint32_t h) { return h == T_SOCK ? g_t_fd : -1; }
static _Atomic uint32_t g_t_event_hits, g_t_event_last;
static int t_set_event(uint32_t h) {
    atomic_store(&g_t_event_last, h);
    atomic_fetch_add(&g_t_event_hits, 1);
    return 1;
}
static uint32_t g_t_port;
static void *t_port_waiter(void *arg) {
    uint32_t bytes = 1, key = 1, ov = 1;
    int r = d2r_GetQueuedCompletionStatus(g_t_port, &bytes, &key, &ov,
                                          D2R_WAIT_INFINITE);
    uint32_t *out = arg;
    out[0] = (uint32_t)r;
    out[1] = d2r_GetLastError();
    out[2] = ov;
    return NULL;
}
typedef struct { int fd; uint32_t n; uint8_t *got; } t_drain;
static void *t_drainer(void *arg) {
    t_drain *d = arg;
    uint32_t have = 0;
    while (have < d->n) {
        ssize_t r = recv(d->fd, d->got + have, d->n - have, 0);
        if (r <= 0) break;
        have += (uint32_t)r;
    }
    d->n = have;
    return NULL;
}
static int64_t t_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#ifdef D2R_SHIM_FAULT_TESTS
/* Allocation faults use the existing opt-in linker wrappers. Production
 * builds retain the ordinary allocator and unchanged public ABI. */
static void test_iocp_packet_reservation(void) {
    const uint32_t OV = SCRATCH + 0x9000u, BUF = SCRATCH + 0x9100u;
    uint32_t bytes = 0, key = 0, ov = 0;
    int sv[2];
    d2r_iocp_reset();
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    g_t_fd = sv[0];
    d2r_overlapped_set_socket_resolver(t_resolve);
    d2r_overlapped_set_event_hook(t_set_event);
    uint32_t port = d2r_CreateIoCompletionPort(T_SOCK, 0, 0x87, 0);
    CHECK(port != 0);

    /* Reject before acceptance: no status/buffer/event/socket side effects,
     * for both read and write. Keep cleanup safe against the old engine. */
    for (int write = 0; write <= 1; write++) {
        for (uint32_t i = 0; i < 20; i += 4)
            d2r_store32(g_mem, OV + i, 0x12345678u + i, 0);
        d2r_store32(g_mem, BUF, 0xAABBCCDDu, 0);
        atomic_store(&g_t_event_hits, 0);
        int hits = atomic_load(&g_fault_hits);
        d2r_SetLastError(0x76543210u);
        inject(FAULT_MALLOC, 0); /* reserved packet is the first malloc */
        uint32_t rc = d2r_overlapped_start(g_mem, T_SOCK, write, BUF, 4, OV);
        inject(FAULT_NONE, 0);
        CHECK(rc == D2R_ERROR_NOT_ENOUGH_MEMORY);
        CHECK(atomic_load(&g_fault_hits) == hits + 1);
        CHECK(d2r_GetLastError() == 0x76543210u);
        CHECK(d2r_overlapped_pending() == 0);
        for (uint32_t i = 0; i < 20; i += 4)
            CHECK(d2r_load32(g_mem, OV + i, 0) == 0x12345678u + i);
        CHECK(d2r_load32(g_mem, BUF, 0) == 0xAABBCCDDu);
        CHECK(atomic_load(&g_t_event_hits) == 0);
        CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
        CHECK(ov == 0 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
        char c;
        CHECK(recv(sv[1], &c, 1, MSG_DONTWAIT) == -1);
        CHECK(errno == EAGAIN || errno == EWOULDBLOCK);
        if (rc == D2R_ERROR_IO_PENDING) {
            d2r_overlapped_cancel_handle(T_SOCK);
            (void)d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0);
            CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x87, 0) == port);
        }
    }

    /* Once accepted, both progress and cancellation must deliver packets
     * while the next malloc is forced to fail. The explicit post afterwards
     * consumes that fault, proving completion did not allocate. */
    for (int cancel = 0; cancel <= 1; cancel++) {
        for (uint32_t i = 0; i < 20; i += 4)
            d2r_store32(g_mem, OV + i, 0, 0);
        d2r_store32(g_mem, OV + 16, 0x00C01234u, 0);
        atomic_store(&g_t_event_hits, 0);
        CHECK(d2r_overlapped_start(g_mem, T_SOCK, 0, BUF, 4, OV) ==
              D2R_ERROR_IO_PENDING);
        int hits = atomic_load(&g_fault_hits);
        inject(FAULT_MALLOC, 0);
        if (cancel) d2r_overlapped_cancel_handle(T_SOCK);
        else CHECK(send(sv[1], "data", 4, 0) == 4);
        CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 2000) ==
              !cancel);
        CHECK(ov == OV && bytes == (cancel ? 0u : 4u) && key == 0x87);
        if (cancel) CHECK(d2r_GetLastError() == D2R_ERROR_OPERATION_ABORTED);
        CHECK(d2r_load32(g_mem, OV, 0) ==
              (cancel ? D2R_STATUS_CANCELLED : D2R_STATUS_SUCCESS));
        int64_t deadline = t_ms() + 2000;
        while (!atomic_load(&g_t_event_hits) && t_ms() < deadline) d2r_Sleep(1);
        CHECK(atomic_load(&g_t_event_hits) == 1);
        CHECK(atomic_load(&g_fault_hits) == hits);
        CHECK(d2r_PostQueuedCompletionStatus(port, 1, 2, 3) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_NOT_ENOUGH_MEMORY);
        CHECK(atomic_load(&g_fault_hits) == hits + 1);
        inject(FAULT_NONE, 0);
        /* Drain any packet from the negative control's successful post. */
        int extra = d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0);
        CHECK(extra == 0 && ov == 0);
    }

    /* Unconsumed reservations are freed on reset and on completion after
     * port close; low-bit suppression is also exercised by test_iocp. */
    CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x87, 0) == port);
    CHECK(d2r_overlapped_start(g_mem, T_SOCK, 0, BUF, 4, OV) ==
          D2R_ERROR_IO_PENDING);
    CHECK(d2r_CloseHandle(port) == 1);
    d2r_overlapped_cancel_handle(T_SOCK);
    CHECK(d2r_overlapped_pending() == 0);
    CHECK(d2r_overlapped_start(g_mem, T_SOCK, 0, BUF, 4, OV) ==
          D2R_ERROR_IO_PENDING);
    d2r_iocp_reset();
    CHECK(d2r_overlapped_pending() == 0);
    d2r_overlapped_set_socket_resolver(NULL);
    d2r_overlapped_set_event_hook(NULL);
    close(sv[0]);
    close(sv[1]);
    puts("iocp packet reservation: fault cases completed");
}
#endif

static void test_iocp(void) {
    d2r_memory *mem = g_mem;
    const uint32_t OV = SCRATCH + 0x9000u, BUF = SCRATCH + 0x9100u;
    uint32_t bytes, key, ov;

    /* --- port creation and parameter errors --- */
    uint32_t port = d2r_CreateIoCompletionPort(D2R_INVALID_HANDLE, 0, 0, 0);
    CHECK((port & 0xFFFF0000u) == D2R_IOCP_HANDLE_BASE);
    CHECK(d2r_iocp_is_port(port));
    d2r_SetLastError(0);
    CHECK(d2r_CreateIoCompletionPort(D2R_INVALID_HANDLE, port, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(d2r_CreateIoCompletionPort(T_SOCK, 0x494F00FFu, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* --- empty queue: timeout 0 and a short timed wait --- */
    ov = 0xDEAD;
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
    CHECK(ov == 0 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
    int64_t t0 = t_ms();
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 30) == 0);
    CHECK(t_ms() - t0 >= 25 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
    CHECK(d2r_GetQueuedCompletionStatus(0x494F00FFu, &bytes, &key, &ov, 0) == 0);
    CHECK(ov == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    /* --- posted packets dequeue FIFO --- */
    CHECK(d2r_PostQueuedCompletionStatus(port, 11, 22, 33) == 1);
    CHECK(d2r_PostQueuedCompletionStatus(port, 44, 55, 66) == 1);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 1);
    CHECK(bytes == 11 && key == 22 && ov == 33);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 1);
    CHECK(bytes == 44 && key == 55 && ov == 66);

    /* --- not a socket without a resolver: the files lane keeps
     * ERROR_NOT_SUPPORTED --- */
    CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 64, OV) ==
          D2R_ERROR_NOT_SUPPORTED_IO);

    int sv[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    g_t_fd = sv[0];
    d2r_overlapped_set_socket_resolver(t_resolve);
    d2r_overlapped_set_event_hook(t_set_event);

    /* associate once; a second association of the same handle fails */
    CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x77, 0) == port);
    CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x78, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* --- read: pending, then completes with the bytes the peer sent --- */
    for (uint32_t i = 0; i < 20; i += 4) d2r_store32(mem, OV + i, 0, 0);
    CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 64, OV) ==
          D2R_ERROR_IO_PENDING);
    CHECK(d2r_load32(mem, OV, 0) == D2R_STATUS_PENDING);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
    CHECK(send(sv[1], "hello", 5, 0) == 5);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 2000) == 1);
    CHECK(bytes == 5 && key == 0x77 && ov == OV);
    CHECK(d2r_load32(mem, OV, 0) == D2R_STATUS_SUCCESS);
    CHECK(d2r_load32(mem, OV + 4, 0) == 5);
    char got[8] = {0};
    guest_read_str(mem, BUF, got, 6);
    CHECK(memcmp(got, "hello", 5) == 0);
    CHECK(d2r_overlapped_pending() == 0);

    /* --- write: copied at issue, completes after every byte is sent --- */
    d2r_mem_write_proto_seed(mem, BUF, "world!", 6, 0);
    CHECK(d2r_overlapped_start(mem, T_SOCK, 1, BUF, 6, OV) ==
          D2R_ERROR_IO_PENDING);
    d2r_mem_write_proto_seed(mem, BUF, "XXXXXX", 6, 0); /* after issue */
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 2000) == 1);
    CHECK(bytes == 6 && ov == OV);
    char rx[8] = {0};
    CHECK(recv(sv[1], rx, sizeof rx, 0) == 6 && memcmp(rx, "world!", 6) == 0);

    /* --- large write larger than the socket buffer, drained by a peer --- */
    {
        const uint32_t N = 600000u;
        uint8_t *pat = malloc(N);
        t_drain d = {sv[1], N, malloc(N)};
        CHECK(pat && d.got);
        for (uint32_t i = 0; i < N; i++) pat[i] = (uint8_t)(i * 7u + (i >> 9));
        /* below the process heap (0x00C00000) in the flat 16 MiB arena */
        const uint32_t BIG = 0x00A00000u;
        CHECK(d2r_mem_is_mapped(mem, BIG, N));
        d2r_mem_write_proto_seed(mem, BIG, pat, N, 0);
        pthread_t th;
        CHECK(pthread_create(&th, NULL, t_drainer, &d) == 0);
        CHECK(d2r_overlapped_start(mem, T_SOCK, 1, BIG, N, OV) ==
              D2R_ERROR_IO_PENDING);
        CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 5000) == 1);
        CHECK(bytes == N);
        pthread_join(th, NULL);
        CHECK(d.n == N && memcmp(d.got, pat, N) == 0);
        free(pat);
        free(d.got);
    }

    /* --- hEvent: signaled through the hook; low bit set = no packet --- */
    atomic_store(&g_t_event_hits, 0);
    d2r_store32(mem, OV + 16, 0x00C01235u, 0);
    CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 64, OV) ==
          D2R_ERROR_IO_PENDING);
    CHECK(send(sv[1], "ab", 2, 0) == 2);
    t0 = t_ms();
    while (d2r_overlapped_pending() && t_ms() - t0 < 2000) d2r_Sleep(1);
    while (!atomic_load(&g_t_event_hits) && t_ms() - t0 < 2000) d2r_Sleep(1);
    CHECK(atomic_load(&g_t_event_last) == 0x00C01234u);
    CHECK(d2r_load32(mem, OV + 4, 0) == 2);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 50) == 0);
    CHECK(ov == 0 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
    d2r_store32(mem, OV + 16, 0, 0);

    /* --- cancel (closesocket): pending read aborts, association drops --- */
    CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 64, OV) ==
          D2R_ERROR_IO_PENDING);
    d2r_overlapped_cancel_handle(T_SOCK);
    CHECK(d2r_overlapped_pending() == 0);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
    CHECK(ov == OV && bytes == 0 && key == 0x77);
    CHECK(d2r_GetLastError() == D2R_ERROR_OPERATION_ABORTED);
    CHECK(d2r_load32(mem, OV, 0) == D2R_STATUS_CANCELLED);
    CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x79, 0) == port);

    /* More than the former 64-event batch capacity: cancellation must
     * signal every event, including low-bit packet suppression. */
    {
        const uint32_t count = 160, base = SCRATCH + 0xA000u;
        atomic_store(&g_t_event_hits, 0);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t item = base + i * 20;
            for (uint32_t j = 0; j < 20; j += 4)
                d2r_store32(mem, item + j, 0, 0);
            d2r_store32(mem, item + 16, 0x00C01235u, 0);
            CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 1, item) ==
                  D2R_ERROR_IO_PENDING);
        }
        CHECK(d2r_overlapped_pending() == count);
        d2r_SetLastError(0x12345678u);
        d2r_overlapped_cancel_handle(T_SOCK);
        CHECK(d2r_GetLastError() == 0x12345678u);
        CHECK(d2r_overlapped_pending() == 0);
        CHECK(atomic_load(&g_t_event_hits) == count);
        for (uint32_t i = 0; i < count; i++)
            CHECK(d2r_load32(mem, base + i * 20, 0) == D2R_STATUS_CANCELLED);
        CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
        CHECK(ov == 0 && d2r_GetLastError() == D2R_WAIT_TIMEOUT);
        CHECK(d2r_CreateIoCompletionPort(T_SOCK, port, 0x79, 0) == port);
    }

    /* Queue all reads before EOF makes them ready in one progress pass.
     * Every event must survive a completion batch larger than 64. */
    {
        const uint32_t count = 160, base = SCRATCH + 0xA000u;
        atomic_store(&g_t_event_hits, 0);
        for (uint32_t i = 0; i < count; i++)
            CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 1,
                                      base + i * 20) == D2R_ERROR_IO_PENDING);
        CHECK(d2r_overlapped_pending() == count);
        CHECK(shutdown(sv[1], SHUT_WR) == 0);
        t0 = t_ms();
        while (atomic_load(&g_t_event_hits) < count && t_ms() - t0 < 2000)
            d2r_Sleep(1);
        CHECK(atomic_load(&g_t_event_hits) == count);
        CHECK(d2r_overlapped_pending() == 0);
        for (uint32_t i = 0; i < count; i++) {
            CHECK(d2r_load32(mem, base + i * 20, 0) == D2R_STATUS_SUCCESS);
            CHECK(d2r_load32(mem, base + i * 20 + 4, 0) == 0);
        }
    }

    /* --- orderly peer close: read completes successfully with 0 bytes --- */
    CHECK(d2r_overlapped_start(mem, T_SOCK, 0, BUF, 64, OV) ==
          D2R_ERROR_IO_PENDING);
    close(sv[1]);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 2000) == 1);
    CHECK(bytes == 0 && key == 0x79 && ov == OV);
    /* write to a closed peer fails with a connection error */
    CHECK(d2r_overlapped_start(mem, T_SOCK, 1, BUF, 6, OV) ==
          D2R_ERROR_IO_PENDING);
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 2000) == 0);
    CHECK(ov == OV && d2r_GetLastError() == D2R_ERROR_NETNAME_DELETED);
    CHECK(d2r_load32(mem, OV, 0) == D2R_STATUS_CONNECTION_RESET);
    d2r_overlapped_cancel_handle(T_SOCK);
    close(sv[0]);

    /* --- closing a port wakes a blocked waiter with ABANDONED_WAIT_0 --- */
    g_t_port = port;
    uint32_t res[3] = {9, 9, 9};
    pthread_t w;
    CHECK(pthread_create(&w, NULL, t_port_waiter, res) == 0);
    d2r_Sleep(30);
    CHECK(d2r_CloseHandle(port) == 1);
    pthread_join(w, NULL);
    CHECK(res[0] == 0 && res[1] == D2R_ERROR_ABANDONED_WAIT_0 && res[2] == 0);
    CHECK(!d2r_iocp_is_port(port));
    CHECK(d2r_GetQueuedCompletionStatus(port, &bytes, &key, &ov, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    /* the slot is reusable */
    uint32_t port2 = d2r_CreateIoCompletionPort(D2R_INVALID_HANDLE, 0, 0, 0);
    CHECK(port2 != 0 && d2r_CloseHandle(port2) == 1);

    d2r_overlapped_set_socket_resolver(NULL);
    d2r_overlapped_set_event_hook(NULL);
    d2r_iocp_reset();
}
#else
static void test_iocp(void) {}
#endif

int main(void) {
    g_mem = d2r_mem_create(0x01000000u); /* 16 MiB: fits the 4 MiB process heap */
    if (!g_mem) {
        fprintf(stderr, "FAIL: arena\n");
        return 1;
    }

#ifdef D2R_SHIM_FAULT_TESTS
    test_vm_failures();
    test_thread_failures();
    d2r_SetLastError(0); /* restore the fresh-TEB precondition of normal tests */
#endif
    test_heap();
    test_critical_sections();
    test_events();
    test_teb_tls();
    test_registry();
    test_files();
    test_crt_shims();
    test_time();
    test_vm();
    test_vm_registry();
    test_heap_no_image_overlap();
    test_threads();
    test_find();
    test_iocp();
#if defined(TEST_HAVE_PTHREADS) && defined(D2R_SHIM_FAULT_TESTS)
    test_iocp_packet_reservation();
#endif

    sandbox_cleanup();
    d2r_registry_reset();
    d2r_mem_destroy(g_mem);

    if (failures) {
        fprintf(stderr, "runtime winshim: FAIL (%d check(s))\n", failures);
        return 1;
    }
    puts("runtime winshim: PASS");
    return 0;
}
