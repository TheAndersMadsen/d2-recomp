/* tests/claude_wave4/kernel32_process_test.c — acceptance test for
 * d2r_register_kernel32_process().
 *
 * Everything is the production code: raw winshim.c, dispatch.c, cpu.c,
 * pe_image.c, address_space.c and the adapters. The only synthetic parts are
 * the guest (an in-memory PE that imports the adapted APIs, plus the
 * deliberately unadapted imports) and the
 * import-contract table, which is authored here independently of the adapter
 * source and installed with d2r_dispatch_set_contracts(), so the dispatcher
 * itself rejects any adapter whose nargs/convention disagrees with the
 * recorded stack width. Guest calls are made the way lifted code makes them:
 * push dwords right to left, push a return address, d2r_dispatch() to the
 * synthetic thunk address, then check EAX, EIP and ESP (ESP == value before
 * the pushes proves the stdcall pop width).
 *
 * Build/run: see docs/reversing/adapters/KERNEL32_PROCESS.md.
 *   --dump   print "dll name stack_bytes conv" for every registration (the
 *            doc's catalogue cross-check consumes this) and exit. */
#define _POSIX_C_SOURCE 200809L

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_process_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* ---- trap capture: cpu-level (d2r_trap) and arena-level ------------------- */
static int  ncpu_traps, nmem_traps;
static char first_cpu_trap[512], last_cpu_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (ncpu_traps++ == 0) snprintf(first_cpu_trap, sizeof first_cpu_trap, "%s", what);
    snprintf(last_cpu_trap, sizeof last_cpu_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *i, void *user) {
    (void)i; (void)user;
    nmem_traps++;
}

/* ---- the synthetic guest PE ------------------------------------------------ */
typedef struct { const char *dll, *name; uint32_t stack_bytes; } imp_t;

/* The contract table: stack_bytes as recorded in
 * metadata/win32-import-contracts.json, written out by hand.
 * GetCurrentThread, GetCurrentThreadId, Sleep (kernel32_sync lane) and
 * GetSystemInfo (kernel32_memory lane) are deliberately absent: this lane
 * does not register them, and their ABI is covered where they are owned. */
static const imp_t IMPORTS[] = {
    {"KERNEL32.dll", "GetCurrentProcess", 0},
    {"KERNEL32.dll", "GetCurrentProcessId", 0},
    {"KERNEL32.dll", "GetVersion", 0},
    {"KERNEL32.dll", "GetVersionExA", 4},
    {"KERNEL32.dll", "GetStartupInfoA", 4},
    {"KERNEL32.dll", "GetTickCount", 0},
    {"KERNEL32.dll", "QueryPerformanceCounter", 4},
    {"KERNEL32.dll", "QueryPerformanceFrequency", 4},
    {"KERNEL32.dll", "GetSystemTimeAsFileTime", 4},
    {"KERNEL32.dll", "GetSystemTime", 4},
    {"KERNEL32.dll", "GetLocalTime", 4},
    {"KERNEL32.dll", "GetTimeZoneInformation", 4},
    {"KERNEL32.dll", "SystemTimeToFileTime", 8},
    {"KERNEL32.dll", "FileTimeToSystemTime", 8},
    {"KERNEL32.dll", "FileTimeToLocalFileTime", 8},
    {"KERNEL32.dll", "CompareFileTime", 8},
    {"KERNEL32.dll", "ExitProcess", 4},
    {"KERNEL32.dll", "TerminateProcess", 8},
    {"KERNEL32.dll", "GetExitCodeProcess", 8},
    /* deliberately unadapted: must trap as "no registered shim" */
    {"KERNEL32.dll", "CreateProcessA", 40},
    {"KERNEL32.dll", "DuplicateHandle", 28},
    {"WINMM.dll", "timeGetTime", 0},
};
#define NIMP (sizeof IMPORTS / sizeof IMPORTS[0])

#define BASE  0x00400000u
#define RDATA 0x2000u
#define K32_OFT 0x100u
#define K32_IAT 0x200u
#define MM_OFT  0x300u
#define MM_IAT  0x310u
#define NAMES   0x400u

