#ifndef D2R_EXCEL_PREFLIGHT_H
#define D2R_EXCEL_PREFLIGHT_H
#include "d2r/excel_parsed_input.h"
#include "d2r/excel_schema_input.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Standalone scratch compilability check of successful, unmodified outputs of
 * parsed_to_input and schema_to_input. Borrow inputs immutably for this call;
 * their backing allocations must remain readable, and out/error must not alias
 * inputs or each other. This is not a validator for forged host pointers.
 *
 * Each call creates and unconditionally destroys its own empty host linkers.
 * Source-header registration order and all already-filtered rows are preserved;
 * no custom missing/filter/guest callback is accepted. Type 22 is rejected even
 * with an absent header or zero rows; other unsupported types/operands follow
 * compile_source_order policy. Host linker failures retain compiler CALLBACK
 * status (including allocation failure inside a linker callback).
 *
 * OK means compilable within that scratch subset ONLY. Missing references may
 * compile to all-ones IDs. IDs/bytes do not predict pre-existing linker state,
 * cross-table resolution, guest callbacks, or original-engine equivalence.
 * No guest reads/writes, runtime registration, or persistent state occur here.
 *
 * out is required: success publishes disposable malloc-owned scratch bytes,
 * released with d2r_excel_bin_free. Failure publishes zero output. Release old
 * output before reuse; never shallow-copy ownership. Inputs remain caller-owned.
 * error is optional; wrapper errors use SIZE_MAX row/column except type 22
 * (schema column reported); compiler diagnostics otherwise pass through.
 */
int d2r_excel_preflight(const d2r_excel_parsed_input *,
    const d2r_excel_schema_input *, d2r_excel_bin *out, d2r_excel_error *error);
#ifdef __cplusplus
}
#endif
#endif
