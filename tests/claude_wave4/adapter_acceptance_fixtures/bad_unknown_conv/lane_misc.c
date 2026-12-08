/* BAD: registration for an import whose calling convention is not verified.
 * DSOUND #1 is observed only by ordinal; the catalogue binds it to no symbol
 * and no convention (`unknown`). Guessing stdcall/1 is not allowed. */
#include "fx_common.h"

static uint32_t shim_one(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1; }

void d2r_register_misc(void) {
    d2r_register_shim_ordinal("DSOUND.dll", 1, shim_one, 1, D2R_CONV_STDCALL);
}
