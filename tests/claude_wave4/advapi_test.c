/* tests/claude_wave4/advapi_test.c — ADVAPI32 adapter acceptance.
 *
 * A synthetic PE (built in memory, independently authored; no Blizzard
 * bytes) imports every ADVAPI32 function the adapter registers. Hand-written
 * "lifted" guest code calls them through their IAT slots exactly the way
 * pcodelift emits imports (push args right-to-left, CALLIND through the IAT,
 * `ret`), so the full path is exercised: IAT thunk -> contract check ->
 * d2r_register_shim body -> winshim registry -> guest memory. The dispatcher
 * runs WITH an import-contract table installed, so a wrong nargs / pop size /
 * convention for any adapter traps at bind time and fails this test.
 *
 * The contract table below is hand-transcribed from
 * metadata/win32-import-contracts.json (all 19 rows: stdcall, status
 * verified); `--dump-contracts` prints it so the report can diff it against
 * the catalogue with a script.
 *
 * Registry isolation: d2r_registry_reset() before and after; the only
 * persistence hook installed is an in-memory capture. Nothing touches disk
 * or the host registry.
 *
 * Build (see docs/reversing/adapters/ADVAPI.md):
 *   cc -std=c11 -Wall -Wextra -Iruntime/include -o build/claude-wave4/advapi/advapi_test \
 *      tests/claude_wave4/advapi_test.c runtime/src/advapi_adapters.c \
 *      runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *      runtime/src/pe_image.c runtime/src/address_space.c -pthread
 */
#include "d2r/advapi_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int ntraps;
static char first_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
}
static int nmemtraps;
static void count_mem_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    nmemtraps++;
}

/* ---- the catalogue rows under test (hand-transcribed) --------------------- */
typedef struct { const char *name; int16_t stack_bytes; } row;
static const row ROWS[D2R_ADVAPI_SHIM_COUNT] = {
    {"CloseServiceHandle", 4},  {"FreeSid", 4},
    {"GetUserNameA", 8},        {"OpenSCManagerA", 12},
    {"OpenServiceA", 12},       {"RegCloseKey", 4},
    {"RegCreateKeyA", 12},      {"RegCreateKeyExA", 36},
    {"RegDeleteKeyA", 8},       {"RegDeleteValueA", 8},
    {"RegEnumValueA", 32},      {"RegFlushKey", 4},
    {"RegOpenKeyA", 12},        {"RegOpenKeyExA", 20},
    {"RegQueryValueExA", 24},   {"RegSetValueExA", 24},
    {"RegisterServiceCtrlHandlerA", 8},
    {"SetServiceStatus", 8},    {"StartServiceCtrlDispatcherA", 4},
};
static d2r_import_contract contracts[D2R_ADVAPI_SHIM_COUNT];
static int called[D2R_ADVAPI_SHIM_COUNT];

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one ADVAPI32 import dir) */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT_OFF 0x100u
#define IAT    (BASE + RDATA + IAT_OFF)
#define FILE_LEN 0xC00u

static uint8_t pe[FILE_LEN];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static void build_pe(void) {
    const uint32_t n = D2R_ADVAPI_SHIM_COUNT;
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);          /* import dir */
    static const struct { const char *nm; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].nm, strlen(s[i].nm));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600; /* file offset of .rdata */
    p32(r + 0, RDATA + 0x40);   /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x180); /* Name              */
    p32(r + 16, RDATA + IAT_OFF); /* FirstThunk       */
    memcpy(pe + r + 0x180, "ADVAPI32.dll", 13);
    uint32_t nm = 0x200;
    for (uint32_t i = 0; i < n; i++) {
        p32(r + 0x40 + 4 * i, RDATA + nm);
        p32(r + IAT_OFF + 4 * i, RDATA + nm);
        memcpy(pe + r + nm + 2, ROWS[i].name, strlen(ROWS[i].name) + 1);
        nm += 2 + (uint32_t)strlen(ROWS[i].name) + 1;
        nm = (nm + 1) & ~1u;
    }
}

