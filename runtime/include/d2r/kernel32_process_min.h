/* d2r/kernel32_process_min.h — minimal HONEST semantics for the KERNEL32
 * process-family debt (ADAPTER_DEBT.md top-10 #8/#9/#10 + FatalAppExitA),
 * as a self-contained adapter lane. See docs/fleet/PROCESS_MIN.md.
 *
 * Honesty is the product. Game.exe calls these imports; the runtime must
 * implement them meaningfully or fail with the CORRECT Win32 error — never
 * silently succeed with wrong semantics. This runtime hosts exactly ONE
 * process: the guest image itself. There is no child-process model, no
 * foreign-process handle table and no loader lock; "CreateProcess" here can
 * never conjure a second address space.
 *
 * Per-function contract (full table in docs/fleet/PROCESS_MIN.md):
 *   CreateProcessA       policy: FALSE + ERROR_ACCESS_DENIED by default;
 *                        a boot-lane host callback may adopt the BOOL.
 *   FatalAppExitA        settable hook; default logs to stderr and RETURNS
 *                        (real Win32 shows a modal dialog and then exits).
 *   FlushInstructionCache genuine no-op returning TRUE (nothing to flush).
 *   ReadProcessMemory    self-pseudo-handle only: a real copy inside the one
 *                        guest arena; anything else ERROR_INVALID_HANDLE.
 *
 * Single ownership: GetCurrentProcess/GetCurrentProcessId/TerminateProcess/
 * GetExitCodeProcess are registered by kernel32_process_adapters.c and
 * IsDebuggerPresent by kernel32_boot_adapters.c — this lane must not
 * re-register them (d2r_register_shim() lets the last registration silently
 * win). d2r_process_min_deferred() lists every considered name we do NOT
 * register, with the reason.
 *
 * Threading: register and d2r_process_min_set_config() during frozen process
 * setup (after d2r_dispatch_init, before the first guest thread runs), like
 * every d2r_register_shim() user. The config is read by shims without a
 * lock; changing it while guest threads run is a caller bug. Counters are
 * relaxed atomics (diagnostics, not synchronization).
 *
 * Everything here is plain C11 with no Win32 header types; guest pointers
 * are 32-bit linear addresses in the d2r_memory arena, read only through
 * the guarded accessors / nontrapping predicates of address_space.h.
 */
#ifndef D2R_KERNEL32_PROCESS_MIN_H
#define D2R_KERNEL32_PROCESS_MIN_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Guest-string capture bound. Longer guest strings are NOT rejected (the
 * real API accepts 32 KiB command lines); the callback just sees a
 * truncated host copy with the flag bit set below. 4096 covers every
 * launch string observed in frozen boot reports. */
#define D2R_PROCESS_MIN_STRING_MAX 4096u

/* Request.truncated bits: the named string hit the capture cap. */
#define D2R_PROCESS_MIN_TRUNCATED_APP 1u
#define D2R_PROCESS_MIN_TRUNCATED_CMD 2u

/* Marker the shims substitute for a guest string whose bytes could not be
 * read (the real API would fault on such a pointer; we refuse/continue
 * instead — see per-function contracts). */
#define D2R_PROCESS_MIN_UNREADABLE_STRING "<unreadable guest string>"

/* GetLastError() code used for partial-copy failures of ReadProcessMemory
 * (ERROR_PARTIAL_COPY from winnt.h; winshim.h does not define it yet). */
#define D2R_PROCESS_MIN_ERROR_PARTIAL_COPY 299u

/* x86 STARTUPINFOA subset the CreateProcessA policy reads (bytes within the
 * 68-byte struct: cb at 0, dwFlags at 44, wShowWindow at 48) and the 16-byte
 * PROCESS_INFORMATION the adopt-TRUE path fills with zeros. */
#define D2R_PROCESS_MIN_STARTUPINFO_SIZE 68u
#define D2R_PROCESS_MIN_PROCINFO_SIZE    16u

/* Host-side summary of the guest STARTUPINFOA fields the policy consumes. */
typedef struct d2r_process_min_startup {
    uint32_t cb;          /* STARTUPINFOA.cb as the guest set it            */
    uint32_t dwFlags;     /* STARTF_* bits                                  */
    uint16_t wShowWindow; /* SW_*                                           */
    uint16_t reserved;    /* zeroed; keeps the struct deterministic         */
} d2r_process_min_startup;

/* Everything the create-policy callback sees, all host-side. The strings
 * are NUL-terminated copies owned by the shim (valid only during the
 * callback); a guest NULL pointer arrives as a NULL here. lpEnvironment,
 * lpCurrentDirectory and the SECURITY_ATTRIBUTES pointers are deliberately
 * NOT parsed: no child process would ever consume them (see docs). */