static uint8_t pe[0x1800];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x3C);          /* import dir */
    static const struct { const char *n; uint32_t va, raw, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x60000020u}, {".rdata", RDATA, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, i ? 0x1000 : 0x200);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                                 /* .rdata file offset */
    memcpy(pe + r + 0x40, "KERNEL32.dll", 13);
    memcpy(pe + r + 0x50, "WINMM.dll", 10);
    /* descriptors {OFT, 0, 0, Name, FT} x2 + terminator */
    p32(r + 0, RDATA + K32_OFT); p32(r + 12, RDATA + 0x40); p32(r + 16, RDATA + K32_IAT);
    p32(r + 20, RDATA + MM_OFT); p32(r + 32, RDATA + 0x50); p32(r + 36, RDATA + MM_IAT);
    uint32_t np = NAMES, k = 0, m = 0;
    for (size_t i = 0; i < NIMP; i++) {
        uint32_t hn = RDATA + np;                       /* hint(2) + name */
        memcpy(pe + r + np + 2, IMPORTS[i].name, strlen(IMPORTS[i].name) + 1);
        np += 2 + (uint32_t)strlen(IMPORTS[i].name) + 1;
        np = (np + 1) & ~1u;
        if (strcmp(IMPORTS[i].dll, "KERNEL32.dll") == 0) {
            p32(r + K32_OFT + 4 * k, hn); p32(r + K32_IAT + 4 * k, hn); k++;
        } else {
            p32(r + MM_OFT + 4 * m, hn); p32(r + MM_IAT + 4 * m, hn); m++;
        }
    }
    return 0x600 + 0x1000;
}

static d2r_pe_image *g_img;
static uint32_t thunk_of(const char *name) {
    uint32_t n = d2r_pe_thunk_count(g_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_img, i);
        if (strcmp(t->name, name) == 0) return t->thunk_addr;
    }
    fprintf(stderr, "test bug: no import %s\n", name);
    exit(2);
}

/* ---- guest-call plumbing --------------------------------------------------- */
static d2r_memory *g_mem;
static d2r_cpu     g_cpu;
#define BUF   0x00600000u /* RW scratch, 64 KiB                              */
#define RO    0x00610000u /* one read-only page                              */
#define RET_ADDR 0x00401006u

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

/* Call import `name` like an x86 caller: returns EAX; verifies the callee
 * popped exactly stack_bytes (ESP back to its pre-push value) and EIP. */
static int g_expect_unbound; /* next callk is a trap: the stack stays as pushed */
static uint32_t callk(const char *name, const uint32_t *args, uint32_t nargs) {
    uint32_t esp0 = esp_of(&g_cpu);
    for (uint32_t i = nargs; i-- > 0;) push(&g_cpu, args[i]);
    push(&g_cpu, RET_ADDR);
    d2r_dispatch(&g_cpu, thunk_of(name), 0x00401000u);
    uint32_t eip = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EIP, 4);
    uint32_t esp = esp_of(&g_cpu);
    if (g_expect_unbound) {
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
        return 0;
    }
    if (eip != RET_ADDR || esp != esp0) {
        fprintf(stderr, "FAIL %s: after call EIP=%08x ESP=%08x (want %08x/%08x)\n",
                name, eip, esp, RET_ADDR, esp0);
        failures++;
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    }
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}
static uint32_t call0(const char *n) { return callk(n, NULL, 0); }
static uint32_t call1(const char *n, uint32_t a) { return callk(n, &a, 1); }
static uint32_t call2(const char *n, uint32_t a, uint32_t b) {
    uint32_t v[2] = {a, b};
    return callk(n, v, 2);
}

static uint32_t ld(uint32_t a) { return d2r_load32(g_mem, a, 0); }
static uint32_t ld16(uint32_t a) { return d2r_load16(g_mem, a, 0); }
static uint8_t  ld8(uint32_t a) { return d2r_load8(g_mem, a, 0); }
static void st(uint32_t a, uint32_t v) { d2r_store32(g_mem, a, v, 0); }
static uint64_t ld64(uint32_t a) { return (uint64_t)ld(a) | ((uint64_t)ld(a + 4) << 32); }
static void st64(uint32_t a, uint64_t v) { st(a, (uint32_t)v); st(a + 4, (uint32_t)(v >> 32)); }
static void fill(uint32_t a, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(g_mem, a + i, v, 0);
}
static int all_zero(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (ld8(a + i)) return 0;
    return 1;
}
static int all_eq(uint32_t a, uint32_t n, uint8_t v) {
    for (uint32_t i = 0; i < n; i++) if (ld8(a + i) != v) return 0;
    return 1;
}

static uint64_t host_filetime_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ((uint64_t)ts.tv_sec + 11644473600ull) * 10000000ull +
           (uint64_t)ts.tv_nsec / 100u;
}
/* Sleep is the kernel32_sync lane's import now; pass time on the host side */
static void host_sleep_ms(uint32_t ms) {
    struct timespec ts = {(time_t)(ms / 1000u),
                          (long)((uint64_t)(ms % 1000u) * 1000000ull)};
    nanosleep(&ts, NULL);
}
static int64_t absdiff(uint64_t a, uint64_t b) {
    return a > b ? (int64_t)(a - b) : (int64_t)(b - a);
}

