/* BAD: lazy registration. The body registers another import while guest code
 * runs; the dispatcher contract requires registration before guest threads. */
#include "fx_common.h"

static uint32_t shim_Sleep(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }
static uint32_t shim_GetSystemInfo(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_zero(a[0], 36);
    fx_put32(a[0] + 4, 4096);
    fx_put32(a[0] + 20, 1);
    fx_put32(a[0] + 28, 0x10000);
    d2r_register_shim("KERNEL32.dll", "Sleep", shim_Sleep, 1, D2R_CONV_STDCALL);
    return 0;
}

void d2r_register_kernel32_memory(void) {
    d2r_register_shim("KERNEL32.dll", "GetSystemInfo", shim_GetSystemInfo, 1, D2R_CONV_STDCALL);
}
