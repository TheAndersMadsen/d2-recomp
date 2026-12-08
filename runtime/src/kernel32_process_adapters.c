/* d2r/kernel32_process_adapters.c — guest import adapters for the KERNEL32 /
 * WINMM process, version and time imports. See
 * include/d2r/kernel32_process_adapters.h and
 * docs/reversing/adapters/KERNEL32_PROCESS.md.
 *
 * Every adapter reads its stack dwords from `args` (already fetched by the
 * dispatcher, one per contract stack dword), reaches guest memory only through
 * c->mem's guarded accessors, and returns the EAX value. Where winshim.c has a
 * native body it is called as is; where winshim.c is absent or too lenient
 * (OSVERSIONINFOEX, TIME_ZONE_INFORMATION, the FILETIME
 * conversions, process exit) the behavior is implemented here with the x86
 * layouts spelled out.
 *
 * Single ownership: GetCurrentThread, GetCurrentThreadId and Sleep are
 * registered only by kernel32_sync_adapters.c, GetSystemInfo only by
 * kernel32_memory_adapters.c. This lane deliberately registers none of them,
 * because d2r_register_shim() lets the last registration silently win and a
 * duplicate body would hide behind it. */
#define _POSIX_C_SOURCE 200809L

#include "d2r/kernel32_process_adapters.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "d2r/winshim.h"

#define K32P_PC 0xFFFFFFFCu /* marker pc: same as winshim's shim faults    */

/* ---- guest memory helpers ------------------------------------------------ */

/* Individual guarded accesses cannot detect an offset that already wrapped
 * in uint32_t arithmetic. Reject the complete structure before forming any
 * field address, even when a diagnostic trap hook returns. */
static int guest_span_ok(uint32_t addr, uint32_t size) {
    if ((uint64_t)addr + size <= 0x100000000ull) return 1;
    d2r_trap("kernel32 process buffer crosses the guest address boundary", K32P_PC);
    return 0;
}

static uint32_t ld32(d2r_memory *mem, uint32_t addr) {
    return d2r_load32(mem, addr, K32P_PC);
}
static void st32(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, K32P_PC);
}
static void st16(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store16(mem, addr, (uint16_t)v, K32P_PC);
}
static void st8(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store8(mem, addr, (uint8_t)v, K32P_PC);
}
/* 8-byte little-endian out value (LARGE_INTEGER / FILETIME): low dword first,
 * independent of host word size. */
static void st64(d2r_memory *mem, uint32_t addr, uint64_t v) {
    st32(mem, addr, (uint32_t)v);
    st32(mem, addr + 4u, (uint32_t)(v >> 32));
}
static uint64_t ld64(d2r_memory *mem, uint32_t addr) {
    uint64_t lo = ld32(mem, addr);
    uint64_t hi = ld32(mem, addr + 4u);
    return lo | (hi << 32);
}
static void zero_fill(d2r_memory *mem, uint32_t addr, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) st8(mem, addr + i, 0);
}

/* ---- process identity ------------------------------------------------------ */

static uint32_t sh_GetCurrentProcess(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return d2r_GetCurrentProcess();
}
static uint32_t sh_GetCurrentProcessId(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return d2r_GetCurrentProcessId();
}

/* GetCurrentThread / GetCurrentThreadId live in kernel32_sync_adapters.c
 * (thread identity is that lane's policy); this lane must not register them. */

/* ---- version / startup / system info ---------------------------------------- */

static uint32_t sh_GetVersion(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return d2r_GetVersion();
}

#define K32P_OSVI_SIZE   148u /* OSVERSIONINFOA                              */
#define K32P_OSVIEX_SIZE 156u /* OSVERSIONINFOEXA                            */

/* Windows XP SP3 (5.1.2600). OSVERSIONINFOEXA appends wServicePackMajor/
 * Minor (WORD), wSuiteMask (WORD), wProductType (BYTE), wReserved (BYTE).
 * Any other dwOSVersionInfoSize fails like the real API. */
