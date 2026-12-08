/* d2r/kernel32_process_min.c — minimal HONEST guest adapters for the
 * KERNEL32 process-family debt. See include/d2r/kernel32_process_min.h and
 * docs/fleet/PROCESS_MIN.md for the per-function contracts and the reasons
 * behind every policy choice.
 *
 * House style follows kernel32_process_adapters.c: each shim reads its stack
 * dwords from `args` (fetched by the dispatcher, one per contract dword),
 * reaches guest memory only through the guarded accessors / nontrapping
 * predicates of address_space.h, sets last error through the REAL TEB path
 * (d2r_SetLastError), and returns the EAX value. Nothing here traps: policy
 * failures are error codes, so a stalled boot stays observable instead of
 * dying at the first refused import.
 *
 * Single ownership: this lane deliberately registers none of the names in
 * d2r_process_min_deferred() — GetCurrentProcess/Id, TerminateProcess,
 * GetExitCodeProcess belong to kernel32_process_adapters.c and
 * IsDebuggerPresent to kernel32_boot_adapters.c, and d2r_register_shim()
 * lets the last registration silently win.
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/kernel32_process_min.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "d2r/winshim.h"

#define K32PM_PC 0xFFFFFFFCu /* marker pc: same as winshim's shim faults    */

/* STARTUPINFOA field offsets (x86, 68 bytes total) the policy reads. */
#define K32PM_SI_CB      0u
#define K32PM_SI_FLAGS  44u
#define K32PM_SI_SHOW   48u

/* ---- policy config and diagnostic counters -------------------------------- */

static d2r_process_min_config g_cfg; /* frozen-setup only; unlocked reads   */

static _Atomic uint32_t g_st_create_calls, g_st_create_denied,
    g_st_create_adopted, g_st_create_failed, g_st_fatal_calls,
    g_st_fatal_hooked, g_st_fatal_defaulted, g_st_flush_calls,
    g_st_rpm_calls, g_st_rpm_ok, g_st_rpm_bad_handle, g_st_rpm_partial;

void d2r_process_min_set_config(const d2r_process_min_config *cfg) {
    if (cfg) g_cfg = *cfg;
    else     g_cfg = (d2r_process_min_config){0};
}

void d2r_process_min_get_config(d2r_process_min_config *out) {
    if (out) *out = g_cfg;
}

void d2r_process_min_stats_get(d2r_process_min_stats *out) {
    if (!out) return;
    *out = (d2r_process_min_stats){
        atomic_load(&g_st_create_calls),  atomic_load(&g_st_create_denied),
        atomic_load(&g_st_create_adopted), atomic_load(&g_st_create_failed),
        atomic_load(&g_st_fatal_calls),   atomic_load(&g_st_fatal_hooked),
        atomic_load(&g_st_fatal_defaulted), atomic_load(&g_st_flush_calls),
        atomic_load(&g_st_rpm_calls),     atomic_load(&g_st_rpm_ok),
        atomic_load(&g_st_rpm_bad_handle), atomic_load(&g_st_rpm_partial)};
}

void d2r_process_min_reset(void) {
    g_cfg = (d2r_process_min_config){0};
    atomic_store(&g_st_create_calls, 0);
    atomic_store(&g_st_create_denied, 0);
    atomic_store(&g_st_create_adopted, 0);
    atomic_store(&g_st_create_failed, 0);
    atomic_store(&g_st_fatal_calls, 0);
    atomic_store(&g_st_fatal_hooked, 0);
    atomic_store(&g_st_fatal_defaulted, 0);
    atomic_store(&g_st_flush_calls, 0);
    atomic_store(&g_st_rpm_calls, 0);
    atomic_store(&g_st_rpm_ok, 0);
    atomic_store(&g_st_rpm_bad_handle, 0);
    atomic_store(&g_st_rpm_partial, 0);
}

/* ---- guest memory helpers -------------------------------------------------- */

static uint32_t ld32(d2r_memory *mem, uint32_t addr) {
    return d2r_load32(mem, addr, K32PM_PC);
}
static void st32(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, K32PM_PC);
}

