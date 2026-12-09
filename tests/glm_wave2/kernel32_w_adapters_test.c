/* tests/glm_wave2/kernel32_w_adapters_test.c — behavioral tests for the
 * KERNEL32 W-twin / file-mapping / Toolhelp32 / date-format adapter lane
 * (wave 44 glm2-adapter-w-twins), driven through a synthetic PE's IAT.
 *
 * The "guest" is an in-memory PE32 (independently authored, no game bytes)
 * importing the 25 KERNEL32.dll names d2r_register_kernel32_w() binds.
 * Every call pushes stdcall arguments + a return address on the guest
 * stack and dispatches the IAT slot value (a synthetic thunk) exactly like
 * lifted `call [IAT]`, then checks ESP/EIP to prove the callee popped the
 * contract's stack width. Files live in a per-run sandbox under
 * build/glm2-w-adapters/ (argv[1] overrides the parent).
 *
 * Families covered:
 *   mapping      anonymous create/map/write-through-view/read-back, view
 *                aliasing, flush, unmap (double unmap rejected), named
 *                objects (ERROR_ALREADY_EXISTS coalescing), file-backed
 *                seeding + write-back through Flush/Unmap, zero-length
 *                file rejection, mapping-past-EOF growth, alignment /
 *                overflow / access-mismatch errors;
 *   W-twins      CopyFileW (incl. CP1252 é and bFailIfExists),
 *                CreateDirectoryW, FindFirstFileW (A->W find-data
 *                transcode, wide é), GetFileAttributesW, GetTempPathW
 *                (size contract), GetModuleHandleW / LoadLibraryW
 *                (A/W agreement on ASCII inputs);
 *   dates        GetDateFormatA/W short/long/year-month/month-day,
 *                GetTimeFormatA/W 12/24h markers, query-size and
 *                insufficient-buffer contracts, flag and SYSTEMTIME
 *                validation — all deterministic;
 *   toolhelp     valid-but-empty snapshots: Create/First/Next with exact
 *                dwSize validation (296/556/28/1064), ERROR_NO_MORE_FILES,
 *                ERROR_BAD_LENGTH, ERROR_INVALID_HANDLE, flag validation,
 *                d2r_kernel32_w_close_handle cooperation;
 *   census       the module inventory contains every KERNEL32 name this
 *                lane moves off the 62-missing list (the tool-level
 *                MISSING->BOUND flip is asserted in
 *                docs/fleet/W_ADAPTERS.md verify commands).
 *
 * Exact link set (production modules only; the one not-owned file is the
 * files lane, whose sync-lane strong reference is stubbed here exactly as
 * in tests/claude_wave4/kernel32_files_test.c):
 *
 *   tests/glm_wave2/kernel32_w_adapters_test.c
 *   runtime/src/kernel32_w_adapters.c runtime/src/kernel32_files_adapters.c
 *   runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c
 *   runtime/src/pe_image.c runtime/src/address_space.c
 *
 * Reproduce (repository root, unique output dir per run):
 *
 *   out=$(mktemp -d build/glm2-w-adapters/run-XXXXXXXX); mkdir -p "$out"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O0 -g -Wall -Wextra -Werror \
 *         -Iruntime/include -o "$out/$cc" \
 *         tests/glm_wave2/kernel32_w_adapters_test.c \
 *         runtime/src/kernel32_w_adapters.c \
 *         runtime/src/kernel32_files_adapters.c \
 *         runtime/src/winshim.c runtime/src/dispatch.c \
 *         runtime/src/cpu.c runtime/src/pe_image.c \
 *         runtime/src/address_space.c -pthread -lm
 *     timeout 120s "$out/$cc" "$out/fixtures"
 *   done
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_w_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/winshim.h"

static int failures, checks;
#define CHECK(cond)                                                          \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int  ncpu_traps, nmem_traps;
static char last_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    ncpu_traps++;
    snprintf(last_trap, sizeof last_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    nmem_traps++;
    snprintf(last_trap, sizeof last_trap, "%s @0x%08x", info->what,
             info->addr);
}

/* ---- standalone stand-in for the sync lane (files-lane strong ref) ------ */

/* kernel32_files_adapters.c calls d2r_kernel32_sync_close_handle() before
 * the winshim close fallback; the sync lane is not linked into this build,
 * so this not-owned stub answers "-1" (not a sync handle) for everything. */
int d2r_kernel32_sync_close_handle(uint32_t handle) {
    (void)handle;
    return -1;
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000. One KERNEL32 import
 *      descriptor; OFT at +0x40 (26 entries), IAT at +0xB0, DLL name at
 *      +0x140, hint/name area from +0x160 — the tables no longer overlap
 *      at 25 imports. ----------------------------------------------- */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT    (BASE + RDATA + 0xB0u)

static const char *const k_imports[] = {
    "CreateFileMappingA", "CreateFileMappingW", "MapViewOfFile",
    "UnmapViewOfFile",    "FlushViewOfFile",     "CopyFileW",
    "CreateDirectoryW",   "FindFirstFileW",      "GetFileAttributesW",
    "GetTempPathW",       "GetModuleHandleW",    "LoadLibraryW",
    "GetDateFormatA",     "GetDateFormatW",      "GetTimeFormatA",
    "GetTimeFormatW",     "CreateToolhelp32Snapshot", "Process32First",
    "Process32FirstW",    "Process32Next",       "Process32NextW",
    "Thread32First",      "Thread32Next",        "Module32FirstW",
    "Module32NextW",
};
enum {
    I_CreateFileMappingA, I_CreateFileMappingW, I_MapViewOfFile,
    I_UnmapViewOfFile, I_FlushViewOfFile, I_CopyFileW, I_CreateDirectoryW,
    I_FindFirstFileW, I_GetFileAttributesW, I_GetTempPathW,
    I_GetModuleHandleW, I_LoadLibraryW, I_GetDateFormatA, I_GetDateFormatW,
    I_GetTimeFormatA, I_GetTimeFormatW, I_CreateToolhelp32Snapshot,
    I_Process32First, I_Process32FirstW, I_Process32Next, I_Process32NextW,
    I_Thread32First, I_Thread32Next, I_Module32FirstW, I_Module32NextW,
    I_COUNT
};
static const uint32_t k_args[I_COUNT] = {
    6, 6, 5, 1, 2, 3, 2, 2, 1, 2, 1, 1, 6, 6, 6, 6, 2, 2, 2, 2, 2, 2, 2, 2,
    2,
};

static uint8_t pe[0xA00];
static void p16(uint32_t o, uint32_t v) {
    pe[o] = (uint8_t)v;
    pe[o + 1] = (uint8_t)(v >> 8);
}
static void p32(uint32_t o, uint32_t v) {
    p16(o, v & 0xFFFF);
    p16(o + 2, v >> 16);
}

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224);
    p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4);
    p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3);
    p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 40); /* import dir */
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; }
        s[2] = {{".text", 0x1000, 0x400, 0x200, 0x60000020u},
                {".rdata", RDATA, 0x600, 0x400, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;
    /* OFT (r+0x40) runs to r+0xA8 with 25 imports, so the IAT sits at
     * r+0xB0 and the name/hint area beyond both tables. */
    p32(r + 0, RDATA + 0x40);   /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x140); /* Name               */
    p32(r + 16, RDATA + 0xB0);  /* FirstThunk (IAT)   */
    memcpy(pe + r + 0x140, "KERNEL32.dll", 13);
    uint32_t hn = 0x160;
    for (uint32_t i = 0; i < I_COUNT; i++) {
        p32(r + 0x40 + 4 * i, RDATA + hn);
        p32(r + 0xB0 + 4 * i, RDATA + hn);
        size_t n = strlen(k_imports[i]) + 1;
        memcpy(pe + r + hn + 2, k_imports[i], n); /* hint 0 */
        hn += (uint32_t)((2 + n + 1) & ~(size_t)1);
    }
    CHECK(hn < 0x400);
    return sizeof pe;
}

