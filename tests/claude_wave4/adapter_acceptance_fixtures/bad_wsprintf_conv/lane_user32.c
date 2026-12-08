/* BAD: wsprintfA is cdecl varargs (caller pops) but registered stdcall, and
 * the stdcall wvsprintfA is registered cdecl. */
#include "fx_common.h"

static uint32_t shim_stub(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0;
}

void d2r_register_user32(void) {
    d2r_register_shim("USER32.dll", "wsprintfA", shim_stub, 2, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "wvsprintfA", shim_stub, 3, D2R_CONV_CDECL);
}
