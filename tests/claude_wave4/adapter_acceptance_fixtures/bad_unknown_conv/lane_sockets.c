/* CONTROL (clean): the same ordinal-registration shape for WS2_32 #9, whose
 * catalogue row is verified stdcall / 4 bytes (htons). It must bind and pass
 * in the same build, proving the unknown-convention detector reads the
 * contract content rather than rejecting ordinals wholesale. */
#include "fx_common.h"

static uint32_t shim_one(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1; }

void d2r_register_socket_stubs(void) {
    d2r_register_shim_ordinal("WS2_32.dll", 9, shim_one, 1, D2R_CONV_STDCALL);
}