/* Contracts as the ABI catalogue would state them (stdcall stack bytes).
 * CreateFileMappingA 24, MapViewOfFile 20, UnmapViewOfFile 4,
 * GetDateFormatA 24 and GetTimeFormatA 24 are the catalogue's verified
 * rows; the rest are this module's registered shapes. */
static d2r_import_contract g_contracts[I_COUNT];
static const int16_t k_stack_bytes[I_COUNT] = {
    24, 24, 20, 4, 8, 12, 8, 8, 4, 8, 4, 4, 24, 24, 24, 24,
    8, 8, 8, 8, 8, 8, 8, 8, 8};

static void install_contracts(void) {
    for (uint32_t i = 0; i < I_COUNT; i++) {
        g_contracts[i].dll = "kernel32.dll";
        g_contracts[i].name = k_imports[i];
        g_contracts[i].conv = D2R_CONTRACT_STDCALL;
        g_contracts[i].stack_bytes = k_stack_bytes[i];
    }
    d2r_dispatch_set_contracts(g_contracts, I_COUNT);
}

/* ---- guest call through the IAT ------------------------------------------ */
static d2r_cpu    cpu;
static d2r_memory *mem;
#define RET_ADDR 0x00401000u

static uint32_t call_import(int idx, const uint32_t *args, uint32_t n) {
    CHECK((uint32_t)n == k_args[idx]);
    uint32_t esp0 = (uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4);
    uint32_t esp = esp0;
    for (uint32_t i = n; i-- > 0;) {
        esp -= 4u;
        d2r_store32(mem, esp, args[i], 0);
    }
    esp -= 4u;
    d2r_store32(mem, esp, RET_ADDR, 0); /* call [IAT] */
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp);
    uint32_t thunk = d2r_load32(mem, IAT + 4u * (uint32_t)idx, 0);
    d2r_dispatch(&cpu, thunk, RET_ADDR - 6u);
    /* stdcall: the callee popped exactly its arguments */
    CHECK((uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4) == esp0);
    CHECK((uint32_t)d2r_reg_get(&cpu, D2R_REG_EIP, 4) == RET_ADDR);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0);
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}
#define CALL(idx, ...)                                                       \
    call_import(idx, (const uint32_t[]){__VA_ARGS__},                        \
                (uint32_t)(sizeof((const uint32_t[]){__VA_ARGS__}) / 4u))

/* ---- guest scratch: [DATA, DATA+128K) RW ---------------------------------- */
#define DATA      0x10000000u
#define WSTR_A    (DATA + 0x0000u) /* wide guest strings                */
#define WSTR_B    (DATA + 0x0400u)
#define WSTR_OUT  (DATA + 0x0800u) /* wide outputs                      */
#define OUT_BUF   (DATA + 0x0C00u) /* narrow outputs / date buffers     */
#define SYSTIME   (DATA + 0x1000u) /* SYSTEMTIME (16 bytes)             */
#define FDW       (DATA + 0x1100u) /* WIN32_FIND_DATAW (592)            */
#define PE32REC   (DATA + 0x1400u) /* PROCESSENTRY32(W) (556)           */
#define THREC     (DATA + 0x1700u) /* THREADENTRY32 (28)                */
#define MEREC     (DATA + 0x1800u) /* MODULEENTRY32W (1064)             */
#define GUARD     (DATA + 0x1F00u) /* untouched sentinel                */
#define SPAN      0x20000u

static void st16(uint32_t at, uint16_t v) { d2r_store16(mem, at, v, 0); }
static uint16_t ld16(uint32_t at) { return d2r_load16(mem, at, 0); }
static uint32_t rd32(uint32_t at) { return d2r_load32(mem, at, 0); }

/* narrow ASCII guest string */
static uint32_t gsa(uint32_t at, const char *s) {
    d2r_mem_write_proto_seed(mem, at, s, (uint32_t)strlen(s) + 1u, 0);
    return at;
}
/* ASCII -> guest UTF-16LE (terminator included) */
static uint32_t gwa(uint32_t at, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++) st16(at + 2u * i, (uint8_t)s[i]);
    return at;
}
/* explicit units (terminator included) */
static uint32_t gwu(uint32_t at, const uint16_t *u, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) st16(at + 2u * i, u[i]);
    return at;
}
/* guest UTF-16LE -> length (unit index of the NUL), -1 when unterminated */
static int wlen(uint32_t at, uint32_t max) {
    for (uint32_t i = 0; i < max; i++)
        if (ld16(at + 2u * i) == 0) return (int)i;
    return -1;
}
/* guest UTF-16LE equals ASCII */
static int weq(uint32_t at, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        if (ld16(at + 2u * i) != (uint8_t)s[i]) return 0;
    return 1;
}
/* p32 into guest memory */
static void p32_local(uint32_t at, uint32_t v) { d2r_store32(mem, at, v, 0); }

static uint32_t rd_gerr(void) { return d2r_GetLastError(); }
/* guest narrow buffer equals C string (NUL included on both sides) */
static int seq(uint32_t at, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        if (d2r_load8(mem, at + (uint32_t)i, 0) != (uint8_t)s[i]) return 0;
    return 1;
}

