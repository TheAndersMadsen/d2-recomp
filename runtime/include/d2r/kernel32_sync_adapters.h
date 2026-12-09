/* d2r/kernel32_sync_adapters.h — guest-ABI adapters for KERNEL32's
 * synchronization, thread, TLS and Sleep imports.
 *
 * winshim.h implements the native bodies (host pointers, host types); this
 * module is the marshaling layer between those bodies and the dispatcher's
 * import-shim ABI (d2r/dispatch.h: d2r_shim_fn, dword arguments read from
 * the guest stack, result in EAX, stdcall callee pop). Every registered
 * adapter's dword count equals the contract catalogue's stack_bytes / 4
 * (metadata/win32-import-contracts.json; the table is printable with
 * d2r_kernel32_sync_table() so the agreement can be checked mechanically).
 *
 * Guest objects (docs/reversing/adapters/KERNEL32_SYNC.md):
 *   * CRITICAL_SECTION — the guest owns a 24-byte x86 RTL_CRITICAL_SECTION
 *     in the arena; the host primitive (winshim's d2r_critical_section,
 *     112 bytes with an embedded pthread mutex) cannot live there. A
 *     side table maps guest address -> host-allocated entry. The guest
 *     struct's LockCount / RecursionCount / OwningThread fields are
 *     mirrored (XP semantics) for code that inspects them.
 *   * Events — winshim's contract: an arena-resident d2r_event whose
 *     linear address is the HANDLE (d2r_WaitForObject recognizes it by
 *     magic). Storage comes from the process heap. A host registry of
 *     live event handles validates every handle before it is turned into
 *     a host pointer, refcounts opens + in-flight waits, and implements
 *     the named-event namespace (CreateEventA/OpenEventA by name).
 *     The registry also keeps a g_mu-held mirror of each event's
 *     signaled state: registry events must only be signaled, reset and
 *     waited through this module's adapters (other runtime code uses
 *     its own static d2r_events). Wait-all refreshes the mirror under the
 *     real mutex. Its readiness scan has no side effects: it never
 *     consumes a signal before every object
 *     in the set is ready.
 *   * Threads — winshim's CreateThread (one pthread, arena stack + TEB)
 *     entered through the dispatcher's d2r_thread_entry_hook.
 *
 * CloseHandle is NOT registered here (kernel32_files owns that import).
 * Its adapter must offer every handle to d2r_kernel32_sync_close_handle()
 * first and fall back to winshim's d2r_CloseHandle (files, find handles,
 * threads) when this returns -1.
 *
 * Interlocked{Increment,Decrement,Exchange,CompareExchange} are registered
 * using the verified legacy x86 stdcall catalogue contracts (4/4/8/12
 * callee-popped bytes). They share d2r_lock_begin/end with lifted LOCK.
 */
#ifndef D2R_KERNEL32_SYNC_ADAPTERS_H
#define D2R_KERNEL32_SYNC_ADAPTERS_H

#include <stdint.h>

#include "d2r/cpu.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Win32 values used by the adapters (real values). */
#define D2R_ERROR_ALREADY_EXISTS          183u
#define D2R_WAIT_ABANDONED_0              0x00000080u
#define D2R_MAXIMUM_WAIT_OBJECTS          64u
#define D2R_THREAD_PRIORITY_ERROR_RETURN  0x7FFFFFFFu
#define D2R_RTL_CRITICAL_SECTION_SIZE     24u /* x86 guest struct */
#define D2R_EVENT_NAME_MAX                260u /* MAX_PATH, incl. NUL */

/* One registration: import name in KERNEL32.dll, adapter, dword count. */
typedef struct d2r_kernel32_sync_entry {
    const char *name;
    d2r_shim_fn fn;
    uint32_t    nargs;
    d2r_conv    conv;
} d2r_kernel32_sync_entry;

/* Register every entry of d2r_kernel32_sync_table() for "KERNEL32.dll"
 * with d2r_register_shim. Process setup only: call after
 * d2r_dispatch_init and before any guest thread runs (the dispatcher's
 * registry is frozen during guest execution). Returns the number of
 * registrations, or -1 if any registration failed. */
int d2r_register_kernel32_sync(void);

/* The registration table (static storage) and its length. */
const d2r_kernel32_sync_entry *d2r_kernel32_sync_table(uint32_t *count);

/* CloseHandle cooperation for the kernel32_files owner:
 *    1  handle was a sync handle and is now closed;
 *    0  (never returned today; reserved for a failing close);
 *   -1  not a handle this module owns — try the next owner. */
int d2r_kernel32_sync_close_handle(uint32_t handle);
/* Nonzero if `handle` is a live event handle created/opened here. */
int d2r_kernel32_sync_owns_handle(uint32_t handle);
/* Non-consuming readiness probe of a registered event (host-side; for
 * tests and diagnostics). Returns 1 signaled, 0 not signaled, -1 when
 * the value is not a registered event handle. Reads the real state under
 * g_mu then the event mutex, refreshing the registry mirror. */
int d2r_kernel32_sync_event_signaled(uint32_t handle);

/* Interlocked bodies in d2r_shim_fn shape (args[0] = guest LONG*). They
 * run inside the CPU's LOCK bracket (d2r_lock_begin/end), so they are
 * atomic with respect to lifted LOCK-prefixed instructions. */
uint32_t d2r_k32sync_InterlockedIncrement(d2r_cpu *c, const uint32_t *args);
uint32_t d2r_k32sync_InterlockedDecrement(d2r_cpu *c, const uint32_t *args);
uint32_t d2r_k32sync_InterlockedExchange(d2r_cpu *c, const uint32_t *args);
uint32_t d2r_k32sync_InterlockedCompareExchange(d2r_cpu *c,
                                                const uint32_t *args);

/* Diagnostics: Win32-undefined usage the adapters tolerated. */
typedef struct d2r_kernel32_sync_stats {
    uint64_t cs_live;           /* guest CRITICAL_SECTIONs with an entry  */
    uint64_t cs_lazy_inits;     /* Enter on a never-initialized section   */
    uint64_t cs_reinit_held;    /* Initialize over a section still held   */
    uint64_t cs_leave_unowned;  /* Leave by a thread not owning it        */
    uint64_t events_live;       /* event objects not yet destroyed        */
    uint64_t wait_polls;        /* WaitForMultipleObjects polling rounds  */
    uint64_t wait_all_restarts; /* wait-all acquisitions lost to a racer  */
} d2r_kernel32_sync_stats;
d2r_kernel32_sync_stats d2r_kernel32_sync_get_stats(void);

/* Host/test teardown: destroy every critical-section entry and event
 * (events are returned to the process heap of the arena they came from).
 * Requires that no guest thread is running or blocked in these APIs and
 * that the arena is still alive. */
void d2r_kernel32_sync_reset(void);

/* Nonzero if the calling thread currently holds any guest CRITICAL_SECTION.
 * Used by runtime pause/checkpoint barriers to avoid parking inside a lock. */
int d2r_k32sync_thread_holds_cs(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_SYNC_ADAPTERS_H */
