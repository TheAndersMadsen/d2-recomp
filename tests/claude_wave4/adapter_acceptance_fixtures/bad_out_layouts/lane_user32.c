/* BAD: PtInRect treats the right/bottom edge as inside (it is exclusive);
 * wsprintfA writes a trailing byte past the formatted string; GetCursorPos
 * writes 16 bytes into a 8-byte POINT. */
#include "fx_common.h"

static uint32_t shim_PtInRect(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    int32_t l = (int32_t)fx_get32(a[0]), t = (int32_t)fx_get32(a[0] + 4);
    int32_t r = (int32_t)fx_get32(a[0] + 8), b = (int32_t)fx_get32(a[0] + 12);
    int32_t x = (int32_t)a[1], y = (int32_t)a[2];
    return x >= l && x <= r && y >= t && y <= b;
}
static uint32_t shim_GetCursorPos(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_zero(a[0], 16);
    return 1;
}
static uint32_t stack_arg(void *ctx, uint32_t i) { return d2r_shim_arg((d2r_cpu *)ctx, 2 + i); }
static uint32_t shim_wsprintfA(d2r_cpu *c, const uint32_t *a) {
    uint32_t n = fx_format(a[0], a[1], stack_arg, c);
    fx_put8(a[0] + n + 1, 0);
    return n;
}

void d2r_register_user32(void) {
    d2r_register_shim("USER32.dll", "PtInRect", shim_PtInRect, 3, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "GetCursorPos", shim_GetCursorPos, 1, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "wsprintfA", shim_wsprintfA, 2, D2R_CONV_CDECL);
}
