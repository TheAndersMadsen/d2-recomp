/* misc_adapter_test.c — acceptance test for d2r_register_misc().
 *
 * Every adapter is reached the way lifted code reaches it: a synthetic PE
 * (built in memory below, no game bytes) imports the names, the dispatcher
 * resolves the IAT thunk, binds the registered shim against an ABI contract
 * table whose stack widths were copied from metadata/win32-import-contracts
 * .json, pops exactly that many bytes, and the test inspects EAX, ESP, guest
 * memory and GetLastError. Header declarations and function bodies alone
 * prove nothing here: a name that is not registered would trap.
 *
 *   --inventory   print "dll<TAB>name<TAB>stack_bytes" for the registered set
 *                 (consumed by the catalogue cross-check in MISC.md)
 *   --real-image PATH
 *                 additionally load a locally supplied PE (e.g. the private
 *                 1.14b Game.exe) and check module presence and
 *                 GetProcAddress against its REAL import table. Nothing from
 *                 the file is copied anywhere; skipped when PATH is absent.
 *
 * Build: see docs/reversing/adapters/MISC.md. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/misc_adapters.h"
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

static int traps;
static char first_trap[256];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (traps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
}
static void count_mem_trap(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    if (traps++ == 0) snprintf(first_trap, sizeof first_trap, "memory trap");
}

/* ---- independently authored expectations: contract stack widths ---------- */
typedef struct expect { const char *dll, *name; uint32_t stack_bytes; } expect;
static const expect k_expect[] = {
    {"kernel32.dll", "GetModuleHandleA", 4},
    {"kernel32.dll", "GetModuleFileNameA", 12},
    {"kernel32.dll", "LoadLibraryA", 4},
    {"kernel32.dll", "LoadLibraryExA", 12},
    {"kernel32.dll", "FreeLibrary", 4},
    {"kernel32.dll", "GetProcAddress", 8},
    {"imm32.dll", "ImmGetContext", 4},
    {"imm32.dll", "ImmReleaseContext", 8},
    {"imm32.dll", "ImmGetOpenStatus", 4},
    {"imm32.dll", "ImmSetOpenStatus", 8},
    {"imm32.dll", "ImmGetConversionStatus", 12},
    {"imm32.dll", "ImmSetConversionStatus", 12},
    {"imm32.dll", "ImmGetCompositionStringA", 16},
    {"imm32.dll", "ImmIsIME", 4},
    {"imm32.dll", "ImmSimulateHotKey", 8},
    {"imm32.dll", "ImmGetCandidateListCountA", 8},
    {"imm32.dll", "ImmGetCandidateListA", 16},
    {"shell32.dll", "SHGetFolderPathA", 20},
    {"shell32.dll", "SHAppBarMessage", 8},
    {"version.dll", "VerQueryValueA", 16},
    {"ole32.dll", "CoTaskMemFree", 4},
};
#define N_EXPECT (sizeof k_expect / sizeof k_expect[0])

/* extra imports that are NOT misc adapters: they exist only so
 * GetProcAddress/module presence can be tested */
typedef struct extra { const char *dll, *name; uint32_t ordinal; } extra;
static const extra k_extra[] = {
    {"KERNEL32.dll", "GetTickCount", 0},
    {"KERNEL32.dll", "FlsAlloc", 0},     /* policy-denied dynamic lookup */
    {"USER32.dll", "MessageBoxA", 0},
    {"ADVAPI32.dll", "RegCloseKey", 0},
    {"WS2_32.dll", NULL, 3},             /* by ordinal */
};
#define N_EXTRA (sizeof k_extra / sizeof k_extra[0])

/* ---- synthetic PE ------------------------------------------------------------ */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define EXP_FN 0x1010u     /* exported function RVA (inside .text) */
static uint8_t pe_buf[0x2000];