static uint32_t sh_GetVersionExA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t p = a[0];
    if (!guest_span_ok(p, 4)) return 0;
    uint32_t size = ld32(mem, p);
    if (size != K32P_OSVI_SIZE && size != K32P_OSVIEX_SIZE) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_span_ok(p, size)) return 0;
    if (!d2r_GetVersionExA(mem, p)) return 0; /* fills the 148-byte base */
    if (size == K32P_OSVIEX_SIZE) {
        st32(mem, p, K32P_OSVIEX_SIZE);
        st16(mem, p + 148u, 3);      /* wServicePackMajor                     */
        st16(mem, p + 150u, 0);      /* wServicePackMinor                     */
        st16(mem, p + 152u, 0x0100); /* wSuiteMask: VER_SUITE_SINGLEUSERTS    */
        st8(mem, p + 154u, 1);       /* wProductType: VER_NT_WORKSTATION      */
        st8(mem, p + 155u, 0);       /* wReserved                             */
    }
    return 1;
}

static uint32_t sh_GetStartupInfoA(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 68)) return 0;
    d2r_GetStartupInfoA(c->mem, a[0]); /* cb=68, everything else 0 */
    return 0;
}

/* GetSystemInfo lives in kernel32_memory_adapters.c (the SYSTEM_INFO answers
 * are that lane's policy); this lane must not register it. */

/* ---- tick / performance counter --------------------------------------------- */

static uint32_t sh_GetTickCount(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return d2r_GetTickCount();
}
static uint32_t sh_timeGetTime(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return d2r_timeGetTime();
}

static uint32_t sh_QueryPerformanceCounter(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8)) return 0;
    int64_t v;
    if (!d2r_QueryPerformanceCounter(&v)) return 0;
    st64(c->mem, a[0], (uint64_t)v);
    return 1;
}

static uint32_t sh_QueryPerformanceFrequency(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8)) return 0;
    int64_t f;
    if (!d2r_QueryPerformanceFrequency(&f)) return 0;
    st64(c->mem, a[0], (uint64_t)f);
    return 1;
}

/* Sleep lives in kernel32_sync_adapters.c; this lane must not register it. */

/* ---- calendar math and FILETIME conversions -------------------------------- */

/* Days since 1970-01-01 of a proleptic Gregorian date (Hinnant's algorithm). */
static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (m > 2 ? m - 3 : m + 9) + 2u) / 5u + d - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int64_t *y, unsigned *m, unsigned *d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int64_t yy = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    unsigned mp = (5u * doy + 2u) / 153u;
    *d = doy - (153u * mp + 2u) / 5u + 1u;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yy + (*m <= 2);
}

#define K32P_DAYS_1601_TO_1970 134774 /* 1601-01-01 .. 1970-01-01 */
#define K32P_TICKS_PER_MS      10000ull
#define K32P_MS_PER_DAY        86400000ull

static int is_leap(int64_t y) {
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}
static unsigned days_in_month(int64_t y, unsigned m) {
    static const unsigned dm[12] = {31, 28, 31, 30, 31, 30,
                                    31, 31, 30, 31, 30, 31};
    return m == 2 && is_leap(y) ? 29u : dm[m - 1];
}

/* SYSTEMTIME (x86, 16 bytes, 8 WORDs) -> FILETIME ticks. Validates like
 * SystemTimeToFileTime: year 1601..30827, real calendar day, h<24 m<60 s<60
 * ms<1000; wDayOfWeek is ignored. 0 on failure (value untouched). */
static int systemtime_to_ticks(d2r_memory *mem, uint32_t p, uint64_t *out) {
    uint32_t w[8];
    for (uint32_t i = 0; i < 8; i++)
        w[i] = d2r_load16(mem, p + 2u * i, K32P_PC);
    uint32_t year = w[0], mon = w[1], day = w[3];
    uint32_t hour = w[4], min = w[5], sec = w[6], ms = w[7];
    if (year < 1601 || year > 30827 || mon < 1 || mon > 12 || day < 1 ||
        day > days_in_month(year, mon) || hour > 23 || min > 59 || sec > 59 ||
        ms > 999)
        return 0;
    int64_t days = days_from_civil(year, mon, day) + K32P_DAYS_1601_TO_1970;
    uint64_t msec = (uint64_t)days * K32P_MS_PER_DAY +
                    ((uint64_t)hour * 3600u + min * 60u + sec) * 1000u + ms;
    uint64_t ticks = msec * K32P_TICKS_PER_MS;
    if (ticks > 0x7FFFFFFFFFFFFFFFull) return 0; /* beyond the API's range */
    *out = ticks;
    return 1;
}

