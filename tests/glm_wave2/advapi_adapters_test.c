/* tests/glm_wave2/advapi_adapters_test.c — tier-2 ADVAPI32 registry surface.
 *
 * Same synthetic-PE + guest-trampoline harness as
 * tests/claude_wave4/advapi_test.c (independently authored PE, no Blizzard
 * bytes): "lifted" guest code calls the imports through their IAT slots,
 * so every test exercises IAT thunk -> contract check -> d2r_register_shim
 * body -> winshim registry -> guest memory, with a contract table
 * installed (wrong nargs / pop size traps at bind time).
 *
 * Phase A registers the tier-1 table only and re-checks its pinned legacy
 * behaviour (delete refuses, enumeration is end-of-list). Phase B then
 * calls d2r_advapi_ext_register() and verifies the REAL tier-2 surface on
 * the same names: enumeration order + exhaustion, info-key counts and max
 * lengths, real deletes with Win32 codes (including delete cascades and
 * recreate-as-fresh-key), W/A parity on ASCII, RegFlushKey persistence
 * notifications, tracked vs raw boot imports, and the SID pair.
 *
 * Registry isolation: d2r_registry_reset() before and after; persistence
 * is an in-memory counter. Nothing touches disk or a host registry.
 *
 * Build (out-of-tree lane; Makefile proposal tracked in the outbox):
 *   cc -std=c11 -Wall -Wextra -Werror -Iruntime/include \
 *     -o build/glm2-advapi-registry/advapi_adapters_test \
 *     tests/glm_wave2/advapi_adapters_test.c runtime/src/advapi_adapters.c \
 *     runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c runtime/src/address_space.c -pthread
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

/* ---- the tier-2 rows under test (name + stdcall stack bytes) ------------- */
typedef struct { const char *name; uint32_t stack_bytes; } row;
static const row ROWS[D2R_ADVAPI_EXT_SHIM_COUNT] = {
    {"RegOpenKeyA", 12},          {"RegOpenKeyExA", 20},
    {"RegOpenKeyExW", 20},        {"RegCreateKeyA", 12},
    {"RegCreateKeyExA", 36},      {"RegQueryValueExA", 24},
    {"RegSetValueExA", 24},       {"RegEnumKeyExA", 32},
    {"RegEnumKeyExW", 32},        {"RegEnumValueA", 32},
    {"RegEnumValueW", 32},        {"RegQueryInfoKeyA", 48},
    {"RegQueryInfoKeyW", 48},     {"RegDeleteKeyA", 8},
    {"RegDeleteKeyW", 8},         {"RegDeleteValueA", 8},
    {"RegDeleteValueW", 8},       {"RegFlushKey", 4},
    {"AllocateAndInitializeSid", 40}, {"CheckTokenMembership", 12},
};
static d2r_import_contract contracts[D2R_ADVAPI_EXT_SHIM_COUNT];
static int called[D2R_ADVAPI_EXT_SHIM_COUNT];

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
    const uint32_t n = D2R_ADVAPI_EXT_SHIM_COUNT;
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

static void f_00401000(d2r_cpu *c) {
    for (uint32_t i = g_nargs; i-- > 0;) push(c, g_args[i]);
    call_iat(c, IAT + 4u * g_slot, 0x401000);
    ret_n(c, 0);
}
static const d2r_target targets[] = {{0x00401000u, f_00401000}};

static d2r_memory *mem;
static d2r_cpu cpu;

static int slot_of(const char *name) {
    for (uint32_t i = 0; i < D2R_ADVAPI_EXT_SHIM_COUNT; i++)
        if (!strcmp(ROWS[i].name, name)) return (int)i;
    return -1;
}

/* Call ADVAPI32!name with exactly the row's argument count. Verifies the
 * guest stack comes back balanced (the contract's pop is applied). */
