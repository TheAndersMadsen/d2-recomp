/* tests/w95/translated_module_test.c — tests for translated second-image
 * loading behind LoadLibraryA / GetProcAddress / FreeLibrary
 * (d2r/translated_module.h, ADR-004).
 *
 * Uses only synthetic PE32 DLL fixtures built in-memory (no Blizzard bytes,
 * no network, no game files). Takes one optional argument: a scratch
 * directory under build/ for the guest sandbox filesystem. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/misc_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/sha256.h"
#include "d2r/teb.h"
#include "d2r/translated_module.h"
#include "d2r/winshim.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond) do {                                                     \
    if (cond) {                                                              \
        g_pass++;                                                            \
    } else {                                                                 \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        g_fail++;                                                            \
    }                                                                        \
} while (0)

/* ---- synthetic PE32 builder ------------------------------------------------ */

#define MAIN_BASE    0x00400000u
#define MOD_BASE     0x10000000u
#define MOD_RDATA    0x00002000u
#define MOD_ENTRY_RVA  0x00001000u
#define MOD_EXPORT_RVA 0x00001040u
#define MOD_ORD_BASE   7u

#define SCRATCH_ADDR 0x00100000u
#define SCRATCH_SIZE 0x00010000u

static void put16(uint8_t *b, uint32_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xFFu);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *b, uint32_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xFFu);
    b[off + 1] = (uint8_t)((v >> 8) & 0xFFu);
    b[off + 2] = (uint8_t)((v >> 16) & 0xFFu);
    b[off + 3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* Build a minimal valid PE32 image with:
 *   - .text  at RVA 0x1000 (file 0x400, size 0x200)
 *   - .rdata at RVA 0x2000 (file 0x600, size 0x1000)
 *   - imports from KERNEL32.dll: imp_names[0..nimp-1]
 *   - optional export directory with one named export `exp_name` at ordinal
 *     `MOD_ORD_BASE` -> `MOD_EXPORT_RVA`.
 * Returns total file size (0x1600). */
static uint32_t build_synth_pe(uint8_t *buf, size_t cap, uint32_t image_base,
                               uint32_t entry_rva, int is_dll,
                               const char *const *imp_names, uint32_t nimp,
                               const char *dll_export_name,
                               const char *exp_name, uint32_t exp_rva,
                               uint32_t *iat_first_rva_out) {
    const uint32_t total = 0x1600u;
    if (cap < total) return 0;
    memset(buf, 0, total);

    /* DOS header */
    buf[0] = 'M'; buf[1] = 'Z';
    put32(buf, 0x3Cu, 0x40u);

    /* PE signature + COFF header */
    memcpy(buf + 0x40u, "PE\0\0", 4);
    uint32_t coff = 0x44u, opt = coff + 20u, sect = opt + 224u;
    put16(buf, coff + 0u, 0x014Cu); /* i386 */
    put16(buf, coff + 2u, 2u);      /* 2 sections */
    put16(buf, coff + 16u, 224u);   /* SizeOfOptionalHeader */
    put16(buf, coff + 18u, is_dll ? 0x2102u : 0x0102u);

    /* Optional header (PE32) */
    put16(buf, opt + 0u, 0x010Bu);
    put32(buf, opt + 16u, entry_rva);
    put32(buf, opt + 28u, image_base);
    put32(buf, opt + 32u, 0x1000u); /* SectionAlignment */
    put32(buf, opt + 36u, 0x200u);  /* FileAlignment */
    put16(buf, opt + 40u, 4u);
    put16(buf, opt + 48u, 4u);
    put32(buf, opt + 56u, 0x3000u); /* SizeOfImage */
    put32(buf, opt + 60u, 0x400u);  /* SizeOfHeaders */
    put16(buf, opt + 68u, 3u);      /* Subsystem: CUI */
    put32(buf, opt + 92u, 16u);     /* NumberOfRvaAndSizes */

    /* Section 0: .text */
    memcpy(buf + sect, ".text", 5);
    put32(buf, sect + 8u, 0x1000u);
    put32(buf, sect + 12u, 0x1000u);
    put32(buf, sect + 16u, 0x200u);
    put32(buf, sect + 20u, 0x400u);
    put32(buf, sect + 36u, 0x60000020u);

    /* Section 1: .rdata */
    uint32_t s1 = sect + 40u;
    memcpy(buf + s1, ".rdata", 6);
    put32(buf, s1 + 8u, 0x1000u);
    put32(buf, s1 + 12u, MOD_RDATA);
    put32(buf, s1 + 16u, 0x1000u);
    put32(buf, s1 + 20u, 0x600u);
    put32(buf, s1 + 36u, 0x40000040u);

    /* Marker byte in .text (never executed as x86) */
    buf[0x400u] = 0xC3u;

    /* Import directory at .rdata+0x000 (file 0x600) */
    const uint32_t r = 0x600u;
    if (nimp > 0) {
        uint32_t ilt = 0x100u;
        uint32_t iat = 0x180u;
        uint32_t str = 0x200u;
        if (iat_first_rva_out) *iat_first_rva_out = MOD_RDATA + iat;
        for (uint32_t i = 0; i < nimp; i++) {
            uint32_t hnr = MOD_RDATA + str;
            size_t nlen = strlen(imp_names[i]);
            memcpy(buf + r + str + 2u, imp_names[i], nlen + 1u);
            str += (uint32_t)(2u + nlen + 1u);
            str = (str + 1u) & ~1u;
            put32(buf, r + ilt + 4u * i, hnr);
            put32(buf, r + iat + 4u * i, hnr);
        }
        uint32_t dll_str = str;
        memcpy(buf + r + dll_str, "KERNEL32.dll", 13u);
        put32(buf, r + 0u, MOD_RDATA + ilt);
        put32(buf, r + 12u, MOD_RDATA + dll_str);
        put32(buf, r + 16u, MOD_RDATA + iat);
        put32(buf, opt + 96u + 8u, MOD_RDATA);
        put32(buf, opt + 96u + 12u, 40u);
    }

    /* Export directory at .rdata+0x400 */
    if (exp_name) {
        uint32_t e = 0x400u;
        put32(buf, r + e + 12u, MOD_RDATA + e + 0x40u); /* Name */
        put32(buf, r + e + 16u, MOD_ORD_BASE);          /* Base */
        put32(buf, r + e + 20u, 1u);                    /* NumberOfFunctions */
        put32(buf, r + e + 24u, 1u);                    /* NumberOfNames */
        put32(buf, r + e + 28u, MOD_RDATA + e + 0x28u); /* AddressOfFunctions */
        put32(buf, r + e + 32u, MOD_RDATA + e + 0x2Cu); /* AddressOfNames */
        put32(buf, r + e + 36u, MOD_RDATA + e + 0x30u); /* AddressOfNameOrdinals */
        put32(buf, r + e + 0x28u, exp_rva);
        put32(buf, r + e + 0x2Cu, MOD_RDATA + e + 0x60u);
        put16(buf, r + e + 0x30u, 0u);
        memcpy(buf + r + e + 0x40u, dll_export_name, strlen(dll_export_name) + 1u);
        memcpy(buf + r + e + 0x60u, exp_name, strlen(exp_name) + 1u);
        put32(buf, opt + 96u + 0u, MOD_RDATA + e);
        put32(buf, opt + 96u + 4u, 0x80u);
    }

    return total;
}

static void sha256_hex(const uint8_t *data, size_t len, char out[65]) {
    uint8_t d[32];
    static const char hx[] = "0123456789abcdef";
    d2r_sha256(data, len, d);
    for (int i = 0; i < 32; i++) {
        out[2 * i] = hx[d[i] >> 4];
        out[2 * i + 1] = hx[d[i] & 0xFu];
    }
    out[64] = 0;
}

static int write_host_file(const char *path, const uint8_t *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    size_t n = fwrite(data, 1, len, fp);
    int rc = fclose(fp);
    return (n == len && rc == 0) ? 0 : -1;
}

/* ---- synthetic lifted functions and shims ---------------------------------- */

static d2r_memory *g_mem;
static d2r_cpu     g_cpu;
static d2r_pe_image *g_main_img;

static uint32_t g_mod_iat_rva = 0;

/* Recorded events from the synthetic module's lifted functions */
static int      g_dllmain_calls = 0;
static uint32_t g_dllmain_hmod[8];
static uint32_t g_dllmain_reason[8];
static uint32_t g_dllmain_reserved[8];
static uint32_t g_dllmain_tick_seen = 0;
static uint32_t g_dllmain_attach_ret = 1u;

static int      g_export_calls = 0;
static uint32_t g_export_args[3];

static int      g_tick_calls = 0;

static char     g_last_notice_hook[600];
static int      g_notice_hook_calls = 0;

static void notice_hook(const char *line, void *user) {
    (void)user;
    g_notice_hook_calls++;
    snprintf(g_last_notice_hook, sizeof g_last_notice_hook, "%s", line);
}

static void reset_events(void) {
    g_dllmain_calls = 0;
    memset(g_dllmain_hmod, 0, sizeof g_dllmain_hmod);
    memset(g_dllmain_reason, 0, sizeof g_dllmain_reason);
    memset(g_dllmain_reserved, 0, sizeof g_dllmain_reserved);
    g_dllmain_tick_seen = 0;
    g_dllmain_attach_ret = 1u;
    g_export_calls = 0;
    memset(g_export_args, 0, sizeof g_export_args);
    g_tick_calls = 0;
    g_last_notice_hook[0] = 0;
    g_notice_hook_calls = 0;
}

/* Native shim for KERNEL32.dll!GetTickCount (stdcall, 0 bytes) */
static uint32_t shim_GetTickCount(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    g_tick_calls++;
    return 0x12345678u;
}

/* Dummy game lifted function at 0x00401000 */
static void f_00401000(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t ret = d2r_load32(c->mem, esp, 0x00401000u);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0u);
    d2r_reg_put(c, D2R_REG_EIP, 4, ret);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u);
}

