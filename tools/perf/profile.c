/* Bring-up counters, intentionally separate from timed builds. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

typedef struct { _Atomic(void *) fn; atomic_uint_fast64_t count; } entry;
static entry entries[32768];
static atomic_uint_fast64_t dropped;
/* Build this file WITHOUT -finstrument-functions. Non-PIE executables let nm
 * symbolize addresses, including static helpers. No async signal handler. */
void __cyg_profile_func_enter(void *fn, void *caller) {
    (void)caller;
    uint32_t start = (uint32_t)((uintptr_t)fn >> 2) & 32767u;
    for (uint32_t i = 0; i < 32768u; ++i) {
        entry *e = &entries[(start + i) & 32767u];
        void *key = atomic_load_explicit(&e->fn, memory_order_relaxed);
        if (!key) {
            atomic_compare_exchange_strong_explicit(&e->fn, &key, fn,
                                                    memory_order_relaxed, memory_order_relaxed);
            if (!key) key = fn;
        }
        if (key == fn) {
            atomic_fetch_add_explicit(&e->count, 1, memory_order_relaxed); return;
        }
    }
    atomic_fetch_add_explicit(&dropped, 1, memory_order_relaxed);
}
void __cyg_profile_func_exit(void *fn, void *caller) { (void)fn; (void)caller; }
static void report(void) {
    for (uint32_t i = 0; i < 32768u; ++i)
        if (atomic_load(&entries[i].fn))
            fprintf(stderr, "PERF_COUNT %p %" PRIuFAST64 "\n", atomic_load(&entries[i].fn), atomic_load(&entries[i].count));
    fprintf(stderr, "PERF_DROPPED %" PRIuFAST64 "\n", atomic_load(&dropped));
}
__attribute__((constructor)) static void install(void) { atexit(report); }
