/* tests/glm_wave1/files_adapter_test.c — combined-lane regression for the
 * KERNEL32 files adapters' CloseHandle, driven through the real dispatcher.
 *
 * Links BOTH the files lane (kernel32_files_adapters.c) and the sync lane
 * (kernel32_sync_adapters.c), the way the combined runtime links them, and
 * proves through a synthetic PE's IAT that:
 *
 *   1. registration is duplicate-free: the files lane binds 14 imports,
 *      CloseHandle exactly once, and GetModuleFileNameA not at all (the
 *      misc lane owns it; a call traps "no registered shim");
 *   2. CloseHandle closes sync-lane event handles first (unnamed and
 *      named/refcounted), leaves LastError untouched on success, and the
 *      destroyed handle then fails everywhere — double close is FALSE with
 *      ERROR_INVALID_HANDLE, never silent success;
 *   3. the winshim fallback still closes file, search and thread handles,
 *      and unknown handles fail with ERROR_INVALID_HANDLE.
 *
 * Independently authored; contains no game bytes. Sandbox files live under
 * the ignored build/glm-wave1/files_adapter/ (argv[1] overrides the parent).
 *
 * Build (repo root):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 *      -o build/glm-wave1/files_adapter/files_adapter_test \
 *      tests/glm_wave1/files_adapter_test.c \
 *      runtime/src/kernel32_files_adapters.c \
 *      runtime/src/kernel32_sync_adapters.c runtime/src/dispatch.c \
 *      runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -pthread -lm
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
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

static int ntraps;
static char last_trap[512];
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    ntraps++;
    snprintf(last_trap, sizeof last_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    ntraps++;
    snprintf(last_trap, sizeof last_trap, "%s @0x%08x", info->what,
             info->addr);
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one KERNEL32 import
 *      descriptor; OFT at +0x40, IAT at +0x100, names from +0x200) ------- */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define IAT   (BASE + RDATA + 0x100u)

enum {
    F_CreateFileA, F_WriteFile, F_ReadFile, F_GetFileType, F_FindFirstFileA,
    F_FindClose, F_CloseHandle, F_CreateEventA, F_OpenEventA, F_SetEvent,
    F_WaitForSingleObject, F_CreateThread, F_Sleep, F_GetModuleFileNameA,
    F_COUNT
};
static const char *const k_names[F_COUNT] = {
    "CreateFileA", "WriteFile", "ReadFile", "GetFileType", "FindFirstFileA",
    "FindClose", "CloseHandle", "CreateEventA", "OpenEventA", "SetEvent",
    "WaitForSingleObject", "CreateThread", "Sleep", "GetModuleFileNameA",
};

/* Contract facts from metadata/win32-import-contracts.json (stdcall
 * stack_bytes; GetModuleFileNameA stays in the catalogue even though only
 * the misc lane — not linked here — registers it). */
static d2r_import_contract g_contracts[F_COUNT];
static const int16_t k_stack_bytes[F_COUNT] = {
    28, 20, 20, 4, 8, 4, 4, 16, 12, 4, 8, 24, 4, 12};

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
    p32(r + 0, RDATA + 0x040);    /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x1F0);   /* Name               */
    p32(r + 16, RDATA + 0x100);   /* FirstThunk (IAT)   */
    memcpy(pe + r + 0x1F0, "KERNEL32.dll", 13);
    uint32_t hn = 0x200;
    for (uint32_t i = 0; i < F_COUNT; i++) {
        p32(r + 0x040 + 4 * i, RDATA + hn);
        p32(r + 0x100 + 4 * i, RDATA + hn);
        size_t n = strlen(k_names[i]) + 1;
        memcpy(pe + r + hn + 2, k_names[i], n);   /* hint 0 */
        hn += (uint32_t)((2 + n + 1) & ~(size_t)1);
    }
    return sizeof pe;
}

static void install_contracts(void) {
    for (uint32_t i = 0; i < F_COUNT; i++) {
        g_contracts[i].dll = "kernel32.dll";
        g_contracts[i].name = k_names[i];
        g_contracts[i].conv = D2R_CONTRACT_STDCALL;
        g_contracts[i].stack_bytes = k_stack_bytes[i];
    }
    d2r_dispatch_set_contracts(g_contracts, F_COUNT);
}

/* ---- guest call through the IAT ------------------------------------------ */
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

