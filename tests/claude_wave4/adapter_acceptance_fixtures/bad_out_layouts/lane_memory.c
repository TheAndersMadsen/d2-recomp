/* BAD guest-pointer layouts: overrun, underrun, missing size field. */
#include "fx_common.h"

/* writes 40 bytes into a 36-byte SYSTEM_INFO */
static uint32_t shim_GetSystemInfo(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_zero(a[0], 40);
    fx_put32(a[0] + 4, 4096);
    fx_put32(a[0] + 20, 1);
    fx_put32(a[0] + 28, 0x10000);
    return 0;
}
/* forgets dwLength (the in/out size field) */
static uint32_t shim_GlobalMemoryStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    fx_zero(a[0], 32);
    fx_put32(a[0] + 4, 37);
    fx_put32(a[0] + 8, 0x40000000u);
    return 0;
}
/* fills the struct from the wrong base: starts 4 bytes early */
static uint32_t shim_VirtualQuery(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t p = a[1] - 4u;
    fx_zero(p, 28);
    fx_put32(p + 4, a[0] & ~0xFFFu);
    fx_put32(p + 16, 0x1000);
    fx_put32(p + 20, 0x1000);
    fx_put32(p + 24, 4);
    return 28;
}

void d2r_register_kernel32_memory(void) {
    d2r_register_shim("KERNEL32.dll", "GetSystemInfo", shim_GetSystemInfo, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "GlobalMemoryStatus", shim_GlobalMemoryStatus, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "VirtualQuery", shim_VirtualQuery, 3, D2R_CONV_STDCALL);
}
