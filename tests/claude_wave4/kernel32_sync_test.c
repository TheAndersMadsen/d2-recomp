/* kernel32_sync_test.c — end-to-end test of the KERNEL32 synchronization
 * adapters through the real import path:
 *
 *   synthetic PE (KERNEL32 imports only) -> d2r_pe_load (IAT thunks)
 *   -> d2r_dispatch resolver -> registered adapter -> winshim body
 *
 * with the production dispatcher (d2r_thread_entry_hook in dispatch.c),
 * the real winshim thread/TEB/stack implementation, and a contract
 * catalogue table mirroring metadata/win32-import-contracts.json, so
 * every call also proves the stdcall pop bytes. "Lifted" guest functions
 * are hand-written in the shape pcodelift emits (ESP arithmetic, return
 * address push, CALLIND through the IAT slot, ret popping into EIP).
 *
 * Independently authored; contains no game bytes.
 *
 *   build/claude-wave4/kernel32_sync/kernel32_sync_test          run
 *   build/claude-wave4/kernel32_sync/kernel32_sync_test --dump   print the
 *       registration table ("name nargs conv") for the catalogue check.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/kernel32_sync_adapters.h"

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static _Atomic int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            atomic_fetch_add(&failures, 1);                                  \
        }                                                                    \
    } while (0)

static _Atomic int ntraps;
static char last_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    atomic_fetch_add(&ntraps, 1);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}

/* ---- synthetic PE: .text @0x1000, .rdata @0x2000 (one KERNEL32 import
 *      descriptor) ------------------------------------------------------- */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define IAT   (BASE + RDATA + 0x100u)

enum {
    K_InitializeCriticalSection, K_DeleteCriticalSection,
    K_EnterCriticalSection, K_LeaveCriticalSection, K_CreateEventA,
    K_OpenEventA, K_SetEvent, K_ResetEvent, K_WaitForSingleObject,
    K_WaitForMultipleObjects, K_CreateThread, K_ExitThread, K_ResumeThread,
    K_SuspendThread, K_SetThreadPriority, K_GetThreadPriority,
    K_GetCurrentThread, K_GetCurrentThreadId, K_TlsAlloc, K_TlsFree,
    K_TlsGetValue, K_TlsSetValue, K_Sleep, K_InterlockedIncrement, K_InterlockedDecrement,
    K_InterlockedExchange, K_InterlockedCompareExchange, K_COUNT
};
static const char *const k_names[K_COUNT] = {
    "InitializeCriticalSection", "DeleteCriticalSection",
    "EnterCriticalSection", "LeaveCriticalSection", "CreateEventA",
    "OpenEventA", "SetEvent", "ResetEvent", "WaitForSingleObject",
    "WaitForMultipleObjects", "CreateThread", "ExitThread", "ResumeThread",
    "SuspendThread", "SetThreadPriority", "GetThreadPriority",
    "GetCurrentThread", "GetCurrentThreadId", "TlsAlloc", "TlsFree",
    "TlsGetValue", "TlsSetValue", "Sleep", "InterlockedIncrement", "InterlockedDecrement",
    "InterlockedExchange", "InterlockedCompareExchange"};

/* Contract facts transcribed from metadata/win32-import-contracts.json
 * (verified legacy x86 export contracts, including Interlocked* and the two
 * IOCP exports evidenced by sdk:ioapiset.h: CreateIoCompletionPort 4 args /
 * 16 stack bytes, GetQueuedCompletionStatus 5 args / 20 stack bytes). Rows
 * are listed in the registration-table order the runtime must keep. */
static const d2r_import_contract k_contracts[] = {
    {"kernel32.dll", "InitializeCriticalSection", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "DeleteCriticalSection", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "EnterCriticalSection", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "LeaveCriticalSection", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "CreateEventA", 0, D2R_CONTRACT_STDCALL, 16},
    {"kernel32.dll", "OpenEventA", 0, D2R_CONTRACT_STDCALL, 12},
    {"kernel32.dll", "SetEvent", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "ResetEvent", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "WaitForSingleObject", 0, D2R_CONTRACT_STDCALL, 8},
    {"kernel32.dll", "WaitForMultipleObjects", 0, D2R_CONTRACT_STDCALL, 16},
    {"kernel32.dll", "CreateThread", 0, D2R_CONTRACT_STDCALL, 24},
    {"kernel32.dll", "ExitThread", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "ResumeThread", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "SuspendThread", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "SetThreadPriority", 0, D2R_CONTRACT_STDCALL, 8},
    {"kernel32.dll", "GetThreadPriority", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "GetCurrentThread", 0, D2R_CONTRACT_STDCALL, 0},
    {"kernel32.dll", "GetCurrentThreadId", 0, D2R_CONTRACT_STDCALL, 0},
    {"kernel32.dll", "TlsAlloc", 0, D2R_CONTRACT_STDCALL, 0},
    {"kernel32.dll", "TlsFree", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "TlsGetValue", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "TlsSetValue", 0, D2R_CONTRACT_STDCALL, 8},
    {"kernel32.dll", "Sleep", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "CreateIoCompletionPort", 0, D2R_CONTRACT_STDCALL, 16},
    {"kernel32.dll", "GetQueuedCompletionStatus", 0, D2R_CONTRACT_STDCALL, 20},
    {"kernel32.dll", "InterlockedIncrement", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "InterlockedDecrement", 0, D2R_CONTRACT_STDCALL, 4},
    {"kernel32.dll", "InterlockedExchange", 0, D2R_CONTRACT_STDCALL, 8},
    {"kernel32.dll", "InterlockedCompareExchange", 0, D2R_CONTRACT_STDCALL, 12},
};