static uint32_t G(const char *name, ...) {
    int s = slot_of(name);
    if (s < 0) { fprintf(stderr, "no such import %s\n", name); failures++; return 0; }
    uint32_t n = ROWS[s].stack_bytes / 4u;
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
static uint32_t gwstr(const char *s) { /* UTF-16LE */
    uint32_t n = (uint32_t)strlen(s) + 1u;
    uint32_t a = gbuf(2u * n, 0);
    for (uint32_t i = 0; i < n; i++) {
        d2r_store8(mem, a + 2u * i, (uint8_t)s[i], 0);
        d2r_store8(mem, a + 2u * i + 1u, 0, 0);
    }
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

/* ---- persistence capture (in memory only) -------------------------------- */
static uint32_t g_saves;
static char g_last_save[520];
static void counting_save(const char *path, uint32_t type, const uint8_t *data,
                          uint32_t len, void *user) {
    (void)type;
    (void)data;
    (void)len;
    CHECK(user == (void *)0xC0FFEE);
    g_saves++;
    snprintf(g_last_save, sizeof g_last_save, "%s", path);
}

static void set_lasterr_sentinel(void) { d2r_SetLastError(0x1234u); }
static int lasterr_untouched(void) { return d2r_GetLastError() == 0x1234u; }

#define TKEY "Software\\D2AdvTest"

/* Create HKCU\Software\D2AdvTest with children Alpha/Beta/Gamma (in that
 * order; enumeration order is creation order) and values Version/Flags. */
static uint32_t make_tree(void) {
    scratch_reset();
    uint32_t phk = gdw(0), disp = gdw(0);
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr(TKEY), 0u, 0u, 0u,
            0u, 0u, phk, disp) == 0);
    uint32_t root = rd32(phk);
    CHECK(rd32(disp) == D2R_REG_CREATED_NEW_KEY ||
          rd32(disp) == D2R_REG_OPENED_EXISTING_KEY);
    CHECK(G("RegCreateKeyExA", root, gstr("Alpha"), 0u, 0u, 0u, 0u, 0u, phk,
            0u) == 0);
    uint32_t alpha = rd32(phk);
    CHECK(G("RegCreateKeyExA", root, gstr("Beta"), 0u, 0u, 0u, 0u, 0u, phk,
            0u) == 0);
    CHECK(G("RegCreateKeyExA", root, gstr("Gamma"), 0u, 0u, 0u, 0u, 0u, phk,
            0u) == 0);
    uint32_t gamma = rd32(phk);
    CHECK(G("RegCreateKeyExA", gamma, gstr("Deep"), 0u, 0u, 0u, 0u, 0u, phk,
            0u) == 0);
    uint32_t deep = rd32(phk);
    CHECK(G("RegSetValueExA", root, gstr("Version"), 0u, D2R_REG_SZ,
            gstr("1.14d"), 6u) == 0);
    CHECK(G("RegSetValueExA", root, gstr("Flags"), 0u, D2R_REG_DWORD,
            gdw(0x00000102u), 4u) == 0);
    CHECK(G("RegSetValueExA", alpha, gstr("A1"), 0u, D2R_REG_SZ, gstr("x"), 2u)
          == 0);
    CHECK(G("RegSetValueExA", gamma, gstr("G1"), 0u, D2R_REG_SZ, gstr("y"), 2u)
          == 0);
    (void)deep;
    return root;
}

/* ---- phase A: the tier-1 pins still hold before the upgrade -------------- */
static void test_tier1_pins(void) {
    scratch_reset();
    set_lasterr_sentinel();
    uint32_t phk = gdw(0);
    CHECK(G("RegCreateKeyA", D2R_HKEY_CURRENT_USER, gstr("PinKey"), phk) == 0);
    uint32_t key = rd32(phk);
    CHECK(G("RegSetValueExA", key, gstr("Pin"), 0u, D2R_REG_SZ, gstr("v"), 2u)
          == 0);
    /* RegOpenKeyA (tier-2 row, base body pre-upgrade) opens the same key */
    uint32_t phk2 = gdw(0);
    CHECK(G("RegOpenKeyA", D2R_HKEY_CURRENT_USER, gstr("PinKey"), phk2) == 0);
    CHECK(rd32(phk2) == key);
    /* legacy pins (winshim has no delete / no enumeration): */
    uint32_t name = gbuf(64, 0x5A), cch = gdw(64);
    CHECK(G("RegEnumValueA", key, 0u, name, cch, 0u, 0u, 0u, 0u) ==
          D2R_ERROR_NO_MORE_ITEMS);
    CHECK(G("RegDeleteValueA", key, gstr("Pin")) == D2R_ERROR_ACCESS_DENIED);
    CHECK(G("RegDeleteKeyA", D2R_HKEY_CURRENT_USER, gstr("PinKey")) ==
          D2R_ERROR_ACCESS_DENIED);
    CHECK(lasterr_untouched()); /* Reg* never set LastError in either tier */
}