/* ---- guest "lifted" trampoline (pcodelift shape) ------------------------ */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static void call_iat(d2r_cpu *c, uint32_t slot, uint32_t pc) {
    push(c, pc + 6u);
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, slot, 4, pc), pc);
}
static void ret_n(d2r_cpu *c, uint32_t n) {
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

static uint32_t g_slot, g_nargs, g_args[D2R_SHIM_MAX_ARGS];

/* 0x401000: push g_args right-to-left; call [IAT + 4*g_slot]; ret.  The
 * import's own contract decides how many bytes are popped. */
static void f_00401000(d2r_cpu *c) {
    for (uint32_t i = g_nargs; i-- > 0;) push(c, g_args[i]);
    call_iat(c, IAT + 4u * g_slot, 0x401000);
    ret_n(c, 0);
}
static const d2r_target targets[] = {{0x00401000u, f_00401000}};

static d2r_memory *mem;
static d2r_cpu cpu;

static int slot_of(const char *name) {
    for (uint32_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++)
        if (!strcmp(ROWS[i].name, name)) return (int)i;
    return -1;
}

/* Call ADVAPI32!name with exactly the catalogue's argument count. Verifies
 * the guest stack comes back balanced (the contract's pop is applied). */
static uint32_t G(const char *name, ...) {
    int s = slot_of(name);
    if (s < 0) { fprintf(stderr, "no such import %s\n", name); failures++; return 0; }
    uint32_t n = (uint32_t)ROWS[s].stack_bytes / 4u;
    va_list ap;
    va_start(ap, name);
    for (uint32_t i = 0; i < n; i++) g_args[i] = va_arg(ap, uint32_t);
    va_end(ap);
    g_slot = (uint32_t)s;
    g_nargs = n;
    called[s] = 1;
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    uint32_t r = d2r_call_guest(&cpu, 0x00401000u, NULL, 0);
    CHECK(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);
    return r;
}

/* ---- guest scratch memory ------------------------------------------------ */
#define SCRATCH 0x00500000u
#define SCRATCH_SIZE 0x10000u
static uint32_t scratch_top;
static void scratch_reset(void) { scratch_top = SCRATCH; }
static uint32_t gbuf(uint32_t n, uint8_t fill) {
    uint32_t a = scratch_top;
    scratch_top += (n + 15u) & ~15u;
    for (uint32_t i = 0; i < n; i++) d2r_store8(mem, a + i, fill, 0);
    return a;
}
static uint32_t gstr(const char *s) {
    uint32_t n = (uint32_t)strlen(s) + 1u;
    uint32_t a = gbuf(n, 0);
    for (uint32_t i = 0; i < n; i++) d2r_store8(mem, a + i, (uint8_t)s[i], 0);
    return a;
}
static uint32_t gdw(uint32_t v) {
    uint32_t a = gbuf(4, 0);
    d2r_store32(mem, a, v, 0);
    return a;
}
static uint32_t rd32(uint32_t a) { return d2r_load32(mem, a, 0); }
static int gbytes_eq(uint32_t a, const void *want, uint32_t n) {
    const uint8_t *w = want;
    for (uint32_t i = 0; i < n; i++)
        if (d2r_load8(mem, a + i, 0) != w[i]) return 0;
    return 1;
}

/* ---- persistence capture (in memory only) --------------------------------- */
static int  saves;
static char save_path[520];
static uint32_t save_type, save_len;
static uint8_t save_data[64];
static void capture_save(const char *path, uint32_t type, const uint8_t *data,
                         uint32_t len, void *user) {
    (void)user;
    saves++;
    snprintf(save_path, sizeof save_path, "%s", path);
    save_type = type;
    save_len = len;
    memcpy(save_data, data, len < sizeof save_data ? len : sizeof save_data);
}

static void set_lasterr_sentinel(void) { d2r_SetLastError(0x1234u); }
static int lasterr_untouched(void) { return d2r_GetLastError() == 0x1234u; }

#define D2_KEY "SOFTWARE\\Blizzard Entertainment\\Diablo II"
#define D2_BETA "SOFTWARE\\Blizzard Entertainment\\Diablo II Beta"
#define KEY_READ_ACCESS 0x20019u
#define KEY_ALL_ACCESS_BITS 0xF003Fu

static void seed_registry(void) {
    static const uint8_t path[] = "C:\\Games\\Diablo II";           /* 19 incl NUL */
    static const uint8_t dword_1[4] = {1, 0, 0, 0};
    static const uint8_t gamma[4] = {0x40, 0, 0, 0};
    static const uint8_t bnet[] = "bnet.example.invalid";
    static const uint8_t blob[3] = {0xDE, 0xAD, 0x00};
    CHECK(d2r_registry_import("HKLM\\" D2_KEY "\\InstallPath", D2R_REG_SZ, path,
                              sizeof path));
    CHECK(d2r_registry_import("HKCU\\" D2_KEY "\\Resolution", D2R_REG_DWORD,
                              dword_1, 4));
    CHECK(d2r_registry_import("HKCU\\" D2_KEY "\\Gamma", D2R_REG_DWORD, gamma, 4));
    CHECK(d2r_registry_import("HKCU\\" D2_KEY "\\Last BNet", D2R_REG_SZ, bnet,
                              sizeof bnet));
    CHECK(d2r_registry_import("HKCU\\" D2_KEY "\\Persistent Ignore",
                              D2R_REG_BINARY, blob, sizeof blob));
}

static void test_registration(void) {
    size_t n = 0;
    const d2r_advapi_entry *e = d2r_advapi_entries(&n);
    CHECK(n == D2R_ADVAPI_SHIM_COUNT && e);
    for (uint32_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++) {
        int s = slot_of(e[i].name);
        CHECK(s >= 0);
        if (s < 0) continue;
        CHECK(e[i].stack_bytes == (uint32_t)ROWS[s].stack_bytes);
        CHECK(e[i].conv == D2R_CONV_STDCALL);
        for (uint32_t j = 0; j < i; j++) CHECK(strcmp(e[j].name, e[i].name));
    }
    CHECK(d2r_register_advapi() == 0);
    CHECK(d2r_register_advapi() == 0); /* idempotent replace */
}

static void test_predefined_and_invalid_handles(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t out = gdw(0xAAAAAAAAu);
    /* an empty subkey opens the predefined key itself */
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, gstr(""), 0u, KEY_READ_ACCESS, out) == 0);
    CHECK(rd32(out) == D2R_HKEY_CURRENT_USER);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_LOCAL_MACHINE, 0u, 0u, KEY_READ_ACCESS, out) == 0);
    CHECK(rd32(out) == D2R_HKEY_LOCAL_MACHINE);
    CHECK(G("RegCloseKey", D2R_HKEY_CURRENT_USER) == 0);       /* never invalidated */
    CHECK(G("RegCloseKey", D2R_HKEY_CURRENT_USER) == 0);
    CHECK(G("RegFlushKey", D2R_HKEY_CLASSES_ROOT) == 0);
    CHECK(G("RegFlushKey", D2R_HKEY_USERS) == 0);
    CHECK(G("RegFlushKey", D2R_HKEY_CURRENT_CONFIG) == 0);
    /* HKEY_PERFORMANCE_DATA / HKEY_DYN_DATA / NULL / junk are not keys */
    const uint32_t bad[] = {0x80000004u, 0x80000006u, 0u, 0x12345678u, 0x40000000u,
                            0x400000FFu, 0xFFFFFFFFu};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(G("RegCloseKey", bad[i]) == D2R_ERROR_INVALID_HANDLE);
        CHECK(G("RegFlushKey", bad[i]) == D2R_ERROR_INVALID_HANDLE);
        CHECK(G("RegOpenKeyA", bad[i], gstr("x"), out) == D2R_ERROR_INVALID_HANDLE);
        CHECK(G("RegQueryValueExA", bad[i], gstr("v"), 0u, 0u, 0u, 0u) ==
              D2R_ERROR_INVALID_HANDLE);
        CHECK(G("RegSetValueExA", bad[i], gstr("v"), 0u, D2R_REG_DWORD, gstr("abcd"), 4u) ==
              D2R_ERROR_INVALID_HANDLE);
        CHECK(G("RegEnumValueA", bad[i], 0u, 0u, 0u, 0u, 0u, 0u, 0u) ==
              D2R_ERROR_INVALID_HANDLE);
    }
    CHECK(rd32(out) == D2R_HKEY_LOCAL_MACHINE); /* failures never write results */
    CHECK(lasterr_untouched());                 /* Reg* never set LastError   */
}