static uint8_t pe[0x1000];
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
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);          /* import dir */
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, 0x600, 0xA00, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    p32(r + 0, RDATA + 0x040);                /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x1F0);               /* Name               */
    p32(r + 16, RDATA + 0x100);               /* FirstThunk (IAT)   */
    memcpy(pe + r + 0x1F0, "KERNEL32.dll", 13);
    uint32_t hn = 0x200;
    for (uint32_t i = 0; i < K_COUNT; i++) {
        p32(r + 0x040 + 4 * i, RDATA + hn);
        p32(r + 0x100 + 4 * i, RDATA + hn);
        size_t len = strlen(k_names[i]) + 1;
        memcpy(pe + r + hn + 2, k_names[i], len);
        hn += (uint32_t)(2 + len + 1) & ~1u;
    }
    return sizeof pe;
}

/* ---- pcodelift-shaped helpers ------------------------------------------- */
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
static uint32_t ret_eax(d2r_cpu *c, uint32_t v, uint32_t pop) {
    d2r_reg_put(c, D2R_REG_EAX, 4, v);
    ret_n(c, pop);
    return v;
}

/* push args right-to-left; call [IAT+4*k]; the callee must pop exactly
 * its stdcall bytes, so ESP afterwards equals ESP before the pushes. */
static _Atomic int esp_mismatch;
static uint32_t imp(d2r_cpu *c, int k, uint32_t n, ...) {
    uint32_t a[8];
    va_list ap;
    va_start(ap, n);
    for (uint32_t i = 0; i < n; i++) a[i] = va_arg(ap, uint32_t);
    va_end(ap);
    uint32_t esp0 = esp_of(c);
    for (uint32_t i = n; i-- > 0;) push(c, a[i]);
    uint32_t pc = 0x00401F00u + 8u * (uint32_t)k;
    push(c, pc + 6u);
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, IAT + 4u * (uint32_t)k, 4, pc), pc);
    if (esp_of(c) != esp0 || d2r_reg_get(c, D2R_REG_EIP, 4) != pc + 6u)
        atomic_fetch_add(&esp_mismatch, 1);
    return (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
}

/* Preserve fail-closed coverage independently of the now-verified ABI. */
static void expect_increment_trap(d2r_cpu *c, const char *reason) {
    int before = atomic_load(&ntraps);
    uint32_t esp0 = esp_of(c);
    push(c, 0x00500040u);
    push(c, 0x00401F06u);
    d2r_dispatch(c, d2r_load32(c->mem, IAT + 4u * K_InterlockedIncrement, 0),
                 0x00401F00u);
    CHECK(atomic_load(&ntraps) > before &&
          strstr(last_trap, "InterlockedIncrement") && strstr(last_trap, reason));
    atomic_store(&ntraps, before);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp0);
}

/* ---- guest data page ---------------------------------------------------- */
#define DATA        0x00500000u
#define G_CS        (DATA + 0x000u)  /* 24-byte CRITICAL_SECTION         */
#define G_CS2       (DATA + 0x020u)
#define G_COUNTER   (DATA + 0x040u)
#define G_TLS_IDX   (DATA + 0x044u)
#define G_EV_GO     (DATA + 0x048u)  /* handle of a manual-reset event   */
#define G_EV_UNSIG  (DATA + 0x04Cu)  /* never-signaled event            */
#define G_TID_OUT   (DATA + 0x060u)  /* [k] lpThreadId out              */
#define G_TID       (DATA + 0x080u)  /* [k] GetCurrentThreadId seen     */
#define G_ESP       (DATA + 0x0A0u)  /* [k] ESP at ThreadProc entry     */
#define G_FS        (DATA + 0x0C0u)  /* [k] FS_OFFSET (TEB)             */
#define G_TLSOK     (DATA + 0x0E0u)  /* [k] TLS value round-trip ok     */
#define G_MIRROR    (DATA + 0x100u)  /* [k] CS mirror fields ok         */
#define G_TIMED     (DATA + 0x120u)  /* worker timeout result           */
#define G_TIMED_MS  (DATA + 0x124u)
#define G_HANDLES   (DATA + 0x140u)  /* handle array for WFMO           */
#define G_NAME_OK   (DATA + 0x200u)
#define G_NAME_MISS (DATA + 0x220u)
#define G_NAME_BAD  (DATA + 0xFF0u)  /* string running off the page     */
#define ITERS       2000u
#define NWORK       3u

