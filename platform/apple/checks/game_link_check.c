#include "d2r/dispatch.h"
#include <stdio.h>
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;
int main(void) {
    if (!g_d2r_target_count || !g_d2r_import_contract_count) return 1;
    /* Force actual archive members into the native link without entering any
     * guest target, mapping a PE or interpreting an instruction. */
    const volatile void *targets = g_d2r_targets;
    const volatile void *contracts = g_d2r_import_contracts;
    if (!targets || !contracts) return 1;
    printf("apple translated archive: PASS (%u targets, %u import contracts; native linkage only)\n",
           g_d2r_target_count, g_d2r_import_contract_count);
    return 0;
}