static void test_open_and_query(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t phk = gdw(0);
    /* missing key: ERROR_FILE_NOT_FOUND returned, *phk untouched */
    CHECK(G("RegOpenKeyExA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY "\\Nope"), 0u,
            KEY_READ_ACCESS, phk) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(rd32(phk) == 0);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY), 0u, KEY_READ_ACCESS,
            phk) == 0);
    uint32_t hklm_d2 = rd32(phk);
    CHECK((hklm_d2 & 0xC0000000u) == 0x40000000u);

    /* --- save path (InstallPath, REG_SZ) -------------------------------- */
    const char want_path[] = "C:\\Games\\Diablo II";
    uint32_t type = gdw(0xFFFFFFFFu), cb = gdw(0);
    /* size + type query: data NULL, cbData provided */
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("InstallPath"), 0u, type, 0u, cb) == 0);
    CHECK(rd32(type) == D2R_REG_SZ && rd32(cb) == sizeof want_path);
    /* type-only query: neither data nor cbData */
    d2r_store32(mem, type, 0xFFFFFFFFu, 0);
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("installpath"), 0u, type, 0u, 0u) == 0);
    CHECK(rd32(type) == D2R_REG_SZ); /* value names are case-insensitive */
    /* exact-size fetch */
    uint32_t buf = gbuf(64, 0x5A);
    d2r_store32(mem, cb, sizeof want_path, 0);
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("InstallPath"), 0u, type, buf, cb) == 0);
    CHECK(rd32(cb) == sizeof want_path);
    CHECK(gbytes_eq(buf, want_path, sizeof want_path));
    CHECK(d2r_load8(mem, buf + sizeof want_path, 0) == 0x5A); /* no overrun */
    /* oversized buffer: *cbData comes back as the bytes written, not capacity */
    uint32_t big = gbuf(260, 0x5A);
    d2r_store32(mem, cb, 260, 0);
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("InstallPath"), 0u, type, big, cb) == 0);
    CHECK(rd32(cb) == sizeof want_path && gbytes_eq(big, want_path, sizeof want_path));
    /* too small: MORE_DATA, needed size reported, type reported, buffer intact */
    uint32_t small = gbuf(8, 0x5A);
    d2r_store32(mem, cb, 3, 0);
    d2r_store32(mem, type, 0, 0);
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("InstallPath"), 0u, type, small, cb) ==
          D2R_ERROR_MORE_DATA);
    CHECK(rd32(cb) == sizeof want_path && rd32(type) == D2R_REG_SZ);
    CHECK(d2r_load8(mem, small, 0) == 0x5A && d2r_load8(mem, small + 2, 0) == 0x5A);
    /* data without a size pointer is invalid; missing value is FILE_NOT_FOUND */
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("InstallPath"), 0u, 0u, buf, 0u) ==
          D2R_ERROR_INVALID_PARAMETER);
    d2r_store32(mem, cb, 64, 0);
    CHECK(G("RegQueryValueExA", hklm_d2, gstr("NoSuchValue"), 0u, type, buf, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(rd32(cb) == 64); /* untouched on failure */
    /* NULL name = the unnamed default value, which was never set */
    CHECK(G("RegQueryValueExA", hklm_d2, 0u, 0u, 0u, 0u, cb) == D2R_ERROR_FILE_NOT_FOUND);
    /* over-long names cannot exist */
    char longname[200];
    memset(longname, 'n', sizeof longname - 1);
    longname[sizeof longname - 1] = 0;
    CHECK(G("RegQueryValueExA", hklm_d2, gstr(longname), 0u, 0u, 0u, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);

    /* --- preferences under HKCU (DWORD, SZ, BINARY) --------------------- */
    CHECK(G("RegOpenKeyA", D2R_HKEY_CURRENT_USER, gstr(D2_KEY), phk) == 0);
    uint32_t hkcu_d2 = rd32(phk);
    d2r_store32(mem, cb, 4, 0);
    CHECK(G("RegQueryValueExA", hkcu_d2, gstr("Resolution"), 0u, type, buf, cb) == 0);
    CHECK(rd32(type) == D2R_REG_DWORD && rd32(cb) == 4 && rd32(buf) == 1);
    d2r_store32(mem, cb, 4, 0);
    CHECK(G("RegQueryValueExA", hkcu_d2, gstr("Gamma"), 0u, type, buf, cb) == 0);
    CHECK(rd32(type) == D2R_REG_DWORD && rd32(buf) == 0x40);
    d2r_store32(mem, cb, 3, 0);
    CHECK(G("RegQueryValueExA", hkcu_d2, gstr("Persistent Ignore"), 0u, type, buf, cb) == 0);
    CHECK(rd32(type) == D2R_REG_BINARY && rd32(cb) == 3 &&
          gbytes_eq(buf, "\xDE\xAD\x00", 3));
    d2r_store32(mem, cb, 64, 0);
    CHECK(G("RegQueryValueExA", hkcu_d2, gstr("Last BNet"), 0u, type, buf, cb) == 0);
    CHECK(rd32(type) == D2R_REG_SZ && rd32(cb) == 21 &&
          gbytes_eq(buf, "bnet.example.invalid", 21));
    /* HKLM and HKCU are separate roots */
    CHECK(G("RegQueryValueExA", hkcu_d2, gstr("InstallPath"), 0u, 0u, 0u, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);

    CHECK(G("RegCloseKey", hklm_d2) == 0);
    CHECK(G("RegCloseKey", hkcu_d2) == 0);
    CHECK(lasterr_untouched());
}

static void test_create_set_and_persist(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t phk = gdw(0), disp = gdw(0xFFFFFFFFu);
    const char *sub = "Software\\Blizzard Entertainment\\Diablo II\\Fresh";
    /* new key: REG_CREATED_NEW_KEY (1); existing: REG_OPENED_EXISTING_KEY (2) */
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr(sub), 0u, 0u, 0u,
            KEY_ALL_ACCESS_BITS, 0u, phk, disp) == 0);
    CHECK(rd32(disp) == D2R_REG_CREATED_NEW_KEY);
    uint32_t h1 = rd32(phk);
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr(sub), 0u, 0u, 0u,
            KEY_ALL_ACCESS_BITS, 0u, phk, disp) == 0);
    CHECK(rd32(disp) == D2R_REG_OPENED_EXISTING_KEY);
    CHECK(rd32(phk) == h1);                 /* same key, same handle value */
    /* disposition is optional */
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr(sub), 0u, 0u, 0u,
            KEY_ALL_ACCESS_BITS, 0u, phk, 0u) == 0);
    /* RegCreateKeyA creates under an open key; RegOpenKeyA finds it again */
    CHECK(G("RegCreateKeyA", h1, gstr("Child"), phk) == 0);
    uint32_t child = rd32(phk);
    CHECK(G("RegOpenKeyA", h1, gstr("child"), phk) == 0 && rd32(phk) == child);
    /* component the shim cannot represent is refused cleanly */
    char longcomp[200];
    memset(longcomp, 'c', sizeof longcomp - 1);
    longcomp[sizeof longcomp - 1] = 0;
    CHECK(G("RegCreateKeyA", h1, gstr(longcomp), phk) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegOpenKeyA", h1, gstr(longcomp), phk) == D2R_ERROR_FILE_NOT_FOUND);

    /* set/query roundtrip + persistence path */
    d2r_registry_set_persist(capture_save, NULL, NULL);
    saves = 0;
    uint32_t val = gdw(0x00000003u);
    CHECK(G("RegSetValueExA", h1, gstr("Resolution"), 0u, D2R_REG_DWORD, val, 4u) == 0);
    CHECK(saves == 1);
    /* components keep the case of the first creator (seeded as SOFTWARE) */
    CHECK(!strcasecmp(save_path,
          "HKCU\\Software\\Blizzard Entertainment\\Diablo II\\Fresh\\Resolution"));
    CHECK(!strncmp(save_path, "HKCU\\", 5));
    CHECK(save_type == D2R_REG_DWORD && save_len == 4 && save_data[0] == 3);
    uint32_t type = gdw(0), cb = gdw(4), out = gbuf(16, 0);
    CHECK(G("RegQueryValueExA", h1, gstr("Resolution"), 0u, type, out, cb) == 0);
    CHECK(rd32(type) == D2R_REG_DWORD && rd32(cb) == 4 && rd32(out) == 3);
    /* overwrite with a different type and size */
    CHECK(G("RegSetValueExA", h1, gstr("Resolution"), 0u, D2R_REG_SZ, gstr("hi"), 3u) == 0);
    d2r_store32(mem, cb, 16, 0);
    CHECK(G("RegQueryValueExA", h1, gstr("RESOLUTION"), 0u, type, out, cb) == 0);
    CHECK(rd32(type) == D2R_REG_SZ && rd32(cb) == 3 && gbytes_eq(out, "hi", 3));
    /* zero-length value; unnamed default value */
    CHECK(G("RegSetValueExA", h1, gstr("Empty"), 0u, D2R_REG_BINARY, 0u, 0u) == 0);
    d2r_store32(mem, cb, 99, 0);
    CHECK(G("RegQueryValueExA", h1, gstr("Empty"), 0u, type, out, cb) == 0);
    CHECK(rd32(type) == D2R_REG_BINARY && rd32(cb) == 0);
    CHECK(G("RegSetValueExA", h1, 0u, 0u, D2R_REG_SZ, gstr("dflt"), 5u) == 0);
    d2r_store32(mem, cb, 16, 0);
    CHECK(G("RegQueryValueExA", h1, 0u, 0u, type, out, cb) == 0 && rd32(cb) == 5);
    /* bad inputs */
    CHECK(G("RegSetValueExA", h1, gstr("Bad"), 0u, D2R_REG_BINARY, 0u, 4u) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegSetValueExA", h1, gstr("Bad"), 0u, D2R_REG_BINARY, 0xDEAD0000u, 4u) ==
          D2R_ERROR_NOACCESS);
    CHECK(G("RegSetValueExA", h1, gstr(longcomp), 0u, D2R_REG_DWORD, val, 4u) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegQueryValueExA", h1, gstr("Bad"), 0u, 0u, 0u, cb) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegFlushKey", h1) == 0);

    CHECK(G("RegCloseKey", child) == 0);
    CHECK(G("RegCloseKey", h1) == 0);
    /* h1 was handed out three times above (create x3) + opened none: close the rest */
    CHECK(G("RegCloseKey", h1) == 0);
    CHECK(G("RegCloseKey", h1) == 0);
    CHECK(G("RegCloseKey", h1) == D2R_ERROR_INVALID_HANDLE); /* fully closed now */
    CHECK(G("RegSetValueExA", h1, gstr("X"), 0u, D2R_REG_DWORD, val, 4u) ==
          D2R_ERROR_INVALID_HANDLE);
    CHECK(lasterr_untouched());
}