static void p16(uint32_t o, uint32_t v) { pe_buf[o] = (uint8_t)v; pe_buf[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

typedef struct imp { const char *dll, *name; uint32_t ordinal; } imp;
static imp g_imp[N_EXPECT + N_EXTRA];
static uint32_t g_nimp;

static const char *canon_dll(const char *lower) {
    /* the PE spells DLL names in the catalogue's mixed case */
    static char buf[8][32];
    static int k;
    char *b = buf[k++ & 7];
    snprintf(b, 32, "%s", lower);
    if (strcmp(lower, "kernel32.dll") == 0) return "KERNEL32.dll";
    if (strcmp(lower, "imm32.dll") == 0) return "IMM32.dll";
    if (strcmp(lower, "shell32.dll") == 0) return "SHELL32.dll";
    if (strcmp(lower, "version.dll") == 0) return "VERSION.dll";
    return "ole32.dll";
}

static uint32_t build_pe(void) {
    memset(pe_buf, 0, sizeof pe_buf);
    for (size_t i = 0; i < N_EXPECT; i++)
        g_imp[g_nimp++] = (imp){canon_dll(k_expect[i].dll), k_expect[i].name, 0};
    for (size_t i = 0; i < N_EXTRA; i++)
        g_imp[g_nimp++] = (imp){k_extra[i].dll, k_extra[i].name, k_extra[i].ordinal};

    pe_buf[0] = 'M'; pe_buf[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe_buf + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x4000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x1800, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe_buf + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x2000 * (uint32_t)i + 0x1000 * (uint32_t)(1 - i)); /* vsize */
        p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe_buf[0x400] = 0xC3;

    const uint32_t r = 0x600;          /* file offset of .rdata (RVA RDATA)  */
    uint32_t desc = 0;                 /* descriptor cursor                  */
    uint32_t tbl = 0x400;              /* ILT/IAT area                       */
    uint32_t str = 0x1000;             /* string area                        */
    /* group imports by DLL in first-appearance order */
    const char *done[16];
    uint32_t ndone = 0;
    for (uint32_t i = 0; i < g_nimp; i++) {
        int seen = 0;
        for (uint32_t d = 0; d < ndone; d++)
            if (strcmp(done[d], g_imp[i].dll) == 0) seen = 1;
        if (seen) continue;
        done[ndone++] = g_imp[i].dll;
        uint32_t cnt = 0;
        for (uint32_t j = 0; j < g_nimp; j++)
            if (strcmp(g_imp[j].dll, g_imp[i].dll) == 0) cnt++;
        uint32_t ilt = tbl, iat = tbl + 4 * (cnt + 1);
        tbl += 8 * (cnt + 1);
        uint32_t slot = 0;
        for (uint32_t j = 0; j < g_nimp; j++) {
            if (strcmp(g_imp[j].dll, g_imp[i].dll) != 0) continue;
            uint32_t v;
            if (g_imp[j].name) {
                v = RDATA + str;
                memcpy(pe_buf + r + str + 2, g_imp[j].name, strlen(g_imp[j].name) + 1);
                str += 2 + (uint32_t)strlen(g_imp[j].name) + 1;
                str = (str + 1) & ~1u;
            } else {
                v = 0x80000000u | g_imp[j].ordinal;
            }
            p32(r + ilt + 4 * slot, v);
            p32(r + iat + 4 * slot, v);
            slot++;
        }
        uint32_t nm = str;
        memcpy(pe_buf + r + str, g_imp[i].dll, strlen(g_imp[i].dll) + 1);
        str += (uint32_t)strlen(g_imp[i].dll) + 2;
        p32(r + desc + 0, RDATA + ilt);
        p32(r + desc + 12, RDATA + nm);
        p32(r + desc + 16, RDATA + iat);
        desc += 20;
    }
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, desc + 20);   /* import dir */

    /* export directory at RDATA+0x300: one named export "d2r_export_a"
     * (ordinal base 5) -> EXP_FN */
    uint32_t e = 0x300;
    p32(r + e + 12, RDATA + e + 0x40);         /* Name (dll)              */
    p32(r + e + 16, 5);                         /* OrdinalBase             */
    p32(r + e + 20, 1); p32(r + e + 24, 1);     /* functions / names       */
    p32(r + e + 28, RDATA + e + 0x28);          /* AddressOfFunctions      */
    p32(r + e + 32, RDATA + e + 0x2C);          /* AddressOfNames          */
    p32(r + e + 36, RDATA + e + 0x30);          /* AddressOfNameOrdinals   */
    p32(r + e + 0x28, EXP_FN);
    p32(r + e + 0x2C, RDATA + e + 0x50);
    p16(r + e + 0x30, 0);
    memcpy(pe_buf + r + e + 0x40, "synth.exe", 10);
    memcpy(pe_buf + r + e + 0x50, "d2r_export_a", 13);
    p32(opt + 96 + 0, RDATA + e); p32(opt + 96 + 4, 0x60);      /* export dir */
    return 0x600 + 0x1800;
}

/* ---- guest harness ------------------------------------------------------------ */
static d2r_memory *g_mem;
static d2r_cpu     g_cpu;
static d2r_pe_image *g_main_img;

static uint32_t thunk_of(const char *dll, const char *name, uint32_t ordinal) {
    uint32_t n = d2r_pe_thunk_count(g_main_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_main_img, i);
        if (strcasecmp(t->dll, dll) != 0) continue;
        if (name ? (!t->by_ordinal && strcmp(t->name, name) == 0)
                 : (t->by_ordinal && t->ordinal == ordinal))
            return t->thunk_addr;
    }
    return 0;
}

static uint32_t esp_of(void) { return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_ESP, 4); }

/* Call an import exactly like `push args; call [IAT]`. Returns EAX; checks
 * that the stdcall callee popped precisely its contract stack width. */
static uint32_t call_thunk(uint32_t thunk, uint32_t pop_bytes,
                           const uint32_t *args, uint32_t n) {
    uint32_t esp0 = esp_of(), esp = esp0;
    for (uint32_t i = n; i-- > 0;) {
        esp -= 4;
        d2r_store32(g_mem, esp, args[i], 0);
    }
    esp -= 4;
    d2r_store32(g_mem, esp, 0x00401234u, 0);          /* return address */
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&g_cpu, thunk, 0x00401000u);
    uint32_t eip = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EIP, 4);
    uint32_t esp1 = esp_of();
    CHECK(eip == 0x00401234u);
    CHECK(esp1 == esp + 4 + pop_bytes);               /* `ret imm16` model */
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0);        /* caller cleanup    */
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}

static uint32_t call_import(const char *dll, const char *name,
                            const uint32_t *args, uint32_t n) {
    uint32_t th = thunk_of(dll, name, 0);
    CHECK(th != 0);
    uint32_t pop = 0;
    for (size_t i = 0; i < N_EXPECT; i++)
        if (strcasecmp(k_expect[i].dll, dll) == 0 &&
            strcmp(k_expect[i].name, name) == 0)
            pop = k_expect[i].stack_bytes;
    CHECK(pop == 4 * n);                              /* test passes exactly the contract's dwords */
    return call_thunk(th, pop, args, n);
}

