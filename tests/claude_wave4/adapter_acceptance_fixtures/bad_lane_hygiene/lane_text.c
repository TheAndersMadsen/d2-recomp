/* BAD: kernel32_text binds a USER32 import (warning only: wrong lane DLL). */
#include "fx_common.h"

static uint32_t shim_SetCursorPos(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1; }

void d2r_register_kernel32_text(void) {
    d2r_register_shim("USER32.dll", "SetCursorPos", shim_SetCursorPos, 2, D2R_CONV_STDCALL);
}