/* Capture a NUL-terminated guest string into dst (dst_cap bytes including
 * the NUL; dst_cap <= D2R_PROCESS_MIN_STRING_MAX + 1). Sets *truncated when
 * the cap was hit without finding a NUL — the callback then sees a flagged
 * truncation, which is honest where a silent cut would not be. Returns the
 * captured length excluding the NUL, or -1 when the scan hit a byte that is
 * not readable: the real API would fault there, and the caller turns that
 * into a clean refusal (ERROR_INVALID_PARAMETER) instead of a guest fault. */
static int32_t guest_string(d2r_memory *mem, uint32_t addr, char *dst,
                            uint32_t dst_cap, uint32_t *truncated) {
    uint32_t n = 0;
    *truncated = 0;
    while (n + 1 < dst_cap) {
        if (!d2r_mem_can_access(mem, addr + n, 1, D2R_PROT_READ)) return -1;
        uint8_t b = d2r_load8(mem, addr + n, K32PM_PC);
        dst[n] = (char)b;
        if (b == 0) return (int32_t)n;
        n++;
    }
    dst[n] = 0;
    *truncated = 1;
    return (int32_t)n;
}

/* ---- CreateProcessA (policy: deny by default, callback may adopt) ---------- */

/* BOOL CreateProcessA(lpApplicationName, lpCommandLine, lpProcessAttributes,
 *     lpThreadAttributes, bInheritHandles, dwCreationFlags, lpEnvironment,
 *     lpCurrentDirectory, lpStartupInfo, lpProcessInformation);
 * stdcall/40.
 *
 * What "process" means here: nothing. The runtime hosts exactly one guest
 * process (this image); there are no child address spaces, so a TRUE with
 * real handles is impossible. Default: FALSE + ERROR_ACCESS_DENIED after
 * SetLastError — the correct Win32 refusal, never a silent fake. The boot
 * lane may inject d2r_process_min_config.create_callback; adopting TRUE
 * zero-fills the 16-byte PROCESS_INFORMATION (a zero handle is invalid
 * Win32, so any consumer fails loudly downstream, never silently) and does
 * NOT touch last error. Adopting FALSE behaves exactly like the default
 * deny. Either way the callback is the single place where a host policy
 * (e.g. the boot lane logging attempted launches) can observe the parsed
 * command line + startup summary. */