/* ---- exit-hook plumbing ------------------------------------------------------ */
static jmp_buf  exit_jmp;
static int      hook_calls;
static uint32_t hook_code;
static void longjmp_hook(uint32_t code, void *user) {
    (void)user;
    hook_calls++;
    hook_code = code;
    longjmp(exit_jmp, 1);
}
static void returning_hook(uint32_t code, void *user) {
    (void)user;
    hook_calls++;
    hook_code = code;
}

/* ---- tests ------------------------------------------------------------------- */

static void test_registry(void) {
    uint32_t n = 0;
    const d2r_kernel32_process_entry *e = d2r_kernel32_process_entries(&n);
    CHECK(n == 20);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(e[i].conv == D2R_CONV_STDCALL);
        /* the contract table above must list the same stack width */
        int found = 0;
        for (size_t j = 0; j < NIMP; j++)
            if (strcmp(IMPORTS[j].name, e[i].name) == 0 &&
                strcmp(IMPORTS[j].dll, e[i].dll) == 0) {
                found = 1;
                CHECK(IMPORTS[j].stack_bytes == 4u * e[i].nargs);
            }
        CHECK(found);
        /* no two entries bind the same import (that is another lane's job) */
        for (uint32_t j = i + 1; j < n; j++)
            CHECK(strcmp(e[i].name, e[j].name) != 0 ||
                  strcmp(e[i].dll, e[j].dll) != 0);
    }
    /* imports whose registrations moved to sibling lanes must stay out of
     * this lane's inventory (single ownership; d2r_register_shim() is
     * last-wins, so a duplicate here would silently shadow the owner) */
    static const char *moved[] = {
        "GetCurrentThread", "GetCurrentThreadId", "Sleep", /* sync lane    */
        "GetSystemInfo",                                 /* memory lane    */
    };
    for (size_t i = 0; i < sizeof moved / sizeof moved[0]; i++) {
        int found = 0;
        for (uint32_t j = 0; j < n; j++)
            if (strcmp(moved[i], e[j].name) == 0) found = 1;
        CHECK(!found);
    }
    /* the documented gaps are not registered */
    uint32_t g = 0;
    const d2r_kernel32_process_gap *gap = d2r_kernel32_process_unavailable(&g);
    CHECK(g == 4);
    for (uint32_t i = 0; i < g; i++) {
        CHECK(gap[i].reason && gap[i].reason[0]);
        for (uint32_t j = 0; j < n; j++) CHECK(strcmp(gap[i].name, e[j].name) != 0);
        /* GetThreadPriority is registered by kernel32_sync: neither a gap
         * nor a registration of this lane */
        CHECK(strcmp(gap[i].name, "GetThreadPriority") != 0);
    }
    for (uint32_t j = 0; j < n; j++) CHECK(strcmp(e[j].name, "GetThreadPriority") != 0);
}

