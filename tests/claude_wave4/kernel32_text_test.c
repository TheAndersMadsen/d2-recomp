/* kernel32_text_test.c — acceptance test for d2r_register_kernel32_text().
 *
 * Everything runs the way the game would: a synthetic PE (built in memory,
 * no Blizzard bytes) imports the adapter names from KERNEL32.dll; a
 * hand-written "lifted" driver pushes the stdcall arguments, CALLs through
 * the IAT thunk and the dispatcher marshals them to the registered shim
 * with an independently authored contract table installed. Every call also
 * checks that the callee popped exactly its stack_bytes and returned to the
 * pushed return address.
 *
 * Build/run (from the repo root):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include -pthread \
 *      -o build/claude-wave4/kernel32_text/k32t_test \
 *      tests/claude_wave4/kernel32_text_test.c \
 *      runtime/src/kernel32_text_adapters.c runtime/src/winshim.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c
 *   build/claude-wave4/kernel32_text/k32t_test
 * `--dump` prints "name stack_bytes" per registered shim (the catalogue
 * cross-check tests/claude_wave4/kernel32_text_contract_check.py reads it).
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_text_adapters.h"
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
#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        long long va_ = (long long)(a), vb_ = (long long)(b);                \
        if (va_ != vb_) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s == %s (%lld vs %lld)\n",         \
                    __FILE__, __LINE__, #a, #b, va_, vb_);                   \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* ---- traps ---------------------------------------------------------------- */
static int cpu_traps, mem_traps;
static char last_cpu_trap[512], last_mem_trap[256];
static void on_cpu_trap(const char *what, uint32_t pc, void *u) {
    (void)pc; (void)u;
    cpu_traps++;
    snprintf(last_cpu_trap, sizeof last_cpu_trap, "%s", what);
}
static void on_mem_trap(const d2r_trap_info *i, void *u) {
    (void)u;
    mem_traps++;
    snprintf(last_mem_trap, sizeof last_mem_trap, "%s @0x%08x", i->what, i->addr);
}

/* ---- the authored contract table (name, stack_bytes) ----------------------- */
static const struct { const char *name; int bytes; } K[] = {
    {"GetCommandLineA", 0},        {"GetEnvironmentStrings", 0},
    {"GetEnvironmentStringsW", 0}, {"FreeEnvironmentStringsA", 4},
    {"FreeEnvironmentStringsW", 4},{"GetACP", 0},
    {"GetOEMCP", 0},               {"IsValidCodePage", 4},
    {"GetCPInfo", 8},              {"MultiByteToWideChar", 24},
    {"WideCharToMultiByte", 32},   {"GetUserDefaultLangID", 0},
    {"GetSystemDefaultLangID", 0}, {"GetUserDefaultLCID", 0},
    {"GetSystemDefaultLCID", 0},   {"GetLocaleInfoA", 16},
    {"GetLocaleInfoW", 16},        {"IsValidLocale", 8},
    {"EnumSystemLocalesA", 8},     {"LCMapStringA", 24},
    {"LCMapStringW", 24},          {"GetStringTypeA", 20},
    {"GetStringTypeW", 16},        {"CompareStringA", 24},
    {"CompareStringW", 24},        {"lstrlenA", 4},
    {"GetLastError", 0},           {"SetLastError", 4},
};
#define NK (sizeof K / sizeof K[0])

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one import DLL) -------- */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT    (BASE + RDATA + 0x200u)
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
    p32(opt + 56, 0x4000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);          /* import dir */
    static const struct { const char *n; uint32_t va, raw, size, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x1000, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].size);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    p32(r + 0, RDATA + 0x100);                /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x300);               /* Name */
    p32(r + 16, RDATA + 0x200);               /* FirstThunk */
    memcpy(pe + r + 0x300, "KERNEL32.dll", 13);
    uint32_t hn = 0x400;
    for (uint32_t i = 0; i < NK; i++) {
        p32(r + 0x100 + 4 * i, RDATA + hn);
        p32(r + 0x200 + 4 * i, RDATA + hn);
        memcpy(pe + r + hn + 2, K[i].name, strlen(K[i].name) + 1);
        hn += (uint32_t)((2 + strlen(K[i].name) + 1 + 1) & ~1u);
    }
    return 0x1600;
}

/* ---- "lifted" guest code (pcodelift shape) --------------------------------- */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static void ret_n(d2r_cpu *c, uint32_t n) {
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

static struct {
    uint32_t slot, n, args[10];
    int      esp_ok, eip_ok;
} g_call;

/* 0x401000: push args right-to-left, call [IAT+4*slot], keep EAX */
static void f_driver(d2r_cpu *c) {
    uint32_t esp0 = esp_of(c);
    for (uint32_t i = g_call.n; i-- > 0;) push(c, g_call.args[i]);
    push(c, 0x401006u);                       /* call [slot]: return address */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT + 4u * g_call.slot, 4, 0x401000),
                 0x401000);
    g_call.esp_ok = esp_of(c) == esp0;        /* callee popped stack_bytes  */
    g_call.eip_ok = d2r_reg_get(c, D2R_REG_EIP, 4) == 0x401006u;
    ret_n(c, 0);
}

/* 0x401100: BOOL CALLBACK LocaleEnumProc(LPSTR) — records the string */
static int  enum_calls, enum_ret = 1;
static char enum_seen[32];
static void f_enumproc(d2r_cpu *c) {
    uint32_t p = (uint32_t)d2r_load(c->mem, esp_of(c) + 4u, 4, 0);
    for (int i = 0; i < 31; i++) {
        enum_seen[i] = (char)d2r_load(c->mem, p + (uint32_t)i, 1, 0);
        enum_seen[i + 1] = 0;
        if (!enum_seen[i]) break;
    }
    enum_calls++;
    d2r_reg_put(c, D2R_REG_EAX, 4, (uint32_t)enum_ret);
    ret_n(c, 4);
}
#define ENUMPROC 0x00401100u

static const d2r_target targets[] = {
    {0x00401000u, f_driver},
    {ENUMPROC, f_enumproc},
};