static uint32_t sh_SystemTimeToFileTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 16) || !guest_span_ok(a[1], 8)) return 0;
    uint64_t ticks;
    if (!systemtime_to_ticks(c->mem, a[0], &ticks)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    st64(c->mem, a[1], ticks);
    return 1;
}

static uint32_t sh_FileTimeToSystemTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8) || !guest_span_ok(a[1], 16)) return 0;
    d2r_memory *mem = c->mem;
    uint64_t ft = ld64(mem, a[0]);
    if (ft > 0x7FFFFFFFFFFFFFFFull) { /* negative FILETIME */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint64_t msec_total = ft / K32P_TICKS_PER_MS;
    uint64_t days = msec_total / K32P_MS_PER_DAY;
    uint32_t msod = (uint32_t)(msec_total % K32P_MS_PER_DAY);
    int64_t y;
    unsigned m, d;
    civil_from_days((int64_t)days - K32P_DAYS_1601_TO_1970, &y, &m, &d);
    uint32_t p = a[1];
    st16(mem, p + 0u, (uint32_t)y);
    st16(mem, p + 2u, m);
    st16(mem, p + 4u, (uint32_t)((days + 1u) % 7u)); /* 1601-01-01 = Monday */
    st16(mem, p + 6u, d);
    st16(mem, p + 8u, msod / 3600000u);
    st16(mem, p + 10u, (msod / 60000u) % 60u);
    st16(mem, p + 12u, (msod / 1000u) % 60u);
    st16(mem, p + 14u, msod % 1000u);
    return 1;
}

static uint32_t sh_CompareFileTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8) || !guest_span_ok(a[1], 8)) return 0;
    uint64_t x = ld64(c->mem, a[0]);
    uint64_t y = ld64(c->mem, a[1]);
    /* FILETIME compares as unsigned 64-bit; LONG result is -1 / 0 / 1 */
    return x < y ? 0xFFFFFFFFu : (x > y ? 1u : 0u);
}

/* UTC offset of the host's local zone right now, in seconds east of UTC. Uses
 * only localtime_r plus the calendar math above (no tm_gmtoff, which strict
 * C11 feature macros hide). Win32 FileTimeToLocalFileTime and
 * GetTimeZoneInformation likewise apply the zone in effect now, not the zone
 * in effect at the converted instant. */
static int64_t host_utc_offset_seconds(void) {
    time_t now = time(NULL);
    struct tm lt;
    tzset();
    if (!localtime_r(&now, &lt)) return 0;
    int64_t wall = days_from_civil(lt.tm_year + 1900, (unsigned)lt.tm_mon + 1u,
                                   (unsigned)lt.tm_mday) * 86400 +
                   lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec;
    return wall - (int64_t)now;
}

static uint32_t sh_FileTimeToLocalFileTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8) || !guest_span_ok(a[1], 8)) return 0;
    uint64_t ft = ld64(c->mem, a[0]);
    int64_t delta = host_utc_offset_seconds() * 10000000;
    if (ft > 0x7FFFFFFFFFFFFFFFull ||
        (delta < 0 && ft < (uint64_t)-delta) ||
        (delta > 0 && ft > 0x7FFFFFFFFFFFFFFFull - (uint64_t)delta)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    st64(c->mem, a[1], ft + (uint64_t)delta);
    return 1;
}

/* TIME_ZONE_INFORMATION (x86, 172 bytes): LONG Bias; WCHAR StandardName[32];
 * SYSTEMTIME StandardDate; LONG StandardBias; WCHAR DaylightName[32];
 * SYSTEMTIME DaylightDate; LONG DaylightBias. The host zone is reported as the
 * single fixed offset in effect now (Bias is minutes WEST of UTC, so UTC =
 * local + Bias), with no transition dates, which is exactly
 * TIME_ZONE_ID_UNKNOWN. Host rules for other dates are not described. */
#define K32P_TZI_SIZE 172u
#define K32P_TIME_ZONE_ID_UNKNOWN 0u

static void put_wide_name(d2r_memory *mem, uint32_t p, const char *s) {
    for (uint32_t i = 0; i < 32 && s[i]; i++) st16(mem, p + 2u * i, (uint8_t)s[i]);
}

