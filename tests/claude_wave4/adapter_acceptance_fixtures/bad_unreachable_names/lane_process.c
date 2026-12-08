/* BAD: spellings that can never match a PE import: wrong case, typo, DLL
 * without the .dll suffix. All three leave the real import unbound. */
#include "fx_common.h"

static uint32_t shim_zero(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }

void d2r_register_kernel32_process(void) {
    d2r_register_shim("KERNEL32.dll", "GetTickcount", shim_zero, 0, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "getTickCount", shim_zero, 0, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32", "Sleep", shim_zero, 1, D2R_CONV_STDCALL);
}