static d2r_memory *mem;
static d2r_cpu     cpu;

static uint32_t gcall(const char *name, uint32_t n, ...) {
    uint32_t slot = NK;
    for (uint32_t i = 0; i < NK; i++)
        if (!strcmp(K[i].name, name)) slot = i;
    if (slot == NK) { fprintf(stderr, "no such import %s\n", name); failures++; return 0; }
    g_call.slot = slot;
    g_call.n = n;
    va_list ap;
    va_start(ap, n);
    for (uint32_t i = 0; i < n; i++) g_call.args[i] = va_arg(ap, uint32_t);
    va_end(ap);
    CHECK_EQ(n * 4, K[slot].bytes);           /* the test itself honors the contract */
    uint32_t r = d2r_call_guest(&cpu, 0x00401000u, NULL, 0);
    CHECK(g_call.esp_ok);
    CHECK(g_call.eip_ok);
    return r;
}

/* ---- guest data helpers -------------------------------------------------------- */
#define DATA   0x00500000u
#define DATA_SZ 0x00200000u
#define S1  (DATA + 0x00000u)     /* inputs  */
#define S2  (DATA + 0x10000u)
#define D1  (DATA + 0x20000u)     /* outputs */
#define D2  (DATA + 0x30000u)
#define BIG (DATA + 0x80000u)
#define UNMAPPED 0x00700000u

static void gput(uint32_t a, const void *p, uint32_t n) { d2r_mem_write_proto_seed(mem, a, p, n, 0); }
static void gputs(uint32_t a, const char *s) { gput(a, s, (uint32_t)strlen(s) + 1u); }
static void gputw(uint32_t a, const uint16_t *w, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) d2r_store16(mem, a + 2u * i, w[i], 0);
}
static void gputws(uint32_t a, const uint16_t *w) {
    uint32_t n = 0;
    while (w[n]) n++;
    gputw(a, w, n + 1u);
}
static void gfill(uint32_t a, uint8_t v, uint32_t n) { memset(d2r_mem_host_ptr(mem, a, n), v, n); }
static uint8_t g8(uint32_t a) { return d2r_load8(mem, a, 0); }
static uint16_t g16(uint32_t a) { return d2r_load16(mem, a, 0); }
static uint32_t g32(uint32_t a) { return d2r_load32(mem, a, 0); }
static int gstreq(uint32_t a, const char *s) {
    for (size_t i = 0;; i++) {
        if (g8(a + (uint32_t)i) != (uint8_t)s[i]) return 0;
        if (!s[i]) return 1;
    }
}
/* guest UTF-16 == expected (n units) */
static int gweq(uint32_t a, const uint16_t *w, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (g16(a + 2u * i) != w[i]) return 0;
    return 1;
}
static uint32_t last_error(void) { return gcall("GetLastError", 0); }
static void clear_error(void) { (void)gcall("SetLastError", 1, 0u); }

/* ------------------------------------------------------------------------------ */

static void test_registry(void) {
    CHECK_EQ(d2r_kernel32_text_count(), NK);
    for (uint32_t i = 0; i < NK; i++) {
        const char *name = NULL; uint32_t nargs = 99; d2r_conv conv = D2R_CONV_CDECL;
        CHECK_EQ(d2r_kernel32_text_describe(i, &name, &nargs, &conv), 0);
        int found = 0;
        for (uint32_t k = 0; k < NK; k++)
            if (name && !strcmp(name, K[k].name)) {
                found = 1;
                CHECK_EQ(nargs * 4, K[k].bytes);
            }
        CHECK(found);
        CHECK_EQ(conv, D2R_CONV_STDCALL);
    }
    CHECK_EQ(d2r_kernel32_text_describe((uint32_t)NK, NULL, NULL, NULL), -1);
}

static void test_last_error(void) {
    clear_error();
    CHECK_EQ(last_error(), 0);
    (void)gcall("SetLastError", 1, 1234u);
    CHECK_EQ(last_error(), 1234);
    /* the value lives in the arena TEB the lifter's fs:[0x34] reads */
    CHECK_EQ(g32(D2R_MAIN_TEB + D2R_TEB_OFF_LAST_ERROR), 1234);
    /* a second thread (own arena TEB) has its own LastError */
    uint32_t teb2 = 0x7FFD4000u;
    CHECK_EQ(d2r_mem_map(mem, teb2, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE), 0);
    d2r_teb *t = d2r_mem_host_ptr(mem, teb2, sizeof *t);
    memset(t, 0, sizeof *t);
    t->self = teb2;
    d2r_teb *main_teb = d2r_teb_install(t);
    CHECK_EQ(last_error(), 0);
    (void)gcall("SetLastError", 1, 7u);
    CHECK_EQ(g32(teb2 + D2R_TEB_OFF_LAST_ERROR), 7);
    d2r_teb_install(main_teb);
    CHECK_EQ(last_error(), 1234);
}

static void test_command_line(void) {
    d2r_shim_set_command_line(mem, "Game.exe -w -ns");
    uint32_t p = gcall("GetCommandLineA", 0);
    CHECK(p != 0);
    CHECK(gstreq(p, "Game.exe -w -ns"));
    CHECK_EQ(gcall("GetCommandLineA", 0), p); /* stable, arena-resident */
    CHECK(d2r_mem_is_mapped(mem, p, 16));
}