/* ---- host sandbox --------------------------------------------------------- */
static char g_root[512];

static void host_path(char *out, size_t cap, const char *rel) {
    snprintf(out, cap, "%s/%s", g_root, rel);
}
static int host_write(const char *rel, const uint8_t *data, size_t n) {
    char p[700];
    host_path(p, sizeof p, rel);
    FILE *f = fopen(p, "wb");
    if (!f) return -1;
    size_t put = fwrite(data, 1, n, f);
    return fclose(f) == 0 && put == n ? 0 : -1;
}
static long host_read(const char *rel, uint8_t *data, size_t cap) {
    char p[700];
    host_path(p, sizeof p, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    size_t got = fread(data, 1, cap, f);
    fclose(f);
    return (long)got;
}
static long host_size(const char *rel) {
    char p[700];
    host_path(p, sizeof p, rel);
    struct stat st;
    return stat(p, &st) == 0 ? (long)st.st_size : -1;
}
static int host_mkdir(const char *rel) {
    char p[700];
    host_path(p, sizeof p, rel);
    return mkdir(p, 0755) == 0 || errno == EEXIST ? 0 : -1;
}
static void host_rm(const char *rel) {
    char p[700];
    host_path(p, sizeof p, rel);
    if (remove(p) != 0 && errno != ENOENT)
        fprintf(stderr, "cleanup: remove %s: %s\n", p, strerror(errno));
}
static int mkdirs(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
        *p = '/';
    }
    return mkdir(tmp, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

static uint8_t seed[8192];

/* ---- mapping: anonymous ----------------------------------------------------- */

static void test_mapping_anonymous(void) {
    uint32_t before = d2r_kernel32_w_get_stats().mappings_created;
    uint32_t h = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                      D2R_W_PAGE_READWRITE, 0, 4096, 0);
    CHECK(h != 0 && h != D2R_W_INVALID_HANDLE_VALUE);
    CHECK(rd_gerr() == 0);
    CHECK(d2r_kernel32_w_get_stats().mappings_created == before + 1);

    /* write through the view as the guest would (guarded arena stores) */
    uint32_t base = CALL(I_MapViewOfFile, h,
                         D2R_W_FILE_MAP_READ | D2R_W_FILE_MAP_WRITE, 0, 0, 0);
    CHECK(base != 0);
    static const uint8_t pattern[16] = {0, 1, 2, 3, 4, 5, 6, 7,
                                        8, 9, 10, 11, 12, 13, 14, 15};
    d2r_mem_write_proto_seed(mem, base, pattern, sizeof pattern, 0);
    for (uint32_t i = 0; i < sizeof pattern; i++)
        CHECK(d2r_load8(mem, base + i, 0) == pattern[i]);

    /* a second view of the same mapping aliases the same region */
    uint32_t base2 = CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0, 0);
    CHECK(base2 == base);
    for (uint32_t i = 0; i < sizeof pattern; i++)
        CHECK(d2r_load8(mem, base2 + i, 0) == pattern[i]);

    /* anonymous flush is a trivial success; both aliased views must be
     * unmapped before the address becomes foreign */
    CHECK(CALL(I_FlushViewOfFile, base, 0) == 1);
    CHECK(CALL(I_UnmapViewOfFile, base) == 1);
    CHECK(d2r_kernel32_w_get_stats().views_mapped == 2);
    CHECK(CALL(I_UnmapViewOfFile, base2) == 1);
    uint32_t rc = CALL(I_UnmapViewOfFile, base);
    CHECK(rc == 0 && rd_gerr() == 487 /* ERROR_INVALID_ADDRESS */);
}

static void test_mapping_errors(void) {
    /* zero-size pagefile-backed mapping, >4 GiB size, bad protect */
    CHECK(CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
               D2R_W_PAGE_READWRITE, 0, 0, 0) == 0 &&
          rd_gerr() == 87);
    CHECK(CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
               D2R_W_PAGE_READWRITE, 1, 0, 0) == 0 &&
          rd_gerr() == 87);
    CHECK(CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0, 0x40, 0,
               4096, 0) == 0 &&
          rd_gerr() == 87);
    /* unknown mapping handle */
    CHECK(CALL(I_MapViewOfFile, 0x1234, D2R_W_FILE_MAP_READ, 0, 0, 0) == 0 &&
          rd_gerr() == 6);
    /* zero desired access and unknown bits */
    uint32_t h = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                      D2R_W_PAGE_READWRITE, 0, 0x30000, 0);
    CHECK(h != 0);
    CHECK(CALL(I_MapViewOfFile, h, 0, 0, 0, 0) == 0 && rd_gerr() == 87);
    CHECK(CALL(I_MapViewOfFile, h, 0x20, 0, 0, 0) == 0 && rd_gerr() == 87);
    /* FILE_MAP_COPY is not supported (reported, not silently emulated) */
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_COPY, 0, 0, 0) == 0 &&
          rd_gerr() == 50);
    /* offset granularity: 64 KiB, ERROR_MAPPED_ALIGNMENT */
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0x1234, 0) == 0 &&
          rd_gerr() == 1132);
    /* beyond the mapping */
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0x40000, 0) ==
              0 &&
          rd_gerr() == 87);
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0x10000,
               0x30000) == 0 &&
          rd_gerr() == 87);
    /* an in-range offset view works */
    uint32_t mid = CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0x10000,
                        0);
    CHECK(mid != 0);
    CHECK(CALL(I_UnmapViewOfFile, mid) == 1);
    /* flush of an address outside every view */
    CHECK(CALL(I_FlushViewOfFile, mid + 0x1234, 0) == 0 && rd_gerr() == 487);
    /* PAGE_READONLY mapping rejects FILE_MAP_WRITE with ACCESS_DENIED */
    uint32_t ro = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                       D2R_W_PAGE_READONLY, 0, 4096, 0);
    CHECK(ro != 0);
    CHECK(CALL(I_MapViewOfFile, ro, D2R_W_FILE_MAP_WRITE, 0, 0, 0) == 0 &&
          rd_gerr() == 5);
    uint32_t rov = CALL(I_MapViewOfFile, ro, D2R_W_FILE_MAP_READ, 0, 0, 0);
    CHECK(rov != 0);
}

