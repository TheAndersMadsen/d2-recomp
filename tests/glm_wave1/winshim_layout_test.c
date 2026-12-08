/* tests/glm_wave1/winshim_layout_test.c — Win32 layout regressions for
 * three independently measured shim defects (see docs/reversing/glm/
 * WINSHIM_FIXES.md):
 *
 *   1. GetSystemTime/GetLocalTime must write exactly the documented
 *      SYSTEMTIME: 8 WORD members = 16 bytes (minwinbase.h). Checked
 *      with canaries after the struct and with the struct placed at the
 *      end of a mapped page, so a 32-byte write traps on the guard page.
 *   2. GetModuleFileNameA truncation: the copy is nSize-1 chars + NUL,
 *      the return value is nSize and the last error is
 *      ERROR_INSUFFICIENT_BUFFER (libloaderapi docs).
 *   3. VirtualQuery on foreign mappings (main stack, PE image) must
 *      round BaseAddress down to the 4 KiB page (memoryapi docs), keep a
 *      meaningful AllocationBase and report exact page-granular regions.
 *      The runtime's one-page system allocations (main TEB, PEB, CPUID
 *      page, worker TEB slots) are adjacent separate mappings; neither
 *      AllocationBase nor RegionSize may merge across them.
 *
 * Everything goes through the real shim bodies over the production
 * 4 GiB arena (guarded loads/stores, trap hook). Standalone main; link
 * with runtime/src/winshim.c + runtime/src/address_space.c.
 *
 * KNOWN_DEVIATION(...) pins current shim answers that are NOT the Win32
 * contract (documented in WINSHIM_FIXES.md "Remaining approximations").
 * They are counted separately: a later fix that flips one is progress,
 * not a regression — update the pin together with the doc.
 *
 * Exit status: 0 pass, 1 failure, 77 skipped (no 4 GiB arena on this
 * host — NOT a pass; nothing was verified).
 */
#include "d2r/address_space.h"
#include "d2r/winshim.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;
static int checks;

#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* same as CHECK, but the pinned answer is a documented deviation from the
 * Win32 contract rather than the contract itself */
static int deviations;
#define KNOWN_DEVIATION(cond)                                                \
    do {                                                                     \
        deviations++;                                                        \
        CHECK(cond);                                                         \
    } while (0)

static int g_traps;
static void count_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    g_traps++;
}

/* Foreign scratch band: [0x00500000, 0x00503000) — below the heap band
 * (0x00C00000) and outside every vm band the shim allocates from. */
#define SCRATCH   0x00500000u
#define SCRATCH_2 0x00502000u
#define SCRATCH_3 0x00502000u /* last mapped page: [0x502000, 0x503000) */

/* Main-thread stack band per docs/reversing/LOADER.md §2:
 * [0x00200000, 0x00300000), initial ESP 0x002FF000. */
#define STACK_LO 0x00200000u
#define STACK_HI 0x00300000u

static uint32_t mbi32(d2r_memory *mem, uint32_t mbi, uint32_t off) {
    return d2r_load32(mem, mbi + off, 0);
}

/* CreateThread is never called here; winshim's trampoline requires the
 * dispatcher-supplied hook to exist at link time. */
uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter) {
    (void)start_address;
    (void)parameter;
    return 0;
}

static uint16_t st16(d2r_memory *mem, uint32_t st, unsigned word) {
    return d2r_load16(mem, st + 2u * word, 0);
}

static void fill(d2r_memory *mem, uint32_t at, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(mem, at + i, v, 0);
}

static int all_bytes(d2r_memory *mem, uint32_t at, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++)
        if (d2r_load8(mem, at + i, 0) != v) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* 1. SYSTEMTIME is 16 bytes                                           */
/* ------------------------------------------------------------------ */