/* Lifted DllMain(hinstDLL, fdwReason, lpReserved) at 0x10001000 (stdcall, 12 bytes).
 * On ATTACH, invokes the module's own IAT slot for KERNEL32.dll!GetTickCount
 * to prove imports are already bound before DllMain runs. */
static void f_10001000(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t ret = d2r_load32(c->mem, esp, 0x10001000u);
    uint32_t hmod = d2r_load32(c->mem, esp + 4u, 0x10001000u);
    uint32_t reason = d2r_load32(c->mem, esp + 8u, 0x10001000u);
    uint32_t reserved = d2r_load32(c->mem, esp + 12u, 0x10001000u);
    if (g_dllmain_calls < 8) {
        g_dllmain_hmod[g_dllmain_calls] = hmod;
        g_dllmain_reason[g_dllmain_calls] = reason;
        g_dllmain_reserved[g_dllmain_calls] = reserved;
    }
    g_dllmain_calls++;
    uint32_t eax = 1u;
    if (reason == D2R_TM_DLL_PROCESS_ATTACH) {
        /* Call imported KERNEL32.dll!GetTickCount via module IAT slot */
        uint32_t thunk = d2r_load32(c->mem, hmod + g_mod_iat_rva, 0x10001000u);
        uint32_t tick = 0;
        if (d2r_call_guest_ex(c, thunk, NULL, 0u, &tick) == D2R_GUEST_RETURNED)
            g_dllmain_tick_seen = tick;
        eax = g_dllmain_attach_ret;
    }
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, ret);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 16u); /* ret 12 */
}