static void test_named_mapping(void) {
    d2r_SetLastError(0); /* success leaves LastError untouched (Win32) */
    uint32_t h1 = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                       D2R_W_PAGE_READWRITE, 0, 4096, gsa(WSTR_A, "D2RW1"));
    CHECK(h1 != 0 && rd_gerr() == 0);
    /* same name: same object, ERROR_ALREADY_EXISTS as info, size ignored */
    uint32_t h2 = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                       D2R_W_PAGE_READWRITE, 0, 8192, gsa(WSTR_A, "D2RW1"));
    CHECK(h2 == h1 && rd_gerr() == 183);
    /* the wide twin opens the same named object */
    uint32_t h3 = CALL(I_CreateFileMappingW, D2R_W_INVALID_HANDLE_VALUE, 0,
                       D2R_W_PAGE_READWRITE, 0, 4096, gwa(WSTR_B, "D2RW1"));
    CHECK(h3 == h1 && rd_gerr() == 183);
    /* a different name is a different object */
    d2r_SetLastError(0);
    uint32_t h4 = CALL(I_CreateFileMappingW, D2R_W_INVALID_HANDLE_VALUE, 0,
                       D2R_W_PAGE_READWRITE, 0, 4096, gwa(WSTR_B, "D2RW2"));
    CHECK(h4 != 0 && h4 != h1 && rd_gerr() == 0);
}

/* ---- mapping: file-backed ---------------------------------------------------- */

static void test_mapping_file_backed(void) {
    CHECK(mkdirs(g_root) == 0);
    CHECK(host_write("map/seed.bin", seed, sizeof seed) == 0);
    uint32_t f = d2r_CreateFileA("C:\\map\\seed.bin", 0xC0000000u, 3, 3, 0);
    CHECK(f != D2R_INVALID_HANDLE);

    /* size 0 means "current file size" */
    uint32_t h = CALL(I_CreateFileMappingA, f, 0, D2R_W_PAGE_READWRITE, 0, 0,
                      0);
    CHECK(h != 0);
    uint32_t base = CALL(I_MapViewOfFile, h,
                         D2R_W_FILE_MAP_READ | D2R_W_FILE_MAP_WRITE, 0, 0, 0);
    CHECK(base != 0);
    for (uint32_t i = 0; i < sizeof seed; i++)
        CHECK(d2r_load8(mem, base + i, 0) == seed[i]);

    /* dirty the view, flush, and see the host file change */
    d2r_store8(mem, base + 5, 0xAA, 0);
    d2r_store8(mem, base + 6, 0xBB, 0);
    uint32_t flushed = d2r_kernel32_w_get_stats().flush_writebacks;
    CHECK(CALL(I_FlushViewOfFile, base, 100) == 1);
    CHECK(d2r_kernel32_w_get_stats().flush_writebacks == flushed + 1);
    uint8_t back[16];
    CHECK(host_read("map/seed.bin", back, sizeof back) == (long)sizeof back);
    CHECK(back[5] == 0xAA && back[6] == 0xBB);
    for (uint32_t i = 0; i < 16; i++)
        if (i != 5 && i != 6) CHECK(back[i] == seed[i]);

    /* unmap writes the whole view back */
    d2r_store8(mem, base + 7, 0xCC, 0);
    CHECK(CALL(I_UnmapViewOfFile, base) == 1);
    CHECK(host_read("map/seed.bin", back, sizeof back) == (long)sizeof back);
    CHECK(back[7] == 0xCC);
    d2r_CloseHandle(f);

    /* zero-length file, size 0: ERROR_FILE_INVALID */
    CHECK(host_write("map/empty.bin", seed, 0) == 0);
    uint32_t ef = d2r_CreateFileA("C:\\map\\empty.bin", 0xC0000000u, 3, 3, 0);
    CHECK(ef != D2R_INVALID_HANDLE);
    CHECK(CALL(I_CreateFileMappingA, ef, 0, D2R_W_PAGE_READWRITE, 0, 0, 0) ==
              0 &&
          rd_gerr() == 1006);
    d2r_CloseHandle(ef);

    /* an explicit size beyond EOF is legal; the tail reads as zeros and
     * writing it extends the file on write-back (real Win32 behavior) */
    CHECK(host_write("map/grow.bin", seed, sizeof seed) == 0);
    uint32_t gf = d2r_CreateFileA("C:\\map\\grow.bin", 0xC0000000u, 3, 3, 0);
    CHECK(gf != D2R_INVALID_HANDLE);
    uint32_t gh = CALL(I_CreateFileMappingA, gf, 0, D2R_W_PAGE_READWRITE, 0,
                       0x10000, 0);
    CHECK(gh != 0);
    uint32_t gbase = CALL(I_MapViewOfFile, gh,
                          D2R_W_FILE_MAP_READ | D2R_W_FILE_MAP_WRITE, 0, 0,
                          0);
    CHECK(gbase != 0);
    for (uint32_t i = 0; i < 32; i++) /* tail beyond EOF reads as zeros */
        CHECK(d2r_load8(mem, gbase + sizeof seed + i, 0) == 0);
    d2r_store8(mem, gbase + 0x8000, 0x5A, 0);
    CHECK(CALL(I_UnmapViewOfFile, gbase) == 1);
    CHECK(host_size("map/grow.bin") == 0x10000);
    CHECK(host_read("map/grow.bin", back, 8) == 8 && back[0] == seed[0]);
    d2r_CloseHandle(gf);
}

/* ---- W-twins ------------------------------------------------------------------ */

static void test_copyfile_w(void) {
    CHECK(host_write("copy/src.txt", seed, 1000) == 0);
    CHECK(CALL(I_CopyFileW, gwa(WSTR_A, "C:\\copy\\src.txt"),
               gwa(WSTR_B, "C:\\copy\\dst.txt"), 0) == 1);
    uint8_t back[1000];
    CHECK(host_read("copy/dst.txt", back, sizeof back) == 1000);
    CHECK(memcmp(back, seed, 1000) == 0);
    /* bFailIfExists over an existing destination */
    CHECK(CALL(I_CopyFileW, gwa(WSTR_A, "C:\\copy\\src.txt"),
               gwa(WSTR_B, "C:\\copy\\dst.txt"), 1) == 0 &&
          rd_gerr() == 80);
    /* overwrite is allowed with bFailIfExists = FALSE */
    CHECK(CALL(I_CopyFileW, gwa(WSTR_A, "C:\\copy\\src.txt"),
               gwa(WSTR_B, "C:\\copy\\dst.txt"), 0) == 1);
    /* missing source propagates the open failure */
    CHECK(CALL(I_CopyFileW, gwa(WSTR_A, "C:\\copy\\missing.txt"),
               gwa(WSTR_B, "C:\\copy\\dst.txt"), 0) == 0 &&
          rd_gerr() == 2);
    /* CP1252: é (U+00E9) survives as byte 0xE9 in the host name */
    uint16_t wsrc[] = {'C',  ':', '\\', 'c', 'o', 'p', 'y', '\\',
                       'c', 'a', 'f', 0x00E9, '.', 't', 'x', 't', 0};
    uint16_t wdst[] = {'C',  ':', '\\', 'c', 'o', 'p', 'y', '\\', 'c',
                       'a', 'f', 0x00E9, '2', '.', 't', 'x', 't', 0};
    CHECK(host_write("copy/caf\xE9.txt", seed, 10) == 0);
    CHECK(CALL(I_CopyFileW, gwu(WSTR_A, wsrc, 17), gwu(WSTR_B, wdst, 18),
               0) == 1);
    CHECK(host_size("copy/caf\xE9"
                    "2.txt") == 10);
}