static void check_systemtime_fields(d2r_memory *mem, uint32_t st) {
    /* Documented member ranges (minwinbase.h): wYear 1601..30827,
     * wMonth 1..12, wDayOfWeek 0..6, wDay 1..31, wHour 0..23,
     * wMinute 0..59, wSecond 0..59, wMilliseconds 0..999. */
    CHECK(st16(mem, st, 0) >= 1601 && st16(mem, st, 0) <= 30827);
    CHECK(st16(mem, st, 1) >= 1 && st16(mem, st, 1) <= 12);
    CHECK(st16(mem, st, 2) <= 6);
    CHECK(st16(mem, st, 3) >= 1 && st16(mem, st, 3) <= 31);
    CHECK(st16(mem, st, 4) <= 23);
    CHECK(st16(mem, st, 5) <= 59);
    CHECK(st16(mem, st, 6) <= 59);
    CHECK(st16(mem, st, 7) <= 999);
}

static void test_systemtime_layout(d2r_memory *mem) {
    /* canary window: struct at SCRATCH+16 inside a 64-byte 0xCA frame */
    fill(mem, SCRATCH, 64, 0xCA);
    uint32_t st = SCRATCH + 16;
    d2r_GetSystemTime(mem, st);
    check_systemtime_fields(mem, st);
    CHECK(all_bytes(mem, st + 16, 16, 0xCA)); /* nothing past the struct */

    fill(mem, SCRATCH, 64, 0x5A);
    d2r_GetLocalTime(mem, st);
    check_systemtime_fields(mem, st);
    CHECK(all_bytes(mem, st + 16, 16, 0x5A));

    /* GetSystemTime and GetLocalTime must agree on the calendar part
     * (same clock read, at most a timezone offset apart). */
    uint32_t a = SCRATCH, b = SCRATCH + 32;
    d2r_GetSystemTime(mem, a);
    d2r_GetLocalTime(mem, b);
    int64_t ya = st16(mem, a, 0), yb = st16(mem, b, 0);
    CHECK(ya - yb <= 1 && yb - ya <= 1); /* year differs by at most 1 */

    /* page boundary: the struct occupies the last 16 bytes of the last
     * mapped page; the next page is guard space, so the old 32-byte
     * write trapped 16 times while the fixed one writes nothing there */
    uint32_t tail = SCRATCH_3 + 0x1000u - 16u; /* 0x502FF0 */
    CHECK(tail >= SCRATCH_3);
    int before = g_traps;
    d2r_GetSystemTime(mem, tail);
    CHECK(g_traps == before); /* exactly 16 bytes, all inside the page */
    check_systemtime_fields(mem, tail);
    before = g_traps;
    d2r_GetLocalTime(mem, tail);
    CHECK(g_traps == before);
    check_systemtime_fields(mem, tail);

    /* FILETIME neighbour writes exactly 8 bytes (regression guard) */
    fill(mem, SCRATCH, 32, 0xC3);
    d2r_GetSystemTimeAsFileTime(mem, SCRATCH + 8);
    CHECK(all_bytes(mem, SCRATCH + 16, 16, 0xC3));
}

/* ------------------------------------------------------------------ */
/* 2. GetModuleFileNameA truncation contract                           */
/* ------------------------------------------------------------------ */

