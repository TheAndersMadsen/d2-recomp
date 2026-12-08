/* kernel32_diag_adapters_test.c — authored tests for the KERNEL32
 * process/diagnostic adapters (runtime/src/kernel32_diag_adapters.c).
 *
 * No Blizzard bytes: a real 32 MiB arena hosts the guest memory; the
 * adapter bodies are pulled from the registered table and called
 * directly with crafted guest stacks (kernel32_rsrc_adapters_test.c
 * pattern). ReadProcessMemory exercises committed/uncommitted spans,
 * the partial-copy contract and the pseudo-handle gate.
 *
 * Auto-build note: the make-runtime generic rule links
 * runtime/src/kernel32_diag_adapters*.c, so this canonical test lives
 * here and runtime/src/kernel32_diag_adapters_test.c is a one-line
 * #include shim (lng/lane documented constraint). */
#include "../../runtime/src/cpu.c" /* first: carries _POSIX_C_SOURCE */
#include "../../runtime/src/pe_image.c"
#include "../../runtime/src/winshim.c"
/* dispatch.c has a file-static g_unresolved; rename its copy (rsrc
 * lane pattern). */
#define g_unresolved g_diag_dispatch_unresolved
#include "../../runtime/src/dispatch.c"
#undef g_unresolved

#include "d2r/kernel32_diag_adapters.h"

#include <stdio.h>
#include <string.h>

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