typedef struct d2r_process_min_create_req {
    const char *application_name; /* host copy or NULL                      */
    const char *command_line;     /* host copy or NULL                      */
    uint32_t    truncated;        /* D2R_PROCESS_MIN_TRUNCATED_* bits       */
    uint32_t    inherit_handles;  /* bInheritHandles, raw dword             */
    uint32_t    creation_flags;   /* dwCreationFlags, raw dword             */
    d2r_process_min_startup startup;
} d2r_process_min_create_req;

/* CreateProcessA policy. Return nonzero to adopt TRUE (the guest sees
 * success — with a zeroed PROCESS_INFORMATION, since no real child handles
 * or ids exist); return 0 to adopt FALSE (the shim then sets
 * ERROR_ACCESS_DENIED). NULL in the config = deny, the default. */
typedef int (*d2r_process_min_create_cb)(const d2r_process_min_create_req *req,
                                         void *user);

/* FatalAppExitA hook. Receives uAction (passed through; real Win32 ignores
 * it) and a captured host copy of the message. MAY return: returning means
 * the guest CONTINUES, which is the fleet default for stalled boots (real
 * Win32 would show a modal dialog and then terminate). A hook that wants
 * real-fatal semantics must itself abort/longjmp to a host boundary. */
typedef void (*d2r_process_min_fatal_cb)(uint32_t action, const char *message,
                                         void *user);

/* The policy point. Defaults (zero struct): no create callback (deny), no
 * fatal hook (log + continue). Set during frozen setup only. */
typedef struct d2r_process_min_config {
    d2r_process_min_create_cb create_callback;
    void                     *create_user;
    d2r_process_min_fatal_cb  fatal_hook;
    void                     *fatal_user;
} d2r_process_min_config;

/* Install cfg (copies it). NULL restores the defaults. */
void d2r_process_min_set_config(const d2r_process_min_config *cfg);
/* Copy the current config into *out (out may be NULL to just query nothing). */
void d2r_process_min_get_config(d2r_process_min_config *out);

/* Diagnostic counters (relaxed; diagnostics only). Each CreateProcessA call
 * counts exactly once: create_calls == denied + adopted + failed_parse. */
typedef struct d2r_process_min_stats {
    uint32_t create_calls;     /* every CreateProcessA entry                */
    uint32_t create_denied;    /* default-deny or callback said FALSE       */
    uint32_t create_adopted;   /* callback said TRUE                        */
    uint32_t create_failed_parse; /* bad struct/string pointers             */
    uint32_t fatal_calls;      /* every FatalAppExitA entry                 */
    uint32_t fatal_hooked;     /* delivered to the installed hook           */
    uint32_t fatal_defaulted;  /* logged to stderr and continued            */
    uint32_t flush_calls;      /* FlushInstructionCache entries             */
    uint32_t rpm_calls;        /* ReadProcessMemory entries                 */
    uint32_t rpm_ok;           /* full copy done (incl. zero-byte)          */
    uint32_t rpm_bad_handle;   /* handle != the self pseudo-handle          */
    uint32_t rpm_partial;      /* range not fully accessible                */
} d2r_process_min_stats;

void d2r_process_min_stats_get(d2r_process_min_stats *out);

/* Tests/tools: restore default config, zero the counters. Does not touch
 * the dispatcher registry (use d2r_shim_reset()). */
void d2r_process_min_reset(void);

/* What this module registers. `nargs` is stack DWORDS (x86 import ABI
 * catalogue, metadata/win32-import-contracts.json: CreateProcessA 40 bytes,
 * FatalAppExitA 8, FlushInstructionCache 12, ReadProcessMemory 20); every
 * entry is D2R_CONV_STDCALL. */
typedef struct d2r_process_min_entry {
    const char *dll;   /* "KERNEL32.dll"                                   */
    const char *name;  /* import name, exact case                          */
    uint32_t    nargs;
    d2r_conv    conv;
} d2r_process_min_entry;

const d2r_process_min_entry *d2r_process_min_entries(uint32_t *count);

/* Considered but deliberately NOT registered, and why. Same shape/spirit as
 * d2r_kernel32_process_gap (kernel32_process_adapters.h). */
typedef struct d2r_process_min_deferred {
    const char *dll;
    const char *name;
    const char *reason;
} d2r_process_min_deferred;

const d2r_process_min_deferred *d2r_process_min_deferred_entries(uint32_t *count);

/* Register the four adapters through d2r_register_shim(). Returns 0, or -1
 * when a registration is refused (entries before the failing one stay
 * registered). Idempotent: a second call re-registers the same bodies. */
int d2r_register_kernel32_process_min(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_PROCESS_MIN_H */