static void test_createdirectory_w(void) {
    CHECK(CALL(I_CreateDirectoryW, gwa(WSTR_A, "C:\\newdir"), 0) == 1);
    char p[700];
    host_path(p, sizeof p, "newdir");
    struct stat st;
    CHECK(stat(p, &st) == 0 && S_ISDIR(st.st_mode));
    CHECK(CALL(I_CreateDirectoryW, gwa(WSTR_A, "C:\\newdir"), 0) == 0 &&
          rd_gerr() == 183);
    CHECK(CALL(I_CreateDirectoryW, gwa(WSTR_A, "C:\\nope\\dir"), 0) == 0 &&
          rd_gerr() == 3);
}

static void test_findfirstfile_w(void) {
    CHECK(host_write("find/a.txt", seed, 11) == 0);
    CHECK(host_write("find/b.txt", seed, 22) == 0);
    CHECK(host_write("find/caf\xE9.txt", seed, 33) == 0);
    CHECK(host_write("find/c.log", seed, 44) == 0);
    d2r_mem_write_proto_seed(mem, FDW, "\0", 1, 0); /* poisoned sentinel */
    /* Guard bytes beyond 592-byte WIN32_FIND_DATAW (regression for +1128 overflow). */
    for (uint32_t i = D2R_W_FIND_DATAW_SIZE; i < 0x300u; i++)
        d2r_store8(mem, FDW + i, 0xAAu, 0);
    uint32_t h = CALL(I_FindFirstFileW, gwa(WSTR_A, "C:\\find\\*.txt"), FDW);
    CHECK(h != D2R_W_INVALID_HANDLE_VALUE);
    for (uint32_t i = D2R_W_FIND_DATAW_SIZE; i < 0x300u; i++)
        CHECK(d2r_load8(mem, FDW + i, 0) == 0xAAu);
    /* WIN32_FIND_DATAW: attributes nonzero, one of the three names, and
     * the size matches the matched file (cFileName at byte offset +44) */
    CHECK(rd32(FDW) != 0);
    int n = wlen(FDW + 44u, 260);
    CHECK(n >= 5);
    char ascii[261];
    for (int i = 0; i < n; i++) {
        CHECK(ld16(FDW + 44u + 2u * (uint32_t)i) < 0x100);
        ascii[i] = (char)ld16(FDW + 44u + 2u * (uint32_t)i);
    }
    ascii[n] = 0;
    long expect = 0;
    if (strcmp(ascii, "a.txt") == 0) expect = 11;
    else if (strcmp(ascii, "b.txt") == 0) expect = 22;
    else if (strcmp(ascii, "caf\xE9.txt") == 0) {
        expect = 33;
        CHECK(ld16(FDW + 44u + 2u * 3u) == 0x00E9); /* wide é survived */
    }
    CHECK(expect != 0);
    CHECK(rd32(FDW + 28u) == 0 && rd32(FDW + 32u) == (uint32_t)expect);
    /* no match: INVALID_HANDLE_VALUE + the winshim reason */
    CHECK(CALL(I_FindFirstFileW, gwa(WSTR_B, "C:\\find\\*.zzz"), FDW) ==
              D2R_W_INVALID_HANDLE_VALUE &&
          rd_gerr() == 2);
    /* unwritable output buffer */
    CHECK(CALL(I_FindFirstFileW, gwa(WSTR_B, "C:\\find\\*.txt"),
               0xDEADBEEF) == D2R_W_INVALID_HANDLE_VALUE &&
          rd_gerr() == 998);
    d2r_FindClose(h);
}