static void test_environment(void) {
    d2r_shim_setenv("D2R_A", "one");
    d2r_shim_setenv("D2R_B", "\x80x\xE9"); /* euro, x, e-acute in CP1252 */

    static const uint16_t want_w[] = {
        'D','2','R','_','A','=','o','n','e',0,
        'D','2','R','_','B','=',0x20AC,'x',0x00E9,0, 0};
    uint32_t w = gcall("GetEnvironmentStringsW", 0);
    CHECK(w != 0);
    CHECK(gweq(w, want_w, sizeof want_w / sizeof want_w[0]));
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, w), 1);
    clear_error();
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, w), 0);     /* double free */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, 0u), 0);
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, 0x12345678u), 0);

    /* A layout: "NAME=VALUE\0...\0\0", raw bytes (no conversion) */
    uint32_t a = gcall("GetEnvironmentStrings", 0);
    CHECK(a != 0);
    static const uint8_t want_a[] = "D2R_A=one\0D2R_B=\x80x\xE9\0";
    for (uint32_t i = 0; i < sizeof want_a; i++) CHECK_EQ(g8(a + i), want_a[i]);
    /* a W block requested while the guest still holds A must not free A */
    uint32_t w2 = gcall("GetEnvironmentStringsW", 0);
    CHECK(w2 != 0 && w2 != a);
    CHECK_EQ(gcall("GetEnvironmentStrings", 0), a);
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, a), 0);     /* wrong family */
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, w2), 1);
    CHECK_EQ(gcall("FreeEnvironmentStringsA", 1, a), 1);
    CHECK_EQ(gcall("FreeEnvironmentStringsA", 1, a), 0);
    CHECK_EQ(gcall("FreeEnvironmentStringsA", 1, 0u), 0);

    /* with no A block outstanding the W block reflects the live environment */
    d2r_shim_setenv("D2R_C", "c");
    uint32_t w3 = gcall("GetEnvironmentStringsW", 0);
    static const uint16_t tail[] = {'D','2','R','_','C','=','c',0,0};
    uint32_t len = 0;
    while (g16(w3 + 2u * len) || g16(w3 + 2u * len + 2u)) len++;
    len += 2; /* final unit pair */
    CHECK(gweq(w3 + 2u * (len - 9u), tail, 9));
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, w3), 1);

    /* empty environment: just the terminating NUL(s) */
    d2r_shim_setenv("D2R_A", NULL);
    d2r_shim_setenv("D2R_B", NULL);
    d2r_shim_setenv("D2R_C", NULL);
    uint32_t w4 = gcall("GetEnvironmentStringsW", 0);
    CHECK(w4 != 0 && g16(w4) == 0);
    CHECK_EQ(gcall("FreeEnvironmentStringsW", 1, w4), 1);
}

static void test_code_pages(void) {
    CHECK_EQ(gcall("GetACP", 0), 1252);
    CHECK_EQ(gcall("GetOEMCP", 0), 437);
    static const uint32_t valid[] = {437, 1252, 28591, 65001};
    static const uint32_t invalid[] = {0, 1, 2, 3, 850, 932, 1250, 12345, 65000};
    for (size_t i = 0; i < 4; i++) CHECK_EQ(gcall("IsValidCodePage", 1, valid[i]), 1);
    for (size_t i = 0; i < 9; i++) CHECK_EQ(gcall("IsValidCodePage", 1, invalid[i]), 0);

    /* CPINFO is 20 bytes: MaxCharSize, DefaultChar[2], LeadByte[12] */
    gfill(D1, 0xAA, 32);
    CHECK_EQ(gcall("GetCPInfo", 2, 1252u, D1), 1);
    static const uint8_t cpi[20] = {1, 0, 0, 0, 0x3F, 0, 0};
    for (int i = 0; i < 20; i++) CHECK_EQ(g8(D1 + (uint32_t)i), cpi[i]);
    for (int i = 20; i < 32; i++) CHECK_EQ(g8(D1 + (uint32_t)i), 0xAA); /* no overrun */
    CHECK_EQ(gcall("GetCPInfo", 2, 0u, D1), 1);       /* CP_ACP */
    CHECK_EQ(g32(D1), 1);
    CHECK_EQ(gcall("GetCPInfo", 2, 65001u, D1), 1);
    CHECK_EQ(g32(D1), 4);
    clear_error();
    CHECK_EQ(gcall("GetCPInfo", 2, 1250u, D1), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    clear_error();
    CHECK_EQ(gcall("GetCPInfo", 2, 1252u, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
}

static void test_mb2wc(void) {
    uint16_t w[64];
    /* ASCII, NUL-terminated (-1) includes the terminator */
    gputs(S1, "Hello");
    gfill(D1, 0xEE, 64);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, (uint32_t)-1, D1, 16u), 6);
    static const uint16_t hello[] = {'H','e','l','l','o',0};
    CHECK(gweq(D1, hello, 6));
    CHECK_EQ(g8(D1 + 12), 0xEE);                                  /* no overrun */
    /* count pass, dst ignored (may be NULL) */
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, (uint32_t)-1, 0u, 0u), 6);
    /* explicit length excludes the terminator */
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 5u, D1, 16u), 5);
    /* code page differences */
    const uint8_t hi[] = {0x80, 0x93, 0x94, 0xE9, 0xFF, 0x81};
    gput(S1, hi, sizeof hi);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 6u, D1, 8u), 6);
    static const uint16_t w1252[] = {0x20AC, 0x201C, 0x201D, 0x00E9, 0x00FF, 0x0081};
    CHECK(gweq(D1, w1252, 6));
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 28591u, 0u, S1, 6u, D1, 8u), 6);
    static const uint16_t wl1[] = {0x0080, 0x0093, 0x0094, 0x00E9, 0x00FF, 0x0081};
    CHECK(gweq(D1, wl1, 6));
    const uint8_t oem[] = {0xE1, 0xC9, 0xFF, 0xB0};
    gput(S1, oem, sizeof oem);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 437u, 0u, S1, 4u, D1, 8u), 4);
    static const uint16_t w437[] = {0x00DF, 0x2554, 0x00A0, 0x2591};
    CHECK(gweq(D1, w437, 4));
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1u, 0u, S1, 4u, D1, 8u), 4);   /* CP_OEMCP */
    CHECK(gweq(D1, w437, 4));
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 0u, 0u, S1, 1u, D1, 8u), 1);   /* CP_ACP   */
    CHECK_EQ(g16(D1), 0x00E1);

    /* errors */
    clear_error();
    gfill(D2, 0x55, 16);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 4u, D2, 2u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK_EQ(g8(D2), 0x55);                                    /* nothing written */
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1250u, 0u, S1, 4u, D2, 8u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 2u, 0u, S1, 4u, D2, 8u), 0);   /* CP_MACCP */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 0u, D2, 8u), 0);  /* cb == 0 */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, 0u, 4u, D2, 8u), 0);  /* src NULL */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 4u, 0u, 8u), 0);  /* dst NULL */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, (uint32_t)-2, D2, 8u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0x10u, S1, 4u, D2, 8u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 3u, S1, 4u, D2, 8u), 0);  /* PRECOMP|COMPOSITE */
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 2u, S1, 4u, D2, 8u), 0);  /* COMPOSITE alone */
    CHECK_EQ(last_error(), D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 1u, S1, 4u, D2, 8u), 0); /* UTF-8: ERR flag only */
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 1u, S1, 1u, D2, 8u), 1);  /* MB_PRECOMPOSED ok */
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 4u, S1, 1u, D2, 8u), 1);  /* USEGLYPHCHARS ok  */

    /* UTF-8: 1..4-byte forms; the 4-byte one becomes a surrogate pair */
    const uint8_t u8[] = {'A', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80};
    gput(S1, u8, sizeof u8);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 0u, S1, 10u, 0u, 0u), 5);
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 8u, S1, 10u, D1, 8u), 5);
    static const uint16_t wu8[] = {'A', 0x00E9, 0x20AC, 0xD83D, 0xDE00};
    CHECK(gweq(D1, wu8, 5));

    /* ill-formed UTF-8: replacement per maximal subpart, or error */
    struct { const uint8_t b[6]; uint32_t n; uint16_t out[6]; uint32_t m; } bad[] = {
        {{0xC0, 0x80},       2, {0xFFFD, 0xFFFD},              2}, /* overlong NUL */
        {{0xC1, 0xBF},       2, {0xFFFD, 0xFFFD},              2},
        {{0xED, 0xA0, 0x80}, 3, {0xFFFD, 0xFFFD, 0xFFFD},      3}, /* encoded surrogate */
        {{0xE2, 0x82},       2, {0xFFFD},                      1}, /* truncated 3-byte */
        {{0xE2, 0x82, 'x'},  3, {0xFFFD, 'x'},                 2},
        {{0xF4, 0x90, 0x80, 0x80}, 4, {0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD}, 4}, /* > U+10FFFF */
        {{0xFF},             1, {0xFFFD},                      1},
        {{0x80, 'a'},        2, {0xFFFD, 'a'},                 2}, /* stray continuation */
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        gput(S1, bad[i].b, bad[i].n);
        CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 0u, S1, bad[i].n, D1, 8u), bad[i].m);
        CHECK(gweq(D1, bad[i].out, bad[i].m));
        clear_error();
        CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 8u, S1, bad[i].n, D1, 8u), 0);
        CHECK_EQ(last_error(), D2R_K32T_ERROR_NO_UNICODE_TRANSLATION);
    }
    (void)w;
}