static void test_identity_and_version(void) {
    CHECK(call0("GetCurrentProcess") == 0xFFFFFFFFu);
    CHECK(call0("GetCurrentProcessId") == (uint32_t)getpid());
    /* GetCurrentThread / GetCurrentThreadId are no longer registered here;
     * tests/glm_wave1/process_adapter_test.c proves them against the
     * kernel32_sync lane's binding through the production dispatcher. */

    uint32_t v = call0("GetVersion");
    CHECK((v & 0xFFu) == 5 && ((v >> 8) & 0xFFu) == 1);   /* 5.1 */
    CHECK((v >> 16) == 2600 && !(v & 0x80000000u));        /* NT, build 2600 */

    /* OSVERSIONINFOA: 148 bytes, nothing past it touched */
    fill(BUF, 0xAA, 0x200);
    st(BUF, 148);
    CHECK(call1("GetVersionExA", BUF) == 1);
    CHECK(ld(BUF) == 148 && ld(BUF + 4) == 5 && ld(BUF + 8) == 1 &&
          ld(BUF + 12) == 2600 && ld(BUF + 16) == 2);
    CHECK(memcmp((uint8_t *)d2r_mem_host_ptr(g_mem, BUF + 20, 16),
                 "Service Pack 3\0", 15) == 0);
    CHECK(all_zero(BUF + 35, 148 - 35));
    CHECK(all_eq(BUF + 148, 0x200 - 148, 0xAA));

    /* OSVERSIONINFOEXA: 156 bytes */
    fill(BUF, 0xAA, 0x200);
    st(BUF, 156);
    CHECK(call1("GetVersionExA", BUF) == 1);
    CHECK(ld(BUF) == 156 && ld(BUF + 4) == 5 && ld(BUF + 12) == 2600);
    CHECK(ld16(BUF + 148) == 3 && ld16(BUF + 150) == 0 &&
          ld16(BUF + 152) == 0x0100 && ld8(BUF + 154) == 1 && ld8(BUF + 155) == 0);
    CHECK(all_eq(BUF + 156, 0x200 - 156, 0xAA));

    /* wrong sizes fail without writing */
    for (uint32_t bad = 0; bad < 3; bad++) {
        uint32_t size = bad == 0 ? 0 : bad == 1 ? 147 : 160;
        fill(BUF, 0xAA, 0x200);
        st(BUF, size);
        d2r_SetLastError(0);
        CHECK(call1("GetVersionExA", BUF) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
        CHECK(all_eq(BUF + 4, 0x200 - 4, 0xAA));
    }

    /* STARTUPINFOA: cb = 68, 64 zero bytes after it, nothing past 68 */
    fill(BUF, 0xAA, 0x100);
    call1("GetStartupInfoA", BUF);
    CHECK(ld(BUF) == 68 && all_zero(BUF + 4, 64) && all_eq(BUF + 68, 0x100 - 68, 0xAA));

    /* guarded stores: a read-only destination traps, never succeeds silently
     * (GetSystemInfo's arena behavior is the kernel32_memory lane's to test) */
    nmem_traps = 0;
    call1("GetStartupInfoA", RO);
    CHECK(nmem_traps > 0);
}

static void test_ticks_and_qpc(void) {
    uint32_t t0 = call0("GetTickCount"), m0 = call0("timeGetTime");
    host_sleep_ms(30);
    uint32_t t1 = call0("GetTickCount"), m1 = call0("timeGetTime");
    CHECK(t1 - t0 >= 25 && t1 - t0 < 5000);
    CHECK(m1 - m0 >= 25 && m1 - m0 < 5000);
    CHECK((m0 - t0) < 1000u || (t0 - m0) < 1000u);   /* one clock */

    /* 64-bit out values: exactly 8 bytes written, low dword first */
    fill(BUF, 0xAA, 0x40);
    CHECK(call1("QueryPerformanceFrequency", BUF) == 1);
    uint64_t freq = ld64(BUF);
    CHECK(freq >= 1000000ull && ld(BUF + 8) == 0xAAAAAAAAu);
    fill(BUF, 0xAA, 0x40);
    CHECK(call1("QueryPerformanceCounter", BUF) == 1);
    uint64_t c0 = ld64(BUF);
    CHECK(ld(BUF + 8) == 0xAAAAAAAAu);
    /* Native and guest paths share a time basis. Re-registering the lane
     * cannot restart a counter already observed by guest code. */
    int64_t native;
    CHECK(d2r_QueryPerformanceCounter(&native) == 1);
    CHECK((uint64_t)native >= c0 && (uint64_t)native - c0 < 5ull * freq);
    CHECK(d2r_register_kernel32_process() == 0);
    host_sleep_ms(40);
    CHECK(call1("QueryPerformanceCounter", BUF) == 1);
    uint64_t c1 = ld64(BUF);
    CHECK(c1 > c0);
    uint64_t ms = (c1 - c0) * 1000ull / freq;
    CHECK(ms >= 35 && ms < 5000);
}

typedef struct { uint16_t y, mo, d, h, mi, s, ms, dow; uint64_t ft; } cal_t;
/* values computed with Python's datetime (proleptic Gregorian) */
static const cal_t CAL[] = {
    {1601,1,1,0,0,0,0,1,0x0000000000000000ULL},
    {1970,1,1,0,0,0,0,4,0x019DB1DED53E8000ULL},
    {1999,12,31,23,59,59,999,5,0x01BF53EB256D18F0ULL},
    {2000,2,29,12,34,56,789,2,0x01BF82B162C9FC50ULL},
    {2004,2,29,0,0,0,1,0,0x01C3FE56F9516710ULL},
    {2038,1,19,3,14,7,123,2,0x01E9FD1ED4B8AE30ULL},
    {2100,3,1,6,7,8,9,1,0x022F9FF3877AAD90ULL},
    {9999,12,31,23,59,59,999,5,0x24C85A5ED1C018F0ULL},
    {1752,9,14,1,2,3,4,4,0x00AA13D4735953C0ULL},
    {2026,10,7,13,5,9,250,3,0x01DD565C7B0E5620ULL},
    {30827,12,31,23,59,59,999,0xFFFF,0x7FFF35F4F06C58F0ULL}, /* dow not checked */
};

static void put_st(uint32_t a, uint32_t y, uint32_t mo, uint32_t dow, uint32_t d,
                   uint32_t h, uint32_t mi, uint32_t s, uint32_t ms) {
    uint32_t w[8] = {y, mo, dow, d, h, mi, s, ms};
    for (int i = 0; i < 8; i++) d2r_store16(g_mem, a + 2u * (uint32_t)i, (uint16_t)w[i], 0);
}
static int st_to_ft(uint32_t y, uint32_t mo, uint32_t d, uint32_t h, uint32_t mi,
                    uint32_t s, uint32_t ms, uint64_t *ft) {
    put_st(BUF + 0x100, y, mo, 99 /* ignored */, d, h, mi, s, ms);
    st64(BUF + 0x120, 0x1111111122222222ull);
    int r = (int)call2("SystemTimeToFileTime", BUF + 0x100, BUF + 0x120);
    *ft = ld64(BUF + 0x120);
    return r;
}

static void test_calendar(void) {
    for (size_t i = 0; i < sizeof CAL / sizeof CAL[0]; i++) {
        const cal_t *k = &CAL[i];
        uint64_t ft;
        CHECK(st_to_ft(k->y, k->mo, k->d, k->h, k->mi, k->s, k->ms, &ft) == 1);
        CHECK(ft == k->ft);
        st64(BUF + 0x140, k->ft);
        fill(BUF + 0x160, 0xAA, 0x30);
        CHECK(call2("FileTimeToSystemTime", BUF + 0x140, BUF + 0x160) == 1);
        CHECK(ld16(BUF + 0x160) == k->y && ld16(BUF + 0x162) == k->mo &&
              ld16(BUF + 0x166) == k->d && ld16(BUF + 0x168) == k->h &&
              ld16(BUF + 0x16A) == k->mi && ld16(BUF + 0x16C) == k->s &&
              ld16(BUF + 0x16E) == k->ms);
        if (k->dow != 0xFFFF) CHECK(ld16(BUF + 0x164) == k->dow);
        CHECK(all_eq(BUF + 0x170, 0x20, 0xAA));          /* exactly 16 bytes */
    }

    /* invalid SYSTEMTIMEs fail, set ERROR_INVALID_PARAMETER, leave the output */
    static const uint16_t bad[][7] = {
        {1600, 1, 1, 0, 0, 0, 0},   {30828, 1, 1, 0, 0, 0, 0},
        {1900, 2, 29, 0, 0, 0, 0},  {2001, 2, 29, 0, 0, 0, 0},
        {2000, 4, 31, 0, 0, 0, 0},  {2000, 0, 1, 0, 0, 0, 0},
        {2000, 13, 1, 0, 0, 0, 0},  {2000, 1, 0, 0, 0, 0, 0},
        {2000, 1, 1, 24, 0, 0, 0},  {2000, 1, 1, 0, 60, 0, 0},
        {2000, 1, 1, 0, 0, 60, 0},  {2000, 1, 1, 0, 0, 0, 1000},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        uint64_t ft;
        d2r_SetLastError(0);
        CHECK(st_to_ft(bad[i][0], bad[i][1], bad[i][2], bad[i][3], bad[i][4],
                       bad[i][5], bad[i][6], &ft) == 0);
        CHECK(ft == 0x1111111122222222ull);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    }
    { uint64_t ft; CHECK(st_to_ft(2000, 2, 29, 0, 0, 0, 0, &ft) == 1); } /* leap */

    /* negative FILETIME (bit 63) fails */
    st64(BUF + 0x140, 0x8000000000000000ULL);
    fill(BUF + 0x160, 0xAA, 16);
    d2r_SetLastError(0);
    CHECK(call2("FileTimeToSystemTime", BUF + 0x140, BUF + 0x160) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER && all_eq(BUF + 0x160, 16, 0xAA));

    /* FILETIME -> SYSTEMTIME -> FILETIME keeps everything but sub-ms ticks */
    uint64_t x = 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 3000; i++) {
        x = x * 6364136223846793005ull + 1442695040888963407ull;
        uint64_t ft = (x >> 1) % 0x24C85A5ED1C018F0ULL;   /* up to year 9999 */
        st64(BUF + 0x140, ft);
        CHECK(call2("FileTimeToSystemTime", BUF + 0x140, BUF + 0x160) == 1);
        CHECK(call2("SystemTimeToFileTime", BUF + 0x160, BUF + 0x180) == 1);
        CHECK(ld64(BUF + 0x180) == ft - ft % 10000u);
        if (failures) break;
    }

    /* CompareFileTime: unsigned 64-bit order, LONG result */
    st64(BUF + 0x140, 5); st64(BUF + 0x148, 7);
    CHECK(call2("CompareFileTime", BUF + 0x140, BUF + 0x148) == 0xFFFFFFFFu);
    CHECK(call2("CompareFileTime", BUF + 0x148, BUF + 0x140) == 1u);
    CHECK(call2("CompareFileTime", BUF + 0x140, BUF + 0x140) == 0u);
    st64(BUF + 0x150, 0x0000000100000000ULL); st64(BUF + 0x158, 0x00000000FFFFFFFFULL);
    CHECK(call2("CompareFileTime", BUF + 0x150, BUF + 0x158) == 1u); /* high word first */
    st64(BUF + 0x150, 0x8000000000000000ULL);
    CHECK(call2("CompareFileTime", BUF + 0x150, BUF + 0x140) == 1u);
}