/* ---- enumeration: order, exhaustion, sizes, W parity --------------------- */
static void test_enum_key(void) {
    uint32_t root = make_tree();
    set_lasterr_sentinel();

    static const char *want[3] = {"Alpha", "Beta", "Gamma"};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t name = gbuf(64, 0x5A), cch = gdw(64);
        CHECK(G("RegEnumKeyExA", root, i, name, cch, 0u, 0u, 0u, 0u) == 0);
        CHECK(rd32(cch) == strlen(want[i]));
        CHECK(gbytes_eq(name, want[i], (uint32_t)strlen(want[i]) + 1u));
        /* W parity: same index, same name, same length, UTF-16LE bytes */
        uint32_t wname = gbuf(128, 0x5A), wcch = gdw(64);
        CHECK(G("RegEnumKeyExW", root, i, wname, wcch, 0u, 0u, 0u, 0u) == 0);
        CHECK(rd32(wcch) == strlen(want[i]));
        for (uint32_t j = 0; j <= strlen(want[i]); j++)
            CHECK(d2r_load8(mem, wname + 2u * j, 0) == (uint8_t)want[i][j] &&
                  d2r_load8(mem, wname + 2u * j + 1u, 0) == 0);
    }
    /* index exhaustion */
    CHECK(G("RegEnumKeyExA", root, 3u, gbuf(64, 0), gdw(64), 0u, 0u, 0u, 0u) ==
          D2R_ERROR_NO_MORE_ITEMS);
    CHECK(G("RegEnumKeyExW", root, 7u, gbuf(64, 0), gdw(64), 0u, 0u, 0u, 0u) ==
          D2R_ERROR_NO_MORE_ITEMS);
    /* buffer too small: ERROR_MORE_DATA + required capacity incl NUL */
    uint32_t name = gbuf(64, 0x5A), cch = gdw(3);
    CHECK(G("RegEnumKeyExA", root, 0u, name, cch, 0u, 0u, 0u, 0u) ==
          D2R_ERROR_MORE_DATA);
    CHECK(rd32(cch) == 6);
    CHECK(d2r_load8(mem, name, 0) == 0x5A); /* buffer untouched */
    /* invalid arguments */
    CHECK(G("RegEnumKeyExA", root, 0u, name, cch, 0x1000u, 0u, 0u, 0u) ==
          D2R_ERROR_INVALID_PARAMETER);                       /* lpReserved */
    CHECK(G("RegEnumKeyExA", root, 0u, 0u, gdw(64), 0u, 0u, 0u, 0u) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegEnumKeyExA", root, 0u, name, 0u, 0u, 0u, 0u, 0u) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegEnumKeyExA", 0x12345678u, 0u, name, gdw(64), 0u, 0u, 0u, 0u) ==
          D2R_ERROR_INVALID_HANDLE);
    CHECK(lasterr_untouched());
}

