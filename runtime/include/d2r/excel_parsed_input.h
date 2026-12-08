#ifndef D2R_EXCEL_PARSED_INPUT_H
#define D2R_EXCEL_PARSED_INPUT_H
#include <stddef.h>
#include <stdint.h>
#include "d2r/excel_compile.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Deliberately bounded bridge, not a replacement parser or guest binding.
 * The recovered parser permits at most 280 columns. Other caps are this
 * helper's acceptance limits, not claims about the original engine. */
#define D2R_EXCEL_PARSED_MAX_COLUMNS 280u
#define D2R_EXCEL_PARSED_MAX_ROWS 4096u
#define D2R_EXCEL_PARSED_MAX_CELL 4096u
#define D2R_EXCEL_PARSED_MAX_BYTES 1048576u

typedef struct d2r_excel_parsed_arena {
    const uint8_t *data; /* caller-owned, readable size bytes, stable during call */
    size_t size;
    uint32_t guest_base; /* guest addresses translate only within this span */
} d2r_excel_parsed_arena;

typedef struct d2r_excel_parsed_input {
    char *data; /* malloc-owned canonical TSV, plus a convenience terminal NUL */
    size_t size; /* excludes terminal NUL; pass this to compile_source_order */
    uint32_t rows, columns;
} d2r_excel_parsed_input;

/* Decode four LE u32s at object_address: header +0, rows +4, row count +8,
 * column count +12. Require contiguous header/rows with exactly column-count
 * NUL-terminated cells followed by LF per line. No pointer is cast from guest
 * memory. No writes to the arena, callbacks, schema loading or compilation.
 * Preserve header order and empty cells, including blank data rows. Reject
 * empty/ASCII-case-duplicate headers, quotes, TAB/CR/LF inside cells and exact
 * first-cell "Expansion" (the raw compiler would filter it again).
 * Counts delimit the live rows: allocation tails may contain stale bytes from
 * original parser compaction and are deliberately not reinterpreted as rows.
 * Header must end precisely at the row pointer. Zero rows are supported.
 * Numeric/schema validation remains the existing compiler's job; use disposable
 * host linkers for preflight before any future side-effecting compile. A custom
 * filter_row callback can change rows and is outside this bridge's guarantee.
 * Return D2R_EXCEL_OK, ARGUMENT (bad arena), FORMAT (layout/canonicalization or
 * bounds/caps), or MEMORY. On failure *out is zero. Release old output before
 * reuse. out must not alias the arena or its descriptor. Caller supplies a valid
 * host span and keeps it immutable for this call (no concurrent guest writes).
 */
int d2r_excel_parsed_to_input(const d2r_excel_parsed_arena *,
                            uint32_t object_address, d2r_excel_parsed_input *out);
/* Safe on NULL/zero; frees host data only and clears the result. */
void d2r_excel_parsed_input_free(d2r_excel_parsed_input *);

#ifdef __cplusplus
}
#endif
#endif
