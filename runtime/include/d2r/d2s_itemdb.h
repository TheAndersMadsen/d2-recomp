/* TXT-backed optional-field traits for the version-96 save reader. */
#ifndef D2R_D2S_ITEMDB_H
#define D2R_D2S_ITEMDB_H
#include "d2r/d2s.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_d2s_itemdb d2r_d2s_itemdb;
typedef struct d2r_d2s_txt {
    const char *data;
    size_t size;
} d2r_d2s_txt;

/* All four inputs are required, including header-only empty item tables.
 * Inputs are borrowed only for this call, need not be NUL terminated and
 * are never changed. On failure *out is NULL. Errors use d2r_d2s_err.
 * Item codes are unique across all tables. Unknown type references and
 * malformed required fields fail with ERR_SCHEMA. See D2S_ITEMDB.md.
 * ItemStatCost is separate: use d2r_d2s_schema_from_isc for the stat schema.
 */
int d2r_d2s_itemdb_create(d2r_d2s_txt armor, d2r_d2s_txt weapons,
                         d2r_d2s_txt misc, d2r_d2s_txt types,
                         d2r_d2s_itemdb **out);
void d2r_d2s_itemdb_free(d2r_d2s_itemdb *db);
size_t d2r_d2s_itemdb_count(const d2r_d2s_itemdb *db);
/* View borrows db; free the db only after the last callback. NULL produces
 * an empty view. Concurrent lookups are read-only. */
d2r_d2s_item_db d2r_d2s_itemdb_view(d2r_d2s_itemdb *db);
/* Accepts a NUL-terminated or space-padded code of up to four bytes, in
 * the five-byte d2s code buffer. Always clears *out (if non-NULL), even on
 * unknown codes / invalid arguments. Returns 1 if found, otherwise 0. */
int d2r_d2s_itemdb_lookup(void *db, const char code[5],
                         d2r_d2s_item_traits *out);
#ifdef __cplusplus
}
#endif
#endif
