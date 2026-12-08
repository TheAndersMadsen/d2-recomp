#define _POSIX_C_SOURCE 200809L
#include "apple_arena.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>

/* MAC_FIRST_RUN gap A5: the reserve-failure capacity ladder. The wrap lane
 * (Linux, like D2R_RESOURCE_TEST_WRAP) forces the production reserve to fail
 * and proves the check still refuses while reporting the largest probed
 * reservation; the unwrapped positive leg pins the success message the
 * portability docs quote verbatim. */
#ifdef D2R_ARENA_TEST_WRAP
static int fail_reserve;
static size_t refuse_maps_at; /* refuse mmap(len >= refuse_maps_at) when nonzero */
d2r_memory *__real_d2r_mem_reserve(void);
void *__real_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t offset);
d2r_memory *__wrap_d2r_mem_reserve(void) {
    if (fail_reserve) return NULL;
    return __real_d2r_mem_reserve();
}
void *__wrap_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t offset) {
    if (refuse_maps_at && len >= refuse_maps_at) return MAP_FAILED;
    return __real_mmap(addr, len, prot, flags, fd, offset);
}
#endif

int main(void) {
    d2r_memory *retained = NULL;
    char message[512] = {0};
    /* Positive control: the real 4 GiB probe passes with the pinned format. */
    assert(d2r_apple_arena_check(&retained, message, sizeof message) == 1);
    assert(strstr(message, "Arena check: reserve=4 GiB"));
    assert(!retained);
#ifdef D2R_ARENA_TEST_WRAP
    /* Production reserve fails and 2 GiB/1 GiB are refused too: the ladder
     * must engage, land on 512 MiB, and the check must STILL refuse. */
    fail_reserve = 1; refuse_maps_at = (size_t)1 << 30;
    message[0] = 0;
    assert(!d2r_apple_arena_check(&retained, message, sizeof message));
    assert(!retained);
    assert(strstr(message, "Arena reserve failed: 4 GiB"));
    assert(strstr(message, "errno="));
    assert(strstr(message, "fallback capacity: largest probed reservation 512 MiB"));
    assert(!strstr(message, "commit="));
    /* Exhausted ladder: every probed size down to 64 MiB refused. */
    fail_reserve = 1; refuse_maps_at = (size_t)64 << 20;
    message[0] = 0;
    assert(!d2r_apple_arena_check(&retained, message, sizeof message));
    assert(!retained);
    assert(strstr(message, "fallback capacity: none (2 GiB..64 MiB all refused)"));
    fail_reserve = 0; refuse_maps_at = 0;
#endif
    return 0;
}
