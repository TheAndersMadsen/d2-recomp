/* Authored microbenchmark, no game bytes. Link unchanged address_space.c,
 * cpu.c, dispatch.c, pe_image.c, winshim.c with -pthread -lm, no LTO.
 * Only the boot_slot.calls operation is modeled, not the boot trace ring.
 * Each timed sample has a three-second process watchdog. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define REQUIRE(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)
#define N 2000000u
#define CONCURRENT_N 100000u
#define ROUNDS 9u
static atomic_ulong slot_calls;
/* Separate externally visible noinline functions retain an identical authored
 * body and prevent folding the result into a constant across dispatch calls. */
__attribute__((noinline)) uint32_t d2r_bench_body(d2r_cpu *c, const uint32_t *a) {
    (void)c; return a[0] * 1664525u + 1013904223u;
}
__attribute__((noinline)) uint32_t d2r_bench_none(d2r_cpu *c, const uint32_t *a) {
    return d2r_bench_body(c, a);
}
__attribute__((noinline)) uint32_t d2r_bench_seq(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&slot_calls, 1u);
    return d2r_bench_body(c, a);
}
__attribute__((noinline)) uint32_t d2r_bench_relaxed(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&slot_calls, 1u, memory_order_relaxed);
    return d2r_bench_body(c, a);
}
static double stamp(clockid_t clock) {
    struct timespec t; REQUIRE(clock_gettime(clock, &t) == 0);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void trap(const char *s, uint32_t pc, void *u) {
    (void)pc; (void)u; fprintf(stderr, "unexpected trap: %s\n", s); exit(1);
}
static void put16(unsigned char *p, unsigned n) {
    p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8);
}
static void put32(unsigned char *p, uint32_t n) {
    put16(p, n); put16(p + 2, n >> 16);
}
static d2r_pe_image *load_image(d2r_memory *mem, uint32_t base,
                                const char *dll) {
    /* One inert read/write section; named Step and ordinal 7 imports.
     * Preferred base equals requested base, so no relocation is needed. */
    unsigned char pe[0x600] = {0};
    pe[0] = 'M'; pe[1] = 'Z'; put32(pe + 0x3c, 0x80);
    pe[0x80] = 'P'; pe[0x81] = 'E';
    put16(pe + 0x84, 0x14c); put16(pe + 0x86, 1);
    put16(pe + 0x94, 224); put16(pe + 0x96, 0x2102);
    unsigned char *opt = pe + 0x98;
    put16(opt, 0x10b); put32(opt + 28, base);
    put32(opt + 32, 0x1000); put32(opt + 36, 0x200);
    put32(opt + 56, 0x2000); put32(opt + 60, 0x200);
    put32(opt + 92, 16); put32(opt + 104, 0x1000);
    put32(opt + 108, 40);
    unsigned char *section = pe + 0x178;
    memcpy(section, ".data", 5); put32(section + 8, 0x400);
    put32(section + 12, 0x1000); put32(section + 16, 0x400);
    put32(section + 20, 0x200); put32(section + 36, 0xc0000040);
    put32(pe + 0x200, 0x1080); put32(pe + 0x20c, 0x1060);
    put32(pe + 0x210, 0x10a0);
    REQUIRE(strlen(dll) < 32);
    strcpy((char *)pe + 0x260, dll);
    put32(pe + 0x280, 0x10c0); put32(pe + 0x284, 0x80000007);
    put32(pe + 0x2a0, 0x10c0); put32(pe + 0x2a4, 0x80000007);
    memcpy(pe + 0x2c2, "Step", 5);
    d2r_pe_image *image = NULL;
    REQUIRE(d2r_pe_load(mem, pe, sizeof pe, base, &image) == 0);
    REQUIRE(image != NULL);
    REQUIRE(d2r_dispatch_add_image(image) == 0);
    return image;
}


/* Correctness only: concurrent increments plus a live observer. Completion is
 * established by pthread_join, never by observing the relaxed counter. */
