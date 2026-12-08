/* d2r/user32_adapters.h — guest import adapters: USER32.dll -> user32shim.
 *
 * Bridges the dispatcher's shim ABI (d2r_shim_fn: raw guest stack dwords,
 * result in EAX) onto the d2r_* USER32 bodies in user32shim.c, and supplies
 * the strong d2r_call_guest_wndproc() that user32shim declares weak, so
 * DispatchMessageA / SendMessageA / CreateWindowExA / DestroyWindow /
 * CallWindowProcA / WM_TIMER TIMERPROCs run LIFTED guest callbacks.
 *
 * Registration contract (d2r/dispatch.h §3):
 *   * call d2r_register_user32() during frozen process setup — after
 *     d2r_dispatch_init(), before the first guest thread runs; registration
 *     is not serialized against guest execution;
 *   * every catalogued entry uses the stack_bytes and convention of
 *     metadata/win32-import-contracts.json (62 observed 1.14b USER32
 *     imports): stdcall nargs = stack_bytes / 4 (PtInRect = 3 dwords:
 *     RECT* + by-value POINT), wsprintfA = cdecl with 2 fixed dwords and
 *     no callee pop;
 *   * registration is ABI wiring only. It does not make the user32shim
 *     bodies semantically complete (see docs/reversing/USER32.md and
 *     docs/reversing/adapters/USER32_ADAPTERS.md for deviations).
 *
 * Guest callback contract (d2r_call_guest_wndproc):
 *   * runs on d2r_current_cpu() — the guest context of the shim currently
 *     executing on this thread — through d2r_call_guest(), which pushes
 *     (hwnd, msg, wparam, lparam) right-to-left plus a sentinel return
 *     address BELOW the active import frame, so nested callbacks never
 *     clobber the caller's arguments; ESP is restored afterwards and the
 *     dispatcher's sentinel check traps on a callee that did not return;
 *   * outside guest context (no current cpu) it traps and returns 0 —
 *     there is no context whose stack the callback could run on;
 *   * TIMERPROCs share the 4-dword stdcall layout
 *     (hwnd, WM_TIMER, idEvent, dwTime) and go through the same hook.
 */
#ifndef D2R_USER32_ADAPTERS_H
#define D2R_USER32_ADAPTERS_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One adapter-table row (exposed for tests and the coverage doc). */
typedef struct d2r_user32_adapter {
    const char  *name;      /* exact import name, DLL is "USER32.dll"   */
    d2r_shim_fn  fn;
    uint8_t      nargs;     /* stack dwords (stdcall) / fixed (cdecl)   */
    uint8_t      conv;      /* d2r_conv                                 */
} d2r_user32_adapter;

/* The catalogued table (every USER32 import of the observed 1.14b
 * Game.exe with a user32shim body). *count receives the row count. */
const d2r_user32_adapter *d2r_user32_adapter_table(uint32_t *count);

/* Register every catalogued row with d2r_register_shim("USER32.dll", ...).
 * Returns the number registered, or -1 if any registration failed. */
int d2r_register_user32(void);

/* Uncatalogued extras (SetTimer, KillTimer, PostMessageA, CallWindowProcA,
 * Get/SetWindowLongA, ...): standard SDK WINAPI shapes that 1.14b Game.exe
 * does not import. With a contract catalogue installed the dispatcher traps
 * if an image imports one without a contract, so registering them never
 * silently guesses an ABI. Returns the count or -1. */
const d2r_user32_adapter *d2r_user32_adapter_extra_table(uint32_t *count);
int d2r_register_user32_extras(void);

/* Diagnostics (tests): guest callbacks invoked through the hook, and
 * callbacks refused because no guest context was current. */
typedef struct d2r_user32_adapter_stats {
    uint64_t callbacks;
    uint64_t refused;
    uint32_t max_depth;     /* deepest nesting of guest callbacks seen */
} d2r_user32_adapter_stats;
d2r_user32_adapter_stats d2r_user32_adapter_get_stats(void);
void d2r_user32_adapter_reset_stats(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_USER32_ADAPTERS_H */
