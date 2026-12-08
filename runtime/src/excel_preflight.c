#include "d2r/excel_preflight.h"
#include <string.h>

int d2r_excel_preflight(const d2r_excel_parsed_input *parsed,
    const d2r_excel_schema_input *schema, d2r_excel_bin *out,
    d2r_excel_error *error) {
    d2r_excel_error local = {D2R_EXCEL_ARGUMENT, SIZE_MAX, SIZE_MAX};
    d2r_excel_linkers *linkers = NULL;
    if (out) memset(out, 0, sizeof(*out));
    if (!out || !parsed || !schema || !parsed->data || !parsed->size ||
        parsed->size > D2R_EXCEL_PARSED_MAX_BYTES || !parsed->columns ||
        parsed->columns > D2R_EXCEL_PARSED_MAX_COLUMNS ||
        parsed->rows > D2R_EXCEL_PARSED_MAX_ROWS || !schema->schema.stride ||
        schema->schema.column_count > D2R_EXCEL_SCHEMA_MAX_COLUMNS ||
        (schema->schema.column_count && !schema->schema.columns)) goto done;
    for (size_t i = 0; i < schema->schema.column_count; ++i) {
        if (schema->schema.columns[i].type == 22) {
            local.status = D2R_EXCEL_UNSUPPORTED;
            local.column = i;
            goto done;
        }
    }
    linkers = d2r_excel_linkers_create();
    if (!linkers) { local.status = D2R_EXCEL_MEMORY; goto done; }
    d2r_excel_callbacks callbacks = {0};
    callbacks.context = linkers;
    callbacks.register_link = d2r_excel_linkers_register;
    callbacks.resolve_link = d2r_excel_linkers_resolve;
    d2r_excel_compile_source_order(&schema->schema, parsed->data, parsed->size,
                                   &callbacks, out, &local);
    /* Defensive count check; accepted bridge inputs never trigger this. */
    if (local.status == D2R_EXCEL_OK && out->count != parsed->rows) {
        d2r_excel_bin_free(out);
        local.status = D2R_EXCEL_FORMAT;
        local.row = local.column = SIZE_MAX;
    }
done:
    d2r_excel_linkers_free(linkers);
    if (error) *error = local;
    return local.status;
}
