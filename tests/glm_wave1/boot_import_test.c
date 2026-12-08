/* tests/glm_wave1/boot_import_test.c — acceptance test for
 * d2r_register_kernel32_boot() (the kernel32_boot lane).
 *
 * Everything is the production code: raw winshim.c, dispatch.c, cpu.c,
 * pe_image.c, address_space.c and the lane itself. The only synthetic parts
 * are the guest (an in-memory PE that imports the adapted APIs) and the
 * import-contract table, which is authored here independently of the lane
 * source and installed with d2r_dispatch_set_contracts(), so the dispatcher
 * itself rejects any adapter whose nargs/convention disagrees with the
 * recorded stack width. Guest calls are made the way lifted code makes
 * them: push dwords right to left, push a return address, d2r_dispatch()
 * to the synthetic thunk address, then check EAX, EIP and ESP (ESP == the
 * value before the pushes proves the stdcall pop width of every call).
 *
 * Covered, per the lane contract (docs/reversing/glm/BOOT_IMPORTS.md):
 *   - registry shape: 14 stdcall entries, no duplicates, no import owned
 *     by a sibling lane (a duplicate would silently shadow the owner);
 *   - the headless standard-handle/console policy and its DIAG variant,
 *     including the SetStdHandle/GetStdHandle round-trip and the rule that
 *     installed file handles never become console handles;
 *   - IsDebuggerPresent/SetHandleCount/OutputDebugStringA;
 *   - the truthful exception policy: filters recorded and returned, never
 *     invoked; UnhandledExceptionFilter reports EXCEPTION_CONTINUE_SEARCH
 *     (the documented deviation); RaiseException traps loudly with the
 *     guest return address (no SEH delivery is claimed);
 *   - bounded FormatMessageA: the Game.exe call shapes (FROM_SYSTEM with
 *     LANG_USER_DEFAULT and NULL Arguments succeeds; FROM_HMODULE |
 *     IGNORE_INSERTS fails), the served language ids, ignored lpSource,
 *     CRLF, ERROR_RESOURCE_LANG_NOT_FOUND for other LANGIDs,
 *     ERROR_MR_MID_NOT_FOUND for uncarried ids, ERROR_INVALID_PARAMETER
 *     for unsupported shapes;
 *   - WriteConsoleA/W with a NULL (SDK _Out_opt_) written-count pointer;
 *   - the truthful gaps: InterlockedIncrement/Decrement (verified stdcall
 *     contracts, owned by the kernel32_sync lane) stay unbound here ("no
 *     registered shim"); and an authored fixture import whose contract
 *     convention is unknown proves a forced shim traps at bind time.
 *
 * Independently authored; contains no game bytes. stderr produced by the
 * diagnostic adapters is captured through a pipe and asserted.
 *
 * Build/run (repo root):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 *      -o build/glm-wave1/boot_import/boot_import_test \
 *      tests/glm_wave1/boot_import_test.c \
 *      runtime/src/kernel32_boot_adapters.c runtime/src/dispatch.c \
 *      runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -pthread -lm
 *   build/glm-wave1/boot_import/boot_import_test
 *
 *   ... same with -fsanitize=address,undefined (the test plus every
 *   runtime/src C unit) for the sanitizer run.
 *
 *   --dump  print "dll name stack_bytes conv" for every registration (the
 *           doc's catalogue cross-check consumes this) and exit. */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_boot_adapters.h"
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
static char last_cpu_trap[512];
static uint32_t last_cpu_trap_pc;
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    ncpu_traps++;
    last_cpu_trap_pc = pc;
    snprintf(last_cpu_trap, sizeof last_cpu_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *i, void *user) {
    (void)i; (void)user;
    nmem_traps++;
}

/* ---- stderr capture -------------------------------------------------------- */
static char cap_buf[8192];
static void capture_begin(int *saved, int p[2]) {
    fflush(stderr);
    if (pipe(p) != 0) { p[0] = p[1] = -1; return; }
    *saved = dup(2);
    dup2(p[1], 2);
    close(p[1]);
}
/* returns captured bytes (cap_buf, NUL-terminated) */
static const char *capture_end(int saved, int p[2]) {
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    ssize_t total = 0;
    if (p[0] >= 0) {
        while (total < (ssize_t)sizeof cap_buf - 1) {
            ssize_t n = read(p[0], cap_buf + total, sizeof cap_buf - 1 - (size_t)total);
            if (n <= 0) break;
            total += n;
        }
        close(p[0]);
    }
    cap_buf[total > 0 ? total : 0] = '\0';
    return cap_buf;
}

