/* BAD: GetTickCount already owned by kernel32_process. */
#include "fx_common.h"

static uint32_t shim_c(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 3; }

void d2r_register_misc(void) {
    d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_c, 0, D2R_CONV_STDCALL);
}
