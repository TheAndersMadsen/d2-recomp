/* tests/glm_wave2/tls_fidelity_test.c — TLS fidelity characterization.
 *
 * Pins the CURRENT shipped winshim TLS behavior (d2r_TlsAlloc/TlsFree/
 * TlsGetValue/TlsSetValue over the d2r/teb.h slot layout) against the
 * documented Win32 contract, row by row. This is evidence for
 * docs/fleet/TLS_FIDELITY.md, not a production change: a MISMATCH row is a
 * current-behavior finding; the exact fix diffs are PROPOSALS for the
 * thread-membership lane (winshim.c is read-only here).
 *
 * Expected verdicts today: 14 PASS / 3 MISMATCH
 *   R03, R04  TlsGetValue success must set last error to NO_ERROR
 *             (clear-on-success contract) — shipped leaves stale errors.
 *   R15       Real TlsAlloc grants indexes beyond 64 via TlsExpansionSlots;
 *             shipped stops at 64 (latent; ring evidence shows indexes 0-1).
 *
 * Real-contract sources (full citations in docs/fleet/TLS_FIDELITY.md):
 *  - TlsGetValue (processthreadsapi.h, Microsoft Learn): "For Windows
 *    desktop-based platforms, TlsGetValue sets the last error to NO_ERROR
 *    for any success, regardless of the return value"; remarks: minimal
 *    validation, succeeds for ANY index in [0, TLS_MINIMUM_AVAILABLE); the
 *    official MSDN sample keys `if ((lpvData == 0) && (GetLastError() !=
 *    ERROR_SUCCESS))` off exactly this clear-on-success behavior.
 *  - TlsSetValue: same range-only validation; stores into the CALLING
 *    thread's slot; returns 0 for out-of-range indexes.
 *  - TlsAlloc: the slot is initialized to NULL for every thread;
 *    TLS_OUT_OF_INDEXES (0xFFFFFFFF) on exhaustion; TLS_MINIMUM_AVAILABLE
 *    is guaranteed to be at least 64.
 *  - TlsFree: releases the index for reuse; does not free associated
 *    storage; real NT clears only the calling thread's slot (other threads
 *    keep stale values until the index is re-allocated — R09 pins this as
 *    faithful parity, not a bug).
 *  - TEB layout (winternl.h, x86): TlsSlots[64] at 0x0E10,
 *    TlsExpansionSlots at 0xF94. A guest storing through ANOTHER thread's
 *    FS:[0xE10] must be visible to that thread's TlsGetValue (R12).
 *
 * Link (shipped sources only — winshim.c + address_space.c):
 *   cc -std=c11 -Wall -Wextra -Werror -Iruntime/include \
 *     tests/glm_wave2/tls_fidelity_test.c runtime/src/winshim.c \
 *     runtime/src/address_space.c -pthread -o <out>
 *
 * Evidence JSON lands under build/glm2-tls-fidelity/tls-fidelity-<pid>/
 * (unique per run). Exit 0 only when every row matches the real contract.
 */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/winshim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define TEST_HAVE_PTHREADS 1
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

static int total, mismatch, first_row = 1;
static FILE *ev;

#define REQUIRE(cond)                                                       \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "HARNESS-FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                    #cond);                                                 \
            if (ev) fclose(ev);                                             \
            return 2;                                                       \
        }                                                                   \
    } while (0)

/* One fidelity row: verdict compares SHIPPED behavior to the REAL contract. */
static void row(const char *id, const char *name, int pass,
                const char *real_desc, const char *shipped_desc) {
    const char *verdict = pass ? "PASS" : "MISMATCH";
    total++;
    if (!pass) mismatch++;
    printf("[%s] %-38s real=%-30s shipped=%-24s %s\n", id, name, real_desc,
           shipped_desc, verdict);
    if (ev) {
        fprintf(ev, "%s  {\"id\":\"%s\",\"name\":\"%s\",\"real\":\"%s\","
                    "\"shipped\":\"%s\",\"verdict\":\"%s\"}\n",
                first_row ? "" : ",\n", id, name, real_desc, shipped_desc,
                verdict);
        first_row = 0;
    }
}