static void test_close_accounting(void) {
    scratch_reset();
    uint32_t phk = gdw(0);
    CHECK(G("RegCreateKeyA", D2R_HKEY_CURRENT_USER, gstr("Software\\Acct"), phk) == 0);
    uint32_t h = rd32(phk);
    CHECK(G("RegOpenKeyA", D2R_HKEY_CURRENT_USER, gstr("Software\\Acct"), phk) == 0);
    CHECK(rd32(phk) == h);
    uint32_t cb = gdw(0);
    CHECK(G("RegQueryValueExA", h, gstr("v"), 0u, 0u, 0u, cb) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegCloseKey", h) == 0);
    CHECK(G("RegQueryValueExA", h, gstr("v"), 0u, 0u, 0u, cb) == D2R_ERROR_FILE_NOT_FOUND); /* still open */
    CHECK(G("RegCloseKey", h) == 0);
    CHECK(G("RegQueryValueExA", h, gstr("v"), 0u, 0u, 0u, cb) == D2R_ERROR_INVALID_HANDLE);
    CHECK(G("RegCloseKey", h) == D2R_ERROR_INVALID_HANDLE);
}

static void test_bad_guest_pointers(void) {
    scratch_reset();
    set_lasterr_sentinel();
    nmemtraps = 0;
    uint32_t phk = gdw(0x77777777u);
    const uint32_t unmapped = 0xDEAD0000u;
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, unmapped, 0u, 0u, phk) == D2R_ERROR_NOACCESS);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, gstr(D2_KEY), 0u, 0u, unmapped) ==
          D2R_ERROR_NOACCESS);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, gstr(D2_KEY), 0u, 0u, 0u) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr("Software\\NoWrite"), 0u, 0u, 0u, 0u,
            0u, phk, unmapped) == D2R_ERROR_NOACCESS);
    /* nothing was created by the failed call */
    CHECK(G("RegOpenKeyA", D2R_HKEY_CURRENT_USER, gstr("Software\\NoWrite"), phk) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(rd32(phk) == 0x77777777u);
    CHECK(G("RegQueryValueExA", D2R_HKEY_CURRENT_USER, unmapped, 0u, 0u, 0u, 0u) ==
          D2R_ERROR_NOACCESS);
    CHECK(G("RegQueryValueExA", D2R_HKEY_CURRENT_USER, gstr("x"), 0u, 0u, 0u, unmapped) ==
          D2R_ERROR_NOACCESS);
    /* Shim failure atomicity: an unmapped data buffer must not write
     * the type or byte-count outputs. Not a Windows error-output promise. */
    uint32_t keyout = gdw(0);
    CHECK(G("RegCreateKeyA", D2R_HKEY_CURRENT_USER, gstr("FaultFixture"), keyout) == 0);
    uint32_t key = rd32(keyout);
    const uint8_t byte = 42;
    CHECK(d2r_RegSetValueExA(key, "v", 0, D2R_REG_BINARY, &byte, 1) == 0);
    uint32_t typ = gdw(0xfeed), cb = gdw(1);
    CHECK(G("RegQueryValueExA", key, gstr("v"), 0u, typ, unmapped, cb) ==
          D2R_ERROR_NOACCESS);
    CHECK(rd32(typ) == 0xfeed && rd32(cb) == 1);
    CHECK(G("RegCloseKey", key) == 0);
    /* unterminated name that runs off the end of the mapping */
    uint32_t edge = SCRATCH + SCRATCH_SIZE - 4u;
    for (uint32_t i = 0; i < 4; i++) d2r_store8(mem, edge + i, 'a', 0);
    CHECK(G("RegOpenKeyA", D2R_HKEY_CURRENT_USER, edge, phk) == D2R_ERROR_NOACCESS);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_CURRENT_USER, unmapped) == D2R_ERROR_NOACCESS);
    CHECK(G("RegDeleteValueA", D2R_HKEY_CURRENT_USER, unmapped) == D2R_ERROR_NOACCESS);
    CHECK(nmemtraps == 0 && ntraps == 0); /* validated, never trapped */
    CHECK(lasterr_untouched());
}

