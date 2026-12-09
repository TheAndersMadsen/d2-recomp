/* d2r/kernel32_diag_adapters.c — KERNEL32 process/diagnostic seams.
 * See include/d2r/kernel32_diag_adapters.h for the family contract and
 * the documented deviations. Pure marshaling over the flat arena: every
 * guest access goes through d2r_mem_host_ptr, every output through the
 * guarded store (kernel32_files_adapters.c house pattern). */
#include "d2r/kernel32_diag_adapters.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "d2r/winshim.h"

/* Win32 error codes this family needs (files-lane spellings). */
#ifndef D2R_ERROR_NOT_SUPPORTED
#define D2R_ERROR_NOT_SUPPORTED 50u
#endif

#define K32 "KERNEL32.dll"

/* Bounded guest ANSI read for the FatalAppExit message (256 cap). */
#define DIAG_MSG_MAX 256u

static _Atomic uint32_t g_cp_refused;
static _Atomic uint32_t g_fae_logged;
static _Atomic uint32_t g_rpm_partial;
static _Atomic uint32_t g_rpm_failed;
static _Atomic(d2r_icache_flush_hook_fn) g_icache_hook;

/* Return address of the import call: diagnostics PC for guarded stores. */
static uint32_t caller_pc(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    const uint8_t *p = d2r_mem_host_ptr(c->mem, esp, 4);
    return p ? (uint32_t)p[0] | (uint32_t)p[1] << 8 |
                   (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24
             : 0xFFFFFFFCu;
}

static uint32_t put32(d2r_cpu *c, uint32_t addr, uint32_t v) {
    d2r_store32(c->mem, addr, v, caller_pc(c));
    return v;
}

/* BOOL FlushInstructionCache(HANDLE, LPCVOID, SIZE_T) — notify hook, return 1. */
static uint32_t a_FlushInstructionCache(d2r_cpu *c, const uint32_t *a) {
    d2r_icache_flush_hook_fn fn =
        atomic_load_explicit(&g_icache_hook, memory_order_acquire);
    if (fn) fn(c, a[1], a[2]);
    return 1;
}

/* BOOL SetConsoleCtrlHandler(PHANDLER_ROUTINE, BOOL) — accepted, never
 * invoked (no console control signal source on this runtime). */
static uint32_t a_SetConsoleCtrlHandler(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return 1;
}

/* VOID FatalAppExitA(UINT, LPCSTR) — log and return. */
static uint32_t a_FatalAppExitA(d2r_cpu *c, const uint32_t *a) {
    char msg[DIAG_MSG_MAX];
    uint32_t addr = a[1];
    uint32_t i;
    (void)a[0]; /* uAction must be 0; Win32 ignores other values too */
    msg[0] = 0;
    for (i = 0; i < DIAG_MSG_MAX - 1u && addr != 0; i++) {
        const uint8_t *p = d2r_mem_host_ptr(c->mem, addr + i, 1);
        if (!p) break;
        msg[i] = (char)*p;
        if (!msg[i]) break;
    }
    msg[i] = 0;
    atomic_fetch_add(&g_fae_logged, 1);
    fprintf(stderr, "d2r: FatalAppExit: %s\n", msg);
    return 0; /* VOID */
}

/* BOOL CreateProcessA(...) — refused; this runtime launches nothing. */
static uint32_t a_CreateProcessA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    atomic_fetch_add(&g_cp_refused, 1);
    d2r_SetLastError(D2R_ERROR_NOT_SUPPORTED);
    return 0;
}

/* BOOL ReadProcessMemory(HANDLE, LPCVOID, LPVOID, SIZE_T, SIZE_T*).
 * Current-process pseudo-handle only: the flat arena IS the process, so
 * the read is a bounded guest->guest copy, page-stepped like the files
 * lane's string reads. Win32 semantics: on a partially readable source
 * the copied prefix is reported through lpNumberOfBytesRead and the call
 * fails with ERROR_PARTIAL_COPY. */