static void test_getfileattributes_w(void) {
    uint32_t attr = CALL(I_GetFileAttributesW,
                         gwa(WSTR_A, "C:\\find\\a.txt"));
    CHECK(attr != D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(CALL(I_GetFileAttributesW, gwa(WSTR_A, "C:\\find\\ghost.txt")) ==
              D2R_INVALID_FILE_ATTRIBUTES &&
          rd_gerr() == 2);
}

static void test_gettemppath_w(void) {
    for (uint32_t i = 0; i < 16; i++) st16(WSTR_OUT + 2u * i, 0x5A5A);
    CHECK(CALL(I_GetTempPathW, 64, WSTR_OUT) == 8);
    CHECK(wlen(WSTR_OUT, 32) == 8 && weq(WSTR_OUT, "C:\\Temp\\"));
    /* too small (incl exact boundary 8 where NUL wouldn't fit): buffer untouched */
    for (uint32_t i = 0; i < 16; i++) st16(WSTR_OUT + 2u * i, 0x5A5A);
    CHECK(CALL(I_GetTempPathW, 8, WSTR_OUT) == 9);
    CHECK(ld16(WSTR_OUT) == 0x5A5A);
    CHECK(CALL(I_GetTempPathW, 4, WSTR_OUT) == 9);
    CHECK(ld16(WSTR_OUT) == 0x5A5A);
    CHECK(CALL(I_GetTempPathW, 0, 0) == 0);
}

static void test_module_w(void) {
    /* A/W agreement on ASCII inputs */
    CHECK(CALL(I_GetModuleHandleW, 0) == 0x00400000u);
    CHECK(CALL(I_GetModuleHandleW, gwa(WSTR_A, "Game.exe")) == 0x00400000u);
    CHECK(CALL(I_GetModuleHandleW, gwa(WSTR_A, "nope.dll")) == 0 &&
          rd_gerr() == 126);
    CHECK(CALL(I_LoadLibraryW, gwa(WSTR_A, "Game.exe")) == 0x00400000u);
    CHECK(CALL(I_LoadLibraryW, gwa(WSTR_A, "nope.dll")) == 0 &&
          rd_gerr() == 126);
    CHECK(CALL(I_LoadLibraryW, 0) == 0 && rd_gerr() == 87);
}

/* ---- dates --------------------------------------------------------------------- */

static void put_systime(uint32_t at, uint16_t y, uint16_t mo, uint16_t dow,
                        uint16_t d, uint16_t h, uint16_t mi, uint16_t s,
                        uint16_t ms) {
    st16(at, y); st16(at + 2, mo); st16(at + 4, dow); st16(at + 6, d);
    st16(at + 8, h); st16(at + 10, mi); st16(at + 12, s);
    st16(at + 14, ms);
}

static void test_dates(void) {
    /* 2006-01-05 03:04:05 (a Thursday) */
    put_systime(SYSTIME, 2006, 1, 4, 5, 3, 4, 5, 0);

    /* Win32 return counts the NUL: "1/5/2006" is 9 TCHARs */
    CHECK(CALL(I_GetDateFormatA, 0x0409, 0, SYSTIME, 0, OUT_BUF, 64) == 9);
    CHECK(seq(OUT_BUF, "1/5/2006"));
    CHECK(CALL(I_GetDateFormatA, 0x0409, D2R_W_DATE_LONGDATE, SYSTIME, 0,
               OUT_BUF, 64) == 26);
    CHECK(seq(OUT_BUF, "Thursday, January 5, 2006"));
    CHECK(CALL(I_GetDateFormatA, 0, D2R_W_DATE_YEARMONTH, SYSTIME, 0,
               OUT_BUF, 64) == 13);
    CHECK(seq(OUT_BUF, "January 2006"));
    CHECK(CALL(I_GetDateFormatA, 0, D2R_W_DATE_MONTHDAY, SYSTIME, 0,
               OUT_BUF, 64) == 10);
    CHECK(seq(OUT_BUF, "January 5"));
    /* wide twin: identical answer widened */
    CHECK(CALL(I_GetDateFormatW, 0x0409, 0, SYSTIME, 0, WSTR_OUT, 64) == 9);
    CHECK(weq(WSTR_OUT, "1/5/2006"));
    /* size query leaves the buffer untouched */
    st16(OUT_BUF, 0x5A5A);
    CHECK(CALL(I_GetDateFormatA, 0, 0, SYSTIME, 0, 0, 0) == 9);
    CHECK(d2r_load16(mem, OUT_BUF, 0) == 0x5A5A);
    /* insufficient buffer */
    CHECK(CALL(I_GetDateFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 4) == 0 &&
          rd_gerr() == 122);
    /* flag validation */
    CHECK(CALL(I_GetDateFormatA, 0, D2R_W_DATE_SHORTDATE |
                                   D2R_W_DATE_LONGDATE,
               SYSTIME, 0, OUT_BUF, 64) == 0 &&
          rd_gerr() == 1004);
    CHECK(CALL(I_GetDateFormatA, 0, 0x10, SYSTIME, 0, OUT_BUF, 64) == 0 &&
          rd_gerr() == 1004);
    /* format pictures unsupported (reported, not silently emulated) */
    CHECK(CALL(I_GetDateFormatA, 0, 0, SYSTIME, 0x1234, OUT_BUF, 64) == 0 &&
          rd_gerr() == 87);
    /* invalid SYSTEMTIME */
    put_systime(SYSTIME, 2006, 13, 0, 5, 3, 4, 5, 0);
    CHECK(CALL(I_GetDateFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 0 &&
          rd_gerr() == 87);
    put_systime(SYSTIME, 2006, 2, 0, 30, 3, 4, 5, 0);
    CHECK(CALL(I_GetDateFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 0);
    put_systime(SYSTIME, 2006, 1, 4, 5, 3, 4, 5, 0);

    /* time formats */
    CHECK(CALL(I_GetTimeFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 11);
    CHECK(seq(OUT_BUF, "3:04:05 AM"));
    CHECK(CALL(I_GetTimeFormatA, 0, D2R_W_TIME_FORCE24HOURFORMAT, SYSTIME,
               0, OUT_BUF, 64) == 9);
    CHECK(seq(OUT_BUF, "03:04:05"));
    CHECK(CALL(I_GetTimeFormatA, 0, D2R_W_TIME_NOMINUTESORSECONDS, SYSTIME,
               0, OUT_BUF, 64) == 5);
    CHECK(seq(OUT_BUF, "3 AM"));
    CHECK(CALL(I_GetTimeFormatA, 0,
               D2R_W_TIME_NOMINUTESORSECONDS |
                   D2R_W_TIME_FORCE24HOURFORMAT,
               SYSTIME, 0, OUT_BUF, 64) == 3);
    CHECK(seq(OUT_BUF, "03"));
    CHECK(CALL(I_GetTimeFormatA, 0, D2R_W_TIME_NOTIMEMARKER, SYSTIME, 0,
               OUT_BUF, 64) == 8);
    CHECK(seq(OUT_BUF, "3:04:05"));
    /* noon and midnight both render as hour 12 */
    put_systime(SYSTIME, 2006, 1, 4, 5, 0, 4, 5, 0);
    CHECK(CALL(I_GetTimeFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 12);
    CHECK(seq(OUT_BUF, "12:04:05 AM"));
    put_systime(SYSTIME, 2006, 1, 4, 5, 12, 4, 5, 0);
    CHECK(CALL(I_GetTimeFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 12);
    CHECK(seq(OUT_BUF, "12:04:05 PM"));
    /* afternoon hour 15 must render as 3 PM, not 15 PM */
    put_systime(SYSTIME, 2006, 1, 4, 5, 15, 4, 5, 0);
    CHECK(CALL(I_GetTimeFormatA, 0, 0, SYSTIME, 0, OUT_BUF, 64) == 11);
    CHECK(seq(OUT_BUF, "3:04:05 PM"));
    CHECK(CALL(I_GetTimeFormatA, 0, D2R_W_TIME_NOMINUTESORSECONDS, SYSTIME,
               0, OUT_BUF, 64) == 5);
    CHECK(seq(OUT_BUF, "3 PM"));
    /* wide twin + current time path (lpDate NULL) succeeds sanely */
    put_systime(SYSTIME, 2006, 1, 4, 5, 3, 4, 5, 0);
    CHECK(CALL(I_GetTimeFormatW, 0, 0, SYSTIME, 0, WSTR_OUT, 64) == 11);
    CHECK(weq(WSTR_OUT, "3:04:05 AM"));
    uint32_t now = CALL(I_GetDateFormatA, 0, 0, 0, 0, OUT_BUF, 64);
    CHECK(now >= 8 && now <= 40);
}

/* ---- toolhelp ------------------------------------------------------------------- */

static void test_toolhelp(void) {
    uint32_t before = d2r_kernel32_w_get_stats().snapshots_created;
    d2r_SetLastError(0); /* success leaves LastError untouched (Win32) */
    uint32_t h = CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPPROCESS,
                      0);
    CHECK(h != D2R_W_INVALID_HANDLE_VALUE && rd_gerr() == 0);
    CHECK(d2r_kernel32_w_get_stats().snapshots_created == before + 1);
    d2r_mem_write_proto_seed(mem, PE32REC, "\0", 1, 0); /* poisoned */
    p32_local(PE32REC, 296); /* a correct PROCESSENTRY32 dwSize */
    /* empty enumeration, struct untouched */
    CHECK(CALL(I_Process32First, h, PE32REC) == 0 && rd_gerr() == 18);
    CHECK(CALL(I_Process32Next, h, PE32REC) == 0 && rd_gerr() == 18);
    CHECK(d2r_load32(mem, PE32REC, 0) == 296);

    /* dwSize validation: too small, wrong variant */
    gsa(PE32REC, "\x27\x01"); /* dwSize = 0x127 = 295 */
    CHECK(CALL(I_Process32First, h, PE32REC) == 0 && rd_gerr() == 24);
    p32_local(PE32REC, 556);
    CHECK(CALL(I_Process32First, h, PE32REC) == 0 && rd_gerr() == 24);
    p32_local(PE32REC, 296);
    CHECK(CALL(I_Process32First, h, PE32REC) == 0 && rd_gerr() == 18);
    /* bad snapshot handle */
    CHECK(CALL(I_Process32First, 0xDEADBEEF, PE32REC) == 0 &&
          rd_gerr() == 6);
    /* close cooperation: once closed, the handle is foreign */
    CHECK(d2r_kernel32_w_close_handle(h) == 1);
    CHECK(d2r_kernel32_w_close_handle(h) == -1);
    CHECK(CALL(I_Process32First, h, PE32REC) == 0 && rd_gerr() == 6);

    /* W process walk with the 556-byte record */
    h = CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPPROCESS, 0);
    CHECK(h != D2R_W_INVALID_HANDLE_VALUE);
    p32_local(PE32REC, 556);
    CHECK(CALL(I_Process32FirstW, h, PE32REC) == 0 && rd_gerr() == 18);
    CHECK(CALL(I_Process32NextW, h, PE32REC) == 0 && rd_gerr() == 18);
    p32_local(PE32REC, 296); /* narrow size on the W walk: bad length */
    CHECK(CALL(I_Process32FirstW, h, PE32REC) == 0 && rd_gerr() == 24);
    d2r_kernel32_w_close_handle(h);

    /* thread walk (28-byte record) */
    h = CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPTHREAD, 0);
    CHECK(h != D2R_W_INVALID_HANDLE_VALUE);
    p32_local(THREC, 28);
    CHECK(CALL(I_Thread32First, h, THREC) == 0 && rd_gerr() == 18);
    CHECK(CALL(I_Thread32Next, h, THREC) == 0 && rd_gerr() == 18);
    p32_local(THREC, 296);
    CHECK(CALL(I_Thread32First, h, THREC) == 0 && rd_gerr() == 24);
    d2r_kernel32_w_close_handle(h);

    /* module walk, wide, scoped to a pid (empty either way) */
    h = CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPMODULE, 0x1234);
    CHECK(h != D2R_W_INVALID_HANDLE_VALUE);
    p32_local(MEREC, 1064);
    CHECK(CALL(I_Module32FirstW, h, MEREC) == 0 && rd_gerr() == 18);
    CHECK(CALL(I_Module32NextW, h, MEREC) == 0 && rd_gerr() == 18);
    p32_local(MEREC, 548);
    CHECK(CALL(I_Module32FirstW, h, MEREC) == 0 && rd_gerr() == 24);
    d2r_kernel32_w_close_handle(h);

    /* flag validation */
    CHECK(CALL(I_CreateToolhelp32Snapshot, 0, 0) ==
              D2R_W_INVALID_HANDLE_VALUE &&
          rd_gerr() == 87);
    CHECK(CALL(I_CreateToolhelp32Snapshot, 0x40, 0) ==
              D2R_W_INVALID_HANDLE_VALUE &&
          rd_gerr() == 87);
    CHECK(CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPPROCESS,
               4711) == D2R_W_INVALID_HANDLE_VALUE &&
          rd_gerr() == 87);
    /* Verify closing snapshots & mappings frees slots across >16 rounds. */
    for (int i = 0; i < 20; i++) {
        uint32_t sh = CALL(I_CreateToolhelp32Snapshot, D2R_W_TH32CS_SNAPPROCESS, 0);
        CHECK(sh != D2R_W_INVALID_HANDLE_VALUE);
        CHECK(d2r_kernel32_w_close_handle(sh) == 1);
        CHECK(d2r_kernel32_w_close_handle(sh) == -1);
    }
    for (int i = 0; i < 20; i++) {
        uint32_t mh = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                           D2R_W_PAGE_READWRITE, 0, 4096, 0);
        CHECK(mh != 0);
        CHECK(d2r_kernel32_w_close_handle(mh) == 1);
        CHECK(d2r_kernel32_w_close_handle(mh) == -1);
    }
}

