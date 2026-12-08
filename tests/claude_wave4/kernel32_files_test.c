/* tests/claude_wave4/kernel32_files_test.c — KERNEL32 file adapters driven
 * through a synthetic PE's IAT.
 *
 * The "guest" is an in-memory PE32 (independently authored, no game bytes)
 * importing 15 KERNEL32.dll names: the 14 d2r_register_kernel32_files()
 * binds, plus GetModuleFileNameA, which the MISC lane owns — this files-only
 * build deliberately leaves it unregistered and the test proves a call
 * traps "no registered shim" instead of running a stale body. Every call
 * pushes stdcall arguments + a return address on the guest stack and
 * dispatches the IAT slot value (a synthetic thunk) exactly like lifted
 * `call [IAT]`, then checks ESP/EIP to prove the callee popped the
 * contract's stack_bytes. Files live in a per-run sandbox under the ignored
 * build/claude-wave4/kernel32_files/ (argv[1] overrides the parent).
 *
 * Standalone link note: kernel32_files_adapters.c has a strong reference to
 * d2r_kernel32_sync_close_handle(); the sync lane is not linked here, so
 * this test supplies a not-owned stub returning -1 (never a sync handle) —
 * only the winshim fallback path of CloseHandle runs in this build. The
 * real event/thread close path through the import is covered by
 * tests/glm_wave1/files_adapter_test.c, which links both lanes.
 *
 *   ./kernel32_files_test [parent-dir]   run the tests
 *   ./kernel32_files_test --bindings     print "name nargs" per binding
 *
 * Build (repo root):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 *      -o build/claude-wave4/kernel32_files/kernel32_files_test \
 *      tests/claude_wave4/kernel32_files_test.c \
 *      runtime/src/kernel32_files_adapters.c runtime/src/dispatch.c \
 *      runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -pthread -lm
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

/* ---- standalone stand-in for the sync lane ------------------------------ */

/* kernel32_files_adapters.c calls d2r_kernel32_sync_close_handle() before
 * the winshim close fallback; the sync lane is not linked into this build,
 * so this not-owned stub answers "-1" (not a sync handle) for everything.
 * The real cooperation is proven by tests/glm_wave1/files_adapter_test.c. */
int d2r_kernel32_sync_close_handle(uint32_t handle) {
    (void)handle;
    return -1;
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one KERNEL32 import
 *      descriptor; OFT at +0x40, IAT at +0x80, names from +0xD0) --------- */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT    (BASE + RDATA + 0x80u)

static const char *const k_imports[] = {
    "CreateFileA",    "ReadFile",          "WriteFile",
    "SetFilePointer", "GetFileSize",       "GetFileType",
    "FlushFileBuffers", "CloseHandle",     "FindFirstFileA",
    "FindNextFileA",  "FindClose",         "GetFileAttributesA",
    "GetCurrentDirectoryA", "SetCurrentDirectoryA",
    "GetModuleFileNameA",   /* misc owns it; last, so bindings [0,14) align */
};
enum {
    I_CreateFileA, I_ReadFile, I_WriteFile, I_SetFilePointer, I_GetFileSize,
    I_GetFileType, I_FlushFileBuffers, I_CloseHandle, I_FindFirstFileA,
    I_FindNextFileA, I_FindClose, I_GetFileAttributesA,
    I_GetCurrentDirectoryA, I_SetCurrentDirectoryA,
    I_GetModuleFileNameA,   /* deliberately unregistered in this build */
    I_COUNT
};

static uint8_t pe[0xA00];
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
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 40);             /* import dir */
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0x400, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;
    p32(r + 0, RDATA + 0x40);    /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0xC0);   /* Name               */
    p32(r + 16, RDATA + 0x80);   /* FirstThunk (IAT)   */
    memcpy(pe + r + 0xC0, "KERNEL32.dll", 13);
    uint32_t hn = 0xD0;
    for (uint32_t i = 0; i < I_COUNT; i++) {
        p32(r + 0x40 + 4 * i, RDATA + hn);
        p32(r + 0x80 + 4 * i, RDATA + hn);
        size_t n = strlen(k_imports[i]) + 1;
        memcpy(pe + r + hn + 2, k_imports[i], n);   /* hint 0 */
        hn += (uint32_t)((2 + n + 1) & ~(size_t)1);
    }
    return sizeof pe;
}