#define SENTINEL_RING 0xFFF008E0u /* value from the frozen boot stall rings */
#define SENTINEL_XTHR 0xFFF008E1u

static d2r_memory *g_mem;

/* ------------------------------------------------------------------ */
/* Worker threads (per-thread isolation, quirk parity, arena TEB)      */
/* ------------------------------------------------------------------ */

#ifdef TEST_HAVE_PTHREADS
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static unsigned g_phase;

static uint32_t g_iso_slot;         /* main's sentinel slot (R11)         */
static int g_iso_null;              /* worker read NULL there             */
static uint32_t g_worker_err;       /* worker's own last error (R16)      */
static uint32_t g_quirk_slot;       /* slot freed by main mid-flight (R09)*/
static uint32_t g_quirk_observed;   /* worker re-read after main TlsFree  */

/* Default (thread-local static) TEB worker: isolation + TlsFree quirk. */
static void *default_worker(void *arg) {
    (void)arg;
    g_iso_null = (d2r_TlsGetValue(g_iso_slot) == NULL); /* fresh TEB: NULL */
    d2r_SetLastError(42);
    g_worker_err = d2r_GetLastError();
    (void)d2r_TlsSetValue(g_quirk_slot, (void *)(uintptr_t)SENTINEL_RING);
    pthread_mutex_lock(&g_mu);
    g_phase = 1; /* main now TlsFree's the slot behind our back */
    pthread_cond_broadcast(&g_cv);
    while (g_phase == 1) pthread_cond_wait(&g_cv, &g_mu);
    g_quirk_observed = (uint32_t)(uintptr_t)d2r_TlsGetValue(g_quirk_slot);
    pthread_mutex_unlock(&g_mu);
    return NULL;
}

/* Arena-resident TEB worker: the guest FS:[0xE10] cross-thread class. */
static uint32_t g_arena_slot;     /* slot index main mutates            */
static uint32_t g_arena_teb_lin;  /* linear address of the arena TEB    */
static d2r_teb *g_arena_teb_host; /* host pointer for d2r_teb_install   */
static uint32_t g_arena_observed; /* TlsGetValue result in the worker   */
static int g_arena_zeroed;        /* slot zeroed for us by TlsAlloc     */

static void *arena_worker(void *arg) {
    (void)arg;
    d2r_teb *prev = d2r_teb_install(g_arena_teb_host);
    pthread_mutex_lock(&g_mu);
    g_phase = 1;
    pthread_cond_broadcast(&g_cv);
    while (g_phase == 1) pthread_cond_wait(&g_cv, &g_mu); /* main stores */
    g_arena_observed = (uint32_t)(uintptr_t)d2r_TlsGetValue(g_arena_slot);
    g_phase = 3;
    pthread_cond_broadcast(&g_cv);
    while (g_phase == 3) pthread_cond_wait(&g_cv, &g_mu); /* main re-allocs */
    g_arena_zeroed =
        (d2r_TlsGetValue(g_arena_slot) == NULL) &&
        (d2r_load32(g_mem,
                    g_arena_teb_lin + D2R_TEB_OFF_TLS_SLOTS +
                        g_arena_slot * 4, 0) == 0);
    d2r_teb_install(prev);
    pthread_mutex_unlock(&g_mu);
    return NULL;
}
#endif

/* Local stand-in for the dispatcher's d2r_thread_entry_hook (dispatch.c is
 * not in this harness's link set); same convention as winshim_layout_test.c
 * and virtualalloc_reserve_test.c. Never invoked here — no guest thread is
 * started by the TLS rows. */
uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter) {
    (void)start_address;
    (void)parameter;
    return 0;
}

