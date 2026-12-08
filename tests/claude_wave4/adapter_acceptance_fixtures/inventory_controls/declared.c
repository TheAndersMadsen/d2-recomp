/* Independently authored inventory-only controls. Registered ABI is stable;
 * the exported declaration count can legitimately disagree, including zero. */
#include <stdlib.h>
#include "d2r/dispatch.h"
#include "d2r/kernel32_files_adapters.h"

static uint32_t d2r_inventory_noop(d2r_cpu *cpu, const uint32_t *args) {
    (void)cpu;
    (void)args;
    return 0;
}

const d2r_k32f_binding *d2r_kernel32_files_bindings(uint32_t *count) {
    static const d2r_k32f_binding entries[] = {{"Sleep", 1}, {"GetCurrentThread", 0}};
    const char *mode = getenv("D2R_INVENTORY_COUNT");
    *count = mode && mode[0] == '0' ? 0 : mode && mode[0] == '1' ? 1 : 2;
    return entries;
}

int d2r_register_kernel32_files(void) {
    d2r_register_shim("KERNEL32.dll", "Sleep", d2r_inventory_noop, 1, D2R_CONV_STDCALL);
    d2r_register_shim("KERNEL32.dll", "GetCurrentThread", d2r_inventory_noop, 0, D2R_CONV_STDCALL);
    return 0;
}
