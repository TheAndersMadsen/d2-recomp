/* Authored host/guest boundary check; works with native 4K and 16K pages. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/fp80.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <unistd.h>

static unsigned traps;
static void trap(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    ++traps;
}
int main(void) {
    d2r_memory *m = d2r_mem_reserve();
    assert(m && d2r_mem_is_arena(m));
    d2r_mem_set_trap(m, trap, NULL);
    assert(d2r_mem_map(m, 0x10000, 0x8000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    void *p = d2r_mem_host_ptr(m, 0x10000, 1);
    assert(p);
    /* Report, do not require, a host pointer above 4 GiB. */
    printf("arena: host_page=%ld high_host_pointer=%d\n", sysconf(_SC_PAGESIZE), (uintptr_t)p > UINT32_MAX);
    d2r_store32(m, 0x13fff, UINT32_C(0xabcdef12), 0);
    assert(d2r_load32(m, 0x13fff, 0) == UINT32_C(0xabcdef12));
    assert(d2r_mem_protect(m, 0x10000, 0x1000, D2R_PROT_READ) == 0);
    d2r_store8(m, 0x11001, 0x55, 0);
    d2r_store8(m, 0x10000, 0xaa, 0);
    assert(traps == 1 && d2r_load8(m, 0x10000, 0) == 0);
    assert(d2r_mem_unmap(m, 0x10000, 0x1000) == 0);
    assert(d2r_load8(m, 0x11001, 0) == 0x55);
    assert(d2r_mem_map(m, 0x10000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    assert(d2r_load8(m, 0x10000, 0) == 0);
    assert(d2r_load8(m, 0x11001, 0) == 0x55);
    assert(d2r_mem_map(m, 0xfffff000u, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store8(m, UINT32_MAX, 0x42, 0);
    assert(d2r_load8(m, UINT32_MAX, 0) == 0x42);
    (void)d2r_load32(m, UINT32_MAX - 1, 0);
    assert(traps == 2);
    uint8_t unaligned[20] = {0};
    d2r_le_put(unaligned + 1, 8, UINT64_C(0xfedcba9876543210));
    assert(d2r_le_get(unaligned + 1, 8) == UINT64_C(0xfedcba9876543210));
    /* 1 + 2^-63 cannot fit in Apple long double; integer fp80 retains it. */
    d2r_fp80 exact = d2r_fp80_make(0, D2R_FP80_BIAS, UINT64_C(0x8000000000000001));
    d2r_fp80_store(exact, unaligned + 1);
    d2r_fp80 back = d2r_fp80_load(unaligned + 1);
    assert(back.sig == exact.sig && back.se == exact.se);
    assert(d2r_mem_destroy(m) == 0);
    puts("arena: PASS unaligned, 16K-neighbor-compatible protections, top guest byte, fp80 storage");
    return 0;
}
