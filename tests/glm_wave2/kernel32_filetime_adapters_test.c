/* kernel32_filetime_adapters_test.c — authored tests for the KERNEL32
 * file-timestamp adapters (runtime/src/kernel32_filetime_adapters.c +
 * the winshim d2r_GetFileTime/d2r_SetFileTime bodies).
 *
 * No Blizzard bytes: the fixture file is created and removed through
 * the winshim host API in the process sandbox root; the guest side is
 * a real arena/CPU pair and the adapters come from the registered
 * table (kernel32_diag_adapters_test.c pattern). GetFileTime is pinned
 * against the host wall-clock window (the write-time value MUST fall
 * between the moments before and after the file was created).
 *
 * Auto-build note: the generic make runtime rule links
 * runtime/src/kernel32_filetime_adapters*.c; the canonical test lives
 * here with a one-line shim in runtime/src (lane-documented pattern). */
#include "../../runtime/src/cpu.c" /* first: carries _POSIX_C_SOURCE */
#include "../../runtime/src/pe_image.c"
#include "../../runtime/src/winshim.c"
#define g_unresolved g_k32ft_dispatch_unresolved
#include "../../runtime/src/dispatch.c"
#undef g_unresolved

#include "d2r/kernel32_filetime_adapters.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static unsigned checks;
static unsigned failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            failed++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