/* ---- the synthetic guest PE ------------------------------------------------ */
/* stack_bytes as recorded in metadata/win32-import-contracts.json, written
 * out by hand (the --dump cross-check compares the lane with the real
 * catalogue). The two Interlocked imports carry their verified stdcall/4
 * contracts and stay unregistered here (kernel32_sync lane owns them).
 * GetLastError belongs to the kernel32_text lane. The last row is an
 * authored fixture, not a real KERNEL32 export: its contract convention is
 * unknown, to prove the dispatcher refuses a shim bound against it. */
typedef struct { const char *name; uint32_t stack_bytes; int conv_unknown; } imp_t;
static const imp_t IMPORTS[] = {
    {"GetStdHandle",                4, 0},
    {"SetStdHandle",                8, 0},
    {"GetConsoleCP",                0, 0},
    {"GetConsoleOutputCP",          0, 0},
    {"GetConsoleMode",              8, 0},
    {"WriteConsoleA",              20, 0},
    {"WriteConsoleW",              20, 0},
    {"IsDebuggerPresent",           0, 0},
    {"SetHandleCount",              4, 0},
    {"OutputDebugStringA",          4, 0},
    {"SetUnhandledExceptionFilter", 4, 0},
    {"UnhandledExceptionFilter",    4, 0},
    {"RaiseException",             16, 0},
    {"FormatMessageA",             28, 0},
    {"InterlockedIncrement",        4, 0}, /* gap: kernel32_sync owns it    */
    {"InterlockedDecrement",        4, 0}, /* gap: kernel32_sync owns it    */
    {"GetLastError",                0, 0}, /* kernel32_text lane owns it    */
    {"D2rFixtureUnknownConv",       4, 1}, /* authored unknown-conv fixture */
};
#define NIMP (sizeof IMPORTS / sizeof IMPORTS[0])

#define BASE  0x00400000u
#define RDATA 0x2000u
#define K32_OFT 0x100u
#define K32_IAT 0x200u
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
    p32(r + 0, RDATA + K32_OFT); p32(r + 12, RDATA + 0x40); p32(r + 16, RDATA + K32_IAT);
    uint32_t np = NAMES, k = 0;
    for (size_t i = 0; i < NIMP; i++) {
        uint32_t hn = RDATA + np;                       /* hint(2) + name */
        memcpy(pe + r + np + 2, IMPORTS[i].name, strlen(IMPORTS[i].name) + 1);
        np += 2 + (uint32_t)strlen(IMPORTS[i].name) + 1;
        np = (np + 1) & ~1u;
        p32(r + K32_OFT + 4 * k, hn); p32(r + K32_IAT + 4 * k, hn); k++;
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
#define RET_ADDR 0x00401006u

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

/* Call import `name` like an x86 caller: returns EAX; verifies the callee
 * popped exactly stack_bytes (ESP back to its pre-push value) and EIP. */
static int g_expect_trap; /* next callk traps: skip the balance check */
static uint32_t callk(const char *name, const uint32_t *args, uint32_t nargs) {
    uint32_t esp0 = esp_of(&g_cpu);
    for (uint32_t i = nargs; i-- > 0;) push(&g_cpu, args[i]);
    push(&g_cpu, RET_ADDR);
    d2r_dispatch(&g_cpu, thunk_of(name), 0x00401000u);
    uint32_t eip = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EIP, 4);
    uint32_t esp = esp_of(&g_cpu);
    if (!g_expect_trap && (eip != RET_ADDR || esp != esp0)) {
        fprintf(stderr, "FAIL %s: after call EIP=%08x ESP=%08x (want %08x/%08x)\n",
                name, eip, esp, RET_ADDR, esp0);
        failures++;
    }
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}
static uint32_t call0(const char *n) { return callk(n, NULL, 0); }
static uint32_t call1(const char *n, uint32_t a) { return callk(n, &a, 1); }
static uint32_t call2(const char *n, uint32_t a, uint32_t b) {
    uint32_t v[2] = {a, b};
    return callk(n, v, 2);
}
static uint32_t call4(const char *n, uint32_t a, uint32_t b, uint32_t c,
                      uint32_t d) {
    uint32_t v[4] = {a, b, c, d};
    return callk(n, v, 4);
}
static uint32_t call7(const char *n, const uint32_t v[7]) {
    return callk(n, v, 7);
}