static uint32_t imp(d2r_cpu *c, int k, uint32_t n, ...) {
    uint32_t a[8];
    va_list ap;
    va_start(ap, n);
    for (uint32_t i = 0; i < n; i++) a[i] = va_arg(ap, uint32_t);
    va_end(ap);
    uint32_t esp0 = esp_of(c);
    for (uint32_t i = n; i-- > 0;) push(c, a[i]);
    uint32_t pc = 0x00402000u + 8u * (uint32_t)k;
    push(c, pc + 6u);                       /* return address */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT + 4u * (uint32_t)k, 4, pc), pc);
    CHECK(esp_of(c) == esp0);               /* stdcall popped its args   */
    CHECK((uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4) == pc + 6u);
    return (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
}

/* ---- guest data page ------------------------------------------------------ */
#define DATA     0x00500000u
#define FD       (DATA + 0x0000u)   /* WIN32_FIND_DATAA (320 bytes) */
#define G_NAME   (DATA + 0x0200u)   /* event name string            */
#define G_PATH   (DATA + 0x0300u)   /* file name string             */
#define G_BUF    (DATA + 0x0400u)   /* I/O buffer                   */
#define G_OUT32  (DATA + 0x0600u)   /* DWORD output                 */
#define G_TID    (DATA + 0x0604u)   /* CreateThread lpThreadId      */

static void put_str(d2r_memory *mem, uint32_t a, const char *s) {
    for (size_t i = 0; i <= strlen(s); i++)
        d2r_store8(mem, a + (uint32_t)i, (uint8_t)s[i], 0);
}

/* 0x401000: DWORD WINAPI worker(void *) { Sleep(30); return 0x5AC0DE05; } */
static void f_00401000(d2r_cpu *c) {
    (void)imp(c, F_Sleep, 1, 30);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0x5AC0DE05u);
    ret_n(c, 4);
}

static const d2r_target targets[] = {{0x00401000u, f_00401000}};

/* ---- host sandbox --------------------------------------------------------- */
static char g_root[512];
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
static long host_read(const char *rel, uint8_t *data, size_t cap) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", g_root, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    size_t got = fread(data, 1, cap, f);
    fclose(f);
    return (long)got;
}
static void host_rm(const char *rel) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", g_root, rel);
    if (remove(p) != 0 && errno != ENOENT)
        fprintf(stderr, "cleanup: remove %s: %s\n", p, strerror(errno));
}

/* LastError sentinel: CloseHandle success must not disturb it. */
#define SENTINEL 0x51515151u

static void test_registration_combined(void) {
    uint32_t n = 0;
    const d2r_k32f_binding *b = d2r_kernel32_files_bindings(&n);
    CHECK(n == 14);
    int close_seen = 0, gmfa_seen = 0;
    for (uint32_t i = 0; i < n; i++) {
        close_seen += strcmp(b[i].name, "CloseHandle") == 0;
        gmfa_seen += strcmp(b[i].name, "GetModuleFileNameA") == 0;
    }
    CHECK(close_seen == 1);            /* files registers CloseHandle once */
    CHECK(gmfa_seen == 0);             /* misc owns GetModuleFileNameA     */
    uint32_t ns = 0;
    const d2r_kernel32_sync_entry *st = d2r_kernel32_sync_table(&ns);
    /* Preserve all 23 original contracts; require the four verified
     * Interlocked additions and the two verified IOCP additions
     * (CreateIoCompletionPort 4 args, GetQueuedCompletionStatus 5 args,
     * per metadata/win32-import-contracts.json sdk:ioapiset.h evidence). */
    static const struct { const char *name; uint32_t nargs; } expected[] = {
        {"InitializeCriticalSection", 1},
        {"DeleteCriticalSection", 1},
        {"EnterCriticalSection", 1},
        {"LeaveCriticalSection", 1},
        {"CreateEventA", 4},
        {"OpenEventA", 3},
        {"SetEvent", 1},
        {"ResetEvent", 1},
        {"WaitForSingleObject", 2},
        {"WaitForMultipleObjects", 4},
        {"CreateThread", 6},
        {"ExitThread", 1},
        {"ResumeThread", 1},
        {"SuspendThread", 1},
        {"SetThreadPriority", 2},
        {"GetThreadPriority", 1},
        {"GetCurrentThread", 0},
        {"GetCurrentThreadId", 0},
        {"TlsAlloc", 0},
        {"TlsFree", 1},
        {"TlsGetValue", 1},
        {"TlsSetValue", 2},
        {"Sleep", 1},
        {"CreateIoCompletionPort", 4},
        {"GetQueuedCompletionStatus", 5},
        {"InterlockedIncrement", 1},
        {"InterlockedDecrement", 1},
        {"InterlockedExchange", 2},
        {"InterlockedCompareExchange", 3},
    };
    CHECK(sizeof expected / sizeof expected[0] == 29);
    CHECK(ns == sizeof expected / sizeof expected[0]);
    for (uint32_t e = 0; e < sizeof expected / sizeof expected[0]; e++) {
        unsigned seen = 0;
        for (uint32_t i = 0; i < ns; i++) {
            if (strcmp(st[i].name, expected[e].name) != 0) continue;
            seen++;
            CHECK(st[i].nargs == expected[e].nargs);
            CHECK(st[i].conv == D2R_CONV_STDCALL);
            CHECK(st[i].fn != NULL);
        }
        CHECK(seen == 1);
    }
    for (uint32_t i = 0; i < ns; i++)
        CHECK(strcmp(st[i].name, "CloseHandle") != 0); /* not in sync lane */
    CHECK(d2r_register_kernel32_sync() == (int)ns);
    CHECK(d2r_register_kernel32_files() == 0);
}

