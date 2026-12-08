#ifndef D2R_IMPORT_GAP_ADAPTERS_H
#define D2R_IMPORT_GAP_ADAPTERS_H
#include "d2r/dispatch.h"
typedef struct d2r_import_gap_entry {
    const char *name;
    d2r_shim_fn fn;
    uint32_t nargs;
    d2r_conv conv;
    const char *reason;   /* why this takeover exists / its bring-up
                           * contract (HLE_AUDIT rule 1: data, not prose) */
    d2r_shim_level level; /* declared body grade (HLE_AUDIT P3#6): full,
                           * or stub for the deliberately-unavailable rows */
} d2r_import_gap_entry;
const d2r_import_gap_entry *d2r_import_gap_table(uint32_t *count);
int d2r_register_import_gap(void);
#endif