/* Lifted export SynthCompute(a, b, c) at 0x10001040 (stdcall, 12 bytes) */
static void f_10001040(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t ret = d2r_load32(c->mem, esp, 0x10001040u);
    uint32_t a0 = d2r_load32(c->mem, esp + 4u, 0x10001040u);
    uint32_t a1 = d2r_load32(c->mem, esp + 8u, 0x10001040u);
    uint32_t a2 = d2r_load32(c->mem, esp + 12u, 0x10001040u);
    g_export_calls++;
    g_export_args[0] = a0;
    g_export_args[1] = a1;
    g_export_args[2] = a2;
    d2r_reg_put(c, D2R_REG_EAX, 4, a0 + a1 * 10u + a2 * 100u);
    d2r_reg_put(c, D2R_REG_EIP, 4, ret);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 16u); /* ret 12 */
}

/* ---- guest call helpers ---------------------------------------------------- */

static uint32_t put_guest_str(uint32_t addr, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        d2r_store8(g_mem, addr + (uint32_t)i, (uint8_t)s[i], 0);
    return addr;
}

static void get_guest_str(uint32_t addr, char *out, size_t cap) {
    size_t i = 0;
    for (; i + 1 < cap; i++) {
        char ch = (char)d2r_load8(g_mem, addr + (uint32_t)i, 0);
        out[i] = ch;
        if (!ch) return;
    }
    out[cap - 1] = 0;
}