static void test_event_close(d2r_cpu *c, d2r_memory *mem) {
    /* unnamed event: create, use, close through the import */
    uint32_t ev = imp(c, F_CreateEventA, 4, 0, 1, 0, 0);
    CHECK(ev != 0);
    CHECK(d2r_kernel32_sync_owns_handle(ev));
    CHECK(d2r_kernel32_sync_get_stats().events_live >= 1);
    CHECK(imp(c, F_SetEvent, 1, ev) == 1);

    d2r_SetLastError(SENTINEL);
    CHECK(imp(c, F_CloseHandle, 1, ev) == 1);
    CHECK(d2r_GetLastError() == SENTINEL);      /* success keeps LastError */
    CHECK(!d2r_kernel32_sync_owns_handle(ev));
    CHECK(imp(c, F_SetEvent, 1, ev) == 0);      /* destroyed handle fails  */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    d2r_SetLastError(SENTINEL);
    CHECK(imp(c, F_CloseHandle, 1, ev) == 0);   /* double close fails      */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(imp(c, F_WaitForSingleObject, 2, ev, 0) == D2R_WAIT_FAILED);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    /* named event with two opens: refcounted close through the import */
    put_str(mem, G_NAME, "Local\\d2r-glm-files");
    uint32_t hn = imp(c, F_CreateEventA, 4, 0, 1, 0, G_NAME);
    CHECK(hn != 0);
    CHECK(imp(c, F_OpenEventA, 3, 0x1F0003u, 0, G_NAME) == hn);
    CHECK(imp(c, F_CloseHandle, 1, hn) == 1);
    CHECK(d2r_kernel32_sync_owns_handle(hn));   /* one open still live     */
    CHECK(imp(c, F_SetEvent, 1, hn) == 1);
    CHECK(imp(c, F_CloseHandle, 1, hn) == 1);   /* last open destroys      */
    CHECK(!d2r_kernel32_sync_owns_handle(hn));
    CHECK(imp(c, F_OpenEventA, 3, 0x1F0003u, 0, G_NAME) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
}

static void test_file_close(d2r_cpu *c, d2r_memory *mem) {
    static const uint8_t magic[4] = {'d', '2', 'r', '!'};
    put_str(mem, G_PATH, "out.bin");
    uint32_t h = imp(c, F_CreateFileA, 7, G_PATH,
                     D2R_GENERIC_READ | D2R_GENERIC_WRITE, 0, 0,
                     D2R_CREATE_ALWAYS, D2R_FILE_ATTRIBUTE_NORMAL, 0);
    CHECK(h != D2R_INVALID_HANDLE);
    CHECK(imp(c, F_GetFileType, 1, h) == D2R_FILE_TYPE_DISK);
    d2r_mem_write_proto_seed(mem, G_BUF, magic, sizeof magic, 0);
    CHECK(imp(c, F_WriteFile, 5, h, G_BUF, 4, G_OUT32, 0) == 1);
    CHECK((uint32_t)d2r_load32(mem, G_OUT32, 0) == 4);

    d2r_SetLastError(SENTINEL);
    CHECK(imp(c, F_CloseHandle, 1, h) == 1);    /* fallback closes files   */
    CHECK(d2r_GetLastError() == SENTINEL);
    CHECK(imp(c, F_GetFileType, 1, h) == D2R_FILE_TYPE_UNKNOWN);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(imp(c, F_CloseHandle, 1, h) == 0);    /* double close fails      */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    uint8_t back[16];
    CHECK(host_read("out.bin", back, sizeof back) == 4);
    CHECK(memcmp(back, magic, sizeof magic) == 0);

    /* a search handle also closes through CloseHandle's fallback; "*.bin"
     * skips the "." and ".." entries Win32 returns for a bare "*" */
    put_str(mem, G_PATH, "*.bin");
    uint32_t hf = imp(c, F_FindFirstFileA, 2, G_PATH, FD);
    CHECK(hf != D2R_INVALID_HANDLE);
    CHECK(strcmp((const char *)d2r_mem_host_ptr(mem, FD + 44u, 8), "out.bin") == 0);
    CHECK(imp(c, F_CloseHandle, 1, hf) == 1);
    CHECK(imp(c, F_FindClose, 1, hf) == 0);     /* already closed          */
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
}

static void test_thread_close(d2r_cpu *c) {
    uint32_t th = imp(c, F_CreateThread, 6, 0, 0, 0x00401000u, 0, 0, G_TID);
    CHECK(th != 0);
    CHECK((uint32_t)d2r_load32(c->mem, G_TID, 0) != 0);
    CHECK(imp(c, F_WaitForSingleObject, 2, th, 5000) == D2R_WAIT_OBJECT_0);
    d2r_SetLastError(SENTINEL);
    CHECK(imp(c, F_CloseHandle, 1, th) == 1);   /* fallback closes threads */
    CHECK(d2r_GetLastError() == SENTINEL);
    CHECK(imp(c, F_CloseHandle, 1, th) == 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
}

static void test_invalid_handles(d2r_cpu *c) {
    static const uint32_t bogus[] = {0u, 9u, 0xDEADBEEFu, 0xFFFFFFFFu};
    for (size_t i = 0; i < sizeof bogus / sizeof bogus[0]; i++) {
        CHECK(imp(c, F_CloseHandle, 1, bogus[i]) == 0);
        CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    }
}

static void test_module_file_name_not_here(d2r_cpu *c) {
    /* GetModuleFileNameA is misc's import; in this files+sync build it must
     * be unregistered, so the call traps instead of running any body. */
    ntraps = 0;
    uint32_t esp0 = esp_of(c);
    push(c, 260);
    push(c, G_BUF);
    push(c, 0);
    uint32_t pc = 0x00402000u + 8u * F_GetModuleFileNameA;
    push(c, pc + 6u);
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT + 4u * F_GetModuleFileNameA, 4, pc), pc);
    CHECK(ntraps == 1);
    CHECK(strstr(last_trap, "GetModuleFileNameA") != NULL);
    CHECK(strstr(last_trap, "no registered shim") != NULL);
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp0);
    ntraps = 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--bindings") == 0) {
        uint32_t n = 0;
        const d2r_k32f_binding *b = d2r_kernel32_files_bindings(&n);
        for (uint32_t i = 0; i < n; i++) printf("%s %u\n", b[i].name, b[i].nargs);
        return 0;
    }
    const char *parent = argc > 1 ? argv[1] : "build/glm-wave1/files_adapter";
    snprintf(g_root, sizeof g_root, "%s/run-%ld", parent, (long)getpid());
    if (mkdirs(g_root) != 0) {
        fprintf(stderr, "cannot create sandbox %s: %s\n", g_root, strerror(errno));
        return 1;
    }
    d2r_file_set_root(g_root);

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, mem_trap, NULL);
    d2r_pe_image *img = NULL;
    int lrc = d2r_pe_load(mem, pe, build_pe(), 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == F_COUNT);

    d2r_dispatch_init(mem, targets, 1);
    CHECK(d2r_dispatch_add_image(img) == 0);
    install_contracts();
    test_registration_combined();

    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);
    CHECK(d2r_mem_map(mem, DATA, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_kernel32_files_reset();

    test_event_close(&c, mem);
    test_file_close(&c, mem);
    test_thread_close(&c);
    test_invalid_handles(&c);
    test_module_file_name_not_here(&c);
    CHECK(d2r_kernel32_sync_get_stats().events_live == 0);
    CHECK(ntraps == 0);                    /* only the expected trap above */

    host_rm("out.bin");
    d2r_kernel32_sync_reset();
    d2r_registry_reset();
    d2r_teb_install(NULL);
    d2r_mem_destroy(mem);
    printf("files_adapter_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