static uint32_t sh_GetTimeZoneInformation(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], K32P_TZI_SIZE)) return 0xFFFFFFFFu;
    d2r_memory *mem = c->mem;
    uint32_t p = a[0];
    int64_t east = host_utc_offset_seconds();
    int32_t bias = (int32_t)(-east / 60);
    zero_fill(mem, p, K32P_TZI_SIZE);
    st32(mem, p + 0u, (uint32_t)bias);
    put_wide_name(mem, p + 4u, "Host local time");
    put_wide_name(mem, p + 88u, "Host local time");
    return K32P_TIME_ZONE_ID_UNKNOWN;
}

/* GetSystemTimeAsFileTime: winshim's clock (writes exactly 8 bytes). */
static uint32_t sh_GetSystemTimeAsFileTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 8)) return 0;
    d2r_GetSystemTimeAsFileTime(c->mem, a[0]);
    return 0;
}

/* SYSTEMTIME is 8 WORDs (16 bytes, minwinbase.h); winshim's bodies write
 * exactly those (realtime clock, UTC or host local, ms truncated). */
static uint32_t sh_GetSystemTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 16)) return 0;
    d2r_GetSystemTime(c->mem, a[0]);
    return 0;
}
static uint32_t sh_GetLocalTime(d2r_cpu *c, const uint32_t *a) {
    if (!guest_span_ok(a[0], 16)) return 0;
    d2r_GetLocalTime(c->mem, a[0]);
    return 0;
}

/* ---- process exit -------------------------------------------------------- */

static _Atomic(d2r_process_exit_fn) g_exit_hook;
static void *g_exit_user;
static atomic_int      g_exit_requested;
static _Atomic uint32_t g_exit_code;

void d2r_kernel32_process_set_exit_hook(d2r_process_exit_fn fn, void *user) {
    g_exit_user = user;
    atomic_store(&g_exit_hook, fn);
}

int d2r_kernel32_process_exit_requested(uint32_t *exit_code) {
    int r = atomic_load(&g_exit_requested);
    if (r && exit_code) *exit_code = atomic_load(&g_exit_code);
    return r;
}

void d2r_kernel32_process_reset(void) {
    atomic_store(&g_exit_hook, (d2r_process_exit_fn)NULL);
    g_exit_user = NULL;
    atomic_store(&g_exit_requested, 0);
    atomic_store(&g_exit_code, 0u);
}

static void process_exit(d2r_cpu *c, uint32_t code, const char *api) {
    /* Binding is the explicit opt-in. The session owns first-code publication;
     * do not reset or conflate it with the legacy process-global observation. */
    if (d2r_guest_request_stop(c, code)) return;
    atomic_store(&g_exit_code, code);
    atomic_store(&g_exit_requested, 1);
    d2r_process_exit_fn fn = atomic_load(&g_exit_hook);
    if (fn) {
        fn(code, g_exit_user);
        char msg[96];
        snprintf(msg, sizeof msg,
                 "%s: the exit hook returned; guest code cannot continue", api);
        d2r_trap(msg, K32P_PC);
        return;
    }
    fflush(NULL);
    exit((int)(code & 0xFFu));
}

static uint32_t sh_ExitProcess(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    process_exit(c, a[0], "ExitProcess");
    return 0; /* only reached if a (test) trap handler returned */
}

/* The only process handle this runtime issues is the GetCurrentProcess()
 * pseudo handle; there is no OpenProcess/CreateProcess surface. */
static int is_self_process(uint32_t h) {
    return h == D2R_CURRENT_PROCESS;
}

