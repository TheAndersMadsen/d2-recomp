#ifndef D2R_EXCEL_SCHEMA_INPUT_H
#define D2R_EXCEL_SCHEMA_INPUT_H
#include "d2r/excel_compile.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Helper policy limits, not original-engine maxima. Byte budget counts all
 * visited 20-byte records (including terminator) plus every name and its NUL.
 * Aliased/repeated names are charged and copied once per descriptor. */
#define D2R_EXCEL_SCHEMA_MAX_COLUMNS 256u
#define D2R_EXCEL_SCHEMA_MAX_NAME 255u
#define D2R_EXCEL_SCHEMA_MAX_BYTES 16384u

typedef struct d2r_excel_schema_arena {
    const uint8_t *data;
    size_t size;
    uint32_t guest_base;
} d2r_excel_schema_arena;

typedef struct d2r_excel_schema_input {
    d2r_excel_schema schema; /* columns/name pointers refer to owned storage */
    d2r_excel_column *owned_columns;
    char *owned_names;
} d2r_excel_schema_input;

/* Decode LE u32 operands at +0 name, +4 type, +8 auxiliary, +12 offset/selector,
 * +16 opaque link identity. Require the documented end/0/0/0/0 terminator,
 * exclude it from schema.column_count, and ignore subsequent arena bytes.
 * Empty schemas are allowed; nonterminal names must be nonempty. stride is
 * supplied explicitly and must be nonzero. No field widths/types/slot targets
 * are interpreted: compiler validation remains required before use.
 * Caller supplies a valid immutable readable host span, stable for the call;
 * no concurrent writes, and out must not alias arena metadata or backing bytes.
 * Span must fit in guest [0,2^32). Guest zero is an address if within the span.
 * No guest pointer casts, dereferences of link identities, callbacks or writes.
 * Return OK, ARGUMENT (bad span/output/stride), FORMAT (bounds/layout/limits),
 * or MEMORY. On every failure out is zero, if non-NULL. Release old output
 * before reuse. Success owns independent copies; do not shallow-copy ownership.
 */
int d2r_excel_schema_to_input(const d2r_excel_schema_arena *,
    uint32_t descriptor_address, uint32_t stride, d2r_excel_schema_input *out);
/* Safe on NULL/zero and repeated release; clears all fields. */
void d2r_excel_schema_input_free(d2r_excel_schema_input *);
#ifdef __cplusplus
}
#endif
#endif