static void test_clocks_and_timezone(void) {
    /* UTC+5:30, no DST: POSIX TZ sign is inverted ("-5:30" = east) */
    setenv("TZ", "IST-5:30", 1);
    tzset();
    const int64_t east = 19800;

    uint64_t host0 = host_filetime_now();
    call1("GetSystemTimeAsFileTime", BUF);
    uint64_t ft = ld64(BUF);
    uint64_t host1 = host_filetime_now();
    CHECK(ft >= host0 - 1 && ft <= host1 + 1);

    fill(BUF + 0x100, 0xAA, 0x40);
    call1("GetSystemTime", BUF + 0x100);
    CHECK(all_eq(BUF + 0x110, 0x30, 0xAA));          /* exactly 16 bytes */
    call2("SystemTimeToFileTime", BUF + 0x100, BUF + 0x120);
    CHECK(absdiff(ld64(BUF + 0x120), host_filetime_now()) < 20000000);   /* 2 s */
    fill(BUF + 0x140, 0xAA, 0x40);
    call1("GetLocalTime", BUF + 0x140);
    CHECK(all_eq(BUF + 0x150, 0x30, 0xAA));          /* exactly 16 bytes */
    call2("SystemTimeToFileTime", BUF + 0x140, BUF + 0x160);
    CHECK(absdiff(ld64(BUF + 0x160), host_filetime_now() + (uint64_t)east * 10000000ull) <
          20000000);

    /* FileTimeToLocalFileTime adds the offset exactly */
    st64(BUF + 0x180, CAL[2].ft);
    CHECK(call2("FileTimeToLocalFileTime", BUF + 0x180, BUF + 0x188) == 1);
    CHECK(ld64(BUF + 0x188) == CAL[2].ft + (uint64_t)east * 10000000ull);

    /* TIME_ZONE_INFORMATION: Bias is minutes WEST (UTC = local + Bias) */
    fill(BUF + 0x200, 0xAA, 0x100);
    CHECK(call1("GetTimeZoneInformation", BUF + 0x200) == 0);   /* ID_UNKNOWN */
    CHECK((int32_t)ld(BUF + 0x200) == -330);
    CHECK(ld16(BUF + 0x204) == 'H' && ld16(BUF + 0x204 + 2 * 15) == 0);   /* NUL-terminated */
    CHECK(all_zero(BUF + 0x200 + 68, 16) && ld(BUF + 0x200 + 84) == 0 &&
          all_zero(BUF + 0x200 + 152, 16) && ld(BUF + 0x200 + 168) == 0);
    CHECK(ld16(BUF + 0x200 + 88) == 'H');
    CHECK(all_eq(BUF + 0x200 + 172, 0x100 - 172, 0xAA));

    /* west of UTC: positive Bias; a FILETIME that would go negative fails */
    setenv("TZ", "EST5", 1);
    tzset();
    call1("GetTimeZoneInformation", BUF + 0x200);
    CHECK((int32_t)ld(BUF + 0x200) == 300);
    st64(BUF + 0x180, 0);
    st64(BUF + 0x188, 0x3333333344444444ull);
    d2r_SetLastError(0);
    CHECK(call2("FileTimeToLocalFileTime", BUF + 0x180, BUF + 0x188) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER &&
          ld64(BUF + 0x188) == 0x3333333344444444ull);
    st64(BUF + 0x180, CAL[2].ft);
    CHECK(call2("FileTimeToLocalFileTime", BUF + 0x180, BUF + 0x188) == 1);
    CHECK(ld64(BUF + 0x188) == CAL[2].ft - 18000ull * 10000000ull);

    setenv("TZ", "UTC0", 1);
    tzset();
    call1("GetTimeZoneInformation", BUF + 0x200);
    CHECK(ld(BUF + 0x200) == 0);
}