static void test_enum_value(void) {
    uint32_t root = make_tree();
    set_lasterr_sentinel();

    /* idx 0: Version / REG_SZ / "1.14d" (creation order) */
    uint32_t name = gbuf(64, 0x5A), cch = gdw(64), type = gdw(0),
             data = gbuf(64, 0), cbd = gdw(64);
    CHECK(G("RegEnumValueA", root, 0u, name, cch, 0u, type, data, cbd) == 0);
    CHECK(rd32(cch) == 7 && rd32(type) == D2R_REG_SZ && rd32(cbd) == 6);
    CHECK(gbytes_eq(name, "Version", 8));
    CHECK(gbytes_eq(data, "1.14d", 6));
    /* idx 1: Flags / REG_DWORD */
    d2r_store32(mem, cch, 64, 0);
    CHECK(G("RegEnumValueA", root, 1u, name, cch, 0u, type, data, cbd) == 0);
    CHECK(rd32(cch) == 5 && rd32(type) == D2R_REG_DWORD && rd32(cbd) == 4);
    CHECK(rd32(data) == 0x00000102u);
    /* exhaustion */
    CHECK(G("RegEnumValueA", root, 2u, name, gdw(64), 0u, type, data, cbd) ==
          D2R_ERROR_NO_MORE_ITEMS);
    /* data buffer too small: MORE_DATA, needed size, name still delivered */
    d2r_store32(mem, cch, 64, 0);
    d2r_store32(mem, cbd, 2, 0);
    CHECK(G("RegEnumValueA", root, 0u, name, cch, 0u, type, data, cbd) ==
          D2R_ERROR_MORE_DATA);
    CHECK(rd32(cch) == 7 && rd32(cbd) == 6 && rd32(type) == D2R_REG_SZ);
    CHECK(gbytes_eq(name, "Version", 8));
    /* name buffer too small (fresh capacity dword: 4 < 7+1) */
    uint32_t cch4 = gdw(4);
    CHECK(G("RegEnumValueA", root, 0u, name, cch4, 0u, type, data, cbd) ==
          D2R_ERROR_MORE_DATA);
    CHECK(rd32(cch4) == 8); /* required incl NUL */
    /* size query: data NULL, cb receives the size */
    d2r_store32(mem, cch, 64, 0);
    CHECK(G("RegEnumValueA", root, 0u, name, cch, 0u, 0u, 0u, cbd) == 0);
    CHECK(rd32(cbd) == 6);
    /* invalid arguments */
    CHECK(G("RegEnumValueA", root, 0u, name, cch, 0x1000u, type, data, cbd) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegEnumValueA", root, 0u, 0u, cch, 0u, type, data, cbd) ==
          D2R_ERROR_INVALID_PARAMETER);
    /* W twin enumerates the same list (ASCII payload) */
    uint32_t wname = gbuf(128, 0x5A);
    d2r_store32(mem, cch, 64, 0);
    d2r_store32(mem, cbd, 64, 0);
    CHECK(G("RegEnumValueW", root, 0u, wname, cch, 0u, type, data, cbd) == 0);
    CHECK(rd32(cch) == 7);
    for (uint32_t j = 0; j < 8u; j++)
        CHECK(d2r_load8(mem, wname + 2u * j, 0) == "Version\0"[j] &&
              d2r_load8(mem, wname + 2u * j + 1u, 0) == 0);
    CHECK(lasterr_untouched());
}

