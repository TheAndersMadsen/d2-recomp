/* d2r/cpu_test.c — standalone self-test for the emulated CPU context.
 * Auto-built by `make runtime` linking cpu.c + address_space.c. */
#include "d2r/cpu.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_traps;

static void counting_trap(const char *what, uint32_t pc, void *user) {
    (void)what;
    (void)pc;
    (void)user;
    g_traps++;
}

static uint32_t hits;
static void test_target_fn(d2r_cpu *c) {
    (void)c;
    hits++;
}

static int g_mtraps, g_mwrites;
static uint32_t g_last_maddr;
static void mem_counting_trap(const d2r_trap_info *t, void *user) {
    (void)user;
    g_mtraps++;
    g_mwrites += t->is_write;
    g_last_maddr = t->addr;
}

static uint32_t misses, last_miss;
static void miss_hook(d2r_cpu *c, uint32_t target, uint32_t pc) {
    (void)c;
    (void)pc;
    misses++;
    last_miss = target;
}

static int g_hook_result;
static int test_hook(d2r_cpu *c, void *user) {
    (void)c;
    ++*(int *)user;
    return g_hook_result;
}

int main(void) {
    d2r_cpu cpu;
    memset(&cpu, 0, sizeof cpu);
    cpu.mem = d2r_mem_create(0x00100000u);
    assert(cpu.mem);
    d2r_cpu_set_trap(counting_trap, NULL);

    /* aliasing: put EAX, read AL/AH/AX; put AH, AL intact */
    d2r_reg_put(&cpu, 0, 4, 0x12345678u);
    assert(d2r_reg_get(&cpu, 0, 1) == 0x78);          /* AL */
    assert(d2r_reg_get(&cpu, 1, 1) == 0x56);          /* AH */
    assert(d2r_reg_get(&cpu, 0, 2) == 0x5678);        /* AX */
    d2r_reg_put(&cpu, 1, 1, 0xAB);                    /* AH = 0xAB */
    assert(d2r_reg_get(&cpu, 0, 4) == 0x1234AB78u);
    d2r_reg_put(&cpu, 0, 1, 0xCD);                    /* AL: low byte only */
    assert(d2r_reg_get(&cpu, 0, 4) == 0x1234ABCDu);
    /* 8-byte register slice */
    d2r_reg_put(&cpu, 0x3F0, 8, 0x0102030405060708ull);
    assert(d2r_reg_get(&cpu, 0x3F4, 4) == 0x01020304u); /* high half, LE */
    /* 10-byte buffer (ST0 style) */
    uint8_t ten[10];
    for (int i = 0; i < 10; i++) ten[i] = (uint8_t)(i * 17 + 1);
    d2r_reg_putbuf(&cpu, 0x220, ten, 10);
    uint8_t back[10] = {0};
    d2r_reg_getbuf(&cpu, 0x220, back, 10);
    assert(memcmp(back, ten, 10) == 0);
    /* flags are 1-byte registers in the same file */
    d2r_reg_put(&cpu, 0x200, 1, 1); /* CF */
    assert(d2r_reg_get(&cpu, 0x200, 1) == 1);

    /* out-of-range register access traps and is safe */
    g_traps = 0;
    assert(d2r_reg_get(&cpu, D2R_REG_FILE_SIZE - 1u, 4) == 0);
    assert(g_traps == 1);
    /* x87 / XMM block above 0x1000 is inside the file */
    d2r_reg_put(&cpu, 0x10A2, 2, 0x3800);                 /* FPUStatusWord */
    assert(d2r_reg_get(&cpu, 0x10A2, 2) == 0x3800);
    d2r_u128 x = ((d2r_u128)0x1122334455667788ull << 64) | 0x99AABBCCDDEEFF00ull;
    d2r_reg_put128(&cpu, 0x13C0, 16, x);                  /* XMM7 */
    assert(d2r_reg_get128(&cpu, 0x13C0, 16) == x);
    assert(d2r_reg_get(&cpu, 0x13C8, 8) == 0x1122334455667788ull);
    assert(g_traps == 1);

    /* ram access, including 64-bit composition */
    d2r_store(cpu.mem, 0x1000, 8, 0x0112233445566778ull, 0);
    assert(d2r_load32(cpu.mem, 0x1000, 0) == 0x45566778u);
    assert(d2r_load32(cpu.mem, 0x1004, 0) == 0x01122334u);
    assert(d2r_load(cpu.mem, 0x1000, 8, 0) == 0x0112233445566778ull);
    assert(d2r_load(cpu.mem, 0x1000, 2, 0) == 0x6778);
    uint8_t wide[10];
    d2r_loadbuf(cpu.mem, 0x1000, wide, 10, 0);
    assert(wide[0] == 0x78 && wide[4] == 0x34 && wide[7] == 0x01);
    d2r_storebuf(cpu.mem, 0x1010, ten, 10, 0);
    memset(wide, 0, sizeof wide);
    d2r_loadbuf(cpu.mem, 0x1010, wide, 10, 0);
    assert(memcmp(wide, ten, 10) == 0);

    /* multi-part accesses never wrap into low memory; they fault through
     * the arena's memory-trap hook (as a read or a write of 0xFFFFFFFF) */
    d2r_mem_set_trap(cpu.mem, mem_counting_trap, NULL);
    g_traps = 0;
    g_mtraps = g_mwrites = 0;
    d2r_store(cpu.mem, 0x10, 4, 0xA5A5A5A5u, 0);
    assert(d2r_load(cpu.mem, 0xFFFFFFFCu, 8, 0) == 0 && g_traps == 1);
    d2r_store(cpu.mem, 0xFFFFFFFEu, 8, 0, 0);
    assert(g_traps == 2 && d2r_load32(cpu.mem, 0x10, 0) == 0xA5A5A5A5u);
    {
        uint8_t w16[16];
        d2r_loadbuf(cpu.mem, 0xFFFFFFF8u, w16, 16, 0);
        d2r_storebuf(cpu.mem, 0xFFFFFFF8u, w16, 16, 0);
        (void)d2r_load128(cpu.mem, 0xFFFFFFFAu, 10, 0);
        assert(g_traps == 5);
    }
    assert(g_mtraps == 5 && g_mwrites == 2 && g_last_maddr == 0xFFFFFFFFu);
    g_traps = 0;

    /* sext / popcount / lzcount */
    assert(d2r_sext(0x80, 1) == (uint64_t)(int64_t)-128);
    assert(d2r_sext(0x1234, 2) == 0x1234);
    assert(d2r_popcount(0, 4) == 0);
    assert(d2r_popcount(0xFFFFFFFFu, 4) == 32);
    assert(d2r_popcount(0xFF, 1) == 8);
    assert(d2r_popcount(0x1FF, 1) == 8); /* width-limited */
    assert(d2r_lzcount(0, 4) == 32);
    assert(d2r_lzcount(1, 4) == 31);
    assert(d2r_lzcount(0x80000000u, 4) == 0);
    assert(d2r_lzcount(0x80, 1) == 0);

    /* division family */
    g_traps = 0;
    assert(d2r_div(10, 3, 4, 0) == 3);
    assert(d2r_rem(10, 3, 4, 0) == 1);
    assert(d2r_div(0xFFFFFFFEu, 3, 4, 0) == 0x55555554u);
    assert((uint32_t)d2r_sdiv(0xFFFFFFFEu, 3, 4, 0) == 0u); /* -2 / 3 = 0 */
    assert((uint32_t)d2r_srem(0xFFFFFFFEu, 3, 4, 0) == 0xFFFFFFFEu); /* -2%3 */
    assert(d2r_sdiv(0x80000000u, 0xFFFFFFFFu, 4, 0) == 0x80000000u);
    assert(d2r_srem(0x80000000u, 0xFFFFFFFFu, 4, 0) == 0);
    assert(d2r_sdiv(0x8000000000000000ull, 0xFFFFFFFFFFFFFFFFull, 8, 0) ==
           0x8000000000000000ull);
    (void)d2r_div(1, 0, 4, 0x42);
    assert(g_traps == 1);
    (void)d2r_srem(1, 0, 8, 0x42);
    assert(g_traps == 2);

    /* float bit plumbing round-trip */
    assert(d2r_f2bits(d2r_bits2f(0x3F800000u)) == 0x3F800000u); /* 1.0f */
    assert(d2r_d2bits(d2r_bits2d(0x3FF0000000000000ull)) ==
           0x3FF0000000000000ull);                              /* 1.0  */
    assert(d2r_trunc_d(-2.9) == -2);
    assert(d2r_trunc_f(7.9f) == 7);
    assert(d2r_trunc_d(1e300) == INT64_MAX);
    assert(d2r_trunc_d(0.0 / 0.0) == 0);                        /* NaN */

    /* 128-bit ram + sext128 + popcount128 */
    d2r_store128(cpu.mem, 0x2000, 16, x, 0);
    assert(d2r_load128(cpu.mem, 0x2000, 16, 0) == x);
    assert(d2r_load128(cpu.mem, 0x2000, 10, 0) == (x & (((d2r_u128)1 << 80) - 1)));
    assert(d2r_sext128(0x80, 1) == ~(d2r_u128)0x7F);
    assert(d2r_popcount128(~(d2r_u128)0, 16) == 128);

    /* x87 80-bit <-> double */
    const double samples[] = {0.0, 1.0, -2.5, 3.141592653589793, 1e-310,
                              -1e300, 4.9e-324, 1.0 / 3.0};
    for (unsigned i = 0; i < sizeof samples / sizeof samples[0]; i++) {
        assert(d2r_f80_to_d(d2r_d_to_f80(samples[i])) == samples[i]);
    }
    /* 1.0 = exponent 0x3FFF, mantissa 0x8000000000000000 */
    assert(d2r_d_to_f80(1.0) ==
           (((d2r_u128)0x3FFFu << 64) | 0x8000000000000000ull));
    /* -0.0 keeps its sign; inf survives; NaN stays NaN */
    assert(d2r_d2bits(d2r_f80_to_d(d2r_d_to_f80(-0.0))) == 1ull << 63);
    assert(d2r_f80_to_d(d2r_d_to_f80(1.0 / 0.0)) == 1.0 / 0.0);
    {
        double n = d2r_f80_to_d(d2r_d_to_f80(0.0 / 0.0));
        assert(n != n);
    }
    /* 64-bit mantissa rounds to nearest-even into 53 bits */
    d2r_u128 one_plus_half_ulp = ((d2r_u128)0x3FFFu << 64) |
                                 (0x8000000000000000ull | 0x400ull);
    assert(d2r_f80_to_d(one_plus_half_ulp) == 1.0);         /* tie -> even */
    assert(d2r_f80_to_d(one_plus_half_ulp + 1) > 1.0);      /* above tie   */

    /* rounding-control modes (x87 RC / MXCSR RC) */
    assert(d2r_round_mode(2.5, 0) == 2.0 && d2r_round_mode(3.5, 0) == 4.0);
    assert(d2r_round_mode(-2.5, 0) == -2.0 && d2r_round_mode(-2.6, 0) == -3.0);
    assert(d2r_round_mode(-2.5, 1) == -3.0 && d2r_round_mode(2.1, 2) == 3.0);
    assert(d2r_round_mode(-2.9, 3) == -2.0);
    assert(d2r_d2bits(d2r_round_mode(-0.4, 0)) == 1ull << 63); /* -0 */
    d2r_cpu_init(&cpu, cpu.mem);
    assert(d2r_reg_get(&cpu, D2R_REG_FPUCW, 2) == 0x027F);
    assert(d2r_x87_round(&cpu, 1.5) == 2.0);
    d2r_reg_put(&cpu, D2R_REG_FPUCW, 2, 0x0E7F);             /* RC = chop */
    assert(d2r_x87_round(&cpu, 1.9) == 1.0);                 /* _ftol path */
    assert(d2r_sse_round(&cpu, 0.5) == 0.0);
    assert(d2r_fscale(3.0, 4.7) == 48.0);
    assert(d2r_fscale(1.0, -1075.0) == 0.0);

    /* CPUID block lives in the production arena */
    {
        d2r_cpu pc;
        d2r_cpu_init(&pc, d2r_mem_reserve());
        assert(pc.mem);
        uint32_t a = d2r_cpuid(&pc, 0, 0x10);
        assert(d2r_load32(pc.mem, a, 0) == 1);
        assert(d2r_load32(pc.mem, a + 4, 0) == 0x756E6547u);  /* "Genu" */
        uint32_t b = d2r_cpuid(&pc, 1, 0x10);
        assert(b != a && (d2r_load32(pc.mem, b + 8, 0) & (1u << 23)) == 0);
        d2r_mem_destroy(pc.mem);
    }
    d2r_lock_begin();
    d2r_lock_begin();          /* abandoned bracket: same thread re-enters */
    d2r_lock_end();
    d2r_lock_end();            /* unowned end is a no-op */
    d2r_lock_begin();
    g_traps = 0;
    d2r_trap("inside a LOCK bracket", 0);   /* releases the lock */
    assert(g_traps == 1);
    d2r_lock_begin();          /* would spin forever if still held */
    d2r_lock_end();
    assert(d2r_rdtsc() != 0);

    /* dispatch through a target table */
    const d2r_target table[] = {{0x00401000u, test_target_fn}};
    d2r_set_targets(table, 1);
    assert(d2r_find_target(0x00401000u) == &table[0]);
    assert(d2r_find_target(0x00401004u) == NULL);
    d2r_dispatch(&cpu, 0x00401000u, 0x1234);
    assert(hits == 1);
    g_traps = 0;
    d2r_dispatch(&cpu, 0x00402000u, 0x1235); /* unknown -> trap */
    assert(g_traps == 1);
    g_traps = 0;
    d2r_call_extern(&cpu, 0x00403000u, 0x1236); /* extern -> trap */
    assert(g_traps == 1);
    assert(d2r_nearest_target(0x00401234u) == &table[0]);
    assert(d2r_nearest_target(0x00400000u) == NULL);
    /* unresolved hook gets misses from both dispatch and call_extern */
    d2r_set_unresolved_hook(miss_hook);
    g_traps = 0;
    d2r_dispatch(&cpu, 0x00402000u, 0x1235);
    d2r_call_extern(&cpu, 0x00403000u, 0x1236);
    d2r_call_extern(&cpu, 0x00401000u, 0x1237);          /* table wins */
    assert(misses == 2 && last_miss == 0x00403000u && g_traps == 0);
    assert(hits == 2);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);

    /* host hooks on lifted functions (build_game.py --guest-hook) */
    d2r_guest_hook_reset();
    assert(d2r_guest_hook_calls(0x00401000u) == 0);
    assert(d2r_guest_hook_run(0x00401000u, &cpu) == 0);      /* wrapper, no hook */
    assert(d2r_guest_hook_calls(0x00401000u) == 1);
    int hook_seen = 0;
    assert(d2r_guest_hook_set(0x00401000u, test_hook, &hook_seen) == 0);
    g_hook_result = 1;
    assert(d2r_guest_hook_run(0x00401000u, &cpu) == 1 && hook_seen == 1);
    g_hook_result = 0;                                       /* declined: lifted body runs */
    assert(d2r_guest_hook_run(0x00401000u, &cpu) == 0 && hook_seen == 2);
    assert(d2r_guest_hook_set(0x00401000u, NULL, NULL) == 0);
    assert(d2r_guest_hook_run(0x00401000u, &cpu) == 0 && hook_seen == 2);
    assert(d2r_guest_hook_calls(0x00401000u) == 4);
    for (uint32_t i = 1; i < D2R_GUEST_HOOK_MAX; i++)         /* the table is small */
        assert(d2r_guest_hook_set(0x00500000u + i, test_hook, &hook_seen) == 0);
    assert(d2r_guest_hook_set(0x00600000u, test_hook, &hook_seen) == -1);
    assert(d2r_guest_hook_run(0x00600000u, &cpu) == 0);      /* and a full one declines */
    assert(d2r_guest_hook_set(0x00600000u, NULL, NULL) == 0); /* clearing the unknown is fine */
    assert(d2r_guest_hook_set(0, test_hook, &hook_seen) == -1);
    d2r_guest_hook_reset();
    assert(d2r_guest_hook_calls(0x00401000u) == 0);

    d2r_mem_destroy(cpu.mem);
    puts("runtime cpu: PASS");
    return 0;
}