/* ---- conversion helpers / registration / reset ---------------------------- */

static void test_helpers(void) {
    /* CP1252: é -> 0xE9, euro -> 0x80, Katakana -> '?' */
    uint16_t w[] = {'c', 'a', 'f', 0x00E9, ' ', 0x20AC, 0x3042, '!', 0};
    gwu(WSTR_A, w, 9);
    char out[32];
    CHECK(d2r_kernel32_w_guest_wide_to_acp(mem, WSTR_A, 16, out,
                                           sizeof out) == 8);
    static const char expect[8] = {'c', 'a', 'f', (char)0xE9, ' ',
                                   (char)0x80, '?', '!'};
    CHECK(memcmp(out, expect, 8) == 0);
    /* round trip */
    CHECK(d2r_kernel32_w_acp_to_guest_wide(mem, WSTR_OUT, "caf\xE9", 16) ==
          0);
    CHECK(wlen(WSTR_OUT, 16) == 4 && ld16(WSTR_OUT + 6) == 0x00E9);
    /* capacity and bounds */
    CHECK(d2r_kernel32_w_guest_wide_to_acp(mem, WSTR_A, 16, out, 4) == -1);
    CHECK(d2r_kernel32_w_guest_wide_to_acp(mem, 0xDEADBEEF, 16, out,
                                           sizeof out) == -1);
    CHECK(d2r_kernel32_w_acp_to_guest_wide(mem, WSTR_OUT, "too long", 4) ==
          -1);
    CHECK(d2r_kernel32_w_acp_to_guest_wide(mem, 0xDEADBEEF, "x", 16) == -1);
    /* unterminated wide string */
    gwu(WSTR_B, (const uint16_t[]){'a', 'b', 'c'}, 3);
    CHECK(d2r_kernel32_w_guest_wide_to_acp(mem, WSTR_B, 3, out,
                                           sizeof out) == -1);
}

