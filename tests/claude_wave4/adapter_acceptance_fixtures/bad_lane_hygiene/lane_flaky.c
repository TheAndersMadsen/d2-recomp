/* BAD: not replayable. The second call registers a different set; also one
 * registration exceeds D2R_SHIM_MAX_ARGS and is refused by the dispatcher. */
#include "fx_common.h"

static uint32_t shim_ret(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }

void d2r_register_kernel32_process(void) {
    static int calls;
    d2r_register_shim("KERNEL32.dll", "Sleep", shim_ret, 1, D2R_CONV_STDCALL);
    if (calls++) d2r_register_shim("KERNEL32.dll", "GetTickCount", shim_ret, 0, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "ExitThread", shim_ret, 17, D2R_CONV_STDCALL);
}