static uint32_t main_thunk(const char *name) {
    uint32_t n = d2r_pe_thunk_count(g_main_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_main_img, i);
        if (t && !t->by_ordinal && strcmp(t->name, name) == 0)
            return t->thunk_addr;
    }
    return 0;
}

static uint32_t guest_LoadLibraryA(const char *path) {
    uint32_t p = put_guest_str(SCRATCH_ADDR, path);
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("LoadLibraryA"), &p, 1u, &eax)
          == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_GetModuleHandleA(const char *name) {
    uint32_t p = put_guest_str(SCRATCH_ADDR + 0x400u, name);
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("GetModuleHandleA"), &p, 1u, &eax)
          == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_GetModuleFileNameA(uint32_t h, char *out, size_t cap) {
    uint32_t buf = SCRATCH_ADDR + 0x800u;
    uint32_t args[3] = {h, buf, (uint32_t)cap};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("GetModuleFileNameA"), args, 3u, &eax)
          == D2R_GUEST_RETURNED);
    if (eax > 0) get_guest_str(buf, out, cap);
    else out[0] = 0;
    return eax;
}

static uint32_t guest_GetProcAddress_name(uint32_t h, const char *name) {
    uint32_t p = put_guest_str(SCRATCH_ADDR + 0xC00u, name);
    uint32_t args[2] = {h, p};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("GetProcAddress"), args, 2u, &eax)
          == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_GetProcAddress_ord(uint32_t h, uint32_t ord) {
    uint32_t args[2] = {h, ord};
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("GetProcAddress"), args, 2u, &eax)
          == D2R_GUEST_RETURNED);
    return eax;
}

static uint32_t guest_FreeLibrary(uint32_t h) {
    uint32_t eax = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, main_thunk("FreeLibrary"), &h, 1u, &eax)
          == D2R_GUEST_RETURNED);
    return eax;
}

/* ---- tables ---------------------------------------------------------------- */

static const d2r_target k_game_targets[] = {
    {0x00401000u, f_00401000},
};

static const d2r_import_contract k_game_contracts[] = {
    {"kernel32.dll", "LoadLibraryA",       0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "GetModuleHandleA",   0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "GetModuleFileNameA", 0, D2R_CONTRACT_STDCALL, 12},
    {"kernel32.dll", "GetProcAddress",     0, D2R_CONTRACT_STDCALL, 8},
    {"kernel32.dll", "FreeLibrary",        0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "GetTickCount",       0, D2R_CONTRACT_STDCALL, 0},
};

static const d2r_target k_mod_targets[] = {
    {MOD_BASE + MOD_ENTRY_RVA,  f_10001000},
    {MOD_BASE + MOD_EXPORT_RVA, f_10001040},
};

