/* Authored public-API range checks; no game data or network I/O. */
#include "d2r/address_space.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned queries, traps;
static void trap_counter(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    traps++;
}
static void query(const d2r_memory *mem, uint32_t a, uint32_t n,
                  int prot, int expected) {
    unsigned before = traps;
    assert(d2r_mem_can_access(mem, a, n, prot) == expected);
    assert(traps == before);
    queries++;
}
static void legacy(int flat, uint32_t size) {
    d2r_memory *m = flat ? d2r_mem_create_flat(size) : d2r_mem_create(size);
    assert(m);
    d2r_mem_set_trap(m, trap_counter, NULL);
    query(m, 0, size, D2R_PROT_READ | D2R_PROT_WRITE, 1);
    query(m, size, 0, D2R_PROT_READ, 1);
    query(m, size, 1, D2R_PROT_READ, 0);
    query(m, size + 1, 0, D2R_PROT_READ, 0);
    query(m, UINT32_MAX, 2, D2R_PROT_WRITE, 0);
    if (size) {
        query(m, size - 1, 1, D2R_PROT_WRITE, 1);
        query(m, size - 1, 2, D2R_PROT_WRITE, 0);
        query(m, 0, 1, D2R_PROT_EXEC, 0);
        assert(d2r_mem_host_ptr(m, size, 0) == NULL);
    }
    assert(d2r_mem_destroy(m) == 0);
}
int main(void) {
    const uint32_t a = 0x10000u;
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    query(NULL, 0, 0, 0, 0);
    query(NULL, 0, 1, D2R_PROT_READ, 0);
    legacy(0, 0); legacy(1, 0);
    legacy(0, 0x1001); legacy(1, 0x1001);
    d2r_memory *m = d2r_mem_reserve();
    assert(m); /* This lane requires the production arena; no silent skip. */
    d2r_mem_set_trap(m, trap_counter, NULL);
    query(m, a, 0, rw, 1);
    query(m, a, 1, 0, 0);
    query(m, a, 1, rw, 0);
    query(m, UINT32_MAX, 0, rw, 1);
    assert(d2r_mem_map(m, a, 0x4000, rw) == 0);
    d2r_store32(m, a, 0x12345678, 0);
    /* Exhaust every valid requested mask against every committed mask. */
    for (int have = 1; have <= (int)D2R_PROT_MASK; have++) {
        assert(d2r_mem_protect(m, a + 0x1000, 0x1000, have) == 0);
        for (int need = 0; need <= (int)D2R_PROT_MASK; need++) {
            query(m, a + 0x1000, 0x1000, need, (have & need) == need);
            query(m, a + 0xfff, 2, need,
                  (have & need) == need && (rw & need) == need);
            query(m, a, 0x3000, need,
                  (have & need) == need && (rw & need) == need);
        }
    }
    query(m, a, 1, 8, 0);
    query(m, a, 0, -1, 0);
    query(m, a, 1, D2R_PROT_READ | 8, 0);
    assert(d2r_mem_protect(m, a + 0x1000, 0x1000, D2R_PROT_WRITE) == 0);
    query(m, a + 0x1000, 1, D2R_PROT_WRITE, 1);
    assert(d2r_mem_host_ptr(m, a + 0x1000, 1) == NULL);
    assert(d2r_mem_is_mapped(m, a + 0x1000, 1));
    assert(d2r_mem_unmap(m, a + 0x1000, 0x1000) == 0);
    query(m, a, 0x1000, rw, 1);
    query(m, a + 0xfff, 2, D2R_PROT_READ, 0);
    query(m, a, 0x3000, 0, 0); /* Mapped endpoints, unmapped middle. */
    assert(d2r_mem_map(m, a + 0x1000, 0x1000, rw) == 0);
    query(m, a, 0x3000, rw, 1);
    assert(d2r_load32(m, a, 0) == 0x12345678);
    assert(d2r_mem_map(m, 0xfffff000u, 0x1000, rw) == 0);
    query(m, UINT32_MAX, 1, rw, 1);
    query(m, UINT32_MAX, 2, rw, 0);
    query(m, 0xfffff000u, 0x1000, rw, 1);
    query(m, 0xfffff000u, 0x1001, rw, 0);
    query(m, 2, UINT32_MAX, rw, 0);
    query(m, 1, UINT32_MAX, rw, 0); /* Fits 4GiB, includes guard pages. */
    assert(traps == 0);
    assert(d2r_mem_destroy(m) == 0);
    printf("memory_access: PASS (%u nontrapping queries)\n", queries);
    return 0;
}