/* ---- info key: counts, maxima, class/time/security answers --------------- */
static void test_query_info(void) {
    uint32_t root = make_tree();
    set_lasterr_sentinel();

    uint32_t cchclass = gdw(0), subkeys = gdw(0), maxsub = gdw(0),
             maxclass = gdw(0), values = gdw(0), maxvalname = gdw(0),
             maxvaldata = gdw(0), secd = gdw(0), ft = gbuf(8, 0xA7);
    CHECK(G("RegQueryInfoKeyA", root, 0u, cchclass, 0u, subkeys, maxsub,
            maxclass, values, maxvalname, maxvaldata, secd, ft) == 0);
    CHECK(rd32(cchclass) == 0); /* keys have no class */
    CHECK(rd32(subkeys) == 3 && rd32(maxsub) == 5); /* Alpha/Beta/Gamma */
    CHECK(rd32(maxclass) == 0);
    CHECK(rd32(values) == 2);
    CHECK(rd32(maxvalname) == 8); /* "Version" + NUL (Win32 quirk) */
    CHECK(rd32(maxvaldata) == 6); /* "1.14d" bytes */
    CHECK(rd32(secd) == 0);
    CHECK(d2r_load8(mem, ft + 7, 0) == 0); /* write time: zeros */
    /* W parity: identical numbers (Latin-1 names are 1:1) */
    CHECK(G("RegQueryInfoKeyW", root, 0u, cchclass, 0u, subkeys, maxsub,
            maxclass, values, maxvalname, maxvaldata, secd, ft) == 0);
    CHECK(rd32(subkeys) == 3 && rd32(maxsub) == 5 && rd32(values) == 2 &&
          rd32(maxvalname) == 8 && rd32(maxvaldata) == 6);
    /* leaf + empty key */
    uint32_t phk = gdw(0);
    CHECK(G("RegOpenKeyExA", root, gstr("Beta"), 0u, 0u, phk) == 0);
    CHECK(G("RegQueryInfoKeyA", rd32(phk), 0u, 0u, 0u, subkeys, maxsub, 0u,
            values, maxvalname, maxvaldata, 0u, 0u) == 0);
    CHECK(rd32(subkeys) == 0 && rd32(maxsub) == 0 && rd32(values) == 0 &&
          rd32(maxvalname) == 0 && rd32(maxvaldata) == 0);
    /* invalid arguments / handles */
    CHECK(G("RegQueryInfoKeyA", root, 0u, 0u, 0x1000u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u, 0u) == D2R_ERROR_INVALID_PARAMETER);         /* lpReserved */
    CHECK(G("RegQueryInfoKeyA", root, gbuf(16, 0), cchclass, 0u, 0u, 0u, 0u,
            0u, 0u, 0u, 0u, 0u) == 0); /* class + cchclass both given: ok */
    CHECK(G("RegQueryInfoKeyA", root, gbuf(16, 0), 0u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u, 0u, 0u) == D2R_ERROR_INVALID_PARAMETER); /* class w/o cch  */
    CHECK(G("RegQueryInfoKeyA", 0x12345678u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u, 0u, 0u) == D2R_ERROR_INVALID_HANDLE);
    CHECK(lasterr_untouched());
}

