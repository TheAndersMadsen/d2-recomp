/* BAD: PtInRect registered with 2 dwords (RECT*, POINT counted as one). The
 * by-value POINT is 8 bytes: 12 stack bytes = 3 dwords. */
#include "fx_common.h"

static uint32_t shim_PtInRect(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return a[0] != 0;
}
static uint32_t shim_GetCursorPos(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_put32(a[0], 1);
    fx_put32(a[0] + 4, 2);
    return 1;
}

void d2r_register_user32(void) {
    d2r_register_shim("USER32.dll", "PtInRect", shim_PtInRect, 2, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "GetCursorPos", shim_GetCursorPos, 1, D2R_CONV_STDCALL);
}
