#include "apple_arena.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

/* Reserve-failure capacity ladder (MAC_FIRST_RUN gap A5, host side): when the
 * full production 4 GiB reservation fails — the unproven case is iOS without
 * the paid extended-VA entitlement — probe successively smaller anonymous
 * PROT_NONE reservations and report the largest one the host grants. This
 * measures the host only: it returns no d2r_memory, a smaller reservation is
 * NOT a bootable arena, and the check's refusal verdict is unchanged. The
 * reported capacity is the datum the first signed-device session needs to
 * choose between D2R_IOS_EXTENDED_VA and a boot-side reserve-smaller design. */
static const char *probe_capacity(char *text, size_t capacity) {
    static const struct { size_t bytes; const char *name; } ladder[] = {
        { (size_t)2 << 30, "2 GiB" },     { (size_t)1 << 30, "1 GiB" },
        { (size_t)512 << 20, "512 MiB" }, { (size_t)256 << 20, "256 MiB" },
        { (size_t)128 << 20, "128 MiB" }, { (size_t)64 << 20, "64 MiB" },
    };
    for (size_t i = 0; i < sizeof ladder / sizeof ladder[0]; i++) {
        void *probe = mmap(NULL, ladder[i].bytes, PROT_NONE,
                           MAP_PRIVATE | MAP_ANONYMOUS
#ifdef MAP_NORESERVE
                           | MAP_NORESERVE
#endif
                           , -1, 0);
        if (probe == MAP_FAILED) continue;
        munmap(probe, ladder[i].bytes);
        snprintf(text, capacity, "largest probed reservation %s", ladder[i].name);
        return text;
    }
    snprintf(text, capacity, "none (2 GiB..64 MiB all refused)");
    return text;
}

int d2r_apple_arena_check(d2r_memory **retained, char *message, size_t capacity) {
    if (!retained || *retained) return 0;
    long page = sysconf(_SC_PAGESIZE);
    errno = 0;
    d2r_memory *memory = d2r_mem_reserve();
    int saved_errno = errno;
    if (!memory) {
        char capacity_text[64];
        snprintf(message, capacity,
                 "Arena reserve failed: 4 GiB, host page=%ld, errno=%d (%s); "
                 "fallback capacity: %s — boot still needs the full 4 GiB "
                 "linear space",
                 page, saved_errno, strerror(saved_errno),
                 probe_capacity(capacity_text, sizeof capacity_text));
        return 0;
    }
    errno = 0;
    int ok = d2r_mem_map(memory, 0x10000u, 4096u, D2R_PROT_READ | D2R_PROT_WRITE) == 0;
    saved_errno = errno;
    if (ok) {
        d2r_store32(memory, 0x10000u, 0x114b2026u, 0);
        ok = d2r_load32(memory, 0x10000u, 0) == 0x114b2026u;
    }
    int released = d2r_mem_destroy(memory) == 0;
    if (!released) *retained = memory;
    snprintf(message, capacity, "Arena check: reserve=4 GiB page=%ld commit=%s release=%s errno=%d",
             page, ok ? "ok" : "failed", released ? "ok" : "failed", saved_errno);
    return ok && released;
}