/* Contracts as in metadata/win32-import-contracts.json (stdcall bytes).
 * Order matches k_imports: GetModuleFileNameA (12) is last. */
static d2r_import_contract g_contracts[I_COUNT];
static const int16_t k_stack_bytes[I_COUNT] = {
    28, 20, 20, 16, 8, 4, 4, 4, 8, 8, 4, 4, 8, 4, 12};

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
    uint32_t esp0 = (uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4);
    uint32_t esp = esp0;
    for (uint32_t i = n; i-- > 0;) {
        esp -= 4u;
        d2r_store32(mem, esp, args[i], 0);
    }
    esp -= 4u;
    d2r_store32(mem, esp, RET_ADDR, 0);                     /* call [IAT] */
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

/* ---- guest scratch: [DATA, DATA+64K) RW, RO page, then unmapped -------- */
#define DATA     0x10000000u
#define RO_PAGE  (DATA + 0x10000u)
#define UNMAPPED (DATA + 0x11000u)
#define S_PATH   (DATA + 0x0000u)  /* guest strings          */
#define S_PATH2  (DATA + 0x0200u)
#define OUT32    (DATA + 0x0400u)  /* DWORD outputs          */
#define OUT32B   (DATA + 0x0404u)
#define FD       (DATA + 0x0800u)  /* WIN32_FIND_DATAA       */
#define BUF      (DATA + 0x1000u)  /* 8 KiB I/O buffer       */
#define SPAN     (RO_PAGE - 10u)   /* string spanning pages  */

static uint32_t gstr(uint32_t at, const char *s) {
    d2r_mem_write_proto_seed(mem, at, s, (uint32_t)strlen(s) + 1u, 0);
    return at;
}
static uint32_t rd32(uint32_t at) { return d2r_load32(mem, at, 0); }
static const uint8_t *host(uint32_t at, uint32_t n) {
    return d2r_mem_host_ptr(mem, at, n);
}

/* ---- host sandbox --------------------------------------------------------- */
static char g_root[512];