/* scratch guest memory */
#define SCRATCH 0x00500000u
static uint32_t put_str(uint32_t at, const char *s) {
    for (size_t i = 0; i <= strlen(s); i++) d2r_store8(g_mem, at + (uint32_t)i, (uint8_t)s[i], 0);
    return at;
}
static void fill(uint32_t at, uint8_t value, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) d2r_store8(g_mem, at + i, value, 0);
}
static void get_str(uint32_t at, char *out, size_t cap) {
    size_t i = 0;
    for (; i + 1 < cap; i++) {
        out[i] = (char)d2r_load8(g_mem, at + (uint32_t)i, 0);
        if (!out[i]) return;
    }
    out[i] = 0;
}

static uint32_t k32(const char *name, uint32_t a0, uint32_t a1, uint32_t a2) {
    uint32_t args[3] = {a0, a1, a2};
    uint32_t n = 3;
    if (!strcmp(name, "GetModuleHandleA") || !strcmp(name, "LoadLibraryA") ||
        !strcmp(name, "FreeLibrary")) n = 1;
    else if (!strcmp(name, "GetProcAddress")) n = 2;
    return call_import("KERNEL32.dll", name, args, n);
}

static void check_inventory(void) {
    size_t n = 0;
    const d2r_misc_shim_info *inv = d2r_misc_inventory(&n);
    CHECK(n == N_EXPECT);
    for (size_t i = 0; i < n && i < N_EXPECT; i++) {
        CHECK(strcasecmp(inv[i].dll, k_expect[i].dll) == 0);
        CHECK(strcmp(inv[i].name, k_expect[i].name) == 0);
        CHECK(inv[i].nargs * 4u == k_expect[i].stack_bytes);
    }
}

/* ---- optional: the real import table ------------------------------------------ */
static void cleanup(void) {
    d2r_registry_reset();
    d2r_misc_reset();
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    if (g_main_img) d2r_pe_destroy(g_main_img);
    g_main_img = NULL;
    g_cpu.mem = NULL;
    if (g_mem) CHECK(d2r_mem_destroy(g_mem) == 0);
    g_mem = NULL;
}

