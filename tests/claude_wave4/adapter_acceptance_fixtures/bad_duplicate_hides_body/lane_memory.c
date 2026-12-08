/* BAD: GetSystemInfo overruns its 36-byte struct. The duplicate in the later
 * kernel32_process lane is correct and wins the registry, so a winner-only
 * layout test would miss this body. */
#include "fx_common.h"

static uint32_t shim_GetSystemInfo(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_zero(a[0], 40);
    fx_put32(a[0] + 4, 4096);
    fx_put32(a[0] + 20, 1);
    fx_put32(a[0] + 28, 0x10000);
    return 0;
}

void d2r_register_kernel32_memory(void) {
    d2r_register_shim("KERNEL32.dll", "GetSystemInfo", shim_GetSystemInfo, 1, D2R_CONV_STDCALL);
}