/* A returning trap hook must never permit field offsets to wrap into low VA. */
static void test_wrapping_buffers(void) {
    const uint32_t p = 0xFFFFFFFCu;
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    CHECK(d2r_mem_map(g_mem, 0, 0x1000, rw) == 0);
    CHECK(d2r_mem_map(g_mem, 0xFFFFF000u, 0x1000, rw) == 0);
    fill(0, 0xA5, 0x1000);
    fill(p, 0xAA, 4);
    static const char *const out[] = {
        "GetStartupInfoA", "QueryPerformanceCounter", "QueryPerformanceFrequency",
        "GetSystemTimeAsFileTime", "GetSystemTime", "GetLocalTime",
        "GetTimeZoneInformation",
    };
    for (size_t i = 0; i < sizeof out / sizeof out[0]; i++) {
        int before = ncpu_traps;
        call1(out[i], p);
        CHECK(ncpu_traps == before + 1 && all_eq(p, 4, 0xAA));
        CHECK(all_eq(0, 0x1000, 0xA5));
    }
    st(p, 148);
    int before = ncpu_traps;
    CHECK(call1("GetVersionExA", p) == 0);
    CHECK(ncpu_traps == before + 1 && ld(p) == 148);
    static const char *const convert[] = {
        "FileTimeToSystemTime", "FileTimeToLocalFileTime", "SystemTimeToFileTime",
    };
    put_st(BUF, 2000, 1, 0, 1, 0, 0, 0, 0);
    for (size_t i = 0; i < sizeof convert / sizeof convert[0]; i++) {
        before = ncpu_traps;
        CHECK(call2(convert[i], p, BUF + 0x100) == 0);
        CHECK(ncpu_traps == before + 1);
        before = ncpu_traps;
        CHECK(call2(convert[i], BUF, p) == 0);
        CHECK(ncpu_traps == before + 1 && ld(p) == 148);
        CHECK(all_eq(0, 0x1000, 0xA5));
    }
    before = ncpu_traps;
    call2("CompareFileTime", p, BUF);
    CHECK(ncpu_traps == before + 1);
    CHECK(d2r_mem_unmap(g_mem, 0, 0x1000) == 0);
    CHECK(d2r_mem_unmap(g_mem, 0xFFFFF000u, 0x1000) == 0);
    ncpu_traps = 0;
}

