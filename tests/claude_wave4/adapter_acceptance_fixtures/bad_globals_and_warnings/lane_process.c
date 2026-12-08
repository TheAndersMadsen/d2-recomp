/* BAD: a file-scope guest cpu pointer (breaks multi-thread guests) and a
 * compiler warning. */
#include "fx_common.h"

static d2r_cpu *g_cpu;

static uint32_t shim_GetTickCount(d2r_cpu *c, const uint32_t *a) {
    int unused;
    (void)a;
    g_cpu = c;
    return 1;
}

void d2r_register_kernel32_process(void) {
    d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_GetTickCount, 0, D2R_CONV_STDCALL);
}