static void test_delete_enum_and_beta_migration(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t phk = gdw(0);
    /* The boot path (stage 0x401A20) opens HKLM\...\Diablo II Beta first. */
    CHECK(G("RegOpenKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_BETA), phk) ==
          D2R_ERROR_FILE_NOT_FOUND);
    /* delete of a missing key/value is FILE_NOT_FOUND like Win32 */
    CHECK(G("RegDeleteKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_BETA)) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_LOCAL_MACHINE, 0u) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_LOCAL_MACHINE, gstr("")) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegOpenKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY), phk) == 0);
    uint32_t hd2 = rd32(phk);
    CHECK(G("RegDeleteValueA", hd2, gstr("Ghost")) == D2R_ERROR_FILE_NOT_FOUND);
    /* the shim has no delete: an existing target is refused and stays */
    CHECK(G("RegDeleteValueA", hd2, gstr("InstallPath")) == D2R_ERROR_ACCESS_DENIED);
    uint32_t cb = gdw(0);
    CHECK(G("RegQueryValueExA", hd2, gstr("InstallPath"), 0u, 0u, 0u, cb) == 0);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY)) == D2R_ERROR_ACCESS_DENIED);
    CHECK(G("RegOpenKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY), phk) == 0);
    CHECK(G("RegCloseKey", rd32(phk)) == 0);

    /* enumeration: validated, then end-of-list (documented limitation) */
    uint32_t name = gbuf(260, 0x5A), cch = gdw(260), type = gdw(0), data = gbuf(1024, 0),
             cbd = gdw(1024);
    CHECK(G("RegEnumValueA", hd2, 0u, name, cch, 0u, type, data, cbd) == D2R_ERROR_NO_MORE_ITEMS);
    CHECK(G("RegEnumValueA", hd2, 0u, name, 0u, 0u, type, data, cbd) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegEnumValueA", hd2, 0u, name, cch, 0x1000u, type, data, cbd) ==
          D2R_ERROR_INVALID_PARAMETER); /* lpReserved must be NULL */
    CHECK(d2r_load8(mem, name, 0) == 0x5A && rd32(cch) == 260);

    /* with a Beta key present the whole migration stage still terminates */
    CHECK(d2r_registry_import("HKLM\\" D2_BETA "\\InstallPath", D2R_REG_SZ,
                              (const uint8_t *)"D:\\old", 7));
    CHECK(G("RegOpenKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_BETA), phk) == 0);
    uint32_t hbeta = rd32(phk);
    CHECK(G("RegCreateKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_KEY), phk) == 0);
    uint32_t hnew = rd32(phk);
    uint32_t idx = 0;
    uint32_t rc;
    do {
        d2r_store32(mem, cch, 260, 0);
        d2r_store32(mem, cbd, 1024, 0);
        rc = G("RegEnumValueA", hbeta, idx++, name, cch, 0u, type, data, cbd);
    } while (rc == 0 && idx < 8);
    CHECK(rc == D2R_ERROR_NO_MORE_ITEMS && idx == 1);
    CHECK(G("RegCloseKey", hnew) == 0);
    CHECK(G("RegCloseKey", hbeta) == 0);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_LOCAL_MACHINE, gstr(D2_BETA)) == D2R_ERROR_ACCESS_DENIED);
    CHECK(G("RegCloseKey", hd2) == 0);
    CHECK(lasterr_untouched());
}

static void test_user_and_sid(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t buf = gbuf(32, 0x5A), cb = gdw(32);
    /* success: *cb = characters including the NUL; LastError untouched */
    CHECK(G("GetUserNameA", buf, cb) == 1);
    CHECK(rd32(cb) == sizeof D2R_ADVAPI_USER_NAME);
    CHECK(gbytes_eq(buf, D2R_ADVAPI_USER_NAME, sizeof D2R_ADVAPI_USER_NAME));
    CHECK(d2r_load8(mem, buf + sizeof D2R_ADVAPI_USER_NAME, 0) == 0x5A);
    CHECK(lasterr_untouched());
    /* exactly sized */
    d2r_store32(mem, cb, sizeof D2R_ADVAPI_USER_NAME, 0);
    CHECK(G("GetUserNameA", buf, cb) == 1);
    /* too small: FALSE + ERROR_INSUFFICIENT_BUFFER, size needed, buffer intact */
    uint32_t small = gbuf(8, 0x5A);
    d2r_store32(mem, cb, 3, 0);
    CHECK(G("GetUserNameA", small, cb) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK(rd32(cb) == sizeof D2R_ADVAPI_USER_NAME);
    CHECK(d2r_load8(mem, small, 0) == 0x5A);
    /* NULL size pointer / unmapped size pointer */
    CHECK(G("GetUserNameA", buf, 0u) == 0 && d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("GetUserNameA", buf, 0xDEAD0000u) == 0 && d2r_GetLastError() == D2R_ERROR_NOACCESS);
    /* FreeSid: NULL return means success */
    CHECK(G("FreeSid", 0u) == 0);
    CHECK(G("FreeSid", 0x12345678u) == 0);
}

static void test_service_path_fails_cleanly(void) {
    scratch_reset();
    /* Game.exe 0x401FB0: manager = OpenSCManagerA(0, 0, SC_MANAGER_ALL_ACCESS);
     * a NULL manager means "not a service" and skips the rest. */
    d2r_SetLastError(0);
    CHECK(G("OpenSCManagerA", 0u, 0u, KEY_ALL_ACCESS_BITS) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    /* the remaining bodies fail with documented statuses (LastError set) */
    CHECK(G("OpenServiceA", 0u, gstr("DIABLO2SRV"), 0xF01FFu) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    d2r_SetLastError(0);
    CHECK(G("CloseServiceHandle", 0u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    uint32_t table = gbuf(16, 0);
    CHECK(G("StartServiceCtrlDispatcherA", table) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_FAILED_SERVICE_CONTROLLER_CONNECT);
    CHECK(G("RegisterServiceCtrlHandlerA", gstr("DIABLO2SRV"), 0x401F50u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_SERVICE_DOES_NOT_EXIST);
    d2r_SetLastError(0);
    CHECK(G("SetServiceStatus", 0u, gbuf(28, 0)) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
}

int main(int argc, char **argv) {
    for (uint32_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++) {
        contracts[i].dll = "advapi32.dll";
        contracts[i].name = ROWS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = ROWS[i].stack_bytes;
    }
    if (argc > 1 && !strcmp(argv[1], "--dump-contracts")) {
        for (uint32_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++)
            printf("%s stdcall %d\n", ROWS[i].name, ROWS[i].stack_bytes);
        return 0;
    }

    d2r_cpu_set_trap(count_trap, NULL);
    d2r_registry_reset(); /* start from an isolated, empty registry */
    d2r_advapi_reset();
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, count_mem_trap, NULL);
    CHECK(d2r_mem_map(mem, SCRATCH, SCRATCH_SIZE, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    d2r_pe_image *img = NULL;
    build_pe();
    int lrc = d2r_pe_load(mem, pe, FILE_LEN, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == D2R_ADVAPI_SHIM_COUNT);

    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_dispatch_set_contracts(contracts, D2R_ADVAPI_SHIM_COUNT);
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);

    test_registration();
    seed_registry();
    test_predefined_and_invalid_handles();
    test_open_and_query();
    test_create_set_and_persist();
    test_close_accounting();
    test_bad_guest_pointers();
    test_delete_enum_and_beta_migration();
    test_user_and_sid();
    test_service_path_fails_cleanly();

    for (uint32_t i = 0; i < D2R_ADVAPI_SHIM_COUNT; i++) {
        if (!called[i]) fprintf(stderr, "never exercised: %s\n", ROWS[i].name);
        CHECK(called[i]);
    }
    if (ntraps) fprintf(stderr, "unexpected trap: %s\n", first_trap);
    CHECK(ntraps == 0);
    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    CHECK(st.unresolved == 0 && st.shim_calls > 100);

    d2r_dispatch_set_contracts(NULL, 0);
    d2r_shim_reset();
    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_mem_destroy(mem);
    d2r_advapi_reset();
    d2r_registry_reset();
    if (failures) {
        fprintf(stderr, "advapi adapters: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("advapi adapters: PASS (%llu shim calls, %u imports bound)\n",
           (unsigned long long)st.shim_calls, D2R_ADVAPI_SHIM_COUNT);
    return 0;
}