static uint32_t ld(uint32_t a) { return d2r_load32(g_mem, a, 0); }
static uint8_t  ld8(uint32_t a) { return d2r_load8(g_mem, a, 0); }
static void st(uint32_t a, uint32_t v) { d2r_store32(g_mem, a, v, 0); }
static void st16(uint32_t a, uint16_t v) { d2r_store16(g_mem, a, v, 0); }
static void st8(uint32_t a, uint8_t v) { d2r_store8(g_mem, a, v, 0); }
static void fill(uint32_t a, uint8_t v, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store8(g_mem, a + i, v, 0);
}

/* Win32 constants the assertions need (real values). */
#define W_STD_INPUT   0xFFFFFFF6u
#define W_STD_OUTPUT  0xFFFFFFF5u
#define W_STD_ERROR   0xFFFFFFF4u
#define W_INVALID_HANDLE_VALUE 0xFFFFFFFFu
#define W_ERROR_INVALID_PARAMETER 87u
#define W_ERROR_INVALID_HANDLE 6u
#define W_ERROR_INSUFFICIENT_BUFFER 122u
#define W_ERROR_MR_MID_NOT_FOUND 317u
#define W_ERROR_RESOURCE_LANG_NOT_FOUND 1815u
#define W_FM_IGNORE_INSERTS 0x00000200u
#define W_FM_FROM_HMODULE   0x00000800u
#define W_FM_FROM_SYSTEM    0x00001000u
#define W_FM_ARGUMENT_ARRAY 0x00002000u

/* GetLastError is owned by the text lane and not registered in this test
 * binary (proven in test_truthful_gaps), so the LastError assertions read
 * the value the way the guest would: the arena TEB's FS:[0x34] field. */
static uint32_t teb_last_error(void) {
    return d2r_teb_current()->last_error_value;
}

/* ---- tests ------------------------------------------------------------------- */

static void test_registry(void) {
    uint32_t n = 0;
    const d2r_kernel32_boot_entry *e = d2r_kernel32_boot_entries(&n);
    CHECK(n == 14);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(e[i].conv == D2R_CONV_STDCALL);
        CHECK(strcmp(e[i].dll, "KERNEL32.dll") == 0);
        int found = 0;
        for (size_t j = 0; j < NIMP; j++)
            if (strcmp(IMPORTS[j].name, e[i].name) == 0) {
                found = 1;
                CHECK(IMPORTS[j].stack_bytes == 4u * e[i].nargs);
            }
        CHECK(found);
        for (uint32_t j = i + 1; j < n; j++)
            CHECK(strcmp(e[i].name, e[j].name) != 0);
    }
    /* imports owned by sibling lanes must stay out of this lane's inventory
     * (d2r_register_shim() is last-wins; a duplicate would shadow them) */
    static const char *owned_elsewhere[] = {
        "GetLastError", "SetLastError", "Sleep", "CloseHandle", "GetFileType",
        "GetModuleHandleA", "GetModuleFileNameA", "GetSystemInfo",
        "GetCurrentThread", "GetCurrentThreadId", "GetCommandLineA",
        "InterlockedIncrement", "InterlockedDecrement", "GetEnvironmentStrings",
    };
    for (size_t i = 0; i < sizeof owned_elsewhere / sizeof owned_elsewhere[0];
         i++) {
        int found = 0;
        for (uint32_t j = 0; j < n; j++)
            if (strcmp(owned_elsewhere[i], e[j].name) == 0) found = 1;
        CHECK(!found);
    }
    /* the documented gaps are exactly the two Interlocked imports, with
     * reasons, and neither is registered */
    uint32_t g = 0;
    const d2r_kernel32_boot_gap *gap = d2r_kernel32_boot_unavailable(&g);
    CHECK(g == 2);
    for (uint32_t i = 0; i < g; i++) {
        CHECK(gap[i].reason && gap[i].reason[0]);
        /* the catalogue now verifies both contracts; the reason is
         * ownership, never a stale "unknown convention" premise */
        CHECK(strstr(gap[i].reason, "kernel32_sync") != NULL);
        CHECK(strstr(gap[i].reason, "unknown") == NULL);
        for (uint32_t j = 0; j < n; j++)
            CHECK(strcmp(gap[i].name, e[j].name) != 0);
    }
}

