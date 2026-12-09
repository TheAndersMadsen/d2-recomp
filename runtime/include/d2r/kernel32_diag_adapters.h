/* d2r/kernel32_diag_adapters.h — guest-ABI adapters for the KERNEL32
 * process/diagnostic seams Game.exe imports but no lane owned (the boot's
 * preflight reported them unbound: docs/fleet/status/impl-seams.md):
 *
 *   FlushInstructionCache 3   SetConsoleCtrlHandler 2   FatalAppExitA 2
 *   CreateProcessA 10         ReadProcessMemory 5
 *
 * Semantics (each deviation documented, none silent):
 *
 *   FlushInstructionCache   no-op success. Lifted guest code never
 *                           rewrites executed guest code on this runtime;
 *                           the cache the guest means does not exist here.
 *   SetConsoleCtrlHandler   accepted and recorded; handlers are never
 *                           invoked (no console control signal source).
 *   FatalAppExitA           logs the message to stderr ("d2r: FatalAppExit:
 *                           ...") and RETURNS. Deviation: Win32 terminates
 *                           the process when the box closes; here the boot
 *                           watchdog owns termination and the log line is
 *                           the evidence.
 *   CreateProcessA          refused: ERROR_NOT_SUPPORTED (50). This
 *                           runtime never launches child processes.
 *   ReadProcessMemory       supported ONLY for the current-process
 *                           pseudo-handle (d2r_GetCurrentProcess()): the
 *                           guest and the "other process" share one flat
 *                           arena, so the read is a bounded guest->guest
 *                           copy with Win32 partial-copy semantics
 *                           (ERROR_PARTIAL_COPY 299, bytes-read written).
 *                           Any other handle fails ERROR_INVALID_HANDLE.
 *
 * All rows are stdcall with the metadata/win32-import-contracts.json
 * stack widths. Registered setup-time only (dispatch.h contract step 3)
 * via d2r_register_kernel32_diag().
 */
#ifndef D2R_KERNEL32_DIAG_ADAPTERS_H
#define D2R_KERNEL32_DIAG_ADAPTERS_H

#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Win32 error codes used here (not already in other lane headers). */
#define D2R_ERROR_PARTIAL_COPY 299u

/* One registered import (name, shim body, stack dwords) — the table
 * accessor exposes fn so tests can call adapters directly. */
typedef struct d2r_k32diag_binding {
    const char *name;
    d2r_shim_fn fn;
    uint32_t    nargs;
} d2r_k32diag_binding;

/* The table d2r_register_kernel32_diag() registers, in order. */
const d2r_k32diag_binding *d2r_kernel32_diag_table(uint32_t *count);

/* Register the five rows with d2r_register_shim("KERNEL32.dll", ...,
 * D2R_CONV_STDCALL). Setup-time only. Returns 0, or -1 if any
 * registration failed. */
int d2r_register_kernel32_diag(void);

typedef struct d2r_k32diag_stats {
    uint32_t createprocess_refused; /* CreateProcessA refusals           */
    uint32_t fatalappexit_logged;   /* FatalAppExitA log lines           */
    uint32_t rpm_partial;           /* ReadProcessMemory partial copies  */
    uint32_t rpm_failed;            /* ReadProcessMemory total failures  */
} d2r_k32diag_stats;

d2r_k32diag_stats d2r_kernel32_diag_stats(void);

/* Tests: zero the counters. */
void d2r_kernel32_diag_reset(void);

/* Optional FlushInstructionCache observation hook (dynamic_module.h).
 * Invoked after guest FlushInstructionCache(hProc, lpBaseAddress, dwSize). */
typedef void (*d2r_icache_flush_hook_fn)(d2r_cpu *c, uint32_t base_addr,
                                         uint32_t size);
void d2r_kernel32_diag_set_icache_hook(d2r_icache_flush_hook_fn fn);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_DIAG_ADAPTERS_H */