static int64_t mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static uint32_t ld(d2r_cpu *c, uint32_t a) { return (uint32_t)d2r_load(c->mem, a, 4, 0); }
static void st(d2r_cpu *c, uint32_t a, uint32_t v) { d2r_store(c->mem, a, 4, v, 0); }
static uint32_t arg0(d2r_cpu *c) { return ld(c, esp_of(c) + 4u); }

/* 0x401000: DWORD WINAPI cs_worker(k) — TLS, contended CS, identity. */
static void f_00401000(d2r_cpu *c) {
    uint32_t k = arg0(c);
    st(c, G_ESP + 4 * k, esp_of(c));
    st(c, G_FS + 4 * k, (uint32_t)d2r_reg_get(c, D2R_REG_FS_OFFSET, 4));
    uint32_t idx = ld(c, G_TLS_IDX);
    uint32_t ok = imp(c, K_TlsGetValue, 1, idx) == 0;   /* fresh thread: 0 */
    ok &= imp(c, K_TlsSetValue, 2, idx, 0x1000u + k);
    uint32_t tid = imp(c, K_GetCurrentThreadId, 0);
    st(c, G_TID + 4 * k, tid);
    uint32_t mirror = 1;
    for (uint32_t i = 0; i < ITERS; i++) {
        imp(c, K_EnterCriticalSection, 1, G_CS);
        if (i == 7) {          /* recursion + guest-visible owner fields */
            imp(c, K_EnterCriticalSection, 1, G_CS);
            mirror &= ld(c, G_CS + 8) == 2 && ld(c, G_CS + 12) == tid &&
                      ld(c, G_CS + 4) == 1;
            imp(c, K_LeaveCriticalSection, 1, G_CS);
        }
        uint32_t v = ld(c, G_COUNTER);
        if ((i & 63) == 0) imp(c, K_Sleep, 1, 0);       /* widen the race */
        st(c, G_COUNTER, v + 1);
        imp(c, K_LeaveCriticalSection, 1, G_CS);
    }
    st(c, G_MIRROR + 4 * k, mirror);
    ok &= imp(c, K_TlsGetValue, 1, idx) == 0x1000u + k;
    st(c, G_TLSOK + 4 * k, ok);
    ret_eax(c, 0xC0DE0000u + k, 4);
}

/* 0x401100: ThreadProc that waits for G_EV_GO, then ExitThread(0xE0|k). */
static void f_00401100(d2r_cpu *c) {
    uint32_t k = arg0(c);
    if (imp(c, K_WaitForSingleObject, 2, ld(c, G_EV_GO), D2R_WAIT_INFINITE) ==
        D2R_WAIT_OBJECT_0)
        imp(c, K_ExitThread, 1, 0xE0000000u | k);
    ret_eax(c, 0xBAD, 4); /* not reached when ExitThread works */
}

/* 0x401200: ThreadProc timing a 50 ms wait on a never-signaled event. */
static void f_00401200(d2r_cpu *c) {
    int64_t t0 = mono_ms();
    st(c, G_TIMED, imp(c, K_WaitForSingleObject, 2, ld(c, G_EV_UNSIG), 50));
    st(c, G_TIMED_MS, (uint32_t)(mono_ms() - t0));
    ret_eax(c, 0x7, 4);
}

/* 0x401300: ThreadProc(ms) { Sleep(ms); return ms; } */
static void f_00401300(d2r_cpu *c) {
    uint32_t ms = arg0(c);
    imp(c, K_Sleep, 1, ms);
    ret_eax(c, ms, 4);
}

static const d2r_target targets[] = {
    {0x00401000u, f_00401000}, {0x00401100u, f_00401100},
    {0x00401200u, f_00401200}, {0x00401300u, f_00401300},
};

static uint32_t last_error_main(d2r_memory *mem) {
    return d2r_load32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_LAST_ERROR, 0);
}