static void test_std_handles_headless(void) {
    /* absent handles: NULL, the documented GUI-process answer */
    CHECK(call1("GetStdHandle", W_STD_INPUT) == 0);
    CHECK(call1("GetStdHandle", W_STD_OUTPUT) == 0);
    CHECK(call1("GetStdHandle", W_STD_ERROR) == 0);
    /* unknown id: INVALID_HANDLE_VALUE + ERROR_INVALID_PARAMETER */
    CHECK(call1("GetStdHandle", 3) == W_INVALID_HANDLE_VALUE);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    /* SetStdHandle/GetStdHandle round-trip (both policies) */
    CHECK(call2("SetStdHandle", 0x11112222, 0) == 0); /* unknown id fails */
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    CHECK(call2("SetStdHandle", W_STD_OUTPUT, 0x0000ABCD) == 1);
    CHECK(call1("GetStdHandle", W_STD_OUTPUT) == 0x0000ABCD);
    CHECK(call1("GetStdHandle", W_STD_INPUT) == 0); /* siblings untouched */
    /* an installed handle is not a console handle */
    st(BUF + 0x10, 0xCAFEBABE);
    CHECK(call2("GetConsoleMode", 0x0000ABCD, BUF + 0x10) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
    CHECK(ld(BUF + 0x10) == 0xCAFEBABE); /* failure leaves the out dword */
    /* storing 0 clears back to absent */
    CHECK(call2("SetStdHandle", W_STD_OUTPUT, 0) == 1);
    CHECK(call1("GetStdHandle", W_STD_OUTPUT) == 0);
}

static void test_console_headless(void) {
    CHECK(call0("GetConsoleCP") == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
    CHECK(call0("GetConsoleOutputCP") == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
    st(BUF + 0x20, 0);
    for (int i = 0; i < 5; i++) st8(BUF + 0x100 + (uint32_t)i, (uint8_t)"head!"[i]);
    uint32_t wv[5] = {0x0000ABCD, BUF + 0x100, 5, BUF + 0x20, 0};
    CHECK(callk("WriteConsoleA", wv, 5) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
    CHECK(ld(BUF + 0x20) == 0); /* written-count untouched on failure */
}

static void test_console_diag(void) {
    CHECK(d2r_kernel32_boot_set_console(D2R_K32BOOT_CONSOLE_DIAG) == 0);
    CHECK(d2r_kernel32_boot_console() == D2R_K32BOOT_CONSOLE_DIAG);
    CHECK(call1("GetStdHandle", W_STD_INPUT) == D2R_K32BOOT_STDIN_TAG);
    CHECK(call1("GetStdHandle", W_STD_OUTPUT) == D2R_K32BOOT_STDOUT_TAG);
    CHECK(call1("GetStdHandle", W_STD_ERROR) == D2R_K32BOOT_STDERR_TAG);

    CHECK(call0("GetConsoleCP") == 437);
    CHECK(call0("GetConsoleOutputCP") == 437);

    st(BUF + 0x10, 0);
    CHECK(call2("GetConsoleMode", D2R_K32BOOT_STDIN_TAG, BUF + 0x10) == 1);
    CHECK(ld(BUF + 0x10) == 0x00000017u);  /* PROCESSED|LINE|ECHO|MOUSE */
    CHECK(call2("GetConsoleMode", D2R_K32BOOT_STDOUT_TAG, BUF + 0x10) == 1);
    CHECK(ld(BUF + 0x10) == 0x00000003u);  /* PROCESSED|WRAP_AT_EOL */
    CHECK(call2("GetConsoleMode", 0x0000ABCD, BUF + 0x10) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);

    /* WriteConsoleA echoes to the host stderr and reports the count */
    for (int i = 0; i < 5; i++) st8(BUF + 0x100 + (uint32_t)i, (uint8_t)"diag!"[i]);
    st(BUF + 0x20, 0);
    int saved, p[2];
    capture_begin(&saved, p);
    uint32_t wv[5] = {D2R_K32BOOT_STDOUT_TAG, BUF + 0x100, 5, BUF + 0x20, 0};
    CHECK(callk("WriteConsoleA", wv, 5) == 1);
    fflush(stderr);
    const char *cap = capture_end(saved, p);
    CHECK(ld(BUF + 0x20) == 5);
    CHECK(strstr(cap, "diag!") != NULL);

    /* WriteConsoleW (UTF-16LE) on the error handle; input handle fails */
    st16(BUF + 0x140, 'o');
    st16(BUF + 0x142, 'k');
    capture_begin(&saved, p);
    uint32_t ww[5] = {D2R_K32BOOT_STDERR_TAG, BUF + 0x140, 2, BUF + 0x24, 0};
    st(BUF + 0x24, 0);
    CHECK(callk("WriteConsoleW", ww, 5) == 1);
    fflush(stderr);
    cap = capture_end(saved, p);
    CHECK(ld(BUF + 0x24) == 2);
    CHECK(strstr(cap, "ok") != NULL);
    /* lpNumberOfCharsWritten is _Out_opt_ (SDK consoleapi.h): a NULL
     * pointer still writes the text and must not fault */
    nmem_traps = 0;
    capture_begin(&saved, p);
    uint32_t wn[5] = {D2R_K32BOOT_STDOUT_TAG, BUF + 0x100, 5, 0, 0};
    CHECK(callk("WriteConsoleA", wn, 5) == 1);
    uint32_t wnw[5] = {D2R_K32BOOT_STDERR_TAG, BUF + 0x140, 2, 0, 0};
    CHECK(callk("WriteConsoleW", wnw, 5) == 1);
    fflush(stderr);
    cap = capture_end(saved, p);
    CHECK(nmem_traps == 0);
    CHECK(strstr(cap, "diag!") != NULL);
    st(BUF + 0x20, 0);
    uint32_t wi[5] = {D2R_K32BOOT_STDIN_TAG, BUF + 0x140, 2, BUF + 0x20, 0};
    CHECK(callk("WriteConsoleA", wi, 5) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
    CHECK(ld(BUF + 0x20) == 0);

    /* an installed file handle is still not a console handle */
    CHECK(call2("SetStdHandle", W_STD_OUTPUT, 0x0000FFEE) == 1);
    CHECK(call1("GetStdHandle", W_STD_OUTPUT) == 0x0000FFEE);
    CHECK(call2("GetConsoleMode", 0x0000FFEE, BUF + 0x10) == 0);
    CHECK(call2("SetStdHandle", W_STD_OUTPUT, 0) == 1);

    CHECK(d2r_kernel32_boot_set_console(99) == -1); /* unknown mode refused */
    CHECK(d2r_kernel32_boot_console() == D2R_K32BOOT_CONSOLE_DIAG);
    CHECK(d2r_kernel32_boot_set_console(D2R_K32BOOT_CONSOLE_HEADLESS) == 0);
    CHECK(call0("GetConsoleCP") == 0); /* back to headless answers */
    CHECK(teb_last_error() == W_ERROR_INVALID_HANDLE);
}

static void test_debugger_and_handlecount(void) {
    CHECK(call0("IsDebuggerPresent") == 0);
    CHECK(call1("SetHandleCount", 20) == 20);
    CHECK(call1("SetHandleCount", 0xFFFFFFFFu) == 0xFFFFFFFFu);
}

static void test_output_debug_string(void) {
    const char *msg = "boot-lane-debug-string";
    for (size_t i = 0; i <= strlen(msg); i++) st8(BUF + 0x180 + (uint32_t)i, (uint8_t)msg[i]);
    int saved, p[2];
    capture_begin(&saved, p);
    CHECK(call1("OutputDebugStringA", BUF + 0x180) == 0);
    fflush(stderr);
    const char *cap = capture_end(saved, p);
    CHECK(strstr(cap, msg) != NULL);
    /* NULL guest pointer: the raw body prints "(null)", no trap */
    capture_begin(&saved, p);
    CHECK(call1("OutputDebugStringA", 0) == 0);
    fflush(stderr);
    cap = capture_end(saved, p);
    CHECK(strstr(cap, "(null)") != NULL);
}

static void test_exception_policy(void) {
    /* filters are recorded and returned, never invoked. The stored filter
     * is winshim process state that no reset clears, so the chain is
     * checked relative to whatever was installed before, then restored. */
    uint32_t before = call1("SetUnhandledExceptionFilter", 0x00685000);
    CHECK(call1("SetUnhandledExceptionFilter", 0x00686000) == 0x00685000);
    CHECK(call1("SetUnhandledExceptionFilter", 0) == 0x00686000);
    CHECK(call1("SetUnhandledExceptionFilter", 0x00687000) == 0);
    CHECK(call1("SetUnhandledExceptionFilter", before) == 0x00687000);

    /* UnhandledExceptionFilter: NULL pointers, then a real record */
    int saved, p[2];
    capture_begin(&saved, p);
    CHECK(call1("UnhandledExceptionFilter", 0) ==
          D2R_K32BOOT_EXCEPTION_CONTINUE_SEARCH);
    fflush(stderr);
    const char *cap = capture_end(saved, p);
    CHECK(strstr(cap, "NULL pointers") != NULL);

    st(BUF + 0x300, 0xC0000005u);          /* ExceptionRecord->ExceptionCode */
    st(BUF + 0x200, BUF + 0x300);          /* EXCEPTION_POINTERS.ExceptionRecord */
    st(BUF + 0x204, BUF + 0x400);          /* EXCEPTION_POINTERS.ContextRecord */
    capture_begin(&saved, p);
    CHECK(call1("UnhandledExceptionFilter", BUF + 0x200) ==
          D2R_K32BOOT_EXCEPTION_CONTINUE_SEARCH);
    fflush(stderr);
    cap = capture_end(saved, p);
    CHECK(strstr(cap, "ExceptionCode=c0000005") != NULL);
    /* NULL ExceptionRecord inside the pointers */
    st(BUF + 0x200, 0);
    capture_begin(&saved, p);
    CHECK(call1("UnhandledExceptionFilter", BUF + 0x200) == 0);
    fflush(stderr);
    cap = capture_end(saved, p);
    CHECK(strstr(cap, "NULL record") != NULL);

    /* RaiseException traps loudly: no SEH delivery exists */
    ncpu_traps = 0;
    g_expect_trap = 1;
    call4("RaiseException", 0xE0000001u, 0, 0, 0);
    g_expect_trap = 0;
    CHECK(ncpu_traps == 1);
    CHECK(strstr(last_cpu_trap, "RaiseException") != NULL);
    CHECK(strstr(last_cpu_trap, "no SEH delivery") != NULL);
    /* the diagnostic names the guest caller (return address at [ESP]) */
    CHECK(strstr(last_cpu_trap, "returning to 00401006") != NULL);
    CHECK(last_cpu_trap_pc == RET_ADDR);
}

static void test_format_message(void) {
    /* FROM_SYSTEM, known id, room for text + CRLF + NUL */
    fill(BUF + 0x500, 0xAA, 64);
    uint32_t f7[7] = {0x00001000u /*FROM_SYSTEM*/, 0, 2 /*FILE_NOT_FOUND*/, 0,
                      BUF + 0x500, 64, 0};
    uint32_t r = call7("FormatMessageA", f7);
    const char *want = "The system cannot find the file specified.";
    CHECK(r == (uint32_t)strlen(want) + 2);
    {
        size_t i;
        for (i = 0; i < strlen(want); i++)
            CHECK(ld8(BUF + 0x500 + (uint32_t)i) == (uint8_t)want[i]);
        CHECK(ld8(BUF + 0x500 + (uint32_t)i) == '\r');
        CHECK(ld8(BUF + 0x500 + (uint32_t)i + 1) == '\n');
        CHECK(ld8(BUF + 0x500 + (uint32_t)i + 2) == 0);
    }
    /* IGNORE_INSERTS gives the same string (no inserts to substitute) */
    fill(BUF + 0x580, 0xAA, 64);
    uint32_t f7i[7] = {0x00001200u /*FROM_SYSTEM|IGNORE_INSERTS*/, 0, 2, 0,
                       BUF + 0x580, 64, 0};
    CHECK(call7("FormatMessageA", f7i) == r);

    /* exact fit succeeds; one byte short fails untouched */
    fill(BUF + 0x600, 0xAA, 64);
    uint32_t f7e[7] = {0x00001000u, 0, 2, 0, BUF + 0x600, r + 1, 0};
    CHECK(call7("FormatMessageA", f7e) == r);
    fill(BUF + 0x640, 0xAA, 64);
    uint32_t f7s[7] = {0x00001000u, 0, 2, 0, BUF + 0x640, r, 0};
    CHECK(call7("FormatMessageA", f7s) == 0);
    CHECK(teb_last_error() == W_ERROR_INSUFFICIENT_BUFFER);
    CHECK(ld8(BUF + 0x640) == 0xAA);

    /* unknown message id: the real ERROR_MR_MID_NOT_FOUND */
    fill(BUF + 0x680, 0xAA, 64);
    uint32_t f7u[7] = {0x00001000u, 0, 9999, 0, BUF + 0x680, 64, 0};
    CHECK(call7("FormatMessageA", f7u) == 0);
    CHECK(teb_last_error() == D2R_K32BOOT_ERROR_MR_MID_NOT_FOUND);

    /* unsupported shapes: ERROR_INVALID_PARAMETER, buffer untouched */
    fill(BUF + 0x6C0, 0xAA, 64);
    uint32_t f7x[7];
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = 0x00001400u; /* FROM_STRING|FROM_SYSTEM */
    f7x[4] = BUF + 0x6C0;
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = 0x00001100u; /* ALLOCATE_BUFFER|FROM_SYSTEM */
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = W_FM_FROM_SYSTEM | W_FM_ARGUMENT_ARRAY;
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = W_FM_FROM_SYSTEM | 0xFFu; /* MAX_WIDTH_MASK: line policy */
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = W_FM_FROM_SYSTEM | 0x50u; /* 80-column line width */
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[0] = 0; /* no source flag at all */
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    memcpy(f7x, f7, sizeof f7x);
    f7x[4] = 0; /* NULL buffer */
    CHECK(call7("FormatMessageA", f7x) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    CHECK(ld8(BUF + 0x6C0) == 0xAA);
}

/* Each FormatMessageA call below starts from a 0xAA-filled buffer and, on
 * failure, also proves the buffer was left untouched. */
static uint32_t fm(uint32_t flags, uint32_t src, uint32_t id, uint32_t lang,
                   uint32_t buf, uint32_t size) {
    fill(buf, 0xAA, 128);
    uint32_t v[7] = {flags, src, id, lang, buf, size, 0 /* Arguments */};
    uint32_t r = call7("FormatMessageA", v);
    if (r == 0) CHECK(ld8(buf) == 0xAA);
    return r;
}
static int fm_text_is(uint32_t buf, const char *want) {
    size_t i, n = strlen(want);
    for (i = 0; i < n; i++)
        if (ld8(buf + (uint32_t)i) != (uint8_t)want[i]) return 0;
    return ld8(buf + (uint32_t)n) == '\r' && ld8(buf + (uint32_t)n + 1) == '\n' &&
           ld8(buf + (uint32_t)n + 2) == 0;
}

static void test_format_message_shapes(void) {
    const char *t2 = "The system cannot find the file specified.";
    const uint32_t n2 = (uint32_t)strlen(t2) + 2u;
    const uint32_t B = BUF + 0x800;

    /* Game.exe 0x417d16 shape: FROM_SYSTEM, no IGNORE_INSERTS,
     * dwLanguageId = LANG_USER_DEFAULT (0x0400), Arguments NULL */
    CHECK(fm(W_FM_FROM_SYSTEM, 0, 2, 0x0400, B, 256) == n2);
    CHECK(fm_text_is(B, t2));
    /* the other ids that resolve to the English table: system default,
     * en-US (both the text lane's GetUser/SystemDefaultLangID answer) */
    CHECK(fm(W_FM_FROM_SYSTEM, 0, 2, 0x0800, B, 256) == n2);
    CHECK(fm_text_is(B, t2));
    CHECK(fm(W_FM_FROM_SYSTEM | W_FM_IGNORE_INSERTS, 0, 2, 0x0409, B, 256) == n2);
    CHECK(fm_text_is(B, t2));
    /* Microsoft-reference text for id 8 */
    CHECK(fm(W_FM_FROM_SYSTEM, 0, 8, 0x0400, B, 256) ==
          (uint32_t)strlen("Not enough memory resources are available to "
                           "process this command.") + 2u);
    CHECK(fm_text_is(B, "Not enough memory resources are available to "
                        "process this command."));

    /* lpSource is ignored without FROM_HMODULE/FROM_STRING */
    CHECK(fm(W_FM_FROM_SYSTEM, 0x00400000u, 2, 0, B, 256) == n2);
    CHECK(fm_text_is(B, t2));

    /* any other specific LANGID: documented ERROR_RESOURCE_LANG_NOT_FOUND */
    static const uint32_t other_lang[] = {0x0407 /* de-DE */, 0x040C /* fr-FR */,
                                          0x0809 /* en-GB */, 0x0009, 0x0C00,
                                          0xFFFFFFFFu};
    for (size_t i = 0; i < sizeof other_lang / sizeof other_lang[0]; i++) {
        CHECK(fm(W_FM_FROM_SYSTEM, 0, 2, other_lang[i], B, 256) == 0);
        CHECK(teb_last_error() == W_ERROR_RESOURCE_LANG_NOT_FOUND);
    }

    /* Game.exe 0x403453 shape: FROM_HMODULE | IGNORE_INSERTS with a module
     * handle — module message tables are not supported: truthful failure */
    CHECK(fm(W_FM_FROM_HMODULE | W_FM_IGNORE_INSERTS, 0x7C900000u, 0xC0000005u,
             0, B, 256) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);
    CHECK(fm(W_FM_FROM_HMODULE | W_FM_FROM_SYSTEM, 0x7C900000u, 2, 0, B, 256) == 0);
    CHECK(teb_last_error() == W_ERROR_INVALID_PARAMETER);

    /* uncarried id under a served language: ERROR_MR_MID_NOT_FOUND */
    CHECK(fm(W_FM_FROM_SYSTEM, 0, 1784, 0x0400, B, 256) == 0);
    CHECK(teb_last_error() == W_ERROR_MR_MID_NOT_FOUND);
    /* zero-sized buffer: insufficient, untouched */
    CHECK(fm(W_FM_FROM_SYSTEM, 0, 2, 0x0400, B, 0) == 0);
    CHECK(teb_last_error() == W_ERROR_INSUFFICIENT_BUFFER);
}

static uint32_t dummy_shim(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0;
}

static void test_truthful_gaps(void) {
    /* GetLastError is the text lane's import: calling it here must trap
     * "no registered shim" — proof this lane did not shadow the owner. */
    ncpu_traps = 0;
    g_expect_trap = 1;
    call0("GetLastError");
    g_expect_trap = 0;
    CHECK(ncpu_traps == 1);
    CHECK(strstr(last_cpu_trap, "no registered shim") != NULL);

    /* InterlockedIncrement/Decrement: verified stdcall/4 contracts, but
     * owned by the kernel32_sync lane — this lane leaves both unbound */
    static const char *sync_owned[] = {"InterlockedIncrement",
                                       "InterlockedDecrement"};
    for (size_t i = 0; i < 2; i++) {
        ncpu_traps = 0;
        g_expect_trap = 1;
        call1(sync_owned[i], BUF);
        g_expect_trap = 0;
        CHECK(ncpu_traps == 1);
        CHECK(strstr(last_cpu_trap, "no registered shim") != NULL);
    }

    /* Generic unknown-contract rule, on an authored fixture import: even a
     * forced shim cannot bind against an unverified convention. */
    CHECK(d2r_register_shim("KERNEL32.dll", "D2rFixtureUnknownConv", dummy_shim,
                            1, D2R_CONV_STDCALL) == 0);
    ncpu_traps = 0;
    g_expect_trap = 1;
    call1("D2rFixtureUnknownConv", BUF);
    g_expect_trap = 0;
    CHECK(ncpu_traps == 1);
    CHECK(strstr(last_cpu_trap, "unverified calling convention") != NULL);
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        uint32_t n;
        const d2r_kernel32_boot_entry *e = d2r_kernel32_boot_entries(&n);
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

    /* contracts first, so the dispatcher validates every adapter at bind;
     * the authored fixture row keeps an "unknown" convention */
    static d2r_import_contract contracts[NIMP];
    static char lower[NIMP][16];
    for (size_t i = 0; i < NIMP; i++) {
        snprintf(lower[i], sizeof lower[i], "%s", "kernel32.dll");
        contracts[i].dll = lower[i];
        contracts[i].name = IMPORTS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = IMPORTS[i].conv_unknown ? D2R_CONTRACT_UNKNOWN
                                                    : D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)IMPORTS[i].stack_bytes;
    }
    d2r_dispatch_set_contracts(contracts, (uint32_t)NIMP);

    CHECK(d2r_register_kernel32_boot() == 0);
    CHECK(d2r_register_kernel32_boot() == 0); /* idempotent */

    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, BUF, 0x10000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    ncpu_traps = 0;
    test_registry();
    test_std_handles_headless();
    test_console_headless();
    test_console_diag();
    test_debugger_and_handlecount();
    test_output_debug_string();
    test_format_message();
    test_format_message_shapes();
    CHECK(ncpu_traps == 0); /* nothing above should have trapped */
    test_exception_policy(); /* RaiseException traps by design */
    test_truthful_gaps();    /* unbound/unknown-contract traps by design */

    d2r_dispatch_stats st_ = d2r_dispatch_get_stats();
    CHECK(st_.shim_calls > 50);

    d2r_kernel32_boot_reset();
    d2r_registry_reset();
    d2r_shim_reset();
    d2r_dispatch_set_contracts(NULL, 0);
    d2r_pe_destroy(g_img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "boot_import: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("boot_import: PASS");
    return 0;
}