static const d2r_import_contract k_mod_contracts[] = {
    {"kernel32.dll", "GetTickCount", 0, D2R_CONTRACT_STDCALL, 0},
};

static const d2r_import_contract k_bad_imp_contracts[] = {
    {"kernel32.dll", "GetTickCount",  0, D2R_CONTRACT_STDCALL, 0},
    {"kernel32.dll", "MissingApiXYZ", 0, D2R_CONTRACT_STDCALL, 0},
};

static void install_dispatcher(const d2r_translated_module_tables *t) {
    d2r_dispatch_init(g_mem, t->targets, t->target_count);
    d2r_dispatch_set_contracts(t->contracts, t->contract_count);
    CHECK(d2r_dispatch_add_image(g_main_img) == 0);
    d2r_register_misc();
    CHECK(d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_GetTickCount,
                            0u, D2R_CONV_STDCALL) == 0);
}

static void reset_dispatcher(void) {
    d2r_dispatch_shutdown();
}

int main(int argc, char **argv) {
    const char *root = (argc > 1 && argv[1][0]) ? argv[1] : "/tmp/d2r_tm_test";
    (void)mkdir(root, 0700);
    char temp_dir[512];
    snprintf(temp_dir, sizeof temp_dir, "%s/Temp", root);
    (void)mkdir(temp_dir, 0700);

    d2r_registry_reset();
    d2r_misc_reset();
    d2r_file_set_root(root);
    d2r_shim_set_module_path("C:\\Game.exe");

    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    CHECK(d2r_mem_map(g_mem, SCRATCH_ADDR, SCRATCH_SIZE,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    /* Build and load synthetic main process image */
    static const char *const main_imps[] = {
        "LoadLibraryA", "GetModuleHandleA", "GetModuleFileNameA",
        "GetProcAddress", "FreeLibrary", "GetTickCount"
    };
    uint8_t main_pe[0x1600];
    uint32_t main_len = build_synth_pe(main_pe, sizeof main_pe, MAIN_BASE,
                                       0x1000u, 0, main_imps, 6u,
                                       NULL, NULL, 0u, NULL);
    CHECK(main_len == sizeof main_pe);
    CHECK(d2r_pe_load(g_mem, main_pe, main_len, 0u, &g_main_img) == 0);
    CHECK(d2r_misc_add_image(g_main_img) == 0);

    /* Build synthetic translated DLL fixture (1 import, 1 named export, entry) */
    static const char *const mod_imps[] = {"GetTickCount"};
    uint8_t mod_pe[0x1600];
    uint32_t mod_len = build_synth_pe(mod_pe, sizeof mod_pe, MOD_BASE,
                                      MOD_ENTRY_RVA, 1, mod_imps, 1u,
                                      "SynthMod.dll", "SynthCompute",
                                      MOD_EXPORT_RVA, &g_mod_iat_rva);
    CHECK(mod_len == sizeof mod_pe);
    char mod_hash[65];
    sha256_hex(mod_pe, mod_len, mod_hash);

    char host_mod_path[600];
    snprintf(host_mod_path, sizeof host_mod_path, "%s/SynthMod.dll", temp_dir);
    CHECK(write_host_file(host_mod_path, mod_pe, mod_len) == 0);

    d2r_translated_module_set_notice_hook(notice_hook, NULL);

    /* ---- Case 1: no module bound -> identical to prior behavior ------------ */
    reset_events();
    d2r_translated_module_unbind();
    CHECK(d2r_translated_module_bound() == 0);
    d2r_translated_module_tables merged;
    char err[256] = "";
    CHECK(d2r_translated_module_merge_tables(
              k_game_targets, 1u, k_game_contracts,
              (uint32_t)(sizeof k_game_contracts / sizeof k_game_contracts[0]),
              &merged, err, sizeof err) == 0);
    /* Pointer-for-pointer identical when nothing is bound */
    CHECK(merged.targets == k_game_targets);
    CHECK(merged.target_count == 1u);
    CHECK(merged.contracts == k_game_contracts);
    install_dispatcher(&merged);

    uint32_t h0 = guest_LoadLibraryA("C:\\Temp\\SynthMod.dll");
    CHECK(h0 == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));
    CHECK(g_dllmain_calls == 0);
    CHECK(g_notice_hook_calls == 0);
    reset_dispatcher();

    /* ---- Case 2: bound hash -> full load, export call, refcount, unload ---- */
    reset_events();
    d2r_translated_module_def def = {
        "SynthMod.dll",
        mod_hash,
        k_mod_targets,
        (uint32_t)(sizeof k_mod_targets / sizeof k_mod_targets[0]),
        k_mod_contracts,
        (uint32_t)(sizeof k_mod_contracts / sizeof k_mod_contracts[0]),
    };
    CHECK(d2r_translated_module_bind(&def, 1u, err, sizeof err) == 0);
    CHECK(d2r_translated_module_bound() == 1u);
    CHECK(d2r_translated_module_merge_tables(
              k_game_targets, 1u, k_game_contracts,
              (uint32_t)(sizeof k_game_contracts / sizeof k_game_contracts[0]),
              &merged, err, sizeof err) == 0);
    CHECK(merged.target_count == 3u);
    install_dispatcher(&merged);

    uint32_t h1 = guest_LoadLibraryA("C:\\Temp\\SynthMod.dll");
    CHECK(h1 == MOD_BASE);
    CHECK(d2r_translated_module_loaded() == 1u);
    CHECK(d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));
    /* Entry ran once with (base, DLL_PROCESS_ATTACH=1, 0) and called its import */
    CHECK(g_dllmain_calls == 1);
    CHECK(g_dllmain_hmod[0] == MOD_BASE);
    CHECK(g_dllmain_reason[0] == D2R_TM_DLL_PROCESS_ATTACH);
    CHECK(g_dllmain_reserved[0] == 0u);
    CHECK(g_dllmain_tick_seen == 0x12345678u);
    CHECK(g_tick_calls == 1);

    /* GetModuleHandleA & GetModuleFileNameA */
    CHECK(guest_GetModuleHandleA("SynthMod.dll") == MOD_BASE);
    char mod_name_out[256] = "";
    uint32_t nlen = guest_GetModuleFileNameA(h1, mod_name_out, sizeof mod_name_out);
    CHECK(nlen == strlen("C:\\Temp\\SynthMod.dll"));
    CHECK(strcmp(mod_name_out, "C:\\Temp\\SynthMod.dll") == 0);

    /* GetProcAddress by name and by ordinal */
    uint32_t fn_by_name = guest_GetProcAddress_name(h1, "SynthCompute");
    uint32_t fn_by_ord  = guest_GetProcAddress_ord(h1, MOD_ORD_BASE);
    CHECK(fn_by_name == MOD_BASE + MOD_EXPORT_RVA);
    CHECK(fn_by_ord == MOD_BASE + MOD_EXPORT_RVA);
    CHECK(guest_GetProcAddress_name(h1, "NoSuchExport") == 0u);
    CHECK(d2r_GetLastError() == D2R_MISC_ERROR_PROC_NOT_FOUND);

    /* Call through dispatcher with arguments intact */
    uint32_t call_args[3] = {3u, 4u, 5u};
    uint32_t call_ret = 0;
    CHECK(d2r_call_guest_ex(&g_cpu, fn_by_name, call_args, 3u, &call_ret)
          == D2R_GUEST_RETURNED);
    CHECK(g_export_calls == 1);
    CHECK(g_export_args[0] == 3u && g_export_args[1] == 4u && g_export_args[2] == 5u);
    CHECK(call_ret == 543u);

    /* Refcounting: second LoadLibraryA bumps refcount, does NOT re-run DllMain */
    uint32_t h2 = guest_LoadLibraryA("C:\\Temp\\SynthMod.dll");
    CHECK(h2 == MOD_BASE);
    CHECK(g_dllmain_calls == 1);

    /* First FreeLibrary drops refcount to 1, does NOT detach or unmap */
    CHECK(guest_FreeLibrary(h1) == 1u);
    CHECK(g_dllmain_calls == 1);
    CHECK(d2r_translated_module_loaded() == 1u);
    CHECK(d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));

    /* Second FreeLibrary runs DllMain(DETACH) and unmaps */
    CHECK(guest_FreeLibrary(h1) == 1u);
    CHECK(g_dllmain_calls == 2);
    CHECK(g_dllmain_hmod[1] == MOD_BASE);
    CHECK(g_dllmain_reason[1] == D2R_TM_DLL_PROCESS_DETACH);
    CHECK(g_dllmain_reserved[1] == 0u);
    CHECK(d2r_translated_module_loaded() == 0u);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));

    /* Third FreeLibrary fails */
    CHECK(guest_FreeLibrary(h1) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);

    /* Full-file hash gate works even under a different filename */
    char host_renamed[600];
    snprintf(host_renamed, sizeof host_renamed, "%s/RenamedCopy.dll", temp_dir);
    CHECK(write_host_file(host_renamed, mod_pe, mod_len) == 0);
    uint32_t hr = guest_LoadLibraryA("C:\\Temp\\RenamedCopy.dll");
    CHECK(hr == MOD_BASE);
    CHECK(guest_GetModuleHandleA("RenamedCopy.dll") == MOD_BASE);
    CHECK(guest_FreeLibrary(hr) == 1u);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));

    /* ---- Case 3: 1 byte flipped -> ERROR_MOD_NOT_FOUND, nothing mapped ----- */
    reset_events();
    uint8_t tampered[0x1600];
    memcpy(tampered, mod_pe, mod_len);
    tampered[0x401u] ^= 0x01u; /* flip a single bit in .text padding */
    CHECK(write_host_file(host_mod_path, tampered, mod_len) == 0);

    d2r_translated_module_stats st_before = d2r_translated_module_get_stats();
    uint32_t ht = guest_LoadLibraryA("C:\\Temp\\SynthMod.dll");
    CHECK(ht == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_MOD_NOT_FOUND);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));
    CHECK(g_dllmain_calls == 0);
    CHECK(g_notice_hook_calls == 1);
    CHECK(strncmp(g_last_notice_hook,
                  "a module was requested that this build does not carry", 53) == 0);
    char last_notice[600] = "";
    CHECK(d2r_translated_module_last_notice(last_notice, sizeof last_notice) > 0);
    CHECK(strcmp(last_notice, g_last_notice_hook) == 0);
    d2r_translated_module_stats st_after = d2r_translated_module_get_stats();
    CHECK(st_after.refused == st_before.refused + 1u);

    /* ---- Case 4: DllMain returns 0 -> fails, unmapped, detach NOT run ------ */
    reset_events();
    CHECK(write_host_file(host_mod_path, mod_pe, mod_len) == 0);
    g_dllmain_attach_ret = 0u;

    uint32_t hf = guest_LoadLibraryA("C:\\Temp\\SynthMod.dll");
    CHECK(hf == 0u);
    CHECK(d2r_GetLastError() == D2R_TM_ERROR_DLL_INIT_FAILED);
    CHECK(g_dllmain_calls == 1);
    CHECK(g_dllmain_reason[0] == D2R_TM_DLL_PROCESS_ATTACH);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));
    CHECK(d2r_translated_module_loaded() == 0u);
    CHECK(g_notice_hook_calls == 1);
    CHECK(strstr(g_last_notice_hook, "returned 0") != NULL);

    reset_dispatcher();

    /* ---- Case 5: unbound import -> fails cleanly and names the import ------ */
    reset_events();
    static const char *const bad_imps[] = {"GetTickCount", "MissingApiXYZ"};
    uint8_t bad_pe[0x1600];
    uint32_t bad_len = build_synth_pe(bad_pe, sizeof bad_pe, MOD_BASE,
                                      MOD_ENTRY_RVA, 1, bad_imps, 2u,
                                      "BadImp.dll", "SynthCompute",
                                      MOD_EXPORT_RVA, &g_mod_iat_rva);
    CHECK(bad_len == sizeof bad_pe);
    char bad_hash[65];
    sha256_hex(bad_pe, bad_len, bad_hash);
    char host_bad_path[600];
    snprintf(host_bad_path, sizeof host_bad_path, "%s/BadImp.dll", temp_dir);
    CHECK(write_host_file(host_bad_path, bad_pe, bad_len) == 0);

    d2r_translated_module_def bad_def = {
        "BadImp.dll",
        bad_hash,
        k_mod_targets,
        (uint32_t)(sizeof k_mod_targets / sizeof k_mod_targets[0]),
        k_bad_imp_contracts,
        (uint32_t)(sizeof k_bad_imp_contracts / sizeof k_bad_imp_contracts[0]),
    };
    CHECK(d2r_translated_module_bind(&bad_def, 1u, err, sizeof err) == 0);
    CHECK(d2r_translated_module_merge_tables(
              k_game_targets, 1u, k_game_contracts,
              (uint32_t)(sizeof k_game_contracts / sizeof k_game_contracts[0]),
              &merged, err, sizeof err) == 0);
    install_dispatcher(&merged);

    uint32_t hb = guest_LoadLibraryA("C:\\Temp\\BadImp.dll");
    CHECK(hb == 0u);
    CHECK(d2r_GetLastError() == D2R_TM_ERROR_PROC_NOT_FOUND);
    CHECK(g_dllmain_calls == 0);
    CHECK(!d2r_mem_is_mapped(g_mem, MOD_BASE, 0x1000u));
    CHECK(d2r_translated_module_loaded() == 0u);
    CHECK(g_notice_hook_calls == 1);
    CHECK(strstr(g_last_notice_hook, "KERNEL32.dll!MissingApiXYZ") != NULL);

    reset_dispatcher();

    /* ---- Case 6: merge table conflict detection ---------------------------- */
    static const d2r_target clash_targets[] = {
        {0x00401000u, f_10001000},
    };
    d2r_translated_module_def clash_def = {
        "Clash.dll", mod_hash, clash_targets, 1u, k_mod_contracts, 1u,
    };
    CHECK(d2r_translated_module_bind(&clash_def, 1u, err, sizeof err) == 0);
    CHECK(d2r_translated_module_merge_tables(
              k_game_targets, 1u, k_game_contracts,
              (uint32_t)(sizeof k_game_contracts / sizeof k_game_contracts[0]),
              &merged, err, sizeof err) == -1);
    CHECK(strstr(err, "0x00401000") != NULL);

    static const d2r_import_contract bad_contract[] = {
        {"kernel32.dll", "GetTickCount", 0, D2R_CONTRACT_STDCALL, 4},
    };
    d2r_translated_module_def bad_c_def = {
        "BadContract.dll", mod_hash, k_mod_targets, 2u, bad_contract, 1u,
    };
    CHECK(d2r_translated_module_bind(&bad_c_def, 1u, err, sizeof err) == 0);
    CHECK(d2r_translated_module_merge_tables(
              k_game_targets, 1u, k_game_contracts,
              (uint32_t)(sizeof k_game_contracts / sizeof k_game_contracts[0]),
              &merged, err, sizeof err) == -1);
    CHECK(strstr(err, "GetTickCount") != NULL);

    /* Teardown */
    d2r_translated_module_unbind();
    d2r_translated_module_set_notice_hook(NULL, NULL);
    d2r_teb_install(NULL);
    CHECK(d2r_pe_destroy(g_main_img) == 0);
    CHECK(d2r_mem_destroy(g_mem) == 0);

    printf("translated_module_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