static int run_real_image(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "real-image: %s not present\n", path);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 1; }
    long sz = ftell(f);
    if (sz <= 0 || (uint64_t)sz > UINT32_MAX || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    uint8_t *bytes = malloc((size_t)sz);
    if (!bytes || fread(bytes, 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f);
        free(bytes);
        fprintf(stderr, "real-image: read failed\n");
        return 1;
    }
    fclose(f);

    d2r_pe_reset_thunk_region();
    d2r_shim_reset();
    d2r_misc_reset();
    d2r_dispatch_set_contracts(NULL, 0);
    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) { free(bytes); return 1; }
    d2r_mem_set_trap(mem, count_mem_trap, NULL);
    g_mem = mem;
    d2r_pe_image *img = NULL;
    if (d2r_pe_load(mem, bytes, (uint32_t)sz, 0, &img) != 0) {
        fprintf(stderr, "real-image: load failed: %s\n", d2r_pe_last_error());
        free(bytes);
        cleanup();
        return 1;
    }
    free(bytes);
    g_main_img = img;
    d2r_dispatch_init(mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_register_misc() == 0);
    CHECK(d2r_misc_add_image(img) == 0);
    CHECK(d2r_thread_setup_main(&g_cpu, mem) == 0);
    const uint32_t scratch = 0x20000000u;
    CHECK(d2r_mem_map(mem, scratch, 0x2000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    uint32_t n = d2r_pe_thunk_count(img), hit = 0, handles = 0;
    /* every real import resolves back to its own thunk, by name or ordinal */
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        uint32_t h = k32("GetModuleHandleA", put_str(scratch, t->dll), 0, 0);
        CHECK(h >= D2R_MISC_MODULE_BASE);
        if (h) handles++;
        uint32_t r = t->by_ordinal
            ? k32("GetProcAddress", h, t->ordinal, 0)
            : k32("GetProcAddress", h, put_str(scratch + 0x100, t->name), 0);
        CHECK(r == t->thunk_addr);
        if (r == t->thunk_addr) hit++;
    }
    /* dynamic names the game uses that this image does not import */
    static const char *const absent[] = {"Keyhook.dll", "psapi.dll", "imagehlp.dll",
        "dbghelp.dll", "tlhelp32.dll", "glide3x.dll", "mscoree.dll"};
    for (size_t i = 0; i < sizeof absent / sizeof absent[0]; i++)
        CHECK(k32("LoadLibraryA", put_str(scratch, absent[i]), 0, 0) == 0);
    uint32_t k = k32("GetModuleHandleA", put_str(scratch, "KERNEL32.DLL"), 0, 0);
    CHECK(k != 0);
    static const char *const unimported[] = {"EncodePointer", "DecodePointer", "FlsAlloc",
        "InitializeCriticalSectionAndSpinCount", "IsProcessorFeaturePresent",
        "GetSystemDefaultUILanguage"};
    for (size_t i = 0; i < sizeof unimported / sizeof unimported[0]; i++)
        CHECK(k32("GetProcAddress", k, put_str(scratch, unimported[i]), 0) == 0);
    /* the guest can call what it got back */
    uint32_t gmh = k32("GetProcAddress", k, put_str(scratch, "GetModuleHandleA"), 0);
    uint32_t zero = 0;
    CHECK(gmh && d2r_call_guest(&g_cpu, gmh, &zero, 1) == D2R_MODULE_HANDLE);
    /* SHGetFolderPathA through the real thunk, as 0x4025A0 calls it */
    uint32_t sh[5] = {0, 5, 0, 0, scratch + 0x400};
    uint32_t th = thunk_of("SHELL32.dll", "SHGetFolderPathA", 0);
    CHECK(th && call_thunk(th, 20, sh, 5) == 0);
    char tmp[300];
    get_str(scratch + 0x400, tmp, sizeof tmp);
    CHECK(strcmp(tmp, "C:\\Users\\Player\\My Documents") == 0);
    CHECK(traps == 0);
    cleanup();
    printf("real-image: %u imports, %u module handles, %u GetProcAddress round trips\n",
           n, handles, hit);
    return failures ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--inventory") == 0) {
        size_t n;
        const d2r_misc_shim_info *inv = d2r_misc_inventory(&n);
        for (size_t i = 0; i < n; i++)
            printf("%s\t%s\t%u\n", inv[i].dll, inv[i].name, inv[i].nargs * 4u);
        return 0;
    }
    d2r_cpu_set_trap(count_trap, NULL);
    if (argc > 2 && strcmp(argv[1], "--real-image") == 0) {
        int rc = run_real_image(argv[2]);
        if (rc) fprintf(stderr, "real-image check failed\n");
        return rc;
    }
    d2r_pe_reset_thunk_region();
    d2r_shim_reset();
    d2r_misc_reset();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, count_mem_trap, NULL);

    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe_buf, len, 0, &g_main_img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && g_main_img);
    if (!g_main_img) return 1;
    CHECK(d2r_pe_thunk_count(g_main_img) == N_EXPECT + N_EXTRA);
    CHECK(d2r_pe_export_by_name(g_main_img, "d2r_export_a") != NULL);

    static const d2r_target targets[] = {{0x00401000u, NULL}};
    d2r_dispatch_init(g_mem, targets, 0);
    CHECK(d2r_dispatch_add_image(g_main_img) == 0);

    /* contract catalogue (independent copy of the stack widths) */
    static d2r_import_contract contracts[N_EXPECT];
    for (size_t i = 0; i < N_EXPECT; i++)
        contracts[i] = (d2r_import_contract){k_expect[i].dll, k_expect[i].name,
                                             0, D2R_CONTRACT_STDCALL,
                                             (int16_t)k_expect[i].stack_bytes};
    d2r_dispatch_set_contracts(contracts, (uint32_t)N_EXPECT);

    check_inventory();
    CHECK(d2r_register_misc() == 0);
    CHECK(d2r_register_misc() == 0);              /* idempotent re-registration */
    CHECK(d2r_misc_add_image(g_main_img) == 0);
    CHECK(d2r_misc_add_image(NULL) == -1);

    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    d2r_shim_set_module_path("C:\\Games\\D2\\Game.exe");
    CHECK(d2r_mem_map(g_mem, SCRATCH, 0x4000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    const uint32_t S_A = SCRATCH, S_B = SCRATCH + 0x400, S_C = SCRATCH + 0x800;
    char tmp[300];

    /* --- every registered import dispatches with the contract pop width ---- */
    for (size_t i = 0; i < N_EXPECT; i++) {
        uint32_t zeros[D2R_SHIM_MAX_ARGS] = {0};
        uint32_t n = k_expect[i].stack_bytes / 4;
        uint32_t th = thunk_of(canon_dll(k_expect[i].dll), k_expect[i].name, 0);
        CHECK(th != 0);
        if (th) call_thunk(th, k_expect[i].stack_bytes, zeros, n);
    }
    CHECK(traps == 0);

    /* --- GetModuleHandleA ------------------------------------------------------ */
    const uint32_t main_h = D2R_MODULE_HANDLE;
    uint32_t k32h = k32("GetModuleHandleA", put_str(S_A, "KERNEL32.DLL"), 0, 0);
    CHECK(k32h >= D2R_MISC_MODULE_BASE && (k32h % D2R_MISC_MODULE_STRIDE) == 0);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "kernel32"), 0, 0) == k32h);
    /* a trailing '.' means "no extension": that is module "kernel32", not
     * "kernel32.dll", so it is not loaded */
    CHECK(k32("GetModuleHandleA", put_str(S_A, "kernel32."), 0, 0) == 0);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "C:\\WINDOWS\\system32\\Kernel32.dll"), 0, 0) == k32h);
    CHECK(k32("GetModuleHandleA", 0, 0, 0) == main_h);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "Game.exe"), 0, 0) == main_h);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "C:\\Games\\D2\\Game.exe"), 0, 0) == main_h);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "dbghelp.dll"), 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "mscoree.dll"), 0, 0) == 0);
    /* NTDLL is part of every process even though the image does not import it */
    uint32_t ntdllh = k32("GetModuleHandleA", put_str(S_A, "NTDLL.DLL"), 0, 0);
    CHECK(ntdllh >= D2R_MISC_MODULE_BASE && ntdllh != k32h);
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", ntdllh, put_str(S_A, "RtlGetVersion"), 0) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);
    CHECK(k32("GetModuleHandleA", put_str(S_A, ""), 0, 0) == 0);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleHandleA", 0x12340000u, 0, 0) == 0);     /* unmapped */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    /* unterminated within the mapped page */
    for (uint32_t i = 0; i < 0x1000; i++)
        d2r_store8(g_mem, SCRATCH + 0x3000 + i, 'a', 0);
    CHECK(k32("GetModuleHandleA", SCRATCH + 0x3000, 0, 0) == 0);
    /* A string must end before 2^32; low VA is not its continuation. */
    CHECK(d2r_mem_map(g_mem, 0, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(g_mem, 0xFFFFF000u, 0x1000,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    put_str(0, "ERNEL32.DLL");
    d2r_store8(g_mem, UINT32_MAX, 'K', 0);
    CHECK(k32("GetModuleHandleA", UINT32_MAX, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(d2r_mem_unmap(g_mem, 0, 0x1000) == 0);
    CHECK(d2r_mem_unmap(g_mem, 0xFFFFF000u, 0x1000) == 0);
    CHECK(traps == 0);

    /* --- GetModuleFileNameA ------------------------------------------------------ */
    fill(S_B, 0xAA, 128);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 128) == 20);
    get_str(S_B, tmp, sizeof tmp);
    CHECK(strcmp(tmp, "C:\\Games\\D2\\Game.exe") == 0);
    CHECK(k32("GetModuleFileNameA", main_h, S_B, 128) == 20);
    CHECK(k32("GetModuleFileNameA", k32h, S_B, 128) == 32);
    get_str(S_B, tmp, sizeof tmp);
    CHECK(strcmp(tmp, "C:\\WINDOWS\\system32\\kernel32.dll") == 0);
    /* truncation: size-1 chars + NUL, returns nSize, ERROR_INSUFFICIENT_BUFFER */
    fill(S_B, 0xAA, 16);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", k32h, S_B, 8) == 8);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    get_str(S_B, tmp, sizeof tmp);
    CHECK(strcmp(tmp, "C:\\WIND") == 0);
    CHECK(d2r_load8(g_mem, S_B + 8, 0) == 0xAA);          /* nothing past nSize */
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 4) == 4);        /* the process image too */
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    get_str(S_B, tmp, sizeof tmp);
    CHECK(strcmp(tmp, "C:\\") == 0);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 21) == 20);      /* exact fit: no truncation */
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 20) == 20);      /* one short: truncated */
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", k32h, S_B, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", 0x12345u, S_B, 64) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", k32h, 0x12340000u, 64) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_NOACCESS);
    d2r_SetLastError(0);
    CHECK(k32("GetModuleFileNameA", k32h, 0, 64) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_NOACCESS);
    /* a buffer running off the mapped end gets nothing written */
    fill(SCRATCH + 0x4000 - 8, 0xAA, 8);
    CHECK(k32("GetModuleFileNameA", k32h, SCRATCH + 0x4000 - 8, 64) == 0);
    CHECK(d2r_load8(g_mem, SCRATCH + 0x4000 - 8, 0) == 0xAA);
    /* The configured image path may exceed MAX_PATH. Apply nSize to the
     * complete path, never to a previously truncated host copy. */
    char long_path[400];
    memset(long_path, 'a', sizeof long_path - 1);
    long_path[sizeof long_path - 1] = 0;
    d2r_shim_set_module_path(long_path);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 400) == 399);
    for (uint32_t i = 0; i < 399; i++) CHECK(d2r_load8(g_mem, S_B + i, 0) == 'a');
    CHECK(d2r_load8(g_mem, S_B + 399, 0) == 0);
    CHECK(k32("GetModuleFileNameA", 0, S_B, 260) == 260);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    CHECK(d2r_load8(g_mem, S_B + 259, 0) == 0 && d2r_load8(g_mem, S_B + 260, 0) == 'a');
    d2r_shim_set_module_path("C:\\Games\\D2\\Game.exe");
    CHECK(traps == 0);

    /* --- LoadLibraryA / LoadLibraryExA / FreeLibrary ------------------------------- */
    uint32_t advh = k32("LoadLibraryA", put_str(S_A, "advapi32.dll"), 0, 0);
    CHECK(advh >= D2R_MISC_MODULE_BASE);
    CHECK(advh != k32h);
    CHECK(k32("GetModuleHandleA", put_str(S_A, "ADVAPI32"), 0, 0) == advh);
    CHECK(k32("LoadLibraryA", put_str(S_A, "Advapi32"), 0, 0) == advh);
    CHECK(k32("FreeLibrary", advh, 0, 0) == 1);
    CHECK(k32("FreeLibrary", advh, 0, 0) == 1);       /* balanced */
    CHECK(k32("FreeLibrary", advh, 0, 0) == 1);       /* over-free: stays resident */
    CHECK(k32("GetModuleHandleA", put_str(S_A, "advapi32.dll"), 0, 0) == advh);
    d2r_SetLastError(0);
    CHECK(k32("LoadLibraryA", put_str(S_A, "Keyhook.dll"), 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(k32("LoadLibraryA", put_str(S_A, "dbghelp.dll"), 0, 0) == 0);
    CHECK(k32("LoadLibraryA", put_str(S_A, "imagehlp.dll"), 0, 0) == 0);
    CHECK(k32("LoadLibraryA", put_str(S_A, "glide3x.dll"), 0, 0) == 0);
    d2r_SetLastError(0);
    CHECK(k32("LoadLibraryA", 0, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(k32("LoadLibraryA", put_str(S_A, ""), 0, 0) == 0);
    CHECK(k32("LoadLibraryA", 0x12340000u, 0, 0) == 0);
    CHECK(k32("LoadLibraryA", put_str(S_A, "Game.exe"), 0, 0) == main_h);
    CHECK(k32("LoadLibraryExA", put_str(S_A, "advapi32.dll"), 0, 0) == advh);
    CHECK(k32("LoadLibraryExA", put_str(S_A, "advapi32.dll"), 0, 0x8) == advh);
    d2r_SetLastError(0);
    CHECK(k32("LoadLibraryExA", put_str(S_A, "advapi32.dll"), 0x77, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(k32("LoadLibraryExA", put_str(S_A, "dbghelp.dll"), 0, 0) == 0);
    d2r_SetLastError(0);
    CHECK(k32("FreeLibrary", 0, 0, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(k32("FreeLibrary", 0xDEADBEEFu, 0, 0) == 0);
    CHECK(k32("FreeLibrary", D2R_MISC_MODULE_BASE + 0x00012345u, 0, 0) == 0);
    CHECK(k32("FreeLibrary", main_h, 0, 0) == 1);
    CHECK(traps == 0);

    /* --- GetProcAddress: guest-callable thunk or 0, never a host pointer ------------ */
    uint32_t th_gmh = thunk_of("KERNEL32.dll", "GetModuleHandleA", 0);
    uint32_t th_tick = thunk_of("KERNEL32.dll", "GetTickCount", 0);
    uint32_t th_mb = thunk_of("USER32.dll", "MessageBoxA", 0);
    uint32_t th_ws3 = thunk_of("WS2_32.dll", NULL, 3);
    CHECK(th_gmh >= D2R_PE_THUNK_BASE && th_tick >= D2R_PE_THUNK_BASE);
    CHECK(th_mb >= D2R_PE_THUNK_BASE && th_ws3 >= D2R_PE_THUNK_BASE);
    uint32_t gpa = thunk_of("KERNEL32.dll", "GetProcAddress", 0);
    uint32_t r = k32("GetProcAddress", k32h, put_str(S_A, "GetModuleHandleA"), 0);
    CHECK(r == th_gmh);
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "GetTickCount"), 0) == th_tick);
    CHECK(k32("GetProcAddress",
              k32("GetModuleHandleA", put_str(S_B, "user32"), 0, 0),
              put_str(S_A, "MessageBoxA"), 0) == th_mb);
    /* ordinal import: lpProcName is the ordinal itself */
    uint32_t ws2h = k32("LoadLibraryA", put_str(S_A, "WS2_32.dll"), 0, 0);
    CHECK(ws2h >= D2R_MISC_MODULE_BASE);
    CHECK(k32("GetProcAddress", ws2h, 3, 0) == th_ws3);
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", ws2h, 99, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);
    CHECK(k32("GetProcAddress", ws2h, 0, 0) == 0);
    CHECK(k32("GetProcAddress", ws2h, 0xFFFF, 0) == 0);
    /* the result is genuinely callable through the dispatcher */
    {
        uint32_t a0[1] = {0};
        CHECK(call_thunk(r, 4, a0, 1) == main_h);
        uint32_t arg = put_str(S_C, "kernel32");
        CHECK(call_thunk(r, 4, &arg, 1) == k32h);
        /* and through d2r_call_guest, the shell's entry path */
        CHECK(d2r_call_guest(&g_cpu, r, a0, 1) == main_h);
        /* GetProcAddress can itself be fetched and called dynamically */
        uint32_t viagpa = k32("GetProcAddress", k32h, put_str(S_A, "GetProcAddress"), 0);
        CHECK(viagpa == gpa);
        uint32_t gp_args[2] = {k32h, put_str(S_A, "GetModuleHandleA")};
        CHECK(d2r_call_guest(&g_cpu, viagpa, gp_args, 2) == th_gmh);
    }
    /* misses: consistent failure */
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "NoSuchExport"), 0) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);
    /* Vista-and-later probes the game makes dynamically fail like on XP */
    CHECK(k32("GetProcAddress", k32("GetModuleHandleA", put_str(S_B, "Shell32.dll"), 0, 0),
              put_str(S_A, "SHGetKnownFolderPath"), 0) == 0);
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "IsProcessorFeaturePresent"), 0) == 0);
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "GetSystemDefaultUILanguage"), 0) == 0);
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "gettickcount"), 0) == 0);  /* exact case */
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, "MessageBoxA"), 0) == 0);   /* wrong module */
    CHECK(k32("GetProcAddress", k32h, put_str(S_A, ""), 0) == 0);
    CHECK(k32("GetProcAddress", k32h, 0x12340000u, 0) == 0);                    /* unmapped name */
    fill(S_C, 'z', 127);
    d2r_store8(g_mem, S_C + 127, 0, 0);
    CHECK(k32("GetProcAddress", k32h, S_C, 0) == 0);                            /* over-long */
    /* policy-denied fallbacks, even though this image imports FlsAlloc */
    CHECK(thunk_of("KERNEL32.dll", "FlsAlloc", 0) != 0);
    static const char *const denied[] = {"FlsAlloc", "FlsGetValue", "FlsSetValue",
        "FlsFree", "EncodePointer", "DecodePointer",
        "InitializeCriticalSectionAndSpinCount"};
    for (size_t i = 0; i < sizeof denied / sizeof denied[0]; i++) {
        d2r_SetLastError(0);
        CHECK(k32("GetProcAddress", k32h, put_str(S_A, denied[i]), 0) == 0);
        CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);
    }
    /* module handle failures: NULL, garbage, absent DLLs */
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", 0, put_str(S_A, "GetTickCount"), 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(k32("GetProcAddress", 0xDEADBEEFu, put_str(S_A, "GetTickCount"), 0) == 0);
    uint32_t dbg = k32("LoadLibraryA", put_str(S_A, "dbghelp.dll"), 0, 0);
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", dbg, put_str(S_A, "MiniDumpWriteDump"), 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    /* main image exports (guest VA, by name and by ordinal) */
    CHECK(k32("GetProcAddress", main_h, put_str(S_A, "d2r_export_a"), 0) == BASE + EXP_FN);
    CHECK(k32("GetProcAddress", main_h, 5, 0) == BASE + EXP_FN);
    d2r_SetLastError(0);
    CHECK(k32("GetProcAddress", main_h, 6, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);
    CHECK(k32("GetProcAddress", main_h, put_str(S_A, "GetTickCount"), 0) == 0);  /* import != export */
    /* every successful result is a thunk or an in-image VA */
    CHECK(r >= D2R_PE_THUNK_BASE);
    d2r_misc_stats st = d2r_misc_get_stats();
    CHECK(st.proc_resolved >= 6 && st.proc_failed >= 10 && st.module_failed >= 8);
    CHECK(traps == 0);

    /* Real raw-file mappings: authored PE bytes, unique sandbox, no game data. */
    {
        char root[] = "/tmp/d2r-datafile-XXXXXX", path[128];
        CHECK(mkdtemp(root) != NULL);
        snprintf(path, sizeof path, "%s/Test.LNG", root);
        FILE *f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f) { CHECK(fwrite(pe_buf, 1, len, f) == len); CHECK(fclose(f) == 0); }
        d2r_file_set_root(root);
        /* A bare DLL name must find a file beside the executable, even when
         * the guest working directory is the sandbox root (the boot case). */
        char subdir[128], subfile[160];
        snprintf(subdir, sizeof subdir, "%s/Installed", root);
        snprintf(subfile, sizeof subfile, "%s/Only.LNG", subdir);
        CHECK(mkdir(subdir, 0700) == 0);
        FILE *appfile = fopen(subfile, "wb");
        CHECK(appfile != NULL);
        if (appfile) {
            CHECK(fwrite(pe_buf, 1, len, appfile) == len);
            CHECK(fclose(appfile) == 0);
        }
        d2r_shim_set_module_path("C:\\Installed\\Game.exe");
        uint32_t apph = k32("LoadLibraryExA", put_str(S_A, "only.lng"), 0, 2);
        CHECK(apph != 0 && (apph & 1u));
        CHECK(k32("FreeLibrary", apph, 0, 0) == 1);
        CHECK(unlink(subfile) == 0);
        CHECK(rmdir(subdir) == 0);
        d2r_shim_set_module_path("C:\\Games\\D2\\Game.exe");
        uint32_t dh = k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 2);
        CHECK(dh != 0 && (dh & 1u));
        uint32_t db = dh & ~1u;
        if (dh) {
            CHECK(d2r_mem_can_access(g_mem, db, len, D2R_PROT_READ));
            CHECK(!d2r_mem_can_access(g_mem, db, len, D2R_PROT_WRITE));
            CHECK(!d2r_mem_can_access(g_mem, db, len, D2R_PROT_EXEC));
            for (uint32_t j = 0; j < len; j++)
                CHECK(d2r_load8(g_mem, db + j, 0) == pe_buf[j]);
            CHECK(k32("GetModuleHandleA", put_str(S_A, "test.lng"), 0, 0) == 0);
            CHECK(k32("GetProcAddress", dh, put_str(S_A, "d2r_export_a"), 0) == 0);
            CHECK(k32("GetModuleFileNameA", dh, S_B, 128) == 0);
            uint32_t second = k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 2);
            CHECK(second && second != dh);
            CHECK(k32("FreeLibrary", dh, 0, 0) == 1);
            CHECK(d2r_mem_is_free(g_mem, db, len));
            CHECK(k32("FreeLibrary", dh, 0, 0) == 0);
            CHECK(d2r_load16(g_mem, second & ~1u, 0) == 0x5a4d);
            CHECK(k32("FreeLibrary", second, 0, 0) == 1);
        }
        CHECK(k32("LoadLibraryExA", put_str(S_A, "missing.lng"), 0, 2) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
        CHECK(k32("LoadLibraryExA", put_str(S_A, "test.lng"), 1, 2) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
        CHECK(k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 0x20) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
        f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f) { CHECK(fwrite("bad PE", 1, 6, f) == 6); CHECK(fclose(f) == 0); }
        CHECK(k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 2) == 0);
        CHECK(d2r_GetLastError() == 193u);
        CHECK(d2r_mem_is_free(g_mem, 0x50000000u, 0x10000u));
        f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f) CHECK(fclose(f) == 0);
        CHECK(k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 2) == 0);
        CHECK(d2r_GetLastError() == 193u);
        f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f) { CHECK(fwrite(pe_buf, 1, len, f) == len); CHECK(fclose(f) == 0); }
        dh = k32("LoadLibraryExA", put_str(S_A, "test.lng"), 0, 2);
        CHECK(dh != 0);
        d2r_misc_reset();
        CHECK(d2r_mem_is_free(g_mem, dh & ~1u, len));
        CHECK(d2r_misc_add_image(g_main_img) == 0);
        d2r_file_set_root(NULL);
        CHECK(unlink(path) == 0);
        CHECK(rmdir(root) == 0);
        CHECK(traps == 0);
    }

    /* --- IMM32: no-IME behaviour ---------------------------------------------------- */
    {
        uint32_t a1[1] = {0x1234}, a2[2] = {0x1234, 5}, a3[3] = {1, 2, 3},
                 a4[4] = {1, S_A, S_B, 64};
        CHECK(call_import("IMM32.dll", "ImmGetContext", a1, 1) == 0);
        CHECK(call_import("IMM32.dll", "ImmReleaseContext", a2, 2) == 1);
        CHECK(call_import("IMM32.dll", "ImmGetOpenStatus", a1, 1) == 0);
        CHECK(call_import("IMM32.dll", "ImmSetOpenStatus", a2, 2) == 0);
        CHECK(call_import("IMM32.dll", "ImmGetConversionStatus", a3, 3) == 0);
        CHECK(call_import("IMM32.dll", "ImmSetConversionStatus", a3, 3) == 0);
        CHECK(call_import("IMM32.dll", "ImmGetCompositionStringA", a4, 4) == 0xFFFFFFFFu);
        CHECK(call_import("IMM32.dll", "ImmIsIME", a1, 1) == 0);
        CHECK(call_import("IMM32.dll", "ImmSimulateHotKey", a2, 2) == 0);
        CHECK(call_import("IMM32.dll", "ImmGetCandidateListCountA", a2, 2) == 0);
        CHECK(call_import("IMM32.dll", "ImmGetCandidateListA", a4, 4) == 0);
    }

    /* --- SHELL32 ----------------------------------------------------------------------- */
    {
        fill(S_B, 0xAA, 300);
        uint32_t a[5] = {0, 0x1A | 0x8000u /* APPDATA|CREATE */, 0, 0, S_B};
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == 0);
        get_str(S_B, tmp, sizeof tmp);
        CHECK(strcmp(tmp, "C:\\Users\\Player\\Application Data") == 0);
        CHECK(d2r_misc_set_user_root("D:\\Saves") == 0);
        a[1] = 0x05; a[3] = 1;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == 0);
        get_str(S_B, tmp, sizeof tmp);
        CHECK(strcmp(tmp, "D:\\Saves\\My Documents") == 0);
        a[1] = 0x23; a[3] = 0;                                /* COMMON_APPDATA */
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == 0);
        get_str(S_B, tmp, sizeof tmp);
        CHECK(strcmp(tmp, "D:\\Saves\\All Users\\Application Data") == 0);
        a[1] = 0x28; a[3] = 0;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == 0);
        get_str(S_B, tmp, sizeof tmp);
        CHECK(strcmp(tmp, "D:\\Saves") == 0);
        CHECK(d2r_misc_set_user_root(NULL) == -1);
        CHECK(d2r_misc_set_user_root("") == -1);
        /* invalid: unknown CSIDL, token, type, NULL/unmapped/short buffer */
        a[1] = 0x7F;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        CHECK(d2r_load8(g_mem, S_B, 0) == 0);                 /* empty string */
        a[1] = 0x1A; a[2] = 0x55;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        a[2] = 0; a[3] = 2;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        a[3] = 0; a[4] = 0;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        a[4] = 0x12340000u;
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        /* MAX_PATH buffer that runs off the end of the mapped region */
        a[4] = SCRATCH + 0x4000 - 100;
        fill(a[4], 0xAA, 100);
        CHECK(call_import("SHELL32.dll", "SHGetFolderPathA", a, 5) == D2R_MISC_E_INVALIDARG);
        CHECK(d2r_load8(g_mem, a[4], 0) == 0xAA);              /* untouched */
        d2r_misc_set_user_root("C:\\Users\\Player");

        /* SHAppBarMessage: no taskbar; the APPBARDATA is left alone */
        fill(S_C, 0xAA, 36);
        uint32_t ab[2] = {7 /* ABM_GETAUTOHIDEBAR, the message the game sends */, S_C};
        CHECK(call_import("SHELL32.dll", "SHAppBarMessage", ab, 2) == 0);
        ab[0] = 4;                                            /* ABM_GETSTATE */
        CHECK(call_import("SHELL32.dll", "SHAppBarMessage", ab, 2) == 0);
        ab[0] = 5;                                            /* GETTASKBARPOS */
        CHECK(call_import("SHELL32.dll", "SHAppBarMessage", ab, 2) == 0);
        ab[1] = 0;
        CHECK(call_import("SHELL32.dll", "SHAppBarMessage", ab, 2) == 0);
        for (uint32_t i = 0; i < 36; i++) CHECK(d2r_load8(g_mem, S_C + i, 0) == 0xAA);
    }

    /* --- VERSION and ole32 ---------------------------------------------------------------- */
    {
        d2r_store32(g_mem, S_A, 0xAAAAAAAAu, 0);
        d2r_store32(g_mem, S_A + 8, 0xBBBBBBBBu, 0);
        uint32_t v[4] = {S_B, put_str(S_C, "\\"), S_A, S_A + 8};
        d2r_SetLastError(0);
        CHECK(call_import("VERSION.dll", "VerQueryValueA", v, 4) == 0);
        CHECK(d2r_load32(g_mem, S_A, 0) == 0);
        CHECK(d2r_load32(g_mem, S_A + 8, 0) == 0);
        CHECK(d2r_GetLastError() == D2R_MISC_ERROR_RESOURCE_DATA_NOT_FOUND);
        uint32_t v2[4] = {0, 0, 0, 0x12340000u};              /* bad out ptrs */
        CHECK(call_import("VERSION.dll", "VerQueryValueA", v2, 4) == 0);
        uint32_t p1[1] = {0}, p2[1] = {0x12345678u};
        CHECK(call_import("ole32.dll", "CoTaskMemFree", p1, 1) == 0);
        CHECK(call_import("ole32.dll", "CoTaskMemFree", p2, 1) == 0);
    }

    CHECK(traps == 0);
    if (traps) fprintf(stderr, "first trap: %s\n", first_trap);
    uint64_t calls = d2r_dispatch_get_stats().shim_calls;
    cleanup();
    if (failures) {
        fprintf(stderr, "misc_adapter_test: %d failure(s)\n", failures);
        return 1;
    }
    size_t n;
    d2r_misc_inventory(&n);
    printf("misc_adapter_test: ok (%zu adapters registered, %u dispatcher shim calls)\n",
           n, (unsigned)calls);
    return 0;
}
