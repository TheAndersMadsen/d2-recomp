/* d2r/gdi32_adapters.h — dispatcher import adapters for the 23 GDI32
 * imports observed in Diablo II 1.14b Game.exe.
 *
 * The bodies live in user32shim.c (d2r_CreateDIBSection, d2r_StretchBlt,
 * ...). Those C functions are NOT guest-ABI entry points: they take host
 * integers and an explicit d2r_memory*. This module decodes the x86
 * __stdcall argument dwords the dispatcher hands to a d2r_shim_fn
 * (`args[i]` = guest stack [ESP+4+4i]) and forwards them, so a lifted
 * `call [IAT slot]` reaches the raw GDI model. Every adapter is registered
 * with its catalogue stack size (metadata/win32-import-contracts.json,
 * all 23 are `stdcall`), so with a contract table installed the dispatcher
 * pops exactly stack_bytes for each call.
 *
 * Registration contract (dispatch.h §"Contract with winshim"):
 *   1. d2r_dispatch_init(mem, ...) first — the adapters use that arena;
 *   2. d2r_register_gdi32() while guest threads are quiescent, before any
 *      guest execution (registration/replacement is not synchronized with
 *      concurrent guest calls).
 * d2r_register_gdi32() also points user32shim at the same arena with
 * d2r_user32_set_memory(); the raw StretchBlt reads pixels through that
 * registration, not through its caller.
 *
 * Scope: argument decoding and result marshaling only. Rendering stays the
 * bounded headless model documented in docs/reversing/USER32.md (8/16/24/32
 * bpp BI_RGB DIB sections, positive-scale SRCCOPY StretchBlt, fixed 8 px
 * character advances, GetPixel == black). GetDC/ReleaseDC are USER32
 * imports and are not registered here. LastError is not set on failure.
 */
#ifndef D2R_GDI32_ADAPTERS_H
#define D2R_GDI32_ADAPTERS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One registered import. `nargs` is the number of stack dwords the
 * adapter consumes (= contract stack_bytes / 4). Always stdcall. */
typedef struct d2r_gdi32_adapter_info {
    const char *dll;   /* "GDI32.dll", as spelled in the import table */
    const char *name;  /* exact import name                           */
    uint32_t    nargs;
} d2r_gdi32_adapter_info;

/* Number of adapters d2r_register_gdi32() installs (23 observed imports). */
uint32_t d2r_gdi32_adapter_count(void);

/* i-th adapter description, NULL when i >= count. Stable storage. */
const d2r_gdi32_adapter_info *d2r_gdi32_adapter_at(uint32_t i);

/* Register all adapters with d2r_register_shim(). Returns 0 when every
 * import registered; -1 (registering nothing) when the dispatcher has no
 * process arena yet, or -1 after a partial failure such as a full shim
 * registry (earlier entries stay registered; d2r_shim_reset() clears them).
 * Calling it again replaces the same registrations. */
int d2r_register_gdi32(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_GDI32_ADAPTERS_H */