#define CHECK_STR(got, want)                                               \
    do {                                                                   \
        const char *g_ = (got), *w_ = (want);                              \
        if (!g_ || strcmp(g_, w_) != 0) {                                  \
            failed++;                                                      \
            printf("FAIL %s:%d: %s == \"%s\" (got %s)\n", __FILE__,        \
                   __LINE__, #got, w_, g_ ? g_ : "(null)");                \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

static d2r_memory *M;
static d2r_cpu     C;

static const d2r_k32diag_binding *row(const char *name) {
    uint32_t n = 0;
    const d2r_k32diag_binding *t = d2r_kernel32_diag_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(t[i].name, name) == 0) return &t[i];
    return NULL;
}

static uint32_t calln(const char *name, const uint32_t *a, uint32_t n) {
    uint32_t args[10] = {0};
    memcpy(args, a, n * sizeof args[0]);
    return row(name)->fn(&C, args);
}

/* ---- FlushInstructionCache / SetConsoleCtrlHandler ---------------- */

static void test_noops(void) {
    CHECK_EQ(row("FlushInstructionCache")->nargs, 3);
    CHECK_EQ(row("SetConsoleCtrlHandler")->nargs, 2);
    CHECK_EQ(calln("FlushInstructionCache",
                   (const uint32_t[]){0xFFFFFFFFu, 0x00400000, 0x1000}, 3),
              1);
    CHECK_EQ(calln("SetConsoleCtrlHandler",
                   (const uint32_t[]){0x00407000, 1}, 2), 1);
    CHECK_EQ(calln("SetConsoleCtrlHandler",
                   (const uint32_t[]){0, 0}, 2), 1);
}

/* ---- CreateProcessA ----------------------------------------------- */

static void test_createprocess_refused(void) {
    d2r_SetLastError(0);
    CHECK_EQ(row("CreateProcessA")->nargs, 10);
    CHECK_EQ(calln("CreateProcessA", (const uint32_t[10]){0}, 10), 0);
    CHECK_EQ(d2r_GetLastError(), 50 /* ERROR_NOT_SUPPORTED */);
    CHECK_EQ(d2r_kernel32_diag_stats().createprocess_refused, 1);
}

/* ---- ReadProcessMemory -------------------------------------------- */

#define RPM_SRC  0x01000000u
#define RPM_DST  0x01100000u
#define RPM_HOLE 0x01200000u /* left unmapped */

static void test_rpm(void) {
    uint8_t payload[0x30];
    uint8_t back[0x30];

    CHECK_EQ(row("ReadProcessMemory")->nargs, 5);
    for (uint32_t i = 0; i < sizeof payload; i++)
        payload[i] = (uint8_t)(i ^ 0x5A);
    memset(back, 0, sizeof back);
    CHECK_EQ(d2r_mem_map(M, RPM_SRC, 0x2000,
                         D2R_PROT_READ | D2R_PROT_WRITE), 0);
    CHECK_EQ(d2r_mem_map(M, RPM_DST, 0x2000,
                         D2R_PROT_READ | D2R_PROT_WRITE), 0);
    memcpy(d2r_mem_host_ptr(M, RPM_SRC, sizeof payload), payload,
           sizeof payload);

    /* full read: TRUE + bytes reported */
    CHECK_EQ(calln("ReadProcessMemory",
                   (const uint32_t[]){0xFFFFFFFFu, RPM_SRC, RPM_DST,
                                      sizeof payload,
                                      (uint32_t)(RPM_DST + 0x100)},
                   5),
              1);
    CHECK_EQ(d2r_load32(M, RPM_DST + 0x100, 0), sizeof payload);
    memcpy(back, d2r_mem_host_ptr(M, RPM_DST, sizeof payload),
           sizeof back);
    CHECK(memcmp(back, payload, sizeof payload) == 0);

    /* size 0: TRUE, zero read */
    CHECK_EQ(calln("ReadProcessMemory",
                   (const uint32_t[]){0xFFFFFFFFu, RPM_SRC, RPM_DST, 0,
                                      (uint32_t)(RPM_DST + 0x100)},
                   5),
              1);
    CHECK_EQ(d2r_load32(M, RPM_DST + 0x100, 0), 0);

    /* unreadable source: FALSE + partial copy semantics */
    d2r_SetLastError(0);
    CHECK_EQ(calln("ReadProcessMemory",
                   (const uint32_t[]){0xFFFFFFFFu, RPM_SRC, RPM_DST,
                                      0x3000,
                                      (uint32_t)(RPM_DST + 0x100)},
                   5),
              0);
    CHECK_EQ(d2r_GetLastError(), 299 /* ERROR_PARTIAL_COPY */);
    CHECK_EQ(d2r_load32(M, RPM_DST + 0x100, 0), 0x2000);

    /* other-process handle: refused, nothing written */
    d2r_SetLastError(0);
    CHECK_EQ(calln("ReadProcessMemory",
                   (const uint32_t[]){0x00001234u, RPM_SRC, RPM_DST, 4,
                                      (uint32_t)(RPM_DST + 0x100)},
                   5),
              0);
    CHECK_EQ(d2r_GetLastError(), 6 /* ERROR_INVALID_HANDLE */);
    {
        d2r_k32diag_stats s = d2r_kernel32_diag_stats();
        CHECK(s.rpm_failed >= 1);
    }
}

/* ---- FatalAppExitA (log-and-return) -------------------------------- */

static void test_fatalappexit(void) {
    const char *msg = "diag fixture fatal path";
    uint32_t addr = 0x01300000u;
    CHECK_EQ(d2r_mem_map(M, addr & ~0xFFFu, 0x1000,
                         D2R_PROT_READ | D2R_PROT_WRITE), 0);
    memcpy(d2r_mem_host_ptr(M, addr, strlen(msg) + 1), msg,
           strlen(msg) + 1);
    CHECK_EQ(row("FatalAppExitA")->nargs, 2);
    CHECK_EQ(calln("FatalAppExitA",
                   (const uint32_t[]){0, addr}, 2), 0);
    CHECK_EQ(d2r_kernel32_diag_stats().fatalappexit_logged, 1);
    /* unreadable message text: still VOID, still logs */
    CHECK_EQ(calln("FatalAppExitA",
                   (const uint32_t[]){0, RPM_HOLE}, 2), 0);
    CHECK_EQ(d2r_kernel32_diag_stats().fatalappexit_logged, 2);
}

/* ---- registration --------------------------------------------------- */

static void test_registration(void) {
    uint32_t n = 0;
    const d2r_k32diag_binding *t = d2r_kernel32_diag_table(&n);
    CHECK_EQ(n, 5);
    CHECK_STR(t[0].name, "FlushInstructionCache");
    CHECK_EQ(t[0].nargs, 3);
    CHECK_STR(t[1].name, "SetConsoleCtrlHandler");
    CHECK_EQ(t[1].nargs, 2);
    CHECK_STR(t[2].name, "FatalAppExitA");
    CHECK_EQ(t[2].nargs, 2);
    CHECK_STR(t[3].name, "CreateProcessA");
    CHECK_EQ(t[3].nargs, 10);
    CHECK_STR(t[4].name, "ReadProcessMemory");
    CHECK_EQ(t[4].nargs, 5);
    CHECK_EQ(d2r_register_kernel32_diag(), 0);
    d2r_shim_reset();
}

int main(void) {
    M = d2r_mem_reserve();
    CHECK(M != NULL);
    CHECK_EQ(d2r_thread_setup_main(&C, M), 0);

    test_noops();
    test_createprocess_refused();
    test_rpm();
    test_fatalappexit();
    test_registration();

    printf("kernel32_diag_adapters: %u checks, %u failed\n", checks,
           failed);
    d2r_mem_destroy(M);
    return failed ? 1 : 0;
}