static uint32_t a_ReadProcessMemory(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t    proc = a[0], src = a[1], dst = a[2], size = a[3],
                readp = a[4];
    uint32_t    copied = 0;

    if (proc != D2R_CURRENT_PROCESS) {
        atomic_fetch_add(&g_rpm_failed, 1);
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    while (copied < size) {
        uint32_t chunk;
        const uint8_t *sp;
        uint8_t *dp;
        /* never cross a page boundary in one span */
        chunk = 0x1000u - ((src + copied) & 0xFFFu);
        if (chunk > size - copied) chunk = size - copied;
        sp = d2r_mem_host_ptr(mem, src + copied, chunk);
        if (!sp) break;
        {
            uint32_t dchunk = 0x1000u - ((dst + copied) & 0xFFFu);
            if (dchunk < chunk) chunk = dchunk;
        }
        /* re-derive both views for the (possibly shrunk) chunk */
        sp = d2r_mem_host_ptr(mem, src + copied, chunk);
        dp = d2r_mem_host_ptr(mem, dst + copied, chunk);
        if (!sp || !dp) break;
        memcpy(dp, sp, chunk);
        copied += chunk;
    }
    if (readp) put32(c, readp, copied);
    if (size == 0 || copied == size) return 1;
    atomic_fetch_add(copied ? &g_rpm_partial : &g_rpm_failed, 1);
    d2r_SetLastError(D2R_ERROR_PARTIAL_COPY);
    return 0;
}

/* ---- registration / introspection ------------------------------------ */

#define DIAG_ROW(n, k) {#n, a_##n, k}
static const d2r_k32diag_binding g_bindings[] = {
    DIAG_ROW(FlushInstructionCache, 3),
    DIAG_ROW(SetConsoleCtrlHandler, 2),
    DIAG_ROW(FatalAppExitA, 2),
    DIAG_ROW(CreateProcessA, 10),
    DIAG_ROW(ReadProcessMemory, 5),
};

const d2r_k32diag_binding *d2r_kernel32_diag_table(uint32_t *count) {
    if (count)
        *count = (uint32_t)(sizeof g_bindings / sizeof g_bindings[0]);
    return g_bindings;
}

int d2r_register_kernel32_diag(void) {
    for (uint32_t i = 0; i < sizeof g_bindings / sizeof g_bindings[0]; i++) {
        d2r_shim_level lvl = (strcmp(g_bindings[i].name, "FlushInstructionCache") == 0 ||
                              strcmp(g_bindings[i].name, "ReadProcessMemory") == 0)
                                 ? D2R_SHIM_FULL
                                 : D2R_SHIM_DIAG;
        if (d2r_register_shim_ex(K32, g_bindings[i].name, g_bindings[i].fn,
                                 g_bindings[i].nargs, D2R_CONV_STDCALL,
                                 "kernel32_diag",
                                 "diagnostic seams: no-op FlushInstructionCache, "
                                 "log-and-return FatalAppExitA, refused CreateProcessA, "
                                 "own-process ReadProcessMemory",
                                 lvl) != 0)
            return -1;
    }
    return 0;
}

d2r_k32diag_stats d2r_kernel32_diag_stats(void) {
    d2r_k32diag_stats s;
    s.createprocess_refused = atomic_load(&g_cp_refused);
    s.fatalappexit_logged   = atomic_load(&g_fae_logged);
    s.rpm_partial           = atomic_load(&g_rpm_partial);
    s.rpm_failed            = atomic_load(&g_rpm_failed);
    return s;
}

void d2r_kernel32_diag_reset(void) {
    atomic_store(&g_cp_refused, 0);
    atomic_store(&g_fae_logged, 0);
    atomic_store(&g_rpm_partial, 0);
    atomic_store(&g_rpm_failed, 0);
}

void d2r_kernel32_diag_set_icache_hook(d2r_icache_flush_hook_fn fn) {
    atomic_store_explicit(&g_icache_hook, fn, memory_order_release);
}