#define CHECK_EQ(got, want)                                                \
    do {                                                                   \
        uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want);              \
        if (g_ != w_) {                                                    \
            failed++;                                                      \
            printf("FAIL %s:%d: %s == %u (got %u)\n", __FILE__,            \
                   __LINE__, #got, w_, g_);                                \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

static d2r_memory *M;
static d2r_cpu     C;

/* FILETIME is 100 ns ticks since 1601-01-01. */
#define FT_EPOCH_DELTA  116444736000000000ull
#define FT_PER_SECOND   10000000ull

static uint64_t ft_ticks(const uint32_t ft[2]) {
    return (uint64_t)ft[0] | ((uint64_t)ft[1] << 32);
}

static uint64_t host_window_lo, host_window_hi;

static const d2r_k32ft_binding *row(const char *name) {
    uint32_t n = 0;
    const d2r_k32ft_binding *t = d2r_kernel32_filetime_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(t[i].name, name) == 0) return &t[i];
    return NULL;
}

static uint32_t calln(const char *name, const uint32_t *a, uint32_t n) {
    uint32_t args[4] = {0};
    memcpy(args, a, n * sizeof args[0]);
    return row(name)->fn(&C, args);
}

/* ---- GetFileTime over a real fixture file -------------------------- */

#define FT_SCRATCH 0x00A00000u /* guest FILETIME outputs */
#define FT_NAME    "k32ft_fixture.tmp"

static void test_getfiletime(uint32_t handle) {
    uint32_t creation[2] = {1, 1}, access[2] = {1, 1}, write_[2] = {1, 1};
    uint64_t ticks;

    CHECK_EQ(row("GetFileTime")->nargs, 4);
    CHECK_EQ(calln("GetFileTime",
                   (const uint32_t[]){handle, FT_SCRATCH, FT_SCRATCH + 8,
                                      FT_SCRATCH + 16},
                   4),
              1);
    {
        const uint8_t *p = d2r_mem_host_ptr(M, FT_SCRATCH, 24);
        CHECK(p != NULL);
        creation[0] = (uint32_t)p[0] | (uint32_t)p[1] << 8 |
                      (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        creation[1] = (uint32_t)p[4] | (uint32_t)p[5] << 8 |
                      (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
        access[0] = (uint32_t)p[8] | (uint32_t)p[9] << 8 |
                    (uint32_t)p[10] << 16 | (uint32_t)p[11] << 24;
        access[1] = (uint32_t)p[12] | (uint32_t)p[13] << 8 |
                    (uint32_t)p[14] << 16 | (uint32_t)p[15] << 24;
        write_[0] = (uint32_t)p[16] | (uint32_t)p[17] << 8 |
                    (uint32_t)p[18] << 16 | (uint32_t)p[19] << 24;
        write_[1] = (uint32_t)p[20] | (uint32_t)p[21] << 8 |
                    (uint32_t)p[22] << 16 | (uint32_t)p[23] << 24;
    }
    /* the write time must fall inside the host wall-clock window */
    ticks = ft_ticks(write_);
    CHECK(ticks / FT_PER_SECOND >= host_window_lo);
    CHECK(ticks / FT_PER_SECOND <= host_window_hi);
    /* documented deviation: creation reports the write time */
    CHECK(ft_ticks(creation) == ticks);
    /* access is a real POSIX stamp from the same file */
    CHECK(ft_ticks(access) / FT_PER_SECOND >= host_window_lo);
}

/* ---- errors --------------------------------------------------------- */

static void test_errors(uint32_t good_handle) {
    const uint32_t BAD = 63; /* inside the table bound, never used */

    /* unknown handle: FALSE + ERROR_INVALID_HANDLE, outputs untouched */
    d2r_SetLastError(0);
    CHECK_EQ(calln("GetFileTime",
                   (const uint32_t[]){BAD, FT_SCRATCH, FT_SCRATCH + 8,
                                      FT_SCRATCH + 16},
                   4),
              0);
    CHECK_EQ(d2r_GetLastError(), 6);
    d2r_SetLastError(0);
    CHECK_EQ(calln("SetFileTime",
                   (const uint32_t[]){BAD, FT_SCRATCH, FT_SCRATCH + 8,
                                      FT_SCRATCH + 16},
                   4),
              0);
    CHECK_EQ(d2r_GetLastError(), 6);

    /* NULL timestamps on a good handle: still success */
    CHECK_EQ(calln("SetFileTime", (const uint32_t[]){good_handle, 0, 0, 0},
                   4),
              1);
    CHECK_EQ(calln("GetFileTime",
                   (const uint32_t[]){good_handle, 0, 0, 0}, 4),
              1);

    /* unreadable guest timestamp pointer: ERROR_NOACCESS (998) */
    d2r_SetLastError(0);
    CHECK_EQ(calln("SetFileTime",
                   (const uint32_t[]){good_handle, 0xDEAD0000u,
                                      FT_SCRATCH, FT_SCRATCH + 8},
                   4),
              0);
    CHECK_EQ(d2r_GetLastError(), 998);
}

/* ---- SetFileTime validated no-op ------------------------------------ */

static void test_setfiletime(uint32_t handle) {
    CHECK_EQ(row("SetFileTime")->nargs, 4);
    CHECK_EQ(calln("SetFileTime",
                   (const uint32_t[]){handle, FT_SCRATCH, FT_SCRATCH + 8,
                                      FT_SCRATCH + 16},
                   4),
              1);
    /* nothing persisted: a re-read still shows the host window */
    test_getfiletime(handle);
}

/* ---- registration ----------------------------------------------------- */

static void test_registration(void) {
    uint32_t n = 0;
    const d2r_k32ft_binding *t = d2r_kernel32_filetime_table(&n);
    CHECK_EQ(n, 2);
    CHECK(strcmp(t[0].name, "GetFileTime") == 0 && t[0].nargs == 4);
    CHECK(strcmp(t[1].name, "SetFileTime") == 0 && t[1].nargs == 4);
    CHECK_EQ(d2r_register_kernel32_filetime(), 0);
    d2r_shim_reset();
}

int main(void) {
    time_t t0, t1;
    uint32_t handle;

    M = d2r_mem_reserve();
    CHECK(M != NULL);
    CHECK_EQ(d2r_thread_setup_main(&C, M), 0);
    CHECK_EQ(d2r_mem_map(M, FT_SCRATCH & ~0xFFFu, 0x1000,
                         D2R_PROT_READ | D2R_PROT_WRITE), 0);

    t0 = time(NULL);
    handle = d2r_CreateFileA(FT_NAME, D2R_GENERIC_WRITE, 0,
                             D2R_CREATE_ALWAYS, 0);
    t1 = time(NULL);
    CHECK(handle != 0xFFFFFFFFu && handle != 0);
    host_window_lo = (uint64_t)t0 + FT_EPOCH_DELTA / FT_PER_SECOND;
    host_window_hi = (uint64_t)t1 + FT_EPOCH_DELTA / FT_PER_SECOND;

    if (handle != 0xFFFFFFFFu && handle) {
        test_getfiletime(handle);
        test_errors(handle);
        test_setfiletime(handle);
        CHECK_EQ(d2r_CloseHandle(handle), 1);
    }

    test_registration();

    /* remove the fixture (sandbox root; best effort) */
    remove(FT_NAME);

    printf("kernel32_filetime_adapters: %u checks, %u failed\n", checks,
           failed);
    d2r_mem_destroy(M);
    return failed ? 1 : 0;
}