static void test_wc2mb(void) {
    /* ASCII incl. terminator */
    static const uint16_t hello[] = {'H','i',0};
    gputws(S1, hello);
    gfill(D1, 0xEE, 16);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, (uint32_t)-1, D1, 8u, 0u, 0u), 3);
    CHECK(g8(D1) == 'H' && g8(D1 + 1) == 'i' && g8(D1 + 2) == 0 && g8(D1 + 3) == 0xEE);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, (uint32_t)-1, 0u, 0u, 0u, 0u), 3);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 2u, D1, 8u, 0u, 0u), 2);

    /* mapped, unmappable, default char, UsedDefaultChar (a 4-byte BOOL) */
    static const uint16_t mix[] = {0x20AC, 0x0416, 'z', 0x0160};
    gputw(S1, mix, 4);
    gfill(D2, 0x77, 16);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 4u, D1, 8u, 0u, D2), 4);
    CHECK(g8(D1) == 0x80 && g8(D1 + 1) == '?' && g8(D1 + 2) == 'z' && g8(D1 + 3) == 0x8A);
    CHECK_EQ(g32(D2), 1);
    CHECK_EQ(g8(D2 + 4), 0x77);
    gput(S2, "#", 2);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 4u, D1, 8u, S2, D2), 4);
    CHECK_EQ(g8(D1 + 1), '#');
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0x400u, S1, 4u, D1, 8u, 0u, D2), 4);
    static const uint16_t clean[] = {'a', 0x00E9};
    gputw(S1, clean, 2);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 2u, D1, 8u, 0u, D2), 2);
    CHECK_EQ(g32(D2), 0);                                      /* FALSE, not untouched */
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 437u, 0u, S1, 2u, D1, 8u, 0u, D2), 2);
    CHECK_EQ(g8(D1 + 1), 0x82);                                /* e-acute in CP437 */
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 28591u, 0u, S1, 2u, D1, 8u, 0u, D2), 2);
    CHECK_EQ(g8(D1 + 1), 0xE9);

    /* surrogates in a single-byte code page: one default char per pair/lone */
    static const uint16_t sur[] = {'a', 0xD83D, 0xDE00, 'b', 0xDC00, 'c'};
    gputw(S1, sur, 6);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 6u, D1, 8u, 0u, D2), 5);
    CHECK(g8(D1) == 'a' && g8(D1 + 1) == '?' && g8(D1 + 2) == 'b' &&
          g8(D1 + 3) == '?' && g8(D1 + 4) == 'c');
    CHECK_EQ(g32(D2), 1);

    /* UTF-8 encode, incl. surrogate pair -> 4 bytes */
    static const uint16_t u16[] = {'A', 0x00E9, 0x20AC, 0xD83D, 0xDE00};
    gputw(S1, u16, 5);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 5u, 0u, 0u, 0u, 0u), 10);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 5u, D1, 16u, 0u, 0u), 10);
    static const uint8_t e8[] = {'A', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80};
    for (int i = 0; i < 10; i++) CHECK_EQ(g8(D1 + (uint32_t)i), e8[i]);
    /* lone surrogates: U+FFFD, or ERROR_NO_UNICODE_TRANSLATION with 0x80 */
    static const uint16_t lone[] = {0xD800, 'x', 0xDC00};
    gputw(S1, lone, 3);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 3u, D1, 16u, 0u, 0u), 7);
    static const uint8_t ef[] = {0xEF, 0xBF, 0xBD, 'x', 0xEF, 0xBF, 0xBD};
    for (int i = 0; i < 7; i++) CHECK_EQ(g8(D1 + (uint32_t)i), ef[i]);
    clear_error();
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0x80u, S1, 3u, D1, 16u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_NO_UNICODE_TRANSLATION);
    /* high surrogate at the very end of a counted run is lone */
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 1u, D1, 16u, 0u, 0u), 3);

    /* errors */
    clear_error();
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 3u, D1, 16u, S2, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);          /* defchar with UTF-8 */
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, S1, 3u, D1, 16u, 0u, D2), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);          /* used flag with UTF-8 */
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0x01u, S1, 3u, D1, 16u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0x80u, S1, 3u, D1, 16u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);         /* ERR flag is UTF-8 only */
    /* WC_COMPOSITECHECK composes supported decomposed sequences (see text_semantics_test). */
    static const uint16_t decomp[] = {'e', 0x0300, '!'};
    gputw(S1, decomp, 3);
    gfill(D1, 0xcc, 16);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0x200u | 0x20u, S1, 3u, D1, 16u, 0u, 0u), 2);
    CHECK_EQ(g8(D1), 0xE8u);
    CHECK_EQ(g8(D1 + 1), '!');
    gputw(S1, lone, 3);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1250u, 0u, S1, 3u, D1, 16u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 0u, D1, 16u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    gfill(D2, 0x55, 16);
    CHECK_EQ(gcall("WideCharToMultiByte", 8, 1252u, 0u, S1, 2u, D2, 1u, 0u, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK_EQ(g8(D2), 0x55);
}

static void test_roundtrips(void) {
    /* every byte survives MB2WC -> WC2MB in each single-byte page */
    uint8_t all[256];
    for (int i = 0; i < 256; i++) all[i] = (uint8_t)i;
    static const uint32_t pages[] = {1252, 437, 28591};
    for (size_t p = 0; p < 3; p++) {
        gput(S1, all, 256);
        CHECK_EQ(gcall("MultiByteToWideChar", 6, pages[p], 0u, S1, 256u, BIG, 256u), 256);
        CHECK_EQ(gcall("WideCharToMultiByte", 8, pages[p], 0u, BIG, 256u, D1, 256u, 0u, D2), 256);
        CHECK_EQ(g32(D2), 0);
        int same = 1;
        for (int i = 0; i < 256; i++) same &= g8(D1 + (uint32_t)i) == (uint8_t)i;
        CHECK(same);
    }
    /* every BMP scalar round-trips through UTF-8 */
    static const uint32_t ranges[2][2] = {{0x0001, 0xD7FF}, {0xE000, 0xFFFF}};
    for (int r = 0; r < 2; r++) {
        uint32_t n = ranges[r][1] - ranges[r][0] + 1;
        uint16_t *w = malloc(n * 2);
        for (uint32_t i = 0; i < n; i++) w[i] = (uint16_t)(ranges[r][0] + i);
        gputw(BIG, w, n);
        int32_t m = (int32_t)gcall("WideCharToMultiByte", 8, 65001u, 0u, BIG, n, 0u, 0u, 0u, 0u);
        CHECK(m >= (int32_t)n && m <= (int32_t)(3 * n));
        CHECK_EQ(gcall("WideCharToMultiByte", 8, 65001u, 0u, BIG, n, BIG + 0x40000u, (uint32_t)m, 0u, 0u), m);
        CHECK_EQ(gcall("MultiByteToWideChar", 6, 65001u, 8u, BIG + 0x40000u, (uint32_t)m, BIG + 0x80000u, n), n);
        CHECK(gweq(BIG + 0x80000u, w, n));
        free(w);
    }
    /* pseudo-random bytes: lenient decode never yields a lone surrogate and
     * re-encoding the result decodes back identically */
    uint32_t x = 0x2545F491u;
    for (int round = 0; round < 40; round++) {
        uint8_t buf[512];
        uint32_t n = 1 + (x % 511);
        for (uint32_t i = 0; i < n; i++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            buf[i] = (round & 1) ? (uint8_t)(0x80 + (x & 0x7F)) : (uint8_t)x;
        }
        gput(S1, buf, n);
        int32_t m = (int32_t)gcall("MultiByteToWideChar", 6, 65001u, 0u, S1, n, D1, 1024u);
        CHECK(m > 0 && (uint32_t)m <= n);
        for (int32_t i = 0; i < m; i++) {
            uint16_t c = g16(D1 + 2u * (uint32_t)i);
            if (c >= 0xD800 && c <= 0xDBFF) {
                CHECK(i + 1 < m);
                uint16_t d = g16(D1 + 2u * (uint32_t)i + 2u);
                CHECK(d >= 0xDC00 && d <= 0xDFFF);
                i++;
            } else {
                CHECK(!(c >= 0xDC00 && c <= 0xDFFF));
            }
        }
        int32_t e = (int32_t)gcall("WideCharToMultiByte", 8, 65001u, 0u, D1, (uint32_t)m, D2, 2048u, 0u, 0u);
        CHECK(e > 0);
        int32_t m2 = (int32_t)gcall("MultiByteToWideChar", 6, 65001u, 8u, D2, (uint32_t)e, BIG, 1024u);
        CHECK_EQ(m2, m);
        CHECK(memcmp(d2r_mem_host_ptr(mem, D1, (uint32_t)m * 2u),
                     d2r_mem_host_ptr(mem, BIG, (uint32_t)m * 2u), (size_t)m * 2u) == 0);
    }
}

static void test_locale(void) {
    CHECK_EQ(gcall("GetUserDefaultLangID", 0), 0x0409);
    CHECK_EQ(gcall("GetSystemDefaultLangID", 0), 0x0409);
    CHECK_EQ(gcall("GetUserDefaultLCID", 0), 0x0409);
    CHECK_EQ(gcall("GetSystemDefaultLCID", 0), 0x0409);

    /* LOCALE_ILANGUAGE (1): string, count pass, exact fit, too small */
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 1u, 0u, 0u), 5);
    gfill(D1, 0xEE, 16);
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 1u, D1, 5u), 5);
    CHECK(gstreq(D1, "0409") && g8(D1 + 5) == 0xEE);
    clear_error();
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 1u, D1, 4u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 1u, 0u, 5u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    /* default selectors (LOCALE_USER_DEFAULT 0x400, SYSTEM_DEFAULT 0x800) */
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0400u, 1u, D1, 16u), 5);
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0800u, 1u, D1, 16u), 5);
    /* W: same text in UTF-16 */
    CHECK_EQ(gcall("GetLocaleInfoW", 4, 0x0409u, 0x1001u, D1, 32u), 8);   /* SENGLANGUAGE */
    static const uint16_t eng[] = {'E','n','g','l','i','s','h',0};
    CHECK(gweq(D1, eng, 8));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x1002u, D1, 32u), 14);  /* SENGCOUNTRY */
    CHECK(gstreq(D1, "United States"));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x2Au, D1, 32u), 7);     /* SDAYNAME1 */
    CHECK(gstreq(D1, "Monday"));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x37u, D1, 32u), 4);     /* SABBREVDAYNAME7 */
    CHECK(gstreq(D1, "Sun"));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x43u, D1, 32u), 9);     /* SMONTHNAME12 */
    CHECK(gstreq(D1, "December"));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x44u, D1, 32u), 4);     /* SABBREVMONTHNAME1 */
    CHECK(gstreq(D1, "Jan"));
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x100Eu, D1, 32u), 1);   /* empty name */
    /* LOCALE_RETURN_NUMBER: DWORD result; A = 4 units, W = 2 units */
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x20001004u, 0u, 0u), 4);
    CHECK_EQ(gcall("GetLocaleInfoW", 4, 0x0409u, 0x20001004u, 0u, 0u), 2);
    gfill(D1, 0xEE, 16);
    CHECK_EQ(gcall("GetLocaleInfoW", 4, 0x0409u, 0x20001004u, D1, 2u), 2);
    CHECK_EQ(g32(D1), 1252);                                   /* IDEFAULTANSICODEPAGE */
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x2000000Bu, D1, 4u), 4);
    CHECK_EQ(g32(D1), 437);                                    /* IDEFAULTCODEPAGE */
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x20000001u, D1, 4u), 4);
    CHECK_EQ(g32(D1), 0x409);                                  /* ILANGUAGE hex id */
    clear_error();
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x20000002u, D1, 4u), 0); /* SLANGUAGE: text */
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0409u, 0x7777u, D1, 16u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    clear_error();
    CHECK_EQ(gcall("GetLocaleInfoA", 4, 0x0411u, 1u, D1, 16u), 0);        /* ja-JP: not installed */
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);

    /* IsValidLocale */
    CHECK_EQ(gcall("IsValidLocale", 2, 0x0409u, 1u), 1);
    CHECK_EQ(gcall("IsValidLocale", 2, 0x0409u, 2u), 1);
    CHECK_EQ(gcall("IsValidLocale", 2, 0x0411u, 1u), 0);
    clear_error();
    CHECK_EQ(gcall("IsValidLocale", 2, 0x0409u, 4u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);

    /* EnumSystemLocalesA: the guest callback is called back with "00000409" */
    enum_calls = 0; enum_seen[0] = 0; enum_ret = 1;
    CHECK_EQ(gcall("EnumSystemLocalesA", 2, ENUMPROC, 1u), 1);
    CHECK_EQ(enum_calls, 1);
    CHECK(!strcmp(enum_seen, "00000409"));
    enum_ret = 0;
    CHECK_EQ(gcall("EnumSystemLocalesA", 2, ENUMPROC, 2u), 1);
    CHECK_EQ(enum_calls, 2);
    enum_ret = 1;
    CHECK_EQ(gcall("EnumSystemLocalesA", 2, ENUMPROC, 4u), 1);     /* alternate sorts: none */
    CHECK_EQ(enum_calls, 2);
    clear_error();
    CHECK_EQ(gcall("EnumSystemLocalesA", 2, ENUMPROC, 0u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("EnumSystemLocalesA", 2, 0u, 1u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
}

static void test_lcmap(void) {
    /* ASCII lower/upper incl. terminator, in place */
    gputs(S1, "Hello, World 123");
    CHECK_EQ(gcall("LCMapStringA", 6, 0x409u, 0x100u, S1, (uint32_t)-1, D1, 32u), 17);
    CHECK(gstreq(D1, "hello, world 123"));
    CHECK_EQ(gcall("LCMapStringA", 6, 0x409u, 0x200u, S1, (uint32_t)-1, S1, 32u), 17);
    CHECK(gstreq(S1, "HELLO, WORLD 123"));                      /* src == dst */
    CHECK_EQ(gcall("LCMapStringA", 6, 0x400u, 0x100u, S1, (uint32_t)-1, 0u, 0u), 17);
    CHECK_EQ(gcall("LCMapStringA", 6, 0x409u, 0x100u, S1, 5u, D1, 5u), 5);

    /* A path works through CP1252: E-acute <-> e-acute, y-diaeresis upper is 0x9F */
    const uint8_t a1[] = {0xC9, 0xE9, 0xFF, 0xB5, 0xDF, 0x8A, 0};
    gput(S1, a1, sizeof a1);
    CHECK_EQ(gcall("LCMapStringA", 6, 0x409u, 0x100u, S1, 7u, D1, 8u), 7);
    CHECK(g8(D1) == 0xE9 && g8(D1 + 1) == 0xE9 && g8(D1 + 2) == 0xFF &&
          g8(D1 + 4) == 0xDF && g8(D1 + 5) == 0x9A);           /* S-caron -> s-caron */
    CHECK_EQ(gcall("LCMapStringA", 6, 0x409u, 0x200u, S1, 7u, D1, 8u), 7);
    CHECK(g8(D1) == 0xC9 && g8(D1 + 1) == 0xC9 && g8(D1 + 2) == 0x9F &&
          g8(D1 + 3) == 0xB5 /* micro: upper is outside CP1252 -> unchanged */ &&
          g8(D1 + 4) == 0xDF && g8(D1 + 5) == 0x8A);

    /* W: Latin-1, Latin Extended-A, Greek, Cyrillic */
    static const uint16_t src[] = {0x00C0, 0x0100, 0x0139, 0x017D, 0x0391, 0x03A3,
                                   0x0416, 0x0401, 0x00D7, 0x00DF, 0x0178, 0};
    static const uint16_t low[] = {0x00E0, 0x0101, 0x013A, 0x017E, 0x03B1, 0x03C3,
                                   0x0436, 0x0451, 0x00D7, 0x00DF, 0x00FF, 0};
    gputws(S1, src);
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x100u, S1, (uint32_t)-1, D1, 32u), 12);
    CHECK(gweq(D1, low, 12));
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x200u, D1, (uint32_t)-1, D2, 32u), 12);
    static const uint16_t up[] = {0x00C0, 0x0100, 0x0139, 0x017D, 0x0391, 0x03A3,
                                  0x0416, 0x0401, 0x00D7, 0x00DF, 0x0178, 0};
    CHECK(gweq(D2, up, 12));
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x200u, S1, 3u, D1, 2u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INSUFFICIENT_BUFFER);
    /* flag validation */
    clear_error();
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x300u, S1, 3u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);            /* lower|upper */
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x80000000u, S1, 3u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x400u, S1, 3u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);     /* SORTKEY */
    CHECK_EQ(gcall("LCMapStringW", 6, 0x411u, 0x100u, S1, 3u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("LCMapStringW", 6, 0x409u, 0x100u, 0u, 3u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
}

static void test_string_type(void) {
    static const uint16_t s[] = {'A', 'a', 'G', '1', ' ', '\t', '\n', 0, '!',
                                 0x00E9, 0x00C9, 0x00D7, 0x00A0, 0x0394, 0x2003};
    static const uint16_t want[] = {0x0181, 0x0182, 0x0101, 0x0084, 0x0048, 0x0068,
                                    0x0028, 0x0020, 0x0010, 0x0102, 0x0101, 0x0010,
                                    0x0048, 0x0101, 0x0048};
    gputw(S1, s, 15);
    gfill(D1, 0xEE, 64);
    CHECK_EQ(gcall("GetStringTypeW", 4, 1u, S1, 15u, D1), 1);
    CHECK(gweq(D1, want, 15));
    CHECK_EQ(g8(D1 + 30), 0xEE);
    /* A: bytes through CP1252 (0x80 = euro: unclassified here) */
    const uint8_t b[] = {'z', 0xE9, 0xC9, 0x80, 0};
    gput(S1, b, 5);
    CHECK_EQ(gcall("GetStringTypeA", 5, 0x409u, 1u, S1, (uint32_t)-1, D1), 1);   /* includes NUL */
    static const uint16_t wa[] = {0x0102, 0x0102, 0x0101, 0x0000, 0x0020};
    CHECK(gweq(D1, wa, 5));
    clear_error();
    CHECK_EQ(gcall("GetStringTypeW", 4, 2u, S1, 1u, D1), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);
    CHECK_EQ(gcall("GetStringTypeW", 4, 8u, S1, 1u, D1), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("GetStringTypeW", 4, 1u, S1, 0u, D1), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("GetStringTypeW", 4, 1u, S1, 1u, 0u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("GetStringTypeA", 5, 0x411u, 1u, S1, 1u, D1), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
}

static int cmpA(const char *a, int32_t la, const char *b, int32_t lb, uint32_t flags) {
    gput(S1, a, (uint32_t)strlen(a) + 1u);
    gput(S2, b, (uint32_t)strlen(b) + 1u);
    return (int)gcall("CompareStringA", 6, 0x409u, flags, S1, (uint32_t)la, S2, (uint32_t)lb);
}

static void test_compare(void) {
    CHECK_EQ(cmpA("abc", -1, "abc", -1, 0), 2);
    CHECK_EQ(cmpA("abc", -1, "abd", -1, 0), 1);
    CHECK_EQ(cmpA("abd", -1, "abc", -1, 0), 3);
    CHECK_EQ(cmpA("ab", -1, "abc", -1, 0), 1);
    CHECK_EQ(cmpA("abc", 3, "abcX", -1, 0), 1);
    CHECK_EQ(cmpA("abcX", 3, "abc", -1, 0), 2);                /* counted lengths */
    CHECK_EQ(cmpA("", -1, "", -1, 0), 2);
    /* letters sort alphabetically regardless of case ... */
    CHECK_EQ(cmpA("a", -1, "B", -1, 0), 1);
    CHECK_EQ(cmpA("B", -1, "a", -1, 0), 3);
    /* ... with lowercase before uppercase as the tie-break, unless ignored */
    CHECK_EQ(cmpA("a", -1, "A", -1, 0), 1);
    CHECK_EQ(cmpA("A", -1, "a", -1, 0), 3);
    CHECK_EQ(cmpA("a", -1, "A", -1, 1), 2);                    /* NORM_IGNORECASE */
    CHECK_EQ(cmpA("Hello", -1, "hELLO", -1, 1), 2);
    /* symbols < digits < letters */
    CHECK_EQ(cmpA("-", -1, "0", -1, 0), 1);
    CHECK_EQ(cmpA("9", -1, "a", -1, 0), 1);
    CHECK_EQ(cmpA("_", -1, "a", -1, 0), 1);
    CHECK_EQ(cmpA("a-b", -1, "ab", -1, 4), 2);                 /* NORM_IGNORESYMBOLS */
    CHECK_EQ(cmpA("a-b", -1, "ab", -1, 0), 1);
    /* accents: primary letter first, accent as second level */
    CHECK_EQ(cmpA("\xE9", -1, "e", -1, 0), 3);
    CHECK_EQ(cmpA("\xE9", -1, "f", -1, 0), 1);
    CHECK_EQ(cmpA("\xE9", -1, "e", -1, 2), 2);                 /* NORM_IGNORENONSPACE */
    CHECK_EQ(cmpA("\xE9", -1, "e", -1, 3), 2);
    /* errors */
    clear_error();
    CHECK_EQ(cmpA("a", -1, "a", -1, 0x8000), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_INVALID_FLAGS);
    CHECK_EQ(gcall("CompareStringA", 6, 0x409u, 0u, 0u, 1u, S2, 1u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    CHECK_EQ(gcall("CompareStringA", 6, 0x411u, 0u, S1, 1u, S2, 1u), 0);
    CHECK_EQ(last_error(), D2R_ERROR_INVALID_PARAMETER);
    /* W */
    static const uint16_t a1[] = {0x0414, 0x0430, 0}, a2[] = {0x0434, 0x0430, 0};
    gputws(S1, a1);
    gputws(S2, a2);
    CHECK_EQ(gcall("CompareStringW", 6, 0x409u, 0u, S1, (uint32_t)-1, S2, (uint32_t)-1), 3);
    CHECK_EQ(gcall("CompareStringW", 6, 0x409u, 1u, S1, (uint32_t)-1, S2, (uint32_t)-1), 2);
    /* embedded NULs with explicit counts are compared as characters */
    static const uint16_t n1[] = {'a', 0, 'b'}, n2[] = {'a', 0, 'c'};
    gputw(S1, n1, 3);
    gputw(S2, n2, 3);
    CHECK_EQ(gcall("CompareStringW", 6, 0x409u, 0u, S1, 3u, S2, 3u), 1);
}

static void test_lstrlen(void) {
    gputs(S1, "twelve chars");
    CHECK_EQ(gcall("lstrlenA", 1, S1), 12);
    gputs(S1, "");
    CHECK_EQ(gcall("lstrlenA", 1, S1), 0);
    CHECK_EQ(gcall("lstrlenA", 1, 0u), 0);
    int before = mem_traps;
    CHECK_EQ(gcall("lstrlenA", 1, UNMAPPED), 0);               /* Win32 swallows the AV */
    CHECK_EQ(mem_traps, before);
}

static void test_faults(void) {
    gputs(S1, "abc");
    int t0 = mem_traps;
    clear_error();
    /* unreadable source: loud arena trap + ERROR_NOACCESS, no host crash */
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, UNMAPPED, 4u, D1, 8u), 0);
    CHECK_EQ(last_error(), D2R_K32T_ERROR_NOACCESS);
    CHECK(mem_traps == t0 + 1);
    CHECK(strstr(last_mem_trap, "unmapped") != NULL);
    /* NUL scan running off the end of a mapped region */
    uint32_t edge = DATA + DATA_SZ - 4u;
    gfill(edge, 'x', 4);
    t0 = mem_traps;
    CHECK_EQ(gcall("MultiByteToWideChar", 6, 1252u, 0u, edge, (uint32_t)-1, D1, 8u), 0);
    CHECK(mem_traps == t0 + 1);
    /* unwritable destination: the guarded store traps, the call does not crash */
    t0 = mem_traps;
    (void)gcall("MultiByteToWideChar", 6, 1252u, 0u, S1, 4u, UNMAPPED, 8u);
    CHECK(mem_traps >= t0 + 1);
    t0 = mem_traps;
    (void)gcall("GetCPInfo", 2, 1252u, UNMAPPED);
    CHECK(mem_traps >= t0 + 1);
    CHECK_EQ(cpu_traps, 0);                                     /* no dispatcher trap */
}

static void test_dispatcher_counters(void) {
    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    CHECK_EQ(st.shim_calls, 407);
    CHECK_EQ(st.unresolved, 0);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--dump")) {
        for (uint32_t i = 0; i < d2r_kernel32_text_count(); i++) {
            const char *name; uint32_t nargs; d2r_conv conv;
            (void)d2r_kernel32_text_describe(i, &name, &nargs, &conv);
            printf("%s %u %s\n", name, nargs * 4u, conv == D2R_CONV_STDCALL ? "stdcall" : "cdecl");
        }
        return 0;
    }
    d2r_cpu_set_trap(on_cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, on_mem_trap, NULL);
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK_EQ(d2r_pe_thunk_count(img), NK);

    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK_EQ(d2r_dispatch_add_image(img), 0);

    /* installed BEFORE registration: nothing may bind without a contract */
    static d2r_import_contract contracts[NK];
    for (uint32_t i = 0; i < NK; i++) {
        contracts[i].dll = "kernel32.dll";
        contracts[i].name = K[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)K[i].bytes;
    }
    d2r_dispatch_set_contracts(contracts, (uint32_t)NK);
    CHECK_EQ(d2r_register_kernel32_text(), 0);
    CHECK_EQ(d2r_register_kernel32_text(), 0);                  /* idempotent */
    d2r_kernel32_text_reset();

    CHECK_EQ(d2r_mem_map(mem, DATA, DATA_SZ, D2R_PROT_READ | D2R_PROT_WRITE), 0);
    CHECK_EQ(d2r_thread_setup_main(&cpu, mem), 0);

    test_registry();
    test_last_error();
    test_command_line();
    test_environment();
    test_code_pages();
    test_mb2wc();
    test_wc2mb();
    test_roundtrips();
    test_locale();
    test_lcmap();
    test_string_type();
    test_compare();
    test_lstrlen();
    test_faults();
    test_dispatcher_counters();

#ifdef D2R_TEXT_EXTRA_TESTS
    D2R_TEXT_EXTRA_TESTS();
#endif

    if (cpu_traps) fprintf(stderr, "unexpected cpu trap: %s\n", last_cpu_trap);
    d2r_mem_destroy(mem);
    if (failures) {
        fprintf(stderr, "kernel32_text_test: %d FAILED\n", failures);
        return 1;
    }
    printf("kernel32_text_test: all checks passed (%llu shim calls)\n",
           (unsigned long long)d2r_dispatch_get_stats().shim_calls);
    return 0;
}