static uint32_t sh_CreateProcessA(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    atomic_fetch_add(&g_st_create_calls, 1);

    /* lpStartupInfo is required and lpProcessInformation is the out-struct;
     * real Windows faults on bad ones — we refuse with the wrapper-standard
     * ERROR_INVALID_PARAMETER, documented in docs/fleet/PROCESS_MIN.md. */
    if (a[8] == 0 || !d2r_mem_can_access(mem, a[8],
                                         D2R_PROCESS_MIN_STARTUPINFO_SIZE,
                                         D2R_PROT_READ) ||
        a[9] == 0 || !d2r_mem_can_access(mem, a[9],
                                         D2R_PROCESS_MIN_PROCINFO_SIZE,
                                         D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        atomic_fetch_add(&g_st_create_failed, 1);
        return 0;
    }

    if (!a[0] && !a[1]) {
        /* no module name anywhere: the real API also refuses a launch with
         * neither lpApplicationName nor lpCommandLine (our documented error
         * choice: ERROR_INVALID_PARAMETER); never offer the callback a
         * launch with nothing to launch */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        atomic_fetch_add(&g_st_create_failed, 1);
        return 0;
    }

    d2r_process_min_create_cb cb = g_cfg.create_callback;
    char appbuf[D2R_PROCESS_MIN_STRING_MAX + 1u];
    char cmdbuf[D2R_PROCESS_MIN_STRING_MAX + 1u];
    const char *app = NULL, *cmd = NULL;
    uint32_t trunc = 0;
    if (cb) { /* strings are only parsed when someone can observe them */
        if (a[0]) {
            uint32_t t;
            if (guest_string(mem, a[0], appbuf, sizeof appbuf, &t) < 0) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                atomic_fetch_add(&g_st_create_failed, 1);
                return 0;
            }
            app = appbuf;
            trunc |= t ? D2R_PROCESS_MIN_TRUNCATED_APP : 0;
        }
        if (a[1]) {
            uint32_t t;
            if (guest_string(mem, a[1], cmdbuf, sizeof cmdbuf, &t) < 0) {
                d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
                atomic_fetch_add(&g_st_create_failed, 1);
                return 0;
            }
            cmd = cmdbuf;
            trunc |= t ? D2R_PROCESS_MIN_TRUNCATED_CMD : 0;
        }
    }

    if (!cb) { /* the default policy: the correct Win32 refusal */
        d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
        atomic_fetch_add(&g_st_create_denied, 1);
        return 0;
    }

    d2r_process_min_create_req req;
    req.application_name = app;
    req.command_line = cmd;
    req.truncated = trunc;
    req.inherit_handles = a[4];
    req.creation_flags = a[5];
    req.startup.cb = ld32(mem, a[8] + K32PM_SI_CB);
    req.startup.dwFlags = ld32(mem, a[8] + K32PM_SI_FLAGS);
    req.startup.wShowWindow =
        (uint16_t)d2r_load16(mem, a[8] + K32PM_SI_SHOW, K32PM_PC);
    req.startup.reserved = 0;
    int adopted = cb(&req, g_cfg.create_user) != 0;
    if (adopted) {
        /* No real child exists: hand out zeros (invalid handles), never
         * garbage. Adopting TRUE claims the launch happened OUTSIDE this
         * runtime; see docs/fleet/PROCESS_MIN.md. Last error untouched. */
        for (uint32_t i = 0; i < D2R_PROCESS_MIN_PROCINFO_SIZE; i++)
            d2r_store8(mem, a[9] + i, 0, K32PM_PC);
        atomic_fetch_add(&g_st_create_adopted, 1);
        return 1;
    }
    d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    atomic_fetch_add(&g_st_create_denied, 1);
    return 0;
}

/* ---- FatalAppExitA (settable hook; default log + continue) ----------------- */

/* VOID FatalAppExitA(uAction, lpMessageText); stdcall/8. Real Win32 shows a
 * modal message box and then terminates the process. That would kill a boot
 * that the fleet wants to keep observing, so the default hook logs through
 * the stderr convention and RETURNS — the guest continues. The settable
 * hook (d2r_process_min_config.fatal_hook) gets the parsed message and may
 * implement real-fatal semantics itself. uAction is passed through (real
 * Win32 ignores it). No return value, no last error. */
static uint32_t sh_FatalAppExitA(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_st_fatal_calls, 1);
    char msgbuf[D2R_PROCESS_MIN_STRING_MAX + 1u];
    const char *msg = "";
    if (a[1]) {
        uint32_t t;
        if (guest_string(c->mem, a[1], msgbuf, sizeof msgbuf, &t) < 0) {
            msg = D2R_PROCESS_MIN_UNREADABLE_STRING;
        } else {
            msg = msgbuf; /* truncation is invisible on this diagnostic path;
                           * the cap exists so the shim is bounded, and every
                           * observed boot message is far below it */
        }
    }
    d2r_process_min_fatal_cb hook = g_cfg.fatal_hook;
    if (hook) {
        atomic_fetch_add(&g_st_fatal_hooked, 1);
        hook(a[0], msg, g_cfg.fatal_user);
    } else {
        atomic_fetch_add(&g_st_fatal_defaulted, 1);
        fprintf(stderr, "d2r-process-min: FatalAppExitA(action=%u): %s\n",
                a[0], msg);
    }
    return 0;
}

/* ---- FlushInstructionCache (genuine no-op) --------------------------------- */

