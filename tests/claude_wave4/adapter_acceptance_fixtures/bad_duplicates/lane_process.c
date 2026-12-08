/* BAD: Sleep is bound twice in one lane with different bodies. */
#include "fx_common.h"

static uint32_t shim_a(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1; }
static uint32_t shim_b(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 2; }

void d2r_register_kernel32_process(void) {
    d2r_register_shim("KERNEL32.dll", "Sleep", shim_a, 1, D2R_CONV_STDCALL);
    d2r_register_shim("kernel32.dll", "Sleep", shim_b, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_a, 0, D2R_CONV_STDCALL);
}
