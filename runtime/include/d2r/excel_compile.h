/* d2r/excel_compile.h — schema-driven Diablo II excel .txt → .bin compiler.
 *
 * Reimplements the D2Common table compiler recovered from Game.exe 1.14d
 * (compile driver 0x006122F0, record compiler 0x006BD780, cache writer
 * 0x006121F0 — docs/fleet/D2COMMON_SCHEMA.md). Output layout is the wave-44
 * corrected one (docs/research/formats.md §7): one u32 record count, then
 * count × stride bytes. No record-length header exists.
 *
 * Column semantics (each verified byte-exact against the 36 real 1.14b
 * reference payloads; see docs/fleet/EXCEL_COMPILE.md):
 *
 *   type 1   inline string, width = aux+1 bytes incl. NUL, NUL-padded
 *   type 2/8 decimal integer, 4 bytes (wrap to width)
 *   type 3   decimal integer, 2 bytes
 *   type 4/6 decimal integer, 1 byte (-1 stores as 0xFF)
 *   type 9/10 4-byte inline code, SPACE-padded; empty cell = 4 spaces;
 *            type 10 also registers the code in its linker
 *   type 13/15 code-link lookup, 1/2 bytes (linker id in `link`)
 *   type 17  string-link registration, 2-byte sequential index
 *   type 19/20/21 string-link lookup, 4/2/1 bytes
 *   type 22  localized-string id (string-table index), 2 bytes;
 *            empty cell = 5382 (the engine's static empty-string entry)
 *   type 23  custom writer callback (monpreset, monstats2, cubemain)
 *   type 25  custom writer; formula/param columns, 4 bytes;
 *            empty cell = 0xFFFFFFFF
 *   type 26  one bit: byte = destination offset, bit = aux % 8
 *
 * Absent columns (descriptor with no matching txt header) are the exe's
 * distinct missing-column path: scalar fields stay zero-filled, every
 * linker-backed field (13/15/17/19/20/21/25) is filled with 0xFF bytes,
 * type 22 stays 0x0000. Both facts verified per-column against armor.bin.
 *
 * Row filter: rows whose first cell is exactly "Expansion" are compiled
 * out (the classic LoD marker row; explains all 11 rows-1 reference bins).
 *
 * The compiler is deterministic, allocation-free and bounds-checked;
 * malformed schemas are rejected up front, never written through.
 */
#ifndef D2R_EXCEL_COMPILE_H
#define D2R_EXCEL_COMPILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ *
 * Errors
 * ------------------------------------------------------------------ */
typedef enum d2r_xc_err {
    D2R_XC_OK = 0,
    D2R_XC_ERR_ARG,       /* NULL argument or missing env callback        */
    D2R_XC_ERR_SCHEMA,    /* descriptor inconsistent with its stride      */
    D2R_XC_ERR_TRUNCATED, /* out buffer smaller than count+records        */
} d2r_xc_err;

const char *d2r_xc_errstr(int err);

/* ------------------------------------------------------------------ *
 * Schemas
 * ------------------------------------------------------------------ */

/* One column descriptor — the exe's 20-byte stack record, flattened. */
typedef struct d2r_xc_col {
    const char *name; /* txt header this descriptor binds to            */
    uint8_t  type;    /* exe descriptor type id; 0 terminates a schema  */
    uint8_t  aux;     /* exe +0x8 operand (max chars / bit index)       */
    uint16_t off;     /* destination byte offset inside the record      */
    uint8_t  width;   /* destination byte width                         */
    uint32_t link;    /* exe +0x10: linker-object VA or callback VA     */
    uint8_t  sel;     /* callback selector (exe +0xC operand, type 23)  */
} d2r_xc_col;

typedef struct d2r_xc_schema {
    const char       *name;   /* table name ("skills", ...)             */
    uint16_t          stride; /* explicit byte stride (exe argument)    */
    const d2r_xc_col *cols;   /* ordered, type 0 terminates             */
} d2r_xc_schema;

/* Registry of the 36 recovered tables (misc/weapons alias armor's shared
 * items schema). Lookup by exact name; index order is alphabetical. */
int d2r_xc_schema_count(void);
const d2r_xc_schema *d2r_xc_schema_by_index(int idx);
const d2r_xc_schema *d2r_xc_schema_by_name(const char *name);

/* ------------------------------------------------------------------ *
 * Input model — parsed txt rows, columns as strings (census model)
 * ------------------------------------------------------------------ */

typedef struct d2r_xc_row {
    const char *const *cells; /* column values; NULL = absent cell     */
    uint16_t ncells;
} d2r_xc_row;

typedef struct d2r_xc_table {
    const d2r_xc_schema *schema;
    const char *const *headers; /* txt header row                       */
    uint16_t nheaders;
    const d2r_xc_row *rows;     /* data rows (Expansion rows allowed)   */
    uint32_t nrows;
} d2r_xc_table;

/* ------------------------------------------------------------------ *
 * Linker environment
 *
 * The exe resolves code/string columns through runtime linker objects
 * (registration pools shared across tables). The compiler stays
 * deterministic and data-agnostic: callers supply the pools.
 *
 * With a NULL env the compiler falls back to a small built-in pool
 * (bounded, first-registration-wins, per-link miss default 0xFFFFFFFF)
 * so authored fixtures compile standalone; the acceptance harness feeds
 * the recovered pool sources instead.
 * ------------------------------------------------------------------ */

/* Special link ids for pools the exe kept in stack slots (no static VA) */
#define D2R_XC_LINK_STRPOOL  1u         /* type 22: localized string ids */
#define D2R_XC_LINK_SKILLRNG 0x96000001u /* skills `range`: none/h2h/rng/both */

typedef struct d2r_xc_env {
    void *ud;
    /* Resolve `key` in the pool `link`; unknown keys return the pool's
     * miss default. Empty keys are the caller's policy (the recovered
     * per-linker miss defaults live here). */
    uint32_t (*lookup)(void *ud, uint32_t link, const char *key);
    /* Register `key` in `link`, returning its (stable) index. */
    uint32_t (*reg)(void *ud, uint32_t link, const char *key);
    /* Type 23 custom writer: parse `cell` (may be NULL when the column
     * is absent, or "" when the cell is empty) and write the callback's
     * field spans at their record offsets. The recovered writers address
     * the whole record (monstats2 0x00657010 writes a per-mode count at
     * 0x15+k plus 12 code bytes at 0x26+12k; cubemain's output writer
     * fills an 84-byte container), so the callback receives the record
     * base and stride and bounds-checks its own spans. */
    void (*callback)(void *ud, uint32_t cb_va, uint8_t sel,
                     const char *cell, uint8_t *rec, uint16_t stride);
} d2r_xc_env;

/* Compile `t` into `out`: u32 record count, then count × stride bytes.
 * `out_len` receives the exact byte count. Deterministic: identical
 * inputs (and env answers) produce identical bytes. */
int d2r_xc_compile(const d2r_xc_table *t, const d2r_xc_env *env,
                   uint8_t *out, size_t cap, size_t *out_len);

/* Number of records `t` compiles to (Expansion marker rows removed). */
uint32_t d2r_xc_record_count(const d2r_xc_table *t);

#ifdef __cplusplus
}
#endif
#endif /* D2R_EXCEL_COMPILE_H */