static uint32_t sh_TerminateProcess(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (!is_self_process(a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    process_exit(c, a[1], "TerminateProcess");
    return 0;
}

static uint32_t sh_GetExitCodeProcess(d2r_cpu *c, const uint32_t *a) {
    if (!is_self_process(a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    st32(c->mem, a[1], D2R_K32P_STILL_ACTIVE);
    return 1;
}

/* ---- registry -------------------------------------------------------------- */

typedef struct k32p_reg {
    d2r_kernel32_process_entry pub;
    d2r_shim_fn                fn;
} k32p_reg;

#define K32P_ROWS(E) \
    E("KERNEL32.dll", "GetCurrentProcess",         0, sh_GetCurrentProcess) \
    E("KERNEL32.dll", "GetCurrentProcessId",       0, sh_GetCurrentProcessId) \
    E("KERNEL32.dll", "GetVersion",                0, sh_GetVersion) \
    E("KERNEL32.dll", "GetVersionExA",             1, sh_GetVersionExA) \
    E("KERNEL32.dll", "GetStartupInfoA",           1, sh_GetStartupInfoA) \
    E("KERNEL32.dll", "GetTickCount",              0, sh_GetTickCount) \
    E("KERNEL32.dll", "QueryPerformanceCounter",   1, sh_QueryPerformanceCounter) \
    E("KERNEL32.dll", "QueryPerformanceFrequency", 1, sh_QueryPerformanceFrequency) \
    E("KERNEL32.dll", "GetSystemTimeAsFileTime",   1, sh_GetSystemTimeAsFileTime) \
    E("KERNEL32.dll", "GetSystemTime",             1, sh_GetSystemTime) \
    E("KERNEL32.dll", "GetLocalTime",              1, sh_GetLocalTime) \
    E("KERNEL32.dll", "GetTimeZoneInformation",    1, sh_GetTimeZoneInformation) \
    E("KERNEL32.dll", "SystemTimeToFileTime",      2, sh_SystemTimeToFileTime) \
    E("KERNEL32.dll", "FileTimeToSystemTime",      2, sh_FileTimeToSystemTime) \
    E("KERNEL32.dll", "FileTimeToLocalFileTime",   2, sh_FileTimeToLocalFileTime) \
    E("KERNEL32.dll", "CompareFileTime",           2, sh_CompareFileTime) \
    E("KERNEL32.dll", "ExitProcess",               1, sh_ExitProcess) \
    E("KERNEL32.dll", "TerminateProcess",          2, sh_TerminateProcess) \
    E("KERNEL32.dll", "GetExitCodeProcess",        2, sh_GetExitCodeProcess) \
    E("WINMM.dll",    "timeGetTime",               0, sh_timeGetTime)

/* Both immutable views come from the same registration rows. */
#define E(dll, name, nargs, fn) {{dll, name, nargs, D2R_CONV_STDCALL}, fn},
static const k32p_reg g_reg[] = {K32P_ROWS(E)};
#undef E

#define E(dll, name, nargs, fn) {dll, name, nargs, D2R_CONV_STDCALL},
static const d2r_kernel32_process_entry g_pub[] = {K32P_ROWS(E)};
#undef E
#undef K32P_ROWS

#define K32P_NREG (sizeof g_reg / sizeof g_reg[0])

/* Only the public view of the table is exposed (no function pointers). */
_Static_assert(sizeof g_pub / sizeof g_pub[0] == K32P_NREG,
               "public inventory and registrations must agree");

const d2r_kernel32_process_entry *d2r_kernel32_process_entries(uint32_t *count) {
    if (count) *count = (uint32_t)K32P_NREG;
    return g_pub;
}

static const d2r_kernel32_process_gap g_gaps[] = {
    {"KERNEL32.dll", "CreateProcessA",
     "no child-process model: the runtime hosts exactly one guest process"},
    {"KERNEL32.dll", "ReadProcessMemory",
     "only the own address space exists; there is no foreign process handle"},
    {"KERNEL32.dll", "GetThreadContext",
     "guest register files are not exposed through a thread handle"},
    {"KERNEL32.dll", "DuplicateHandle",
     "needs a process-wide handle table with reference counts; winshim thread, "
     "event and file handles have no duplicate operation"},
};

const d2r_kernel32_process_gap *d2r_kernel32_process_unavailable(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof g_gaps / sizeof g_gaps[0]);
    return g_gaps;
}

int d2r_register_kernel32_process(void) {
    for (uint32_t i = 0; i < K32P_NREG; i++) {
        const k32p_reg *r = &g_reg[i];
        int rc = (r->fn == sh_ExitProcess || r->fn == sh_TerminateProcess)
            ? d2r_register_cooperative_shim_ex(r->pub.dll, r->pub.name,
                r->fn, r->pub.nargs, r->pub.conv, D2R_COOPERATIVE_ABI,
                "kernel32_process",
                "audited cooperative exit: publishes the first exit code "
                "and returns for guarded C unwind (the only certified "
                "exit path)",
                D2R_SHIM_FULL)
            : d2r_register_shim_ex(r->pub.dll, r->pub.name, r->fn,
                r->pub.nargs, r->pub.conv, "kernel32_process",
                "single-process seams: environment block, pseudo handles "
                "and thread state live in the arena; every guest access "
                "is bounds-checked",
                D2R_SHIM_FULL);
        if (rc != 0)
            return -1;
    }
    return 0;
}