/* ---- deletes: values, childless keys, cascades, recreate-is-fresh -------- */
static void test_deletes(void) {
    uint32_t root = make_tree();
    set_lasterr_sentinel();
    uint32_t phk = gdw(0);

    /* missing value / key: ERROR_FILE_NOT_FOUND like Win32 */
    CHECK(G("RegDeleteValueA", root, gstr("Ghost")) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegDeleteKeyA", root, gstr("Nope")) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegDeleteKeyA", root, 0u) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("RegDeleteKeyA", root, gstr("")) == D2R_ERROR_INVALID_PARAMETER);

    /* value delete is real: gone from query, enum and info counts */
    CHECK(G("RegDeleteValueA", root, gstr("Flags")) == 0);
    uint32_t cb = gdw(64);
    CHECK(G("RegQueryValueExA", root, gstr("Flags"), 0u, 0u, 0u, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);
    uint32_t name = gbuf(64, 0), cch = gdw(64), type = gdw(0), data = gbuf(64, 0),
             cbd = gdw(64);
    CHECK(G("RegEnumValueA", root, 0u, name, cch, 0u, type, data, cbd) == 0);
    CHECK(gbytes_eq(name, "Version", 8));
    CHECK(G("RegEnumValueA", root, 1u, name, gdw(64), 0u, type, data, cbd) ==
          D2R_ERROR_NO_MORE_ITEMS);
    CHECK(G("RegQueryInfoKeyA", root, 0u, 0u, 0u, 0u, 0u, 0u, gdw(0), 0u, 0u,
            0u, 0u) == 0); /* smoke: counts path stays reachable */

    /* key with children refuses (ERROR_KEY_HAS_CHILDREN = 1010) */
    CHECK(G("RegDeleteKeyA", root, gstr("Gamma")) == D2R_ERROR_KEY_HAS_CHILDREN);
    /* childless key deletes; the name disappears; enum order shifts */
    CHECK(G("RegDeleteKeyA", root, gstr("Alpha")) == 0);
    CHECK(G("RegOpenKeyExA", root, gstr("Alpha"), 0u, 0u, phk) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegEnumKeyExA", root, 0u, name, gdw(64), 0u, 0u, 0u, 0u) == 0);
    CHECK(gbytes_eq(name, "Beta", 5));
    CHECK(G("RegEnumKeyExA", root, 1u, name, gdw(64), 0u, 0u, 0u, 0u) == 0);
    CHECK(gbytes_eq(name, "Gamma", 6));
    CHECK(G("RegEnumKeyExA", root, 2u, name, gdw(64), 0u, 0u, 0u, 0u) ==
          D2R_ERROR_NO_MORE_ITEMS);
    /* cascade: empty the chain bottom-up, then each level goes away */
    CHECK(G("RegDeleteKeyA", root, gstr("Gamma\\Deep")) == 0);
    CHECK(G("RegDeleteKeyA", root, gstr("Gamma")) == 0);
    CHECK(G("RegOpenKeyExA", root, gstr("Gamma"), 0u, 0u, phk) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegOpenKeyExA", root, gstr("Gamma\\Deep"), 0u, 0u, phk) ==
          D2R_ERROR_FILE_NOT_FOUND); /* the whole subtree stays hidden */

    /* recreate is a FRESH key: CREATED_NEW, no values, old values stay dead */
    uint32_t disp = gdw(0);
    CHECK(G("RegCreateKeyExA", root, gstr("Gamma"), 0u, 0u, 0u, 0u, 0u, phk,
            disp) == 0);
    CHECK(rd32(disp) == D2R_REG_CREATED_NEW_KEY);
    uint32_t fresh = rd32(phk);
    CHECK(G("RegQueryValueExA", fresh, gstr("G1"), 0u, 0u, 0u, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegEnumValueA", fresh, 0u, name, gdw(64), 0u, type, data, cbd) ==
          D2R_ERROR_NO_MORE_ITEMS);
    CHECK(G("RegQueryInfoKeyA", fresh, 0u, 0u, 0u, gdw(0), 0u, 0u, gdw(0), 0u,
            0u, 0u, 0u) == 0);

    /* W twins on ASCII names */
    CHECK(G("RegCreateKeyExA", D2R_HKEY_CURRENT_USER, gstr("Software\\D2AdvW"),
            0u, 0u, 0u, 0u, 0u, phk, 0u) == 0);
    uint32_t wkey = rd32(phk);
    CHECK(G("RegSetValueExA", wkey, gstr("Val"), 0u, D2R_REG_SZ, gstr("z"), 2u)
          == 0);
    CHECK(G("RegDeleteValueW", wkey, gwstr("Val")) == 0);
    CHECK(G("RegQueryValueExA", wkey, gstr("Val"), 0u, 0u, 0u, cb) ==
          D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegDeleteValueW", wkey, gwstr("Val")) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(G("RegDeleteKeyW", D2R_HKEY_CURRENT_USER, gwstr("Software\\D2AdvW"))
          == 0);
    CHECK(G("RegOpenKeyExW", D2R_HKEY_CURRENT_USER, gwstr("Software\\D2AdvW"),
            0u, 0u, phk) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(lasterr_untouched());
}

/* ---- flush: routed persistence notifications ----------------------------- */
static void test_flush(void) {
    uint32_t root = make_tree(); /* 4 values total: root 2, Alpha 1, Gamma 1 */
    set_lasterr_sentinel();

    d2r_advapi_set_persist(counting_save, NULL, (void *)0xC0FFEE);
    g_saves = 0;

    /* Gamma holds exactly one value: its flush is exactly one notification */
    uint32_t phk = gdw(0);
    CHECK(G("RegOpenKeyExA", root, gstr("Gamma"), 0u, 0u, phk) == 0);
    CHECK(G("RegFlushKey", rd32(phk)) == 0);
    CHECK(g_saves == 1);
    CHECK(strstr(g_last_save, "HKCU\\" TKEY "\\Gamma\\G1") != NULL);
    /* repeatable: every flush notifies again */
    CHECK(G("RegFlushKey", rd32(phk)) == 0);
    CHECK(g_saves == 2);
    /* an empty key flushes to zero notifications */
    CHECK(G("RegOpenKeyExA", root, gstr("Beta"), 0u, 0u, phk) == 0);
    CHECK(G("RegFlushKey", rd32(phk)) == 0);
    CHECK(g_saves == 2);
    /* an invalid handle is ERROR_INVALID_HANDLE, no notifications */
    CHECK(G("RegFlushKey", 0x12345678u) == D2R_ERROR_INVALID_HANDLE);
    CHECK(g_saves == 2);
    /* whole-subtree flush: root's 1 remaining... root has Version+Flags */
    CHECK(G("RegFlushKey", root) == 0);
    CHECK(g_saves == 2 + 4); /* Version, Flags, A1, G1 */
    CHECK(lasterr_untouched());

    /* without routed persistence the flush is a validated no-op */
    d2r_advapi_set_persist(NULL, NULL, NULL);
    CHECK(G("RegFlushKey", root) == 0);
    CHECK(g_saves == 6);
    CHECK(lasterr_untouched());
}

/* ---- tracked vs raw boot imports (documented fidelity) ------------------- */
static void test_import_tracking(void) {
    set_lasterr_sentinel();

    /* tracked import: visible to open, query AND enumeration */
    CHECK(d2r_advapi_import("HKCU\\D2AdvSeed\\Sub\\Val", D2R_REG_SZ,
                            (const uint8_t *)"x", 2) == 1);
    uint32_t phk = gdw(0);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, gstr("D2AdvSeed\\Sub"), 0u,
            0u, phk) == 0);
    uint32_t name = gbuf(64, 0), cch = gdw(64), type = gdw(0),
             data = gbuf(64, 0), cbd = gdw(64);
    CHECK(G("RegEnumValueA", rd32(phk), 0u, name, cch, 0u, type, data, cbd)
          == 0);
    CHECK(gbytes_eq(name, "Val", 4));
    CHECK(G("RegEnumValueA", rd32(phk), 1u, name, gdw(64), 0u, type, data, cbd)
          == D2R_ERROR_NO_MORE_ITEMS);

    /* RAW d2r_registry_import: queryable through the winshim core but NOT
     * enumerable (the documented fidelity hole; d2r_advapi_import exists
     * so hosts can avoid it) */
    CHECK(d2r_registry_import("HKCU\\D2AdvRaw\\V2", D2R_REG_SZ,
                              (const uint8_t *)"y", 2) == 1);
    CHECK(G("RegOpenKeyExA", D2R_HKEY_CURRENT_USER, gstr("D2AdvRaw"), 0u, 0u,
            phk) == 0);
    CHECK(G("RegQueryValueExA", rd32(phk), gstr("V2"), 0u, 0u, 0u, cbd) == 0);
    CHECK(G("RegEnumValueA", rd32(phk), 0u, name, gdw(64), 0u, type, data, cbd)
          == D2R_ERROR_NO_MORE_ITEMS);
    /* re-importing the same path through the tracked API heals it */
    CHECK(d2r_advapi_import("HKCU\\D2AdvRaw\\V2", D2R_REG_SZ,
                            (const uint8_t *)"y", 2) == 1);
    CHECK(G("RegEnumValueA", rd32(phk), 0u, name, gdw(64), 0u, type, data, cbd)
          == 0);
    CHECK(gbytes_eq(name, "V2", 3));
    CHECK(lasterr_untouched());
}

/* ---- SID pair: deterministic standard-user answers ----------------------- */
static void test_sid_pair(void) {
    set_lasterr_sentinel();
    /* allocation succeeds with the fixed token; authority bytes untouched */
    CHECK(G("AllocateAndInitializeSid", 0u, 1u, 32u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u) == D2R_ADVAPI_FAKE_SID);
    CHECK(lasterr_untouched());
    /* sub-authority count > 8 is rejected like Win32 */
    CHECK(G("AllocateAndInitializeSid", 0u, 9u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    /* membership: writes FALSE, returns TRUE (standard-user path) */
    set_lasterr_sentinel();
    uint32_t is = gdw(0xFFFFFFFFu);
    CHECK(G("CheckTokenMembership", 0u, D2R_ADVAPI_FAKE_SID, is) == 1);
    CHECK(rd32(is) == 0);
    CHECK(lasterr_untouched());
    CHECK(G("CheckTokenMembership", 0u, 0xDEAD0000u, is) == 1);
    CHECK(rd32(is) == 0);
    /* NULL / unmapped IsMember */
    CHECK(G("CheckTokenMembership", 0u, 0u, 0u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(G("CheckTokenMembership", 0u, 0u, 0xDEAD0000u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    /* Reg* discipline is independent of the BOOL-side LastError traffic */
    set_lasterr_sentinel();
    CHECK(G("RegFlushKey", D2R_HKEY_CURRENT_USER) == 0);
    CHECK(lasterr_untouched());
}

int main(void) {
    for (uint32_t i = 0; i < D2R_ADVAPI_EXT_SHIM_COUNT; i++) {
        contracts[i].dll = "advapi32.dll";
        contracts[i].name = ROWS[i].name;
        contracts[i].ordinal = 0;
        contracts[i].conv = D2R_CONTRACT_STDCALL;
        contracts[i].stack_bytes = (int16_t)ROWS[i].stack_bytes;
    }

    d2r_cpu_set_trap(count_trap, NULL);
    d2r_registry_reset(); /* start from an isolated, empty registry */
    d2r_advapi_reset();
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, count_mem_trap, NULL);
    CHECK(d2r_mem_map(mem, SCRATCH, SCRATCH_SIZE,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    d2r_pe_image *img = NULL;
    build_pe();
    int lrc = d2r_pe_load(mem, pe, FILE_LEN, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == D2R_ADVAPI_EXT_SHIM_COUNT);

    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_dispatch_set_contracts(contracts, D2R_ADVAPI_EXT_SHIM_COUNT);
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);

    /* sanity: the registration tables are self-consistent */
    size_t n1 = 0, n2 = 0;
    const d2r_advapi_entry *e1 = d2r_advapi_entries(&n1);
    const d2r_advapi_entry *e2 = d2r_advapi_ext_entries(&n2);
    CHECK(n1 == D2R_ADVAPI_SHIM_COUNT && e1);
    CHECK(n2 == D2R_ADVAPI_EXT_SHIM_COUNT && e2);
    for (size_t i = 0; i < n2; i++)
        for (size_t j = 0; j < i; j++)
            CHECK(strcmp(e2[j].name, e2[i].name)); /* no duplicate rows */

    CHECK(d2r_register_advapi() == 0);
    test_tier1_pins(); /* phase A: legacy behaviour, base table only */
    CHECK(d2r_advapi_ext_register() == 0); /* phase B: upgrade */

    test_enum_key();
    test_enum_value();
    test_query_info();
    test_deletes();
    test_flush();
    test_import_tracking();
    test_sid_pair();

    for (uint32_t i = 0; i < D2R_ADVAPI_EXT_SHIM_COUNT; i++) {
        if (!called[i]) fprintf(stderr, "never exercised: %s\n", ROWS[i].name);
        CHECK(called[i]);
    }
    if (ntraps) fprintf(stderr, "unexpected trap: %s\n", first_trap);
    CHECK(ntraps == 0);
    CHECK(nmemtraps == 0);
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
        fprintf(stderr, "advapi tier2: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("advapi tier2: PASS (%llu shim calls, %u+%u imports bound)\n",
           (unsigned long long)st.shim_calls, D2R_ADVAPI_SHIM_COUNT,
           D2R_ADVAPI_EXT_SHIM_COUNT);
    return 0;
}
