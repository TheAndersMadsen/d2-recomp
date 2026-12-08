/* good fixture lane: kernel32_files — original arities 7 / 5 / 1. */
#include "fx_common.h"
#include "d2r/kernel32_files_adapters.h"

static uint32_t shim_CreateFileA(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0xFFFFFFFFu; }
static uint32_t shim_ReadFile(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }
static uint32_t shim_CloseHandle(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1; }

/* declared inventory (same shape as the real adapter header); must match the
 * registrations below */
static const d2r_k32f_binding g_bindings[] = {{"CreateFileA", 7}, {"ReadFile", 5}, {"CloseHandle", 1}};
const d2r_k32f_binding *d2r_kernel32_files_bindings(uint32_t *count) {
    if (count) *count = 3;
    return g_bindings;
}

int d2r_register_kernel32_files(void) {
    int rc = 0;
    rc |= d2r_register_shim("KERNEL32.dll", "CreateFileA", shim_CreateFileA, 7, D2R_CONV_STDCALL);
    rc |= d2r_register_shim("KERNEL32.dll", "ReadFile", shim_ReadFile, 5, D2R_CONV_STDCALL);
    rc |= d2r_register_shim("KERNEL32.dll", "CloseHandle", shim_CloseHandle, 1, D2R_CONV_STDCALL);
    return rc;
}