static void test_module_filename(d2r_memory *mem) {
    static const char path[] = "/games/d2/Game.exe"; /* strlen 18 */
    uint32_t buf = SCRATCH + 0x40;
    uint32_t canary = buf + 0x40;
    d2r_shim_set_module_path(path);

    /* success: length without the NUL, error untouched */
    d2r_SetLastError(0);
    fill(mem, buf, 0x48, 0xEE);
    CHECK(d2r_GetModuleFileNameA(mem, D2R_MODULE_HANDLE, buf, 260) == 18);
    CHECK(d2r_load8(mem, buf + 18, 0) == 0);
    CHECK(d2r_GetLastError() == 0);
    CHECK(all_bytes(mem, canary, 8, 0xEE));
    /* NULL module = the executable image, same contract */
    CHECK(d2r_GetModuleFileNameA(mem, 0, buf, 260) == 18);

    /* exact fit (nSize == len + 1): not truncated, no error */
    d2r_SetLastError(0);
    CHECK(d2r_GetModuleFileNameA(mem, 0, buf, 19) == 18);
    CHECK(d2r_load8(mem, buf + 18, 0) == 0);
    CHECK(d2r_GetLastError() == 0);

    /* truncated: copy is nSize-1 chars + NUL, return is nSize, last
     * error ERROR_INSUFFICIENT_BUFFER (documented; XP keeps the last
     * error at ERROR_SUCCESS — callers must key off the return) */
    fill(mem, buf, 0x48, 0xEE);
    d2r_SetLastError(0);
    CHECK(d2r_GetModuleFileNameA(mem, 0, buf, 8) == 8);
    CHECK(d2r_load8(mem, buf + 7, 0) == 0);
    for (int i = 0; i < 7; i++)
        CHECK(d2r_load8(mem, buf + (uint32_t)i, 0) == (uint8_t)path[i]);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK(all_bytes(mem, canary, 8, 0xEE)); /* no overrun past the copy */

    /* nSize 1: only the NUL fits, still returns nSize */
    d2r_SetLastError(0);
    CHECK(d2r_GetModuleFileNameA(mem, 0, buf, 1) == 1);
    CHECK(d2r_load8(mem, buf, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);

    /* nSize 0: returns 0 (documented XP behaviour) */
    CHECK(d2r_GetModuleFileNameA(mem, 0, buf, 0) == 0);

    /* bad module handle: 0 + ERROR_INVALID_PARAMETER */
    d2r_SetLastError(0);
    CHECK(d2r_GetModuleFileNameA(mem, 0xDEAD, buf, 16) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
}

/* ------------------------------------------------------------------ */
/* 3. VirtualQuery page rounding on foreign mappings                   */
/* ------------------------------------------------------------------ */

static void test_virtualquery_foreign(d2r_memory *mem) {
    uint32_t mbi = SCRATCH + 0x80;
    /* the shell maps the main stack [0x200000, 0x300000) RW as a
     * foreign (non-shim-managed) mapping — reproduce that exactly */
    CHECK(d2r_mem_is_free(mem, STACK_LO, STACK_HI - STACK_LO));
    CHECK(d2r_mem_map(mem, STACK_LO, STACK_HI - STACK_LO,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    /* mid-page query: BaseAddress is the PAGE, AllocationBase the
     * mapping base (0x2F0000/0x2FF000 vs the documented 0x2FF000 was
     * the measured defect) */
    CHECK(d2r_VirtualQuery(mem, 0x002FF123u, mbi, D2R_MBI_SIZE) ==
          (int)D2R_MBI_SIZE);
    CHECK(mbi32(mem, mbi, 0) == 0x002FF000u);  /* BaseAddress: page    */
    CHECK(mbi32(mem, mbi, 4) == STACK_LO);     /* AllocationBase       */
    CHECK(mbi32(mem, mbi, 8) == D2R_PAGE_READWRITE);
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);     /* one committed page   */
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_COMMIT);
    CHECK(mbi32(mem, mbi, 20) == D2R_PAGE_READWRITE);
    CHECK(mbi32(mem, mbi, 24) == D2R_MEM_PRIVATE);

    /* exact page start and last byte of the same page */
    CHECK(d2r_VirtualQuery(mem, 0x002FF000u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x002FF000u);
    CHECK(d2r_VirtualQuery(mem, 0x002FFFFFu, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x002FF000u);

    /* bottom of the stack: whole mapping is one committed region */
    CHECK(d2r_VirtualQuery(mem, STACK_LO + 0x23u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == STACK_LO);
    CHECK(mbi32(mem, mbi, 4) == STACK_LO);
    CHECK(mbi32(mem, mbi, 12) == STACK_HI - STACK_LO);

    /* free space below the stack: MEM_FREE, no allocation, exact run */
    CHECK(d2r_VirtualQuery(mem, 0x001FF123u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x001FF000u);
    CHECK(mbi32(mem, mbi, 4) == 0);            /* undefined when free  */
    CHECK(mbi32(mem, mbi, 8) == 0);
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);     /* stops at the stack   */
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_FREE);
    CHECK(mbi32(mem, mbi, 20) == D2R_PAGE_NOACCESS);
    CHECK(mbi32(mem, mbi, 24) == 0);

    /* partially decommitted stack: state flips at the page boundary */
    CHECK(d2r_mem_unmap(mem, 0x002F0000u, 0xF000u) == 0);
    CHECK(d2r_VirtualQuery(mem, 0x002FE123u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x002FE000u);
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_FREE);
    CHECK(d2r_VirtualQuery(mem, 0x002FF123u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x002FF000u);
    /* KNOWN DEVIATION: Win32 answers the reservation base 0x200000. The
     * arena keeps no allocation record for foreign ranges (decommitted ==
     * unmapped == free), so the shim reports the start of the contiguous
     * committed run, which here is the page itself. */
    KNOWN_DEVIATION(mbi32(mem, mbi, 4) == 0x002FF000u);
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_COMMIT);
    CHECK(d2r_mem_map(mem, 0x002F0000u, 0xF000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0); /* restore */

    /* a shim reservation above the stack bounds free-space runs */
    uint32_t r = d2r_VirtualAlloc(mem, 0x00310000u, 0x10000u,
                                  D2R_MEM_RESERVE, D2R_PAGE_READWRITE);
    CHECK(r == 0x00310000u);
    CHECK(d2r_VirtualQuery(mem, 0x00305123u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x00305000u);
    CHECK(mbi32(mem, mbi, 12) == 0xB000u); /* [0x305000, 0x310000) */
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_FREE);
    CHECK(d2r_VirtualFree(mem, r, 0, D2R_MEM_RELEASE) == 1);

    /* shim-managed regions keep their vm-branch answers (regression):
     * system-picked reserve+commit, query inside -> committed RW */
    uint32_t v = d2r_VirtualAlloc(mem, 0, 0x20000u,
                                  D2R_MEM_RESERVE | D2R_MEM_COMMIT,
                                  D2R_PAGE_READWRITE);
    CHECK(v != 0);
    CHECK(d2r_VirtualQuery(mem, v + 0x1234u, mbi, D2R_MBI_SIZE) > 0);
    /* KNOWN DEVIATION: Win32 answers BaseAddress v+0x1000 (the queried
     * page) and RegionSize 0x1F000; the managed branch reports the whole
     * committed piece from its start. Inconsistent with the foreign
     * branch above, which rounds to the page. */
    KNOWN_DEVIATION(mbi32(mem, mbi, 0) == v);
    KNOWN_DEVIATION(mbi32(mem, mbi, 12) == 0x20000u);
    CHECK(mbi32(mem, mbi, 4) == v);
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_COMMIT);
    CHECK(d2r_VirtualFree(mem, v, 0, D2R_MEM_RELEASE) == 1);
    CHECK(d2r_VirtualQuery(mem, v, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_FREE);
    CHECK(mbi32(mem, mbi, 4) == 0);

    /* buffer too small: fails with ERROR_INVALID_PARAMETER */
    d2r_SetLastError(0);
    CHECK(d2r_VirtualQuery(mem, 0x002FF123u, mbi, 27) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
}

/* ------------------------------------------------------------------ */
/* 4. One-page system allocations are not merged with neighbours       */
/* ------------------------------------------------------------------ */

/* Addresses the runtime maps as separate one-page allocations (mirrors of
 * dispatch.h D2R_MAIN_TEB / D2R_PEB, cpu.h D2R_CPUID_PAGE and winshim.c's
 * worker TEB slots, D2R_TEB_FIRST descending; docs/reversing/LOADER.md
 * §2). Not included directly: cpu.h needs unsigned __int128. */
#define MAIN_TEB   0x7FFDE000u
#define PEB        0x7FFDF000u
#define CPUID_PAGE 0x7FFE1000u
#define TEB_SLOT0  0x7FFD4000u
#define TEB_SLOT1  0x7FFD3000u
#define TEB_SLOT2  0x7FFD2000u
#define TEB_LOWEST 0x7FDD5000u /* slot 511 */

static void expect_one_page_alloc(d2r_memory *mem, uint32_t mbi,
                                  uint32_t page) {
    CHECK(d2r_VirtualQuery(mem, page + 0x10u, mbi, D2R_MBI_SIZE) ==
          (int)D2R_MBI_SIZE);
    CHECK(mbi32(mem, mbi, 0) == page);       /* BaseAddress              */
    CHECK(mbi32(mem, mbi, 4) == page);       /* own AllocationBase       */
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);   /* region ends at its page  */
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_COMMIT);
}

static void test_virtualquery_system_pages(d2r_memory *mem) {
    uint32_t mbi = SCRATCH + 0x80;
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;

    /* dispatch.c d2r_thread_setup_main: main TEB and PEB, two separate
     * adjacent d2r_mem_map calls */
    CHECK(d2r_mem_map(mem, MAIN_TEB, 0x1000u, rw) == 0);
    CHECK(d2r_mem_map(mem, PEB, 0x1000u, rw) == 0);
    expect_one_page_alloc(mem, mbi, MAIN_TEB); /* no run into the PEB    */
    expect_one_page_alloc(mem, mbi, PEB);      /* not AllocationBase=TEB */

    /* cpu.c CPUID page, with an unrelated foreign page mapped directly
     * below it (0x7FFE0000) so the boundary is the only thing splitting */
    CHECK(d2r_mem_map(mem, CPUID_PAGE - 0x1000u, 0x1000u, rw) == 0);
    CHECK(d2r_mem_map(mem, CPUID_PAGE, 0x1000u, rw) == 0);
    expect_one_page_alloc(mem, mbi, CPUID_PAGE);
    CHECK(d2r_VirtualQuery(mem, CPUID_PAGE - 0xFF0u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == CPUID_PAGE - 0x1000u);
    CHECK(mbi32(mem, mbi, 12) == 0x1000u);   /* stops at the CPUID page  */

    /* winshim teb_slot_take: worker TEBs at 0x7FFD4000, 0x7FFD3000, ...
     * each its own one-page d2r_mem_map */
    CHECK(d2r_mem_map(mem, TEB_SLOT0, 0x1000u, rw) == 0);
    CHECK(d2r_mem_map(mem, TEB_SLOT1, 0x1000u, rw) == 0);
    CHECK(d2r_mem_map(mem, TEB_SLOT2, 0x1000u, rw) == 0);
    expect_one_page_alloc(mem, mbi, TEB_SLOT0); /* not slot 1's base     */
    expect_one_page_alloc(mem, mbi, TEB_SLOT1); /* neither neighbour     */
    expect_one_page_alloc(mem, mbi, TEB_SLOT2); /* no run into slot 1    */
    /* lowest slot: a foreign page right below it stays a separate run */
    CHECK(d2r_mem_map(mem, TEB_LOWEST - 0x2000u, 0x3000u, rw) == 0);
    CHECK(d2r_VirtualQuery(mem, TEB_LOWEST - 0x2000u, mbi,
                           D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 4) == TEB_LOWEST - 0x2000u);
    CHECK(mbi32(mem, mbi, 12) == 0x2000u);   /* stops below slot 511     */
    expect_one_page_alloc(mem, mbi, TEB_LOWEST);
    /* page just above slot 0 is outside the slot range: an ordinary
     * foreign mapping there merges downward only until slot 0 */
    CHECK(d2r_mem_map(mem, TEB_SLOT0 + 0x1000u, 0x2000u, rw) == 0);
    CHECK(d2r_VirtualQuery(mem, TEB_SLOT0 + 0x1800u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == TEB_SLOT0 + 0x1000u);
    CHECK(mbi32(mem, mbi, 4) == TEB_SLOT0 + 0x1000u);
    CHECK(mbi32(mem, mbi, 12) == 0x2000u);
    expect_one_page_alloc(mem, mbi, TEB_SLOT0);

    /* KNOWN DEVIATION: two ordinary adjacent foreign mappings made by
     * separate d2r_mem_map calls are indistinguishable (no allocation
     * record) and are reported as one allocation and one region. Win32
     * would answer AllocationBase 0x00602000 and RegionSize 0x1000. */
    CHECK(d2r_mem_map(mem, 0x00600000u, 0x2000u, rw) == 0);
    CHECK(d2r_mem_map(mem, 0x00602000u, 0x1000u, rw) == 0);
    CHECK(d2r_VirtualQuery(mem, 0x00602010u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x00602000u);
    KNOWN_DEVIATION(mbi32(mem, mbi, 4) == 0x00600000u);
    CHECK(d2r_VirtualQuery(mem, 0x00600010u, mbi, D2R_MBI_SIZE) > 0);
    KNOWN_DEVIATION(mbi32(mem, mbi, 12) == 0x3000u);

    /* KNOWN DEVIATION: foreign Protect is always PAGE_READWRITE, even for
     * a page the arena maps read-only (no per-page protection query). */
    CHECK(d2r_mem_protect(mem, 0x00600000u, 0x1000u, D2R_PROT_READ) == 0);
    CHECK(d2r_VirtualQuery(mem, 0x00600010u, mbi, D2R_MBI_SIZE) > 0);
    KNOWN_DEVIATION(mbi32(mem, mbi, 20) == D2R_PAGE_READWRITE);
}

/* Flat (calloc fallback) backend: same page rounding, legacy 64 KiB
 * AllocationBase estimate, whole-space committed run. */
static void test_virtualquery_flat(void) {
    d2r_memory *mem = d2r_mem_create_flat(0x00100000u);
    CHECK(mem != NULL);
    if (!mem) return;
    uint32_t mbi = 0x00010000u;
    CHECK(d2r_VirtualQuery(mem, 0x00012345u, mbi, D2R_MBI_SIZE) > 0);
    CHECK(mbi32(mem, mbi, 0) == 0x00012000u); /* page, not 64 KiB      */
    /* KNOWN DEVIATION: the flat backend has no allocation metadata; the
     * AllocationBase is the legacy 64 KiB-granularity estimate. */
    KNOWN_DEVIATION(mbi32(mem, mbi, 4) == 0x00010000u);
    CHECK(mbi32(mem, mbi, 12) == 0x00100000u - 0x00012000u);
    CHECK(mbi32(mem, mbi, 16) == D2R_MEM_COMMIT);
    CHECK(mbi32(mem, mbi, 24) == D2R_MEM_PRIVATE);
    d2r_mem_destroy(mem);
}

int main(void) {
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) {
        fprintf(stderr, "winshim_layout_test: SKIP (exit 77, not a pass): "
                        "no 4 GiB arena on this host\n");
        return 77;
    }
    d2r_mem_set_trap(mem, count_trap, NULL);
    CHECK(d2r_mem_map(mem, SCRATCH, 0x3000u,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    test_systemtime_layout(mem);
    test_module_filename(mem);
    test_virtualquery_foreign(mem);
    test_virtualquery_system_pages(mem);

    d2r_mem_destroy(mem);
    test_virtualquery_flat();

    printf("winshim_layout_test: %d checks (%d pinned known deviations), "
           "%d failures, %d traps\n",
           checks, deviations, failures, g_traps);
    return failures ? 1 : 0;
}