static void put_str(d2r_memory *mem, uint32_t a, const char *s) {
    for (size_t i = 0; i <= strlen(s); i++)
        d2r_store8(mem, a + (uint32_t)i, (uint8_t)s[i], 0);
}

/* ---- native Interlocked stress (bodies only; not registered) ---------- */
static d2r_memory *g_mem_for_il;
static void *il_worker(void *arg) {
    (void)arg;
    d2r_cpu *c = calloc(1, sizeof *c);
    c->mem = g_mem_for_il;
    uint32_t a[1] = {G_COUNTER};
    for (int i = 0; i < 20000; i++) d2r_k32sync_InterlockedIncrement(c, a);
    for (int i = 0; i < 5000; i++) d2r_k32sync_InterlockedDecrement(c, a);
    free(c);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        uint32_t n;
        const d2r_kernel32_sync_entry *t = d2r_kernel32_sync_table(&n);
        for (uint32_t i = 0; i < n; i++)
            printf("%s %u %s\n", t[i].name, t[i].nargs,
                   t[i].conv == D2R_CONV_STDCALL ? "stdcall" : "cdecl");
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "--dump-contracts") == 0) {
        for (uint32_t i = 0; i < sizeof k_contracts / sizeof k_contracts[0]; i++)
            printf("%s %u %s\n", k_contracts[i].name,
                   k_contracts[i].stack_bytes / 4,
                   k_contracts[i].conv == D2R_CONTRACT_STDCALL ? "stdcall" : "unknown");
        return 0;
    }
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_pe_image *img = NULL;
    int lrc = d2r_pe_load(mem, pe, build_pe(), 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == K_COUNT);
    CHECK(d2r_mem_map(mem, DATA, 0x1000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_dispatch_set_contracts(k_contracts,
                               sizeof k_contracts / sizeof k_contracts[0]);

    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);
    expect_increment_trap(&c, "no registered shim");

    /* 1. registration: 29 verified stdcall imports — the 23 originals, all
     *    four Interlocked exports, and the two IOCP rows — in table order */
    const uint32_t n_expected =
        (uint32_t)(sizeof k_contracts / sizeof k_contracts[0]);
    CHECK(n_expected == 29);                    /* authored expectation */
    uint32_t nt;
    const d2r_kernel32_sync_entry *tab = d2r_kernel32_sync_table(&nt);
    CHECK(nt == n_expected);                    /* count must match exactly */
    CHECK(d2r_register_kernel32_sync() == (int)n_expected);
    /* Compare only as many rows as the expected table holds: a count
     * mismatch fails the checks above but can never read past k_contracts. */
    const uint32_t n_cmp = nt < n_expected ? nt : n_expected;
    for (uint32_t i = 0; i < n_cmp; i++) {
        CHECK(strcmp(tab[i].name, k_contracts[i].name) == 0);
        CHECK(tab[i].conv == D2R_CONV_STDCALL);
        CHECK(tab[i].nargs * 4 == (uint32_t)k_contracts[i].stack_bytes);
        CHECK(strcmp(tab[i].name, "CloseHandle") != 0); /* kernel32_files */
    }

    uint32_t main_tid = imp(&c, K_GetCurrentThreadId, 0);
    CHECK(imp(&c, K_GetCurrentThread, 0) == D2R_CURRENT_THREAD);

    /* 2. TLS on the main thread lands in the arena TEB slot */
    uint32_t idx = imp(&c, K_TlsAlloc, 0);
    CHECK(idx < D2R_TEB_TLS_SLOT_COUNT);
    d2r_store32(mem, G_TLS_IDX, idx, 0);
    CHECK(imp(&c, K_TlsSetValue, 2, idx, 0xABCD1234u) == 1);
    imp(&c, K_Sleep, 1, 0);                   /* touches nothing        */
    d2r_store32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_LAST_ERROR, 77, 0);
    CHECK(imp(&c, K_TlsGetValue, 1, idx) == 0xABCD1234u);
    CHECK(last_error_main(mem) == 0);        /* cleared on success      */
    CHECK(d2r_load32(mem, D2R_MAIN_TEB + D2R_TEB_OFF_TLS_SLOTS + 4 * idx, 0) ==
          0xABCD1234u);
    CHECK(imp(&c, K_TlsGetValue, 1, 64) == 0 &&
          last_error_main(mem) == D2R_ERROR_INVALID_PARAMETER);
    uint32_t idx2 = imp(&c, K_TlsAlloc, 0);
    CHECK(idx2 != idx && imp(&c, K_TlsFree, 1, idx2) == 1);
    CHECK(imp(&c, K_TlsFree, 1, idx2) == 0 &&
          last_error_main(mem) == D2R_ERROR_INVALID_PARAMETER);

    /* 3. critical section: guest struct mirror, recursion, unowned leave */
    imp(&c, K_InitializeCriticalSection, 1, G_CS);
    CHECK(d2r_load32(mem, G_CS + 4, 0) == 0xFFFFFFFFu);
    imp(&c, K_EnterCriticalSection, 1, G_CS);
    imp(&c, K_EnterCriticalSection, 1, G_CS);
    CHECK(d2r_load32(mem, G_CS + 4, 0) == 1);          /* LockCount      */
    CHECK(d2r_load32(mem, G_CS + 8, 0) == 2);          /* RecursionCount */
    CHECK(d2r_load32(mem, G_CS + 12, 0) == main_tid);  /* OwningThread   */
    imp(&c, K_LeaveCriticalSection, 1, G_CS);
    imp(&c, K_LeaveCriticalSection, 1, G_CS);
    CHECK(d2r_load32(mem, G_CS + 4, 0) == 0xFFFFFFFFu);
    CHECK(d2r_load32(mem, G_CS + 8, 0) == 0 && d2r_load32(mem, G_CS + 12, 0) == 0);
    imp(&c, K_LeaveCriticalSection, 1, G_CS);          /* not owned      */
    CHECK(d2r_kernel32_sync_get_stats().cs_leave_unowned == 1);
    imp(&c, K_EnterCriticalSection, 1, G_CS2);         /* never inited   */
    imp(&c, K_LeaveCriticalSection, 1, G_CS2);
    imp(&c, K_DeleteCriticalSection, 1, G_CS2);
    CHECK(d2r_kernel32_sync_get_stats().cs_lazy_inits == 1);
    CHECK(d2r_kernel32_sync_get_stats().cs_live == 1); /* G_CS only      */
    {
        int before = atomic_load(&ntraps);
        imp(&c, K_EnterCriticalSection, 1, 0x00000010u); /* unmapped: trap */
        CHECK(atomic_load(&ntraps) == before + 1 &&
              strstr(last_trap, "EnterCriticalSection: CRITICAL_SECTION "
                                "0x00000010 is not mapped"));
        atomic_store(&ntraps, before);
    }

    /* 4. events: open-missing, invalid handles, named namespace, resets */
    put_str(mem, G_NAME_MISS, "DIABLO_II_OK");
    CHECK(imp(&c, K_OpenEventA, 3, 0x1F0003u, 0, G_NAME_MISS) == 0);
    CHECK(last_error_main(mem) == D2R_ERROR_FILE_NOT_FOUND);
    CHECK(imp(&c, K_SetEvent, 1, 0) == 0 &&
          last_error_main(mem) == D2R_ERROR_INVALID_HANDLE);
    CHECK(imp(&c, K_WaitForSingleObject, 2, 0x1234u, 0) == D2R_WAIT_FAILED &&
          last_error_main(mem) == D2R_ERROR_INVALID_HANDLE);
    CHECK(imp(&c, K_WaitForSingleObject, 2, 3u, 0) == D2R_WAIT_FAILED);
    put_str(mem, G_NAME_OK, "Local\\d2r-test");
    uint32_t hn = imp(&c, K_CreateEventA, 4, 0, 1, 0, G_NAME_OK);
    CHECK(hn != 0 && last_error_main(mem) == 0);
    CHECK(d2r_kernel32_sync_owns_handle(hn));
    put_str(mem, G_NAME_MISS, "d2r-test");               /* same object */
    CHECK(imp(&c, K_CreateEventA, 4, 0, 0, 0, G_NAME_MISS) == hn &&
          last_error_main(mem) == D2R_ERROR_ALREADY_EXISTS);
    CHECK(imp(&c, K_OpenEventA, 3, 0x1F0003u, 0, G_NAME_MISS) == hn);
    CHECK(imp(&c, K_SetEvent, 1, hn) == 1);
    CHECK(d2r_WaitForObject(mem, hn, 0) == D2R_WAIT_OBJECT_0); /* winshim view */
    CHECK(d2r_kernel32_sync_close_handle(hn) == 1);
    CHECK(d2r_kernel32_sync_close_handle(hn) == 1);
    CHECK(d2r_kernel32_sync_owns_handle(hn));
    CHECK(d2r_kernel32_sync_close_handle(hn) == 1);
    CHECK(!d2r_kernel32_sync_owns_handle(hn));
    CHECK(d2r_kernel32_sync_close_handle(hn) == -1);
    CHECK(d2r_kernel32_sync_get_stats().events_live == 0);
    d2r_store8(mem, G_NAME_BAD + 0, 'x', 0);    /* no NUL before page end */
    for (uint32_t i = 1; i < 16; i++) d2r_store8(mem, G_NAME_BAD + i, 'x', 0);
    CHECK(imp(&c, K_CreateEventA, 4, 0, 0, 0, G_NAME_BAD) == 0 &&
          last_error_main(mem) == 998u);

    uint32_t ev_auto = imp(&c, K_CreateEventA, 4, 0, 0, 0, 0);
    uint32_t ev_man = imp(&c, K_CreateEventA, 4, 0, 1, 1, 0);
    CHECK(ev_auto && ev_man && ev_auto != ev_man);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_SetEvent, 1, ev_auto) == 1);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_OBJECT_0);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_man, 0) == D2R_WAIT_OBJECT_0);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_man, 0) == D2R_WAIT_OBJECT_0);
    CHECK(imp(&c, K_ResetEvent, 1, ev_man) == 1);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_man, 0) == D2R_WAIT_TIMEOUT);
    {
        int64_t t0 = mono_ms();
        CHECK(imp(&c, K_WaitForSingleObject, 2, ev_man, 40) == D2R_WAIT_TIMEOUT);
        int64_t dt = mono_ms() - t0;
        CHECK(dt >= 38 && dt < 1000);
    }

    /* 5. WaitForMultipleObjects on events */
    d2r_store32(mem, G_HANDLES + 0, ev_man, 0);
    d2r_store32(mem, G_HANDLES + 4, ev_auto, 0);
    imp(&c, K_SetEvent, 1, ev_auto);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 0, 0) ==
          D2R_WAIT_OBJECT_0 + 1);                          /* any         */
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_TIMEOUT);
    imp(&c, K_SetEvent, 1, ev_auto);                       /* only B set  */
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 1, 20) ==
          D2R_WAIT_TIMEOUT);                               /* all         */
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_OBJECT_0);
    imp(&c, K_SetEvent, 1, ev_auto);
    imp(&c, K_SetEvent, 1, ev_man);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 1, 0) ==
          D2R_WAIT_OBJECT_0);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_auto, 0) == D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ev_man, 0) == D2R_WAIT_OBJECT_0);
    d2r_store32(mem, G_HANDLES + 4, ev_man, 0);            /* duplicate   */
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 1, 0) ==
              D2R_WAIT_FAILED &&
          last_error_main(mem) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 0, G_HANDLES, 0, 0) ==
          D2R_WAIT_FAILED);
    d2r_store32(mem, G_HANDLES + 4, 0xDEAD0000u, 0);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 0, 0) ==
              D2R_WAIT_FAILED &&
          last_error_main(mem) == D2R_ERROR_INVALID_HANDLE);

    /* 6. guest threads: own CPU/TEB/stack, contended CS, TLS, exit codes */
    d2r_store32(mem, G_COUNTER, 0, 0);
    uint32_t th[NWORK];
    for (uint32_t k = 0; k < NWORK; k++) {
        th[k] = imp(&c, K_CreateThread, 6, 0, 0x10000u, 0x00401000u, k, 0,
                    G_TID_OUT + 4 * k);
        CHECK(th[k] != 0);
    }
    for (uint32_t k = 0; k < NWORK; k++)
        CHECK(imp(&c, K_WaitForSingleObject, 2, th[k], D2R_WAIT_INFINITE) ==
              D2R_WAIT_OBJECT_0);
    CHECK(d2r_load32(mem, G_COUNTER, 0) == NWORK * ITERS);
    for (uint32_t k = 0; k < NWORK; k++) {
        uint32_t code = 0;
        d2r_store32(mem, G_HANDLES, 0, 0);
        CHECK(d2r_GetExitCodeThread(mem, th[k], G_HANDLES) == 1);
        code = d2r_load32(mem, G_HANDLES, 0);
        CHECK(code == 0xC0DE0000u + k);
        uint32_t tid = d2r_load32(mem, G_TID + 4 * k, 0);
        uint32_t esp = d2r_load32(mem, G_ESP + 4 * k, 0);
        uint32_t fs = d2r_load32(mem, G_FS + 4 * k, 0);
        CHECK(tid != 0 && tid != main_tid &&
              tid == d2r_load32(mem, G_TID_OUT + 4 * k, 0));
        CHECK(esp < D2R_MAIN_STACK_LIMIT || esp >= D2R_MAIN_STACK_BASE);
        CHECK(fs != 0 && fs != D2R_MAIN_TEB);
        CHECK(d2r_load32(mem, G_TLSOK + 4 * k, 0) == 1);
        CHECK(d2r_load32(mem, G_MIRROR + 4 * k, 0) == 1);
        CHECK(!d2r_mem_is_mapped(mem, esp, 4));    /* stack released     */
        for (uint32_t j = 0; j < k; j++) {
            CHECK(tid != d2r_load32(mem, G_TID + 4 * j, 0));
            CHECK(fs != d2r_load32(mem, G_FS + 4 * j, 0));
            uint32_t ej = d2r_load32(mem, G_ESP + 4 * j, 0);
            CHECK(esp - ej >= 0x10000u && ej - esp >= 0x10000u);
        }
    }
    CHECK(imp(&c, K_TlsGetValue, 1, idx) == 0xABCD1234u);  /* main kept it */
    CHECK(d2r_load32(mem, G_CS + 4, 0) == 0xFFFFFFFFu);
    for (uint32_t k = 0; k < NWORK; k++) CHECK(d2r_CloseHandle(th[k]) == 1);

    /* 7. CREATE_SUSPENDED, ResumeThread, ExitThread from guest code */
    d2r_store32(mem, G_EV_GO, imp(&c, K_CreateEventA, 4, 0, 1, 0, 0), 0);
    uint32_t ts = imp(&c, K_CreateThread, 6, 0, 0, 0x00401100u, 7,
                      D2R_CREATE_SUSPENDED, 0);
    CHECK(ts != 0);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ts, 30) == D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_SuspendThread, 1, ts) == 1);
    CHECK(imp(&c, K_ResumeThread, 1, ts) == 2);
    CHECK(imp(&c, K_ResumeThread, 1, ts) == 1);            /* runs now    */
    CHECK(imp(&c, K_WaitForSingleObject, 2, ts, 30) == D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_SetEvent, 1, d2r_load32(mem, G_EV_GO, 0)) == 1);
    CHECK(imp(&c, K_WaitForSingleObject, 2, ts, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_GetExitCodeThread(mem, ts, G_HANDLES) == 1 &&
          d2r_load32(mem, G_HANDLES, 0) == 0xE0000007u);
    CHECK(imp(&c, K_ResumeThread, 1, 0xDEAD0000u) == 0xFFFFFFFFu);
    CHECK(d2r_CloseHandle(ts) == 1);

    /* 8. waits/timeouts on a worker thread + WFMO over thread handles */
    d2r_store32(mem, G_EV_UNSIG, imp(&c, K_CreateEventA, 4, 0, 0, 0, 0), 0);
    uint32_t tw = imp(&c, K_CreateThread, 6, 0, 0, 0x00401200u, 0, 0, 0);
    CHECK(imp(&c, K_WaitForSingleObject, 2, tw, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_load32(mem, G_TIMED, 0) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_load32(mem, G_TIMED_MS, 0) >= 48 &&
          d2r_load32(mem, G_TIMED_MS, 0) < 2000);
    CHECK(d2r_CloseHandle(tw) == 1);
    uint32_t slow = imp(&c, K_CreateThread, 6, 0, 0, 0x00401300u, 300, 0, 0);
    uint32_t fast = imp(&c, K_CreateThread, 6, 0, 0, 0x00401300u, 10, 0, 0);
    d2r_store32(mem, G_HANDLES + 0, slow, 0);
    d2r_store32(mem, G_HANDLES + 4, fast, 0);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 0,
              D2R_WAIT_INFINITE) == D2R_WAIT_OBJECT_0 + 1);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 1, 20) ==
          D2R_WAIT_TIMEOUT);
    CHECK(imp(&c, K_WaitForMultipleObjects, 4, 2, G_HANDLES, 1,
              D2R_WAIT_INFINITE) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_CloseHandle(slow) == 1 && d2r_CloseHandle(fast) == 1);

    /* 9. priorities: recorded, validated, pseudo handle on the main thread */
    CHECK(imp(&c, K_GetThreadPriority, 1, D2R_CURRENT_THREAD) == 0);
    CHECK(imp(&c, K_SetThreadPriority, 2, D2R_CURRENT_THREAD, 2) == 1);
    CHECK(imp(&c, K_GetThreadPriority, 1, D2R_CURRENT_THREAD) == 2);
    CHECK(imp(&c, K_SetThreadPriority, 2, D2R_CURRENT_THREAD, 7) == 0 &&
          last_error_main(mem) == D2R_ERROR_INVALID_PARAMETER);
    CHECK(imp(&c, K_GetThreadPriority, 1, 0x1234u) ==
          D2R_THREAD_PRIORITY_ERROR_RETURN);
    uint32_t tp = imp(&c, K_CreateThread, 6, 0, 0, 0x00401300u, 1,
                      D2R_CREATE_SUSPENDED, 0);
    CHECK(imp(&c, K_SetThreadPriority, 2, tp, (uint32_t)-2) == 1);
    CHECK(imp(&c, K_GetThreadPriority, 1, tp) == (uint32_t)-2);
    CHECK(imp(&c, K_ResumeThread, 1, tp) == 1);
    CHECK(imp(&c, K_WaitForSingleObject, 2, tp, 5000) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_CloseHandle(tp) == 1);

    /* 10. Real dispatcher verifies EIP/ESP for every Interlocked arity. */
    {
        CHECK(d2r_register_kernel32_sync() ==
              (int)(sizeof k_contracts / sizeof k_contracts[0])); /* idempotent */
        /* Deliberately malformed fixture, not a claim about the catalogue. */
        d2r_import_contract unknown = {"kernel32.dll", "InterlockedIncrement",
                                      0, D2R_CONTRACT_UNKNOWN, 4};
        d2r_dispatch_set_contracts(&unknown, 1);
        expect_increment_trap(&c, "unverified calling convention");
        d2r_dispatch_set_contracts(k_contracts,
                                  sizeof k_contracts / sizeof k_contracts[0]);
        d2r_store32(mem, G_COUNTER, UINT32_MAX, 0);
        CHECK(imp(&c, K_InterlockedIncrement, 1, G_COUNTER) == 0);
        CHECK(imp(&c, K_InterlockedDecrement, 1, G_COUNTER) == UINT32_MAX);
        CHECK(imp(&c, K_InterlockedExchange, 2, G_COUNTER, 9u) == UINT32_MAX);
        CHECK(imp(&c, K_InterlockedCompareExchange, 3, G_COUNTER, 11u, 9u) == 9);
        CHECK(ld(&c, G_COUNTER) == 11);
        CHECK(imp(&c, K_InterlockedCompareExchange, 3, G_COUNTER, 12u, 99u) == 11);
        CHECK(ld(&c, G_COUNTER) == 11);

        d2r_store32(mem, G_COUNTER, 5, 0);
        uint32_t a1[1] = {G_COUNTER}, a2[2] = {G_COUNTER, 9},
                 a3[3] = {G_COUNTER, 11, 9}, a4[3] = {G_COUNTER, 12, 99};
        CHECK(d2r_k32sync_InterlockedIncrement(&c, a1) == 6);
        CHECK(d2r_k32sync_InterlockedDecrement(&c, a1) == 5);
        CHECK(d2r_k32sync_InterlockedExchange(&c, a2) == 5);
        CHECK(d2r_k32sync_InterlockedCompareExchange(&c, a3) == 9);
        CHECK(d2r_load32(mem, G_COUNTER, 0) == 11);
        CHECK(d2r_k32sync_InterlockedCompareExchange(&c, a4) == 11);
        CHECK(d2r_load32(mem, G_COUNTER, 0) == 11);
        d2r_store32(mem, G_COUNTER, 0, 0);
        g_mem_for_il = mem;
        pthread_t p[4];
        for (int i = 0; i < 4; i++) pthread_create(&p[i], NULL, il_worker, NULL);
        for (int i = 0; i < 4; i++) pthread_join(p[i], NULL);
        CHECK(d2r_load32(mem, G_COUNTER, 0) == 4u * 15000u);
    }

    /* 11. teardown */
    imp(&c, K_DeleteCriticalSection, 1, G_CS);
    CHECK(d2r_kernel32_sync_get_stats().cs_live == 0);
    CHECK(d2r_kernel32_sync_get_stats().events_live == 4);
    CHECK(d2r_kernel32_sync_get_stats().wait_polls > 0);
    CHECK(imp(&c, K_TlsFree, 1, idx) == 1);
    d2r_kernel32_sync_reset();
    CHECK(d2r_kernel32_sync_get_stats().events_live == 0);
    CHECK(atomic_load(&esp_mismatch) == 0);
    CHECK(atomic_load(&ntraps) == 0);
    if (atomic_load(&ntraps)) fprintf(stderr, "last trap: %s\n", last_trap);
    d2r_dispatch_stats ds = d2r_dispatch_get_stats();
    d2r_teb_install(NULL);
    d2r_registry_reset();
    d2r_dispatch_set_contracts(NULL, 0);
    d2r_shim_reset();
    d2r_pe_destroy(img);
    d2r_mem_destroy(mem);

    int f = atomic_load(&failures);
    if (f) {
        fprintf(stderr, "kernel32_sync_test: %d FAILED\n", f);
        return 1;
    }
    printf("kernel32_sync_test: OK (%llu shim calls, %u workers x %u CS "
           "iterations)\n", (unsigned long long)ds.shim_calls, NWORK, ITERS);
    return 0;
}
