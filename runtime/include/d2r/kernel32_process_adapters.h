/* d2r/kernel32_process_adapters.h — guest import adapters for the KERNEL32 /
 * WINMM process, version and time surface.
 *
 * winshim.h declares the native bodies (`d2r_GetTickCount(void)`, ...) with
 * host-shaped signatures: host pointers, a leading d2r_memory *, 64-bit
 * out-parameters through int64_t *, void returns. A lifted caller reaches
 * none of those. It pushes N dwords, calls through a synthetic IAT thunk and
 * expects the result in EAX. The adapters in kernel32_process_adapters.c
 * bind the two, one d2r_shim_fn per import, and register each with
 * d2r_register_shim() under the stack width the x86 import ABI catalogue
 * (metadata/win32-import-contracts.json) records for it.
 *
 * Being declared here, or having a d2r_ body in winshim.h, is NOT coverage.
 * An import is covered only when it is registered AND the dispatcher binds it
 * against its contract. d2r_kernel32_process_entries() lists exactly what
 * this module registers; d2r_kernel32_process_unavailable() lists the
 * process-related imports no lane registers (they stay unbound, so the
 * dispatcher traps loudly with the import name and caller).
 *
 * Threading: like every d2r_register_shim() user, call this during frozen
 * process setup — after d2r_dispatch_init and before any guest thread runs.
 * The exit hook is set in the same phase. Nothing here is a Win32 header
 * type; every guest pointer is a 32-bit linear address in the d2r_memory
 * arena and is accessed through the guarded load/store API. Structures that
 * cross 2^32 are rejected through the CPU trap hook before field addresses
 * can wrap; other access violations use the arena trap hook.
 */
#ifndef D2R_KERNEL32_PROCESS_ADAPTERS_H
#define D2R_KERNEL32_PROCESS_ADAPTERS_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Register every adapter in d2r_kernel32_process_entries() through
 * d2r_register_shim(). Returns 0, or -1 when a registration is refused (the
 * dispatcher registry is full); entries before the failing one stay
 * registered. QueryPerformanceCounter preserves winshim's monotonic time
 * basis; registration never resets the clock. Idempotent for the registry:
 * a second call re-registers the same bodies. */
int d2r_register_kernel32_process(void);

/* What this module registers. `nargs` is the number of stack DWORDS the
 * adapter reads (== stack_bytes / 4 in the catalogue, not the C parameter
 * count); every entry is D2R_CONV_STDCALL. */
typedef struct d2r_kernel32_process_entry {
    const char *dll;   /* "KERNEL32.dll" / "WINMM.dll"                       */
    const char *name;  /* import name, exact case                            */
    uint32_t    nargs;
    d2r_conv    conv;
} d2r_kernel32_process_entry;

const d2r_kernel32_process_entry *d2r_kernel32_process_entries(uint32_t *count);

/* Process-related imports of Game.exe 1.14b that NO adapter lane registers,
 * and why. Calling one traps in the dispatcher ("has no registered shim").
 * Imports a sibling lane owns are not listed here even though this lane does
 * not register them (e.g. GetThreadPriority: kernel32_sync). */
typedef struct d2r_kernel32_process_gap {
    const char *dll;
    const char *name;
    const char *reason;
} d2r_kernel32_process_gap;

const d2r_kernel32_process_gap *d2r_kernel32_process_unavailable(uint32_t *count);

/* ---- process exit -------------------------------------------------------- */

/* Opt-in cooperative contract: a CPU explicitly bound to a certified guest
 * session publishes its first exit code and returns for guarded C unwind.
 * It does not invoke the legacy hook or change the legacy global request.
 * Query d2r_guest_exit_code(session, ...). Binding all CPUs and retaining the
 * session through quiescence are host obligations; worker adoption is pending.
 * Only ExitProcess/TerminateProcess are certified; other imports remain gated.
 *
 * ExitProcess / TerminateProcess(self) do not return on Windows. The adapter
 * records the request, then calls the hook. The hook MUST NOT return (end the
 * process, or longjmp/unwind out of the guest to the host shell). If it does
 * return, the adapter raises d2r_trap("...hook returned...") because the
 * guest cannot legally continue. With no hook installed the default is
 * fflush(NULL); exit(code & 0xFF): the host process ends, as ExitProcess
 * would end the original one (POSIX exit status is 8 bits). Platform shells
 * that need an orderly shutdown (window teardown, joining workers) must
 * install a hook. NULL restores the default. */
typedef void (*d2r_process_exit_fn)(uint32_t exit_code, void *user);
void d2r_kernel32_process_set_exit_hook(d2r_process_exit_fn fn, void *user);

/* 1 once ExitProcess or TerminateProcess(self) was called (storing the code in
 * *exit_code when non-NULL); 0 otherwise. */
int d2r_kernel32_process_exit_requested(uint32_t *exit_code);

/* Tests/tools: clear the exit hook and the recorded exit request. Does not
 * touch the dispatcher registry (use d2r_shim_reset()). */
void d2r_kernel32_process_reset(void);

/* Constants of the answers given (kept here so tests and docs cannot drift
 * from the code). SYSTEM_INFO's wProcessorLevel/wProcessorRevision were once
 * patched here to match cpu.c's d2r_cpuid() leaf 1 EAX 0x633 (family 6, model
 * 3, stepping 3); GetSystemInfo is now registered only by
 * kernel32_memory_adapters.c, which reports winshim's raw values (5 / 0) —
 * see docs/reversing/adapters/KERNEL32_PROCESS.md, "Single ownership". */
#define D2R_K32P_STILL_ACTIVE       259u    /* GetExitCodeProcess(self)       */

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_PROCESS_ADAPTERS_H */