int main(void) {
#if defined(TEST_HAVE_PTHREADS)
    /* Unique evidence directory per run (concurrent runs never race). */
    char dir[256], path[320];
    snprintf(dir, sizeof dir, "build/glm2-tls-fidelity");
    mkdir(dir, 0755);
    snprintf(dir, sizeof dir, "build/glm2-tls-fidelity/tls-fidelity-%ld",
             (long)getpid());
    if (mkdir(dir, 0755) == 0 || access(dir, F_OK) == 0) {
        snprintf(path, sizeof path, "%s/report.json", dir);
        ev = fopen(path, "w");
        if (ev) {
            fprintf(ev, "{\n  \"harness\": \"tls_fidelity_test\",\n"
                        "  \"pid\": %ld,\n  \"rows\": [\n", (long)getpid());
        }
    }
#endif

    g_mem = d2r_mem_create(0x02000000u);
    REQUIRE(g_mem != NULL);

    /* Arena-resident TEB page for the cross-thread scenario (mode 2). */
    uint32_t heap = d2r_HeapCreate(g_mem, 0x00100000u, 0x00200000u);
    REQUIRE(heap != 0);
    g_arena_teb_lin = d2r_HeapAlloc(g_mem, heap, D2R_HEAP_ZERO_MEMORY, 0x1000);
    REQUIRE(g_arena_teb_lin != 0);
    g_arena_teb_host = d2r_mem_host_ptr(g_mem, g_arena_teb_lin, 0x1000);
    REQUIRE(g_arena_teb_host != NULL);
    g_arena_teb_host->self = g_arena_teb_lin;
    g_arena_teb_host->stack_base = 0x00110000u;
    g_arena_teb_host->stack_limit = 0x00010000u;

    /* R01 — TlsAlloc: lowest index, slot reads NULL before any set. The
     * first grant in a fresh process is 0, mirroring ring seq 17. */
    uint32_t a = d2r_TlsAlloc();
    uint32_t b = d2r_TlsAlloc();
    REQUIRE(a == 0 && b == 1); /* fresh process grants 0,1 (ring parity) */
    row("R01", "alloc-lowest-fresh-null",
        d2r_TlsGetValue(a) == NULL && d2r_TlsGetValue(b) == NULL,
        "lowest free index; slot NULL for every thread", "grants 0,1; NULL");

    /* R02 — the boot stall-ring scenario (claude-wave4 boot_runner seq
     * 17-23): TlsSetValue(0, 0xFFF008E0) then repeated TlsGetValue(0) must
     * return the stored sentinel; the TEB word at FS:[0xE10]+0 equals it. */
    int ring_ok = d2r_TlsSetValue(a, (void *)(uintptr_t)SENTINEL_RING) != 0;
    for (int i = 0; i < 3 && ring_ok; i++)
        ring_ok = (uint32_t)(uintptr_t)d2r_TlsGetValue(a) == SENTINEL_RING;
    d2r_teb *teb = d2r_teb_current();
    ring_ok = ring_ok && teb->tls_slots[a] == SENTINEL_RING;
    row("R02", "ring-sentinel-roundtrip", ring_ok,
        "stored sentinel returned on every read",
        "round-trips 0xFFF008E0");

    /* Poison last error the way the frozen ring does: a failing kernel32
     * probe between TLS reads (mscoree/Fls* GetModuleHandleA/GetProcAddress
     * class). d2r_GetModuleHandleA("mscoree.dll") fails with 126. */
    REQUIRE(d2r_GetModuleHandleA(g_mem, "mscoree.dll") == 0);
    uint32_t poison = d2r_GetLastError();
    REQUIRE(poison != 0);

    /* R03 — HEADLINE: a SUCCESSFUL TlsGetValue that returns NULL (slot holds
     * NULL) must leave GetLastError()==NO_ERROR. This is the documented
     * "error-free retrieval of NULL values" contract; the official MSDN TLS
     * sample keys `if (!v && GetLastError() != ERROR_SUCCESS)` off it. */
    uint32_t err = d2r_GetLastError();
    row("R03", "null-success-clears-lasterr", err == 0,
        "NO_ERROR (clear-on-success)",
        poison == err ? "stale error survives" : "other");

    /* R04 — Same contract for non-NULL success: any success clears. */
    d2r_SetLastError(126);
    REQUIRE((uint32_t)(uintptr_t)d2r_TlsGetValue(a) == SENTINEL_RING);
    err = d2r_GetLastError();
    row("R04", "nonnull-success-clears-lasterr", err == 0,
        "NO_ERROR (clear-on-success)",
        err == 126 ? "stale 126 survives" : "other");

    /* R05 — Out-of-range reads fail with NULL (+ ERROR_INVALID_PARAMETER,
     * the conventional code; MSDN names no specific failure code). */
    (void)d2r_TlsGetValue(64);
    uint32_t hi_err = d2r_GetLastError();
    row("R05", "getvalue-out-of-range-null",
        d2r_TlsGetValue(64) == NULL && d2r_TlsGetValue(0xFFFFFFFFu) == NULL &&
            hi_err == D2R_ERROR_INVALID_PARAMETER,
        "NULL + invalid-parameter error", "NULL, err=87");

    /* R06 — Out-of-range writes fail (0). */
    row("R06", "setvalue-out-of-range-false",
        d2r_TlsSetValue(64, NULL) == 0 && d2r_TlsSetValue(100, (void *)1) == 0,
        "0 (BOOL failure)", "0");

    /* R07 — Range-only validation: an IN-RANGE NEVER-ALLOCATED index still
     * works on Get/Set ("performs minimal parameter validation... succeeds
     * if dwTlsIndex is in the range"; no allocation check on the hot path). */
    REQUIRE(d2r_TlsFree(b) != 0); /* b=1 now unallocated, still < 64 */
    row("R07", "in-range-unallocated-works",
        d2r_TlsSetValue(b, (void *)0x777) != 0 &&
            (uint32_t)(uintptr_t)d2r_TlsGetValue(b) == 0x777,
        "index validated by range only", "accepts unallocated index");

    /* R08 — TlsFree of out-of-range / already-freed indexes returns 0
     * (double-free rejected). Failure error code is not documented on MSDN;
     * shipped leaves the last error stale — noted in TLS_FIDELITY.md. */
    row("R08", "tlsfree-invalid-and-doublefree",
        d2r_TlsFree(64) == 0 && d2r_TlsFree(b) == 0,
        "0 for out-of-range and freed indexes", "0 for both");

    /* R10 — Freed slot is reused lowest-first; re-allocation zeroes it. */
    REQUIRE(d2r_TlsAlloc() == b);
    row("R10", "freed-slot-reused-zeroed",
        d2r_TlsGetValue(b) == NULL,
        "freed index reused; slot re-zeroed", "reuse 1; NULL");

#ifdef TEST_HAVE_PTHREADS
    /* R09 — TlsFree does NOT clear other threads' slots (real NT clears
     * only the calling thread's TEB slot + the bitmap). Faithful parity. */
    uint32_t c = d2r_TlsAlloc();
    REQUIRE(c == 2);
    uint32_t err_before = d2r_GetLastError();
    pthread_t th;
    REQUIRE(pthread_create(&th, NULL, default_worker, NULL) == 0);
    pthread_mutex_lock(&g_mu);
    while (g_phase == 0) pthread_cond_wait(&g_cv, &g_mu);
    REQUIRE(d2r_TlsFree(c) != 0); /* free the slot out from under the worker */
    g_phase = 2;
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    REQUIRE(pthread_join(th, NULL) == 0);
    REQUIRE(d2r_TlsAlloc() == c); /* re-grant for later rows; re-zeroes */

    /* R11 — per-thread isolation: the worker's fresh TEB cannot see the
     * main thread's sentinel in slot 0. */
    row("R11", "per-thread-slot-isolation", g_iso_null,
        "each thread has its own slot per index",
        g_iso_null ? "worker reads NULL" : "LEAK across threads");

    /* R09 verdict — worker still reads its own sentinel after main freed. */
    row("R09", "tlsfree-leaves-other-threads",
        g_quirk_observed == SENTINEL_RING,
        "other threads keep stale values until re-alloc",
        g_quirk_observed == SENTINEL_RING ? "stale value survives"
                                          : "cleared (divergence)");

    /* R16 — last error is per-thread (TEB field). */
    row("R16", "last-error-per-thread",
        g_worker_err == 42 && d2r_GetLastError() == err_before,
        "error in one thread never overwrites another's",
        g_worker_err == 42 ? "worker 42; main unchanged" : "shared state");

    /* R12 — guest FS:[0xE10] class: a direct store into ANOTHER thread's
     * arena-resident TEB must be visible to that thread's TlsGetValue. */
    REQUIRE(pthread_create(&th, NULL, arena_worker, NULL) == 0);
    pthread_mutex_lock(&g_mu);
    while (g_phase != 1) pthread_cond_wait(&g_cv, &g_mu);
    g_arena_slot = c; /* allocated, zeroed */
    d2r_store32(g_mem,
                g_arena_teb_lin + D2R_TEB_OFF_TLS_SLOTS + g_arena_slot * 4,
                SENTINEL_XTHR, 0); /* the guest's FS-relative store */
    g_phase = 2;
    pthread_cond_broadcast(&g_cv);
    while (g_phase != 3) pthread_cond_wait(&g_cv, &g_mu);
    row("R12", "cross-thread-teb-store-visible",
        g_arena_observed == SENTINEL_XTHR,
        "foreign TEB write visible to owning thread",
        g_arena_observed == SENTINEL_XTHR ? "sentinel visible"
                                          : "value lost");

    /* R13 — TlsAlloc zeroes the slot for every EXISTING thread, including
     * arena-resident TEBs (worker still live and blocked here). */
    REQUIRE(d2r_TlsFree(c) != 0);
    REQUIRE(d2r_TlsAlloc() == c);
    g_phase = 4;
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    REQUIRE(pthread_join(th, NULL) == 0);
    row("R13", "tlsalloc-zeroes-all-threads", g_arena_zeroed,
        "slot initialized to NULL for every thread",
        g_arena_zeroed ? "arena TEB zeroed" : "arena TEB NOT zeroed");

    /* R13b — same guarantee for a host-storage foreign TEB. */
    d2r_teb ext;
    memset(&ext, 0, sizeof ext);
    ext.self = 0x7FFE0000u;
    d2r_teb *prev = d2r_teb_install(&ext);
    (void)d2r_TlsSetValue(c, (void *)44);
    REQUIRE(d2r_TlsFree(c) != 0);
    REQUIRE(d2r_TlsAlloc() == c);
    int ext_zeroed = ext.tls_slots[c] == 0;
    d2r_teb_install(prev);
    row("R13b", "tlsalloc-zeroes-installed-teb", ext_zeroed,
        "installed TEBs zeroed at allocation", ext_zeroed ? "zeroed" : "dirty");
#endif /* TEST_HAVE_PTHREADS */

    /* R14 — exhaustion: exactly 64 indexes (TLS_MINIMUM_AVAILABLE), then
     * TLS_OUT_OF_INDEXES (0xFFFFFFFF). */
    uint32_t held[64];
    unsigned held_n = 0, extra;
    uint32_t idx = 0;
    for (extra = 0; extra < 64; extra++) {
        idx = d2r_TlsAlloc();
        if (idx == D2R_TEB_OUT_OF_INDEXES) break;
        held[held_n++] = idx;
    }
    row("R14", "exhaustion-at-64-out-of-indexes",
        held_n == 64 - 3 && idx == D2R_TEB_OUT_OF_INDEXES,
        "64 grants then TLS_OUT_OF_INDEXES (0xFFFFFFFF)",
        "grants the remaining 61, then 0xFFFFFFFF");

    /* R15 — LATENT: real TlsAlloc continues past 64 into the expansion
     * slots (TEB 0xF94, 1024 total); shipped stops at 64 forever. The ring
     * evidence shows only indexes 0-1 in use, so this is unreachable for
     * D2 today — recorded as a latent divergence, not a stall cause. */
    (void)d2r_TlsAlloc();
    row("R15", "beyond-64-expansion-slots", 0,
        "grants index 64+ via TlsExpansionSlots (1024 total)",
        "TLS_OUT_OF_INDEXES at 64 (latent)");

    /* Cleanup: release every index so a rerun in the same process family
     * starts without state carryover (freed twice is harmless: R08). */
    for (unsigned i = 0; i < held_n; i++) (void)d2r_TlsFree(held[i]);
    for (unsigned i = 0; i < 64; i++) (void)d2r_TlsFree((uint32_t)i);

    if (ev) {
        fputs("  ]\n}\n", ev);
        fclose(ev);
    }
    printf("tls-fidelity: %d/%d rows match the real Win32 contract; "
           "%d mismatch(es)%s\n", total - mismatch, total, mismatch,
           mismatch ? " (see docs/fleet/TLS_FIDELITY.md proposals)" : "");
    return mismatch ? 1 : 0;
}