/* BOOL FlushInstructionCache(hProcess, lpBaseAddress, dwSize); stdcall/12.
 * Correct no-op, not a lazy one: the runtime never executes self-modified
 * guest bytes, because the PE loader maps executable sections READ|EXEC
 * (runtime/src/pe_image.c: PE_SCN_MEM_EXEC adds only D2R_PROT_EXEC on top
 * of D2R_PROT_READ — never WRITE) and every guest store goes through the
 * arena guards, which refuse non-writable pages. So there is nothing to
 * synchronize and all three arguments are rightly ignored — the same answer
 * as winshim.c's host-side body, now reachable from the dispatcher. */
static uint32_t sh_FlushInstructionCache(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    atomic_fetch_add(&g_st_flush_calls, 1);
    return 1;
}

/* ---- ReadProcessMemory (self-pseudo-handle only) --------------------------- */

/* BOOL ReadProcessMemory(hProcess, lpBaseAddress, lpBuffer, nSize,
 *     lpNumberOfBytesRead); stdcall/20.
 *
 * There is exactly one process, so the only honest handle is the
 * GetCurrentProcess() pseudo-handle (D2R_CURRENT_PROCESS, issued by the
 * kernel32_process lane); anything else gets ERROR_INVALID_HANDLE without
 * touching *lpNumberOfBytesRead, like the real API. Self-reads are a real
 * bounded copy inside the one guest arena (memmove semantics — src/dst may
 * overlap). The arena is all-or-nothing, so a range that is not fully
 * accessible yields ERROR_PARTIAL_COPY with *lpNumberOfBytesRead = 0 (the
 * real API can transfer partially; we cannot half-fault — documented).
 * lpNumberOfBytesRead may be NULL (ignored, like real Win32); a NON-NULL
 * but unwritable count pointer is refused with ERROR_INVALID_PARAMETER
 * where the real API would fault. nSize == 0 transfers zero bytes and
 * succeeds with *count = 0 (our documented choice). */
static uint32_t sh_ReadProcessMemory(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t handle = a[0], base = a[1], buf = a[2], size = a[3], count_p = a[4];
    atomic_fetch_add(&g_st_rpm_calls, 1);
    if (handle != D2R_CURRENT_PROCESS) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        atomic_fetch_add(&g_st_rpm_bad_handle, 1);
        return 0;
    }
    if (size == 0) {
        if (count_p) st32(mem, count_p, 0);
        atomic_fetch_add(&g_st_rpm_ok, 1);
        return 1;
    }
    if (count_p &&
        !d2r_mem_can_access(mem, count_p, 4, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        atomic_fetch_add(&g_st_rpm_partial, 1);
        return 0;
    }
    if (!d2r_mem_can_access(mem, base, size, D2R_PROT_READ) ||
        !d2r_mem_can_access(mem, buf, size, D2R_PROT_WRITE)) {
        if (count_p) st32(mem, count_p, 0);
        d2r_SetLastError(D2R_PROCESS_MIN_ERROR_PARTIAL_COPY);
        atomic_fetch_add(&g_st_rpm_partial, 1);
        return 0;
    }
    uint8_t *src = d2r_mem_host_ptr(mem, base, size);
    uint8_t *dst = d2r_mem_host_ptr(mem, buf, size);
    if (!src || !dst) { /* unreachable after can_access; keep it honest */
        if (count_p) st32(mem, count_p, 0);
        d2r_SetLastError(D2R_PROCESS_MIN_ERROR_PARTIAL_COPY);
        atomic_fetch_add(&g_st_rpm_partial, 1);
        return 0;
    }
    memmove(dst, src, size);
    if (count_p) st32(mem, count_p, size);
    atomic_fetch_add(&g_st_rpm_ok, 1);
    return 1;
}

/* ---- registration table and the deferred list ------------------------------ */

typedef struct k32pm_reg {
    d2r_process_min_entry pub;
    d2r_shim_fn           fn;
} k32pm_reg;