static void test_registration(void) {
    uint32_t n = 0;
    const d2r_kernel32_w_entry *e = d2r_kernel32_w_entries(&n);
    CHECK(n == I_COUNT && n == 25);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(strcmp(e[i].dll, "KERNEL32.dll") == 0);
        CHECK(strcmp(e[i].name, k_imports[i]) == 0);
        CHECK(e[i].nargs == k_args[i]);
        CHECK(e[i].conv == D2R_CONV_STDCALL);
    }
    /* every KERNEL32 name this lane takes off the census's 62-missing
     * list is in the inventory (the tool-level flip is checked in the
     * W_ADAPTERS.md verify commands) */
    static const char *const k_census[] = {
        "CopyFileW", "CreateDirectoryW", "CreateFileMappingA",
        "CreateToolhelp32Snapshot", "FindFirstFileW", "GetDateFormatA",
        "GetFileAttributesW", "GetModuleHandleW", "GetTempPathW",
        "GetTimeFormatA", "LoadLibraryW", "MapViewOfFile", "Module32FirstW",
        "Module32NextW", "Process32First", "Process32FirstW",
        "Process32Next", "Process32NextW", "Thread32First", "Thread32Next",
        "UnmapViewOfFile",
    };
    for (uint32_t i = 0; i < sizeof k_census / sizeof k_census[0]; i++) {
        int found = 0;
        for (uint32_t j = 0; j < n; j++)
            if (strcmp(e[j].name, k_census[i]) == 0) found = 1;
        CHECK(found);
    }
    /* the declared gaps are the honest rest of the KERNEL32 missing list */
    uint32_t g = 0;
    const d2r_kernel32_w_gap *gp = d2r_kernel32_w_unavailable(&g);
    CHECK(g == 14);
    int has_resource = 0;
    for (uint32_t i = 0; i < g; i++) {
        CHECK(strcmp(gp[i].dll, "KERNEL32.dll") == 0);
        if (strcmp(gp[i].name, "FindResourceA") == 0) has_resource = 1;
    }
    CHECK(has_resource);
}

static void test_reset(void) {
    uint32_t h = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
                      D2R_W_PAGE_READWRITE, 0, 4096, 0);
    CHECK(h != 0);
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0, 0) != 0);
    d2r_kernel32_w_reset();
    /* every record is gone: the handle is foreign, stats are zero */
    CHECK(CALL(I_MapViewOfFile, h, D2R_W_FILE_MAP_READ, 0, 0, 0) == 0 &&
          rd_gerr() == 6);
    d2r_kernel32_w_stats s = d2r_kernel32_w_get_stats();
    CHECK(s.mappings_created == 0 && s.views_mapped == 0 &&
          s.flush_writebacks == 0 && s.snapshots_created == 0);
    /* a fresh mapping works after the reset */
    h = CALL(I_CreateFileMappingA, D2R_W_INVALID_HANDLE_VALUE, 0,
             D2R_W_PAGE_READWRITE, 0, 4096, 0);
    CHECK(h != 0);
}

/* ---- main ---------------------------------------------------------------- */

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--bindings") == 0) {
        uint32_t n = 0;
        const d2r_kernel32_w_entry *e = d2r_kernel32_w_entries(&n);
        for (uint32_t i = 0; i < n; i++)
            printf("%s %u\n", e[i].name, e[i].nargs);
        return 0;
    }
    const char *parent =
        argc > 1 ? argv[1] : "build/glm2-w-adapters/fixtures";
    snprintf(g_root, sizeof g_root, "%s/run-%ld", parent, (long)getpid());
    if (mkdirs(g_root) != 0) {
        fprintf(stderr, "cannot create sandbox %s: %s\n", g_root,
                strerror(errno));
        return 1;
    }
    for (size_t i = 0; i < sizeof seed; i++)
        seed[i] = (uint8_t)(i * 7u + 3u);
    CHECK(host_mkdir("map") == 0);
    CHECK(host_mkdir("copy") == 0);
    CHECK(host_mkdir("find") == 0);

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, mem_trap, NULL);
    d2r_pe_image *img = NULL;
    int lrc = d2r_pe_load(mem, pe, build_pe(), 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == I_COUNT);

    d2r_dispatch_init(mem, NULL, 0); /* no lifted code: thunks only */
    CHECK(d2r_register_kernel32_w() == 0);
    CHECK(d2r_dispatch_add_image(img) == 0);
    install_contracts();
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    CHECK(d2r_mem_map(mem, DATA, SPAN, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_kernel32_w_reset(); /* clean lane state, then point the sandbox at
                             * this run's per-run root */
    d2r_file_set_root(g_root);

    test_mapping_anonymous();
    test_mapping_errors();
    test_named_mapping();
    test_mapping_file_backed();
    test_copyfile_w();
    test_createdirectory_w();
    test_findfirstfile_w();
    test_getfileattributes_w();
    test_gettemppath_w();
    test_module_w();
    test_dates();
    test_toolhelp();
    test_helpers();
    test_registration();
    test_reset();

    d2r_dispatch_stats ds = d2r_dispatch_get_stats();
    CHECK(ds.unresolved == 0);
    CHECK(nmem_traps == 0 && ncpu_traps == 0);

    host_rm("map/seed.bin");
    host_rm("map/empty.bin");
    host_rm("map/grow.bin");
    host_rm("map");
    host_rm("copy/src.txt");
    host_rm("copy/dst.txt");
    host_rm("copy/caf\xE9.txt");
    host_rm("copy/caf\xE9"
            "2.txt");
    host_rm("copy");
    host_rm("find/a.txt");
    host_rm("find/b.txt");
    host_rm("find/caf\xE9.txt");
    host_rm("find/c.log");
    host_rm("find");
    host_rm("newdir");
    host_rm("");
    d2r_kernel32_w_reset();
    d2r_mem_destroy(mem);
    printf("kernel32_w_adapters_test: %d checks, %d failures, "
           "%llu shim calls\n",
           checks, failures, (unsigned long long)ds.shim_calls);
    return failures ? 1 : 0;
}