static atomic_uint finished;
static void *increment(void *unused) {
    (void)unused;
    for (unsigned i = 0; i < CONCURRENT_N; i++)
        atomic_fetch_add_explicit(&slot_calls, 1u, memory_order_relaxed);
    atomic_fetch_add_explicit(&finished, 1u, memory_order_release);
    return NULL;
}
static void concurrent_check(void) {
    pthread_t t[2];
    atomic_store(&slot_calls, 0); atomic_init(&finished, 0);
    alarm(3);
    for (unsigned i = 0; i < 2; i++) REQUIRE(pthread_create(&t[i], NULL, increment, NULL) == 0);
    unsigned long prev = 0;
    while (atomic_load_explicit(&finished, memory_order_acquire) != 2) {
        unsigned long now = atomic_load_explicit(&slot_calls, memory_order_relaxed);
        REQUIRE(now >= prev && now <= 2u * CONCURRENT_N); prev = now;
    }
    for (unsigned i = 0; i < 2; i++) REQUIRE(pthread_join(t[i], NULL) == 0);
    REQUIRE(atomic_load_explicit(&slot_calls, memory_order_relaxed) == 2u * CONCURRENT_N);
    alarm(0);
    puts("PASS concurrent relaxed increments/read/join total=200000");
}
int main(void) {
    const char *names[] = {"none", "seq_cst", "relaxed"};
    d2r_shim_fn functions[] = {d2r_bench_none, d2r_bench_seq, d2r_bench_relaxed};
    atomic_init(&slot_calls, 0);
    printf("CONFIG iterations=%u rounds=%u atomic_ulong_bytes=%zu lock_free=%d\n",
           N, ROUNDS, sizeof(slot_calls), atomic_is_lock_free(&slot_calls));
    concurrent_check();
    d2r_memory *mem = d2r_mem_reserve(); REQUIRE(mem);
    d2r_dispatch_init(mem, NULL, 0);
    d2r_cpu cpu; REQUIRE(d2r_thread_setup_main(&cpu, mem) == 0);
    d2r_cpu_set_trap(trap, NULL);
    d2r_pe_image *img = load_image(mem, 0x400000, "bench.dll");
    uint32_t thunk = d2r_load32(mem, 0x4010a0, 0);
    const uint32_t sp = D2R_MAIN_ESP - 64;
    d2r_store32(mem, sp, 0x12344321, 0);
    d2r_store32(mem, sp - 4, 0xcafefeed, 0);
    d2r_store32(mem, sp + 8, 0xfeedcafe, 0);
    for (unsigned round = 0; round < ROUNDS; round++) {
        /* Cyclic order balances each mode across first/second/third position. */
        for (unsigned pos = 0; pos < 3; pos++) {
            unsigned mode = (round + pos) % 3;
            REQUIRE(d2r_register_shim("bench.dll", "Step", functions[mode], 1,
                                     D2R_CONV_STDCALL) == 0);
            d2r_reg_put(&cpu, D2R_REG_ESP, 4, sp);
            d2r_store32(mem, sp + 4, 7, 0);
            d2r_dispatch(&cpu, thunk, 0x400000); /* bind outside timing */
            atomic_store(&slot_calls, 0);
            uint64_t before = d2r_dispatch_get_stats().shim_calls;
            uint64_t sum = 0, expected = 0;
            for (unsigned i = 0; i < N; i++)
                expected += (uint32_t)(i * 1664525u + 1013904223u);
            alarm(3);
            double w0 = stamp(CLOCK_MONOTONIC), c0 = stamp(CLOCK_PROCESS_CPUTIME_ID);
            for (unsigned i = 0; i < N; i++) {
                d2r_store32(mem, sp + 4, i, 0);
                d2r_reg_put(&cpu, D2R_REG_ESP, 4, sp);
                d2r_dispatch(&cpu, thunk, 0x400000);
                sum += d2r_reg_get(&cpu, D2R_REG_EAX, 4);
            }
            double cpu_s = stamp(CLOCK_PROCESS_CPUTIME_ID) - c0;
            double wall_s = stamp(CLOCK_MONOTONIC) - w0;
            alarm(0);
            unsigned long count = atomic_load_explicit(&slot_calls, memory_order_relaxed);
            REQUIRE(sum == expected && count == (mode ? N : 0));
            REQUIRE(d2r_dispatch_get_stats().shim_calls - before == N);
            REQUIRE(d2r_dispatch_get_stats().unresolved == 0);
            REQUIRE(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == sp + 8);
            REQUIRE(d2r_reg_get(&cpu, D2R_REG_EIP, 4) == 0x12344321);
            REQUIRE(d2r_load32(mem, sp - 4, 0) == 0xcafefeed);
            REQUIRE(d2r_load32(mem, sp + 8, 0) == 0xfeedcafe);
            REQUIRE(d2r_load32(mem, sp + 4, 0) == N - 1);
            REQUIRE(d2r_current_cpu() == NULL);
            printf("SAMPLE %u %s wall_s=%.9f cpu_s=%.9f sum=%llu count=%lu\n",
                   round, names[mode], wall_s, cpu_s, (unsigned long long)sum, count);
        }
    }
    d2r_teb_install(NULL); d2r_dispatch_shutdown();
    REQUIRE(d2r_pe_destroy(img) == 0);
    REQUIRE(d2r_mem_destroy(mem) == 0);
    puts("PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim");
    return 0;
}