#define K32PM_ROWS(E) \
    E("KERNEL32.dll", "CreateProcessA",       10, sh_CreateProcessA) \
    E("KERNEL32.dll", "FatalAppExitA",         2, sh_FatalAppExitA) \
    E("KERNEL32.dll", "FlushInstructionCache", 3, sh_FlushInstructionCache) \
    E("KERNEL32.dll", "ReadProcessMemory",     5, sh_ReadProcessMemory)

#define E(dll, name, nargs, fn) {{dll, name, nargs, D2R_CONV_STDCALL}, fn},
static const k32pm_reg g_reg[] = {K32PM_ROWS(E)};
#undef E

#define E(dll, name, nargs, fn) {dll, name, nargs, D2R_CONV_STDCALL},
static const d2r_process_min_entry g_pub[] = {K32PM_ROWS(E)};
#undef E
#undef K32PM_ROWS

#define K32PM_NREG (sizeof g_reg / sizeof g_reg[0])

_Static_assert(sizeof g_pub / sizeof g_pub[0] == K32PM_NREG,
               "public inventory and registrations must agree");

const d2r_process_min_entry *d2r_process_min_entries(uint32_t *count) {
    if (count) *count = (uint32_t)K32PM_NREG;
    return g_pub;
}

/* Considered from the census/DEBT lists and deliberately NOT registered. */
static const d2r_process_min_deferred g_deferred[] = {
    {"KERNEL32.dll", "CreateProcessW",
     "no ABI contract row (census '-'); with the contract catalogue installed "
     "the dispatcher would refuse the bind, so registering it would be silent "
     "coverage only in contract-less contexts — the A twin carries the policy"},
    {"KERNEL32.dll", "FatalAppExitW",
     "no ABI contract row; the A twin carries the policy"},
    {"KERNEL32.dll", "IsDebuggerPresent",
     "owned by kernel32_boot_adapters.c (headless FALSE); single ownership"},
    {"KERNEL32.dll", "GetCurrentProcess",
     "owned by kernel32_process_adapters.c (issues D2R_CURRENT_PROCESS, the "
     "only handle this lane accepts)"},
    {"KERNEL32.dll", "GetCurrentProcessId",
     "owned by kernel32_process_adapters.c"},
    {"KERNEL32.dll", "TerminateProcess",
     "owned by kernel32_process_adapters.c (self-exit boundary)"},
    {"KERNEL32.dll", "GetExitCodeProcess",
     "owned by kernel32_process_adapters.c (STILL_ACTIVE answer)"},
    {"KERNEL32.dll", "OpenProcess",
     "no foreign-process model: issuing handles would fake identity"},
    {"KERNEL32.dll", "WriteProcessMemory",
     "same handle model gap as ReadProcessMemory; no honest writer until a "
     "lane owns foreign-handle semantics (none can exist here)"},
    {"KERNEL32.dll", "GetProcessId",
     "trivial follow-up (map the self pseudo-handle to d2r_GetCurrentProcessId); "
     "deferred to keep this lane at the DEBT-listed minimum"},
    {"KERNEL32.dll", "SetConsoleCtrlHandler",
     "control-event model belongs to a console lane; winshim accepts-and-"
     "ignores at the host layer only"},
    {"KERNEL32.dll", "CreateToolhelp32Snapshot",
     "needs a snapshot model (Process32*/Thread32*/Module32* walks); no "
     "surviving boot report shows any reach (DEBT: absence of evidence)"},
};

const d2r_process_min_deferred *d2r_process_min_deferred_entries(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof g_deferred / sizeof g_deferred[0]);
    return g_deferred;
}

int d2r_register_kernel32_process_min(void) {
    for (uint32_t i = 0; i < K32PM_NREG; i++) {
        if (d2r_register_shim_ex(g_pub[i].dll, g_pub[i].name, g_reg[i].fn,
                                 g_pub[i].nargs, g_pub[i].conv,
                                 "kernel32_process_min",
                                 "honest error-code adapters for the "
                                 "process-family debt (PROCESS_MIN.md): "
                                 "policy failures are LastError codes, "
                                 "never traps; a stalled boot stays "
                                 "observable",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}
