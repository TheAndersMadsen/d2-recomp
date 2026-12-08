/* good fixture lane: kernel32_memory (3 imports, correct ABI and layouts). */
#include "fx_common.h"

static uint32_t shim_GetProcessHeap(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0x00500000u;
}
static uint32_t shim_GetSystemInfo(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t p = a[0];
    fx_zero(p, 36);
    fx_put32(p + 4, 4096);          /* dwPageSize */
    fx_put32(p + 8, 0x00010000u);   /* lpMinimumApplicationAddress */
    fx_put32(p + 12, 0x7FFEFFFFu);  /* lpMaximumApplicationAddress */
    fx_put32(p + 16, 1);            /* dwActiveProcessorMask */
    fx_put32(p + 20, 1);            /* dwNumberOfProcessors */
    fx_put32(p + 24, 586);          /* dwProcessorType */
    fx_put32(p + 28, 0x10000);      /* dwAllocationGranularity */
    return 0;
}
static uint32_t shim_GlobalMemoryStatus(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t p = a[0];
    fx_zero(p, 32);
    fx_put32(p, 32);                /* dwLength */
    fx_put32(p + 4, 37);            /* dwMemoryLoad */
    fx_put32(p + 8, 0x40000000u);   /* dwTotalPhys */
    return 0;
}
static uint32_t shim_VirtualQuery(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (a[2] < 28) return 0;
    uint32_t p = a[1];
    fx_zero(p, 28);
    fx_put32(p, a[0] & ~0xFFFu);    /* BaseAddress */
    fx_put32(p + 4, a[0] & ~0xFFFu);
    fx_put32(p + 8, 4);
    fx_put32(p + 12, 0x1000);       /* RegionSize */
    fx_put32(p + 16, 0x1000);       /* MEM_COMMIT */
    fx_put32(p + 20, 4);
    fx_put32(p + 24, 0x20000);      /* MEM_PRIVATE */
    return 28;
}

void d2r_register_kernel32_memory(void) {
    d2r_register_shim("KERNEL32.dll", "GetProcessHeap", shim_GetProcessHeap, 0, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "GetSystemInfo", shim_GetSystemInfo, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "GlobalMemoryStatus", shim_GlobalMemoryStatus, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "VirtualQuery", shim_VirtualQuery, 3, D2R_CONV_STDCALL);
}
