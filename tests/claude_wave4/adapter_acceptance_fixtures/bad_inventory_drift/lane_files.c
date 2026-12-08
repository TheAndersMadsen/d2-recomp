/* BAD: the lane's own declared inventory drifted from what it registers.
 * Declares CloseHandle (never registered) and SetFilePointer with 3 dwords
 * (registered with the contract's 4); registers WriteFile without declaring it. */
#include "fx_common.h"
#include "d2r/kernel32_files_adapters.h"

static uint32_t shim_ret(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }

static const d2r_k32f_binding g_bindings[] = {
    {"CreateFileA", 7}, {"CloseHandle", 1}, {"SetFilePointer", 3}};
const d2r_k32f_binding *d2r_kernel32_files_bindings(uint32_t *count) {
    if (count) *count = 3;
    return g_bindings;
}

int d2r_register_kernel32_files(void) {
    d2r_register_shim("KERNEL32.dll", "CreateFileA", shim_ret, 7, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "SetFilePointer", shim_ret, 4, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "WriteFile", shim_ret, 5, D2R_CONV_STDCALL);
    return 0;
}