static void host_path(char *out, size_t cap, const char *rel) {
    snprintf(out, cap, "%s/%s", g_root, rel);
}
static int host_mkdir(const char *rel) {
    char p[700];
    host_path(p, sizeof p, rel);
    return mkdir(p, 0755) == 0 || errno == EEXIST ? 0 : -1;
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

/* ---- tests ------------------------------------------------------------------ */

static void test_paths(void) {
    char out[D2R_K32F_MAX_PATH];
    d2r_kernel32_files_reset();
    CHECK(d2r_kernel32_files_full_path("a\\.\\b\\..\\c", out, sizeof out) == 0 &&
          strcmp(out, "C:\\a\\c") == 0);
    CHECK(d2r_kernel32_files_full_path("/x//y/", out, sizeof out) == 0 &&
          strcmp(out, "C:\\x\\y") == 0);
    CHECK(d2r_kernel32_files_full_path("D:\\y\\", out, sizeof out) == 0 &&
          strcmp(out, "D:\\y") == 0);
    CHECK(d2r_kernel32_files_full_path("C:\\..\\..\\z", out, sizeof out) == 0 &&
          strcmp(out, "C:\\z") == 0);                 /* ".." stops at root */
    CHECK(d2r_kernel32_files_full_path("C:\\", out, sizeof out) == 0 &&
          strcmp(out, "C:\\") == 0);
    CHECK(d2r_kernel32_files_full_path("\\\\srv\\share", out, sizeof out) ==
          D2R_ERROR_INVALID_PARAMETER);
    CHECK(d2r_kernel32_files_full_path("", out, sizeof out) ==
          D2R_ERROR_PATH_NOT_FOUND);
    CHECK(d2r_kernel32_files_set_current_directory("C:\\Game\\Save") == 0);
    CHECK(d2r_kernel32_files_full_path("..\\x.ini", out, sizeof out) == 0 &&
          strcmp(out, "C:\\Game\\x.ini") == 0);
    CHECK(d2r_kernel32_files_full_path("C:rel", out, sizeof out) == 0 &&
          strcmp(out, "C:\\Game\\Save\\rel") == 0);
    CHECK(d2r_kernel32_files_full_path("\\top", out, sizeof out) == 0 &&
          strcmp(out, "C:\\top") == 0);
    CHECK(d2r_kernel32_files_set_current_directory("relative") == -1);
    d2r_kernel32_files_reset();
}

static void test_registration(void) {
    uint32_t n = 0;
    const d2r_k32f_binding *b = d2r_kernel32_files_bindings(&n);
    CHECK(n == I_COUNT - 1u);      /* GetModuleFileNameA moved to misc */
    int close_seen = 0, gmfa_seen = 0;
    for (uint32_t i = 0; i < n && i < I_COUNT; i++) {
        CHECK(strcmp(b[i].name, k_imports[i]) == 0);
        CHECK(b[i].nargs * 4u == (uint32_t)k_stack_bytes[i]);
        close_seen += strcmp(b[i].name, "CloseHandle") == 0;
        gmfa_seen += strcmp(b[i].name, "GetModuleFileNameA") == 0;
    }
    CHECK(close_seen == 1);                       /* registered exactly once */
    CHECK(gmfa_seen == 0);                     /* misc owns it, not files */
    CHECK(d2r_register_kernel32_files() == 0);
    char buf[200];
    for (uint32_t i = 0; i < I_COUNT; i++) {
        if (i == I_GetModuleFileNameA) continue;      /* not this lane's    */
        d2r_dispatch_describe(rd32(IAT + 4u * i), buf, sizeof buf);
        CHECK(strstr(buf, "[shim]") != NULL);
    }
}

static void test_current_directory(void) {
    /* default "C:\": fits -> length without NUL */
    CHECK(CALL(I_GetCurrentDirectoryA, 260, S_PATH2) == 3);
    CHECK(strcmp((const char *)host(S_PATH2, 4), "C:\\") == 0);
    /* too small -> required size incl. NUL, buffer untouched */
    gstr(S_PATH2, "zzzz");
    CHECK(CALL(I_GetCurrentDirectoryA, 3, S_PATH2) == 4);
    CHECK(memcmp(host(S_PATH2, 4), "zzzz", 4) == 0);
    CHECK(CALL(I_GetCurrentDirectoryA, 0, 0) == 4);

    CHECK(CALL(I_SetCurrentDirectoryA, gstr(S_PATH, "DATA")) == 1);
    CHECK(CALL(I_GetCurrentDirectoryA, 260, S_PATH2) == 7);
    CHECK(strcmp((const char *)host(S_PATH2, 8), "C:\\DATA") == 0);
    /* missing directory, a file, and ".." clamped at the drive root */
    d2r_SetLastError(0);
    CHECK(CALL(I_SetCurrentDirectoryA, gstr(S_PATH, "nope")) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(CALL(I_SetCurrentDirectoryA, gstr(S_PATH, "global\\seed.txt")) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_DIRECTORY);
    CHECK(CALL(I_SetCurrentDirectoryA, gstr(S_PATH, "..\\..\\..")) == 1);
    CHECK(CALL(I_GetCurrentDirectoryA, 260, S_PATH2) == 3);
    CHECK(CALL(I_SetCurrentDirectoryA, gstr(S_PATH, "c:\\data")) == 1);
}

static uint8_t seed[300];

static void test_read_seek(void) {
    /* relative to the guest current directory C:\data */
    uint32_t h = CALL(I_CreateFileA, gstr(S_PATH, "Global\\SEED.txt"),
                      D2R_GENERIC_READ, 1 /* FILE_SHARE_READ */, 0,
                      D2R_OPEN_EXISTING, D2R_FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(CALL(I_GetFileType, h) == D2R_FILE_TYPE_DISK);
    d2r_store32(mem, OUT32, 0xAAAAAAAAu, 0);
    CHECK(CALL(I_GetFileSize, h, OUT32) == sizeof seed);
    CHECK(rd32(OUT32) == 0);
    CHECK(CALL(I_GetFileSize, h, 0) == sizeof seed);

    /* plain read */
    d2r_store32(mem, OUT32, 0xAAAAAAAAu, 0);
    CHECK(CALL(I_ReadFile, h, BUF, 100, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 100);
    CHECK(memcmp(host(BUF, 100), seed, 100) == 0);

    /* signed 32-bit distance, no high pointer */
    CHECK(CALL(I_SetFilePointer, h, (uint32_t)-50, 0, D2R_FILE_CURRENT) == 50);
    CHECK(CALL(I_ReadFile, h, BUF, 10, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 10 && memcmp(host(BUF, 10), seed + 50, 10) == 0);

    /* 64-bit distance high:low = -10, from the end; high receives 0 */
    d2r_store32(mem, OUT32B, 0xFFFFFFFFu, 0);
    CHECK(CALL(I_SetFilePointer, h, 0xFFFFFFF6u, OUT32B, D2R_FILE_END) == 290);
    CHECK(rd32(OUT32B) == 0);
    /* low half is unsigned when a high pointer is given: 0:0x80000000 */
    d2r_store32(mem, OUT32B, 0, 0);
    CHECK(CALL(I_SetFilePointer, h, 0x80000000u, OUT32B, D2R_FILE_BEGIN) ==
          0x80000000u);
    CHECK(rd32(OUT32B) == 0);
    /* negative target */
    d2r_SetLastError(0);
    CHECK(CALL(I_SetFilePointer, h, (uint32_t)-1, 0, D2R_FILE_BEGIN) ==
          D2R_INVALID_SET_FILE_POINTER);
    CHECK(d2r_GetLastError() == D2R_ERROR_NEGATIVE_SEEK);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, 7) == D2R_INVALID_SET_FILE_POINTER);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* short read at EOF, then EOF success with 0 bytes */
    CHECK(CALL(I_SetFilePointer, h, 290, 0, D2R_FILE_BEGIN) == 290);
    CHECK(CALL(I_ReadFile, h, BUF, 100, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 10 && memcmp(host(BUF, 10), seed + 290, 10) == 0);
    d2r_store32(mem, OUT32, 0xAAAAAAAAu, 0);
    CHECK(CALL(I_ReadFile, h, BUF, 100, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 0);

    /* unreadable destination: no I/O, pointer unchanged */
    CHECK(CALL(I_SetFilePointer, h, 5, 0, D2R_FILE_BEGIN) == 5);
    CHECK(CALL(I_ReadFile, h, UNMAPPED, 16, OUT32, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(rd32(OUT32) == 0);
    CHECK(CALL(I_ReadFile, h, BUF + 0x1FF8u, 0x10000u, OUT32, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);      /* runs off RW */
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 5);
    /* unwritable count pointer */
    CHECK(CALL(I_ReadFile, h, BUF, 4, UNMAPPED, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    /* read-only destination page: the write preflight rejects the whole
     * range before any I/O (see docs/reversing/adapters/FILES_PREFLIGHT.md),
     * so no guarded-store trap fires and neither the zeroed count output
     * nor the cursor moves. */
    nmem_traps = 0;
    d2r_SetLastError(0);
    CHECK(CALL(I_ReadFile, h, RO_PAGE, 4, OUT32, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(nmem_traps == 0);
    CHECK(rd32(OUT32) == 0);
    nmem_traps = 0;

    /* OVERLAPPED is reported, not emulated */
    d2r_k32f_stats s0 = d2r_kernel32_files_stats();
    CHECK(CALL(I_ReadFile, h, BUF, 4, OUT32, DATA + 0x600u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_SUPPORTED);
    CHECK(d2r_kernel32_files_stats().overlapped_rejected ==
          s0.overlapped_rejected + 1);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 5);

    /* invalid handles */
    d2r_store32(mem, OUT32, 0xAAAAAAAAu, 0);
    CHECK(CALL(I_ReadFile, 0x1234u, BUF, 4, OUT32, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(rd32(OUT32) == 0);
    CHECK(CALL(I_GetFileSize, 0x1234u, OUT32) == 0xFFFFFFFFu);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(CALL(I_SetFilePointer, 0x1234u, 0, 0, 0) == D2R_INVALID_SET_FILE_POINTER);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(CALL(I_GetFileType, 0x1234u) == D2R_FILE_TYPE_UNKNOWN);

    CHECK(CALL(I_CloseHandle, h) == 1);
    CHECK(CALL(I_CloseHandle, h) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(CALL(I_GetFileType, h) == D2R_FILE_TYPE_UNKNOWN);
    CHECK(CALL(I_CloseHandle, 0) == 0);

    /* missing file */
    CHECK(CALL(I_CreateFileA, gstr(S_PATH, "global\\absent.bin"),
               D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING, 0, 0) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
}

/* Authored boundary regression: no large file is needed to exercise seek
 * arithmetic. All rejected moves leave the cursor and guest high word intact. */
static void test_seek_boundaries(void) {
    uint32_t h = CALL(I_CreateFileA, gstr(S_PATH, "C:\\data\\global\\seed.txt"),
                      D2R_GENERIC_READ, 1, 0, D2R_OPEN_EXISTING, 0, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    static const struct {
        uint32_t lo, hi, method, error;
    } bad[] = {
        {UINT32_MAX, INT32_MAX, D2R_FILE_CURRENT, D2R_ERROR_INVALID_PARAMETER},
        {UINT32_MAX, INT32_MAX, D2R_FILE_END, D2R_ERROR_INVALID_PARAMETER},
        /* Exactly INT64_MAX after addition: representable but unsupported. */
        {UINT32_MAX - 1u, INT32_MAX, D2R_FILE_CURRENT, D2R_ERROR_INVALID_PARAMETER},
        {0, 0x80000000u, D2R_FILE_CURRENT, D2R_ERROR_NEGATIVE_SEEK},
        {0, 0x80000000u, D2R_FILE_END, D2R_ERROR_NEGATIVE_SEEK},
        {0xFFFFFFFEu, UINT32_MAX, D2R_FILE_CURRENT, D2R_ERROR_NEGATIVE_SEEK},
        {0, 1, D2R_FILE_BEGIN, D2R_ERROR_INVALID_PARAMETER},
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(CALL(I_SetFilePointer, h, 1, 0, D2R_FILE_BEGIN) == 1);
        d2r_store32(mem, OUT32B, bad[i].hi, 0);
        d2r_SetLastError(0x1234u);
        CHECK(CALL(I_SetFilePointer, h, bad[i].lo, OUT32B, bad[i].method) ==
              D2R_INVALID_SET_FILE_POINTER);
        CHECK(d2r_GetLastError() == bad[i].error);
        CHECK(rd32(OUT32B) == bad[i].hi);
        CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 1);
        CHECK(d2r_GetLastError() == bad[i].error);
    }
    /* Full-width -1 must succeed from position 1. */
    d2r_store32(mem, OUT32B, UINT32_MAX, 0);
    CHECK(CALL(I_SetFilePointer, h, UINT32_MAX, OUT32B, D2R_FILE_CURRENT) == 0);
    CHECK(rd32(OUT32B) == 0);
    /* With no high pointer the same low word is signed and fails at zero. */
    CHECK(CALL(I_SetFilePointer, h, UINT32_MAX, 0, D2R_FILE_CURRENT) ==
          D2R_INVALID_SET_FILE_POINTER);
    CHECK(d2r_GetLastError() == D2R_ERROR_NEGATIVE_SEEK);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 0);
    /* With high=0 the low half is unsigned, including the return sentinel. */
    d2r_store32(mem, OUT32B, 0, 0);
    d2r_SetLastError(0x1234u);
    CHECK(CALL(I_SetFilePointer, h, UINT32_MAX, OUT32B, D2R_FILE_BEGIN) ==
          UINT32_MAX);
    CHECK(d2r_GetLastError() == D2R_ERROR_SUCCESS);
    CHECK(rd32(OUT32B) == 0);
    d2r_SetLastError(0x1234u);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == UINT32_MAX);
    CHECK(d2r_GetLastError() == D2R_ERROR_SUCCESS);
    CHECK(CALL(I_SetFilePointer, h, 1, 0, D2R_FILE_CURRENT) == UINT32_MAX);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    /* -4294967295: high:low must be combined before signed arithmetic. */
    d2r_store32(mem, OUT32B, UINT32_MAX, 0);
    CHECK(CALL(I_SetFilePointer, h, 1, OUT32B, D2R_FILE_CURRENT) == 0);
    CHECK(rd32(OUT32B) == 0);
    CHECK(CALL(I_GetFileSize, h, 0) == sizeof seed); /* seeking never grows it */
    CHECK(CALL(I_ReadFile, h, BUF, 1, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 1 && host(BUF, 1)[0] == seed[0]);
    CHECK(CALL(I_CloseHandle, h) == 1);
}

static void test_size_sentinel(void) {
    char path[700];
    host_path(path, sizeof path, "sentinel.bin");
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    /* Synthetic sparse file, no multi-gigabyte allocation or game data. */
    int rc = ftruncate(fileno(f), (off_t)UINT32_MAX);
    CHECK(rc == 0);
    CHECK(fclose(f) == 0);
    if (rc != 0) { host_rm("sentinel.bin"); return; }
    uint32_t h = CALL(I_CreateFileA, gstr(S_PATH, "C:\\sentinel.bin"),
                      D2R_GENERIC_READ, 1, 0, D2R_OPEN_EXISTING, 0, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(CALL(I_SetFilePointer, h, 7, 0, D2R_FILE_BEGIN) == 7);
    for (int high = 0; high < 2; high++) {
        d2r_store32(mem, OUT32B, 0x12345678u, 0);
        d2r_SetLastError(0x1234u);
        CHECK(CALL(I_GetFileSize, h, high ? OUT32B : 0) == UINT32_MAX);
        CHECK(d2r_GetLastError() == D2R_ERROR_SUCCESS);
        CHECK(rd32(OUT32B) == (high ? 0 : 0x12345678u));
        CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 7);
    }
    CHECK(CALL(I_CloseHandle, h) == 1);
    d2r_store32(mem, OUT32B, 0x12345678u, 0);
    CHECK(CALL(I_GetFileSize, h, OUT32B) == UINT32_MAX);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(rd32(OUT32B) == 0x12345678u);
    host_rm("sentinel.bin");
}

static void test_write_temp(void) {
    /* parent directory missing -> PATH_NOT_FOUND */
    CHECK(CALL(I_CreateFileA, gstr(S_PATH, "C:\\Tmp\\out.bin"),
               D2R_GENERIC_READ | D2R_GENERIC_WRITE, 0, 0, D2R_CREATE_ALWAYS,
               D2R_FILE_ATTRIBUTE_NORMAL, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);
    CHECK(host_mkdir("tmp") == 0);
    uint32_t h = CALL(I_CreateFileA, gstr(S_PATH, "C:\\Tmp\\out.bin"),
                      D2R_GENERIC_READ | D2R_GENERIC_WRITE, 0, 0,
                      D2R_CREATE_ALWAYS, D2R_FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    uint8_t pat[64];
    for (int i = 0; i < 64; i++) pat[i] = (uint8_t)(0xC0 ^ i);
    d2r_mem_write_proto_seed(mem, BUF, pat, sizeof pat, 0);
    d2r_store32(mem, OUT32, 0xAAAAAAAAu, 0);
    CHECK(CALL(I_WriteFile, h, BUF, 64, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 64);
    CHECK(CALL(I_WriteFile, h, 0, 0, OUT32, 0) == 1);       /* zero bytes */
    CHECK(rd32(OUT32) == 0);
    CHECK(CALL(I_WriteFile, h, UNMAPPED, 8, OUT32, 0) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(CALL(I_WriteFile, h, BUF, 8, OUT32, DATA + 0x600u) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_SUPPORTED);
    CHECK(CALL(I_FlushFileBuffers, h) == 1);
    CHECK(CALL(I_GetFileSize, h, 0) == 64);
    CHECK(CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_BEGIN) == 0);
    memset((void *)host(BUF, 64), 0, 64);
    CHECK(CALL(I_ReadFile, h, BUF, 64, OUT32, 0) == 1);
    CHECK(rd32(OUT32) == 64 && memcmp(host(BUF, 64), pat, 64) == 0);
    CHECK(CALL(I_CloseHandle, h) == 1);
    CHECK(CALL(I_FlushFileBuffers, h) == 0);
    /* host sees exactly the bytes written */
    uint8_t back[128];
    CHECK(host_read("tmp/out.bin", back, sizeof back) == 64);
    CHECK(memcmp(back, pat, 64) == 0);
    /* CREATE_NEW on an existing file */
    CHECK(CALL(I_CreateFileA, gstr(S_PATH, "\\tmp\\OUT.BIN"),
               D2R_GENERIC_WRITE, 0, 0, D2R_CREATE_NEW, 0, 0) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_EXISTS);
    CHECK(CALL(I_GetFileAttributesA, gstr(S_PATH, "c:\\TMP\\out.bin")) ==
          D2R_FILE_ATTRIBUTE_NORMAL);
}

static void test_find(void) {
    static const uint8_t one = 1;
    CHECK(host_write("data/global/a1.dat", &one, 1) == 0);
    CHECK(host_write("data/global/a2.dat", &one, 1) == 0);
    CHECK(host_write("data/global/b.txt", &one, 1) == 0);
    int seen_a1 = 0, seen_a2 = 0, other = 0;
    uint32_t h = CALL(I_FindFirstFileA, gstr(S_PATH, "global\\*.DAT"), FD);
    CHECK(h != D2R_INVALID_HANDLE);
    if (h != D2R_INVALID_HANDLE) {
        int guard = 0;
        do {
            const char *nm = (const char *)host(FD + 44u, 260);
            if (strcmp(nm, "a1.dat") == 0) seen_a1++;
            else if (strcmp(nm, "a2.dat") == 0) seen_a2++;
            else other++;
            CHECK(rd32(FD + 32u) == 1);                 /* nFileSizeLow */
        } while (CALL(I_FindNextFileA, h, FD) && ++guard < 16);
        CHECK(d2r_GetLastError() == D2R_ERROR_NO_MORE_FILES);
        CHECK(CALL(I_FindClose, h) == 1);
        CHECK(CALL(I_FindClose, h) == 0);
    }
    CHECK(seen_a1 == 1 && seen_a2 == 1 && other == 0);

    /* a search handle also closes through the universal CloseHandle */
    h = CALL(I_FindFirstFileA, gstr(S_PATH, "C:\\data\\global\\b.txt"), FD);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(strcmp((const char *)host(FD + 44u, 8), "b.txt") == 0);
    CHECK(CALL(I_FindNextFileA, h, FD) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_NO_MORE_FILES);
    CHECK(CALL(I_CloseHandle, h) == 1);

    CHECK(CALL(I_FindFirstFileA, gstr(S_PATH, "nothere\\*"), FD) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);
    CHECK(CALL(I_FindFirstFileA, gstr(S_PATH, "global\\*.zip"), FD) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(CALL(I_FindFirstFileA, gstr(S_PATH, "global\\*"), UNMAPPED) ==
          D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(CALL(I_FindNextFileA, 0x777u, FD) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    CHECK(CALL(I_GetFileAttributesA, gstr(S_PATH, "C:\\Data")) ==
          D2R_FILE_ATTRIBUTE_DIRECTORY);
    CHECK(CALL(I_GetFileAttributesA, gstr(S_PATH, "C:\\")) ==
          D2R_FILE_ATTRIBUTE_DIRECTORY);
    CHECK(CALL(I_GetFileAttributesA, gstr(S_PATH, "global\\missing")) ==
          D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
}

static void test_strings_and_module(void) {
    /* no NUL within MAX_PATH */
    char longs[400];
    memset(longs, 'a', sizeof longs - 1);
    longs[sizeof longs - 1] = '\0';
    CHECK(CALL(I_GetFileAttributesA, gstr(BUF, longs)) ==
          D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILENAME_EXCED_RANGE);
    /* 259 chars fit the copy bound but not joined to "C:\data\" */
    longs[259] = '\0';
    CHECK(CALL(I_GetFileAttributesA, gstr(BUF, longs)) ==
          D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILENAME_EXCED_RANGE);
    /* 240 chars + "C:\data\" fits: resolved and simply not found */
    longs[240] = '\0';
    CHECK(CALL(I_GetFileAttributesA, gstr(BUF, longs)) ==
          D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
    /* NULL and unmapped string pointers */
    CHECK(CALL(I_CreateFileA, 0, D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING,
               0, 0) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
    CHECK(CALL(I_GetFileAttributesA, UNMAPPED) == D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    /* string crossing a page boundary: RW -> RO page is fine (read only) */
    CHECK(CALL(I_GetFileAttributesA, SPAN) == D2R_FILE_ATTRIBUTE_DIRECTORY);
    /* string running from the RO page into unmapped space */
    CHECK(CALL(I_GetFileAttributesA, UNMAPPED - 4u) ==
          D2R_INVALID_FILE_ATTRIBUTES);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    CHECK(ncpu_traps == 0 && nmem_traps == 0);
}

static void test_module_file_name_moved_to_misc(void) {
    /* GetModuleFileNameA is the misc lane's import (full truncation
     * contract, see MISC.md and tests/claude_wave4/misc_adapter_test.c).
     * This files-only build must leave it unregistered: a call through
     * the IAT traps "no registered shim" instead of running a stale thin
     * body that would silently shadow misc's registration order. */
    ncpu_traps = 0;
    uint32_t esp0 = (uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4);
    /* push GetModuleFileNameA(0, S_PATH2, 260) + return address, exactly
     * like the lifted `push 260; push buf; push 0; call [IAT]` shape */
    d2r_store32(mem, esp0 - 4u, 260, 0);
    d2r_store32(mem, esp0 - 8u, S_PATH2, 0);
    d2r_store32(mem, esp0 - 12u, 0, 0);
    d2r_store32(mem, esp0 - 16u, RET_ADDR, 0);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0 - 16u);
    d2r_dispatch(&cpu, rd32(IAT + 4u * I_GetModuleFileNameA), RET_ADDR - 6u);
    CHECK(ncpu_traps == 1 &&
          strstr(last_trap, "GetModuleFileNameA") &&
          strstr(last_trap, "no registered shim"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0);
    ncpu_traps = 0;
}

static void test_contract_mismatch(void) {
    /* a catalogue disagreeing with the registration must trap, not run */
    d2r_import_contract bad[I_COUNT];
    memcpy(bad, g_contracts, sizeof bad);
    bad[I_CloseHandle].stack_bytes = 8;
    d2r_dispatch_set_contracts(bad, I_COUNT);
    ncpu_traps = 0;
    uint32_t esp0 = (uint32_t)d2r_reg_get(&cpu, D2R_REG_ESP, 4);
    d2r_store32(mem, esp0 - 4u, 0x55u, 0);
    d2r_store32(mem, esp0 - 8u, RET_ADDR, 0);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0 - 8u);
    d2r_dispatch(&cpu, rd32(IAT + 4u * I_CloseHandle), RET_ADDR - 6u);
    CHECK(ncpu_traps == 1 &&
          strstr(last_trap, "KERNEL32.dll!CloseHandle") &&
          strstr(last_trap, "stdcall/8 bytes but the shim is registered "
                            "stdcall/1 dwords"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp0);
    install_contracts();
    ncpu_traps = 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--bindings") == 0) {
        uint32_t n = 0;
        const d2r_k32f_binding *b = d2r_kernel32_files_bindings(&n);
        for (uint32_t i = 0; i < n; i++) printf("%s %u\n", b[i].name, b[i].nargs);
        return 0;
    }
    const char *parent = argc > 1 ? argv[1] : "build/claude-wave4/kernel32_files";
    snprintf(g_root, sizeof g_root, "%s/run-%ld", parent, (long)getpid());
    if (mkdirs(g_root) != 0) {
        fprintf(stderr, "cannot create sandbox %s: %s\n", g_root, strerror(errno));
        return 1;
    }
    for (size_t i = 0; i < sizeof seed; i++) seed[i] = (uint8_t)(i * 7u + 3u);
    CHECK(host_mkdir("data") == 0 && host_mkdir("data/global") == 0);
    CHECK(host_write("data/global/seed.txt", seed, sizeof seed) == 0);
    d2r_file_set_root(g_root);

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

    d2r_dispatch_init(mem, NULL, 0);    /* no lifted code: thunks only */
    CHECK(d2r_dispatch_add_image(img) == 0);
    install_contracts();
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    CHECK(d2r_mem_map(mem, DATA, 0x10000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(mem, RO_PAGE, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    /* SPAN: a path crossing from the RW block into the RO page; the RO
     * page ends in "AAAA" running into unmapped space without a NUL */
    {
        static const char span[] = "C:\\data\\global\\..";
        d2r_mem_write_proto_seed(mem, SPAN, span, sizeof span, 0);
        d2r_mem_write_proto_seed(mem, UNMAPPED - 4u, "AAAA", 4, 0);
    }
    CHECK(d2r_mem_protect(mem, RO_PAGE, 0x1000u, D2R_PROT_READ) == 0);

    d2r_kernel32_files_reset();
    test_paths();
    test_registration();
    test_current_directory();
    test_read_seek();
    test_seek_boundaries();
    test_size_sentinel();
    test_write_temp();
    test_find();
    test_strings_and_module();
    test_module_file_name_moved_to_misc();
    test_contract_mismatch();
    CHECK(d2r_kernel32_files_stats().overlapped_rejected == 2);
    d2r_dispatch_stats ds = d2r_dispatch_get_stats();
    /* two deliberate traps: GetModuleFileNameA (no registered shim; misc
     * owns it) and the CloseHandle contract mismatch below */
    CHECK(ds.unresolved == 2);

    host_rm("tmp/out.bin");
    host_rm("tmp");
    host_rm("data/global/a1.dat");
    host_rm("data/global/a2.dat");
    host_rm("data/global/b.txt");
    host_rm("data/global/seed.txt");
    host_rm("data/global");
    host_rm("data");
    host_rm("");
    d2r_registry_reset();
    d2r_mem_destroy(mem);
    printf("kernel32_files_test: %d checks, %d failures, %llu shim calls\n",
           checks, failures, (unsigned long long)ds.shim_calls);
    return failures ? 1 : 0;
}
