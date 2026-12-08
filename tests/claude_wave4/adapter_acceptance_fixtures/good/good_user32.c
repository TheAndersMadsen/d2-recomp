/* good fixture lane: user32 — PtInRect is 3 dwords, wsprintfA is cdecl with
 * 2 fixed dwords, wvsprintfA is stdcall with 3. */
#include "fx_common.h"

static uint32_t shim_PtInRect(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    int32_t l = (int32_t)fx_get32(a[0]), t = (int32_t)fx_get32(a[0] + 4);
    int32_t r = (int32_t)fx_get32(a[0] + 8), b = (int32_t)fx_get32(a[0] + 12);
    int32_t x = (int32_t)a[1], y = (int32_t)a[2];
    return x >= l && x < r && y >= t && y < b;
}
static uint32_t shim_SetRect(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    for (uint32_t i = 0; i < 4; i++) fx_put32(a[0] + 4 * i, a[1 + i]);
    return 1;
}
static uint32_t shim_CopyRect(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    for (uint32_t i = 0; i < 4; i++) fx_put32(a[0] + 4 * i, fx_get32(a[1] + 4 * i));
    return 1;
}
static uint32_t shim_GetCursorPos(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_put32(a[0], 320);
    fx_put32(a[0] + 4, 240);
    return 1;
}
static uint32_t stack_arg(void *ctx, uint32_t i) { return d2r_shim_arg((d2r_cpu *)ctx, 2 + i); }
static uint32_t va_arg_at(void *ctx, uint32_t i) { return fx_get32(*(uint32_t *)ctx + 4 * i); }
static uint32_t shim_wsprintfA(d2r_cpu *c, const uint32_t *a) { return fx_format(a[0], a[1], stack_arg, c); }
static uint32_t shim_wvsprintfA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t va = a[2];
    return fx_format(a[0], a[1], va_arg_at, &va);
}

void d2r_register_user32(void) {
    d2r_register_shim("USER32.dll", "PtInRect", shim_PtInRect, 3, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "SetRect", shim_SetRect, 5, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "CopyRect", shim_CopyRect, 2, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "GetCursorPos", shim_GetCursorPos, 1, D2R_CONV_STDCALL);
    d2r_register_shim("USER32.dll", "wsprintfA", shim_wsprintfA, 2, D2R_CONV_CDECL);
    d2r_register_shim("USER32.dll", "wvsprintfA", shim_wvsprintfA, 3, D2R_CONV_STDCALL);
}