static void test_exit_semantics(void) {
    uint32_t code = 0;
    d2r_kernel32_process_reset();
    CHECK(!d2r_kernel32_process_exit_requested(&code));

    /* GetExitCodeProcess / TerminateProcess honor only the self pseudo handle */
    st(BUF, 0x55555555u);
    CHECK(call2("GetExitCodeProcess", 0xFFFFFFFFu, BUF) == 1 && ld(BUF) == 259);
    st(BUF, 0x55555555u);
    d2r_SetLastError(0);
    CHECK(call2("GetExitCodeProcess", 0x1234u, BUF) == 0 && ld(BUF) == 0x55555555u &&
          d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(call2("GetExitCodeProcess", 0, BUF) == 0);
    d2r_SetLastError(0);
    CHECK(call2("TerminateProcess", 0x1234u, 9) == 0 &&
          d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(!d2r_kernel32_process_exit_requested(NULL));

    /* a hook that unwinds: the guest never gets control back */
    d2r_kernel32_process_set_exit_hook(longjmp_hook, NULL);
    hook_calls = 0;
    int returned = 0;
    uint32_t esp0 = esp_of(&g_cpu);
    if (setjmp(exit_jmp) == 0) {
        call1("ExitProcess", 0x1234u);
        returned = 1;
    }
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    CHECK(!returned && hook_calls == 1 && hook_code == 0x1234u);
    CHECK(d2r_kernel32_process_exit_requested(&code) && code == 0x1234u);

    d2r_kernel32_process_reset();
    hook_calls = 0;
    d2r_kernel32_process_set_exit_hook(longjmp_hook, NULL);
    returned = 0;
    if (setjmp(exit_jmp) == 0) {
        call2("TerminateProcess", 0xFFFFFFFFu, 77);
        returned = 1;
    }
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    CHECK(!returned && hook_calls == 1 && hook_code == 77);
    CHECK(d2r_kernel32_process_exit_requested(&code) && code == 77);

    /* a hook that returns is a bug: loud trap, request still recorded */
    d2r_kernel32_process_reset();
    d2r_kernel32_process_set_exit_hook(returning_hook, NULL);
    hook_calls = 0;
    ncpu_traps = 0;
    call1("ExitProcess", 3);
    CHECK(hook_calls == 1 && hook_code == 3 && ncpu_traps == 1 &&
          strstr(first_cpu_trap, "ExitProcess: the exit hook returned"));
    CHECK(d2r_kernel32_process_exit_requested(&code) && code == 3);

    d2r_kernel32_process_reset();
    CHECK(!d2r_kernel32_process_exit_requested(&code));

    /* default (no hook): the host process ends with the code's low 8 bits */
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
        call1("ExitProcess", 0x105u);
        _exit(99);   /* reached only if ExitProcess returned */
    }
    int status = 0;
    CHECK(pid > 0 && waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 5);
}

static void test_unadapted_imports_trap(void) {
    static const char *names[] = {"CreateProcessA", "DuplicateHandle"};
    for (size_t i = 0; i < 2; i++) {
        ncpu_traps = 0;
        uint32_t args[10] = {0};
        uint32_t n = i == 0 ? 10 : 7;
        g_expect_unbound = 1;
        (void)callk(names[i], args, n);
        g_expect_unbound = 0;
        CHECK(ncpu_traps >= 1);
        char want[64];
        snprintf(want, sizeof want, "KERNEL32.dll!%s", names[i]);
        CHECK(strstr(first_cpu_trap, want) && strstr(first_cpu_trap, "no registered shim"));
        d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    }
}

/* GetCurrentThreadId through a real guest worker is covered by
 * tests/glm_wave1/process_adapter_test.c against the kernel32_sync lane's
 * binding (this lane no longer registers it). */

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        uint32_t n;
        const d2r_kernel32_process_entry *e = d2r_kernel32_process_entries(&n);
        for (uint32_t i = 0; i < n; i++)
            printf("%s %s %u %s\n", e[i].dll, e[i].name, 4u * e[i].nargs,
                   e[i].conv == D2R_CONV_STDCALL ? "stdcall" : "cdecl");
        return 0;
    }

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, mem_trap, NULL);

    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &g_img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && g_img && d2r_pe_thunk_count(g_img) == NIMP);
    if (!g_img) return 1;

    d2r_dispatch_init(g_mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(g_img) == 0);

    /* contracts first, so the dispatcher validates every adapter at bind */
    static d2r_import_contract contracts[sizeof IMPORTS / sizeof IMPORTS[0]];
    static char lower[sizeof IMPORTS / sizeof IMPORTS[0]][16];
    for (size_t i = 0; i < NIMP; i++) {
        snprintf(lower[i], sizeof lower[i], "%s",
                 strcmp(IMPORTS[i].dll, "WINMM.dll") == 0 ? "winmm.dll" : "kernel32.dll");
        contracts[i].dll = lower[i];
        contracts[i].name = IMPORTS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)IMPORTS[i].stack_bytes;
    }
    d2r_dispatch_set_contracts(contracts, (uint32_t)NIMP);

    CHECK(d2r_register_kernel32_process() == 0);
    CHECK(d2r_register_kernel32_process() == 0);   /* idempotent */

    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, BUF, 0x10000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(g_mem, RO, 0x1000, D2R_PROT_READ) == 0);

    ncpu_traps = 0;
    test_registry();
    test_identity_and_version();
    test_ticks_and_qpc();
    test_calendar();
    test_clocks_and_timezone();
    CHECK(ncpu_traps == 0);          /* nothing above should have trapped */
    test_wrapping_buffers();
    test_exit_semantics();
    test_unadapted_imports_trap();

    d2r_dispatch_stats st_ = d2r_dispatch_get_stats();
    CHECK(st_.shim_calls > 100);

    d2r_registry_reset();            /* join guest workers before teardown */
    d2r_kernel32_process_reset();
    d2r_shim_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    d2r_pe_destroy(g_img);
    g_img = NULL;
    g_cpu.mem = NULL;
    CHECK(d2r_mem_destroy(g_mem) == 0);
    g_mem = NULL;
    if (failures) {
        fprintf(stderr, "kernel32_process: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("kernel32_process: PASS");
    return 0;
}
