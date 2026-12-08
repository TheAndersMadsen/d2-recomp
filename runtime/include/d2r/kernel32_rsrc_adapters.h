/* d2r/kernel32_rsrc_adapters.h — KERNEL32 resource + local-memory family:
 * FindResourceA/W, LoadResource, LockResource, SizeofResource, FreeResource,
 * EnumResourceNamesA/W over PE .rsrc trees, and LocalAlloc/LocalFree/
 * LocalReAlloc/LocalSize/LocalLock/LocalUnlock/LocalDiscard over the heap
 * shim.
 *
 * These are the remaining KERNEL32 rows the import census classifies
 * MISSING and kernel32_w_adapters.c holds as honest gaps (docs/fleet/
 * IMPORT_CENSUS.md; its k_gaps table names FindResourceA, LoadResource,
 * LockResource, SizeofResource, FreeResource, LocalAlloc and LocalFree
 * as "its own lane" — this is that lane).
 *
 * Two layers, both host-callable and guest-callable:
 *
 *   core      d2r_rsrc_* walks RAW PE32 file bytes with the proven
 *             three-level resource-tree semantics of runtime/src/lng.c
 *             (glm2-lng-reader, wave 44 — the walk here is derived from
 *             it with attribution; lng.c is read-only, so the minimal
 *             walk is copied rather than shared, see
 *             docs/fleet/RSRC_LOCALALLOC.md). Deltas: find matches ANY
 *             language (the FindResourceA shape — FindResource has no
 *             lang argument), adds case-insensitive ANSI/UTF-16 name
 *             matching for named tree levels, and can enumerate the
 *             names of one type directory. This module's additions:
 *             the FindResourceEx best-language rule (exact LANGID ->
 *             neutral 0 -> first leaf) via d2r_rsrc_find_q, and
 *             string-typed resources — a TYPE level that is itself a
 *             NAME ("MYTYPE") matches case-insensitively and
 *             enumerates like an ID type. Zero allocation, borrowed
 *             views, fully bounds-checked at open (dcc/d2s/tbl policy).
 *
 *   local mem d2r_Local* sits on d2r_GetProcessHeap/d2r_Heap* exactly
 *             like the Global family in winshim.c. FIXED blocks are
 *             GMEM-style (handle == linear address, LocalLock identity).
 *             LMEM_MOVEABLE handles are table handles at
 *             D2R_LOCAL_HANDLE_BASE|slot — never guest pointers — with
 *             real lock counts, LMEM_MODIFY fixed->movable conversion,
 *             LocalDiscard (movable-only, minwinbase.h macro
 *             LocalReAlloc(h, 0, LMEM_MOVEABLE)), and Win32 error
 *             semantics (INVALID_HANDLE / NOT_LOCKED / DISCARDED /
 *             NOT_ENOUGH_MEMORY / INVALID_PARAMETER).
 *
 * Module model (no loader changes): adapters resolve HMODULE through a
 * setup-time registry — d2r_rsrc_set_module(hmodule, bytes, len) binds a
 * module handle to its RAW PE file bytes (the same bytes pe loader /
 * d2r_pe_load_datafile put in the arena). hModule NULL means the main
 * image (D2R_MODULE_HANDLE). LoadResource COPIES the leaf payload into
 * the guest arena (process heap) so LockResource returns a guest-
 * readable linear address — Win32 maps instead of copying; that
 * deviation is documented in docs/fleet/RSRC_LOCALALLOC.md. FreeResource
 * releases the copy. HRSRC handles are deterministic tags at
 * D2R_RSRC_HRSRC_BASE|slot, never pointers.
 *
 * Adapters are d2r_shim_fn bodies registered with the catalogue stack
 * widths (metadata/win32-import-contracts.json): FindResourceA 12 B,
 * LoadResource 8 B, LockResource 4 B, SizeofResource 8 B, FreeResource
 * 4 B — all "verified" rows. FindResourceW, FindResourceExA/W,
 * EnumResourceNamesA/W and LocalReAlloc/Size/Lock/Unlock/Discard have NO
 * catalogue rows yet (beyond the observed import surface; the
 * contract-gated dispatcher traps their thunks until rows are added —
 * the catalogue is not this lane's file).
 *
 * Process-setup contract (dispatch.h): call d2r_register_kernel32_rsrc()
 * once, after d2r_dispatch_init() and before any guest thread runs.
 */
#ifndef D2R_KERNEL32_RSRC_ADAPTERS_H
#define D2R_KERNEL32_RSRC_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Errors (house tbl/dcc/lng enum shape)                               */
/* ------------------------------------------------------------------ */

typedef enum d2r_rsrc_err {
    D2R_RSRC_OK = 0,
    D2R_RSRC_ERR_ARG,         /* NULL handle/buffer, bad index            */
    D2R_RSRC_ERR_TRUNCATED,   /* buffer smaller than a required structure */
    D2R_RSRC_ERR_BAD_IMAGE,   /* not PE32/i386 or resource dir unreadable */
    D2R_RSRC_ERR_NO_RESOURCE, /* valid PE32 without a resource directory  */
    D2R_RSRC_ERR_BAD_OFFSET,  /* tree pointer/data RVA outside its region */
    D2R_RSRC_ERR_BAD_TREE,    /* depth/entry violations, hostile fan-out  */
    D2R_RSRC_ERR_NOT_FOUND,   /* no such leaf / type directory            */
} d2r_rsrc_err;

/* Resource types (subset; the walker is generic). Values are the Win32
 * RT_* constants so adapters can take MAKEINTRESOURCE type ids as-is. */
#define D2R_RSRC_RT_CURSOR       1u
#define D2R_RSRC_RT_BITMAP       2u
#define D2R_RSRC_RT_ICON         3u
#define D2R_RSRC_RT_MENU         4u
#define D2R_RSRC_RT_DIALOG       5u
#define D2R_RSRC_RT_STRING       6u
#define D2R_RSRC_RT_ACCELERATOR  9u
#define D2R_RSRC_RT_RCDATA      10u
#define D2R_RSRC_RT_MESSAGETABLE 11u
#define D2R_RSRC_RT_VERSION     16u

#define D2R_RSRC_MAX_SECTIONS   96u  /* mirrors pe_image.c PE_MAX_SECTIONS */
#define D2R_RSRC_MAX_NAMES     256u  /* names per type dir (host arrays)   */

/* One language leaf — the resource a FindResource/LoadResource pair
 * addresses. type/name IDs are 0 when that tree level used a Unicode
 * name; the NAME level's string is a borrowed UTF-16LE view. */
typedef struct d2r_rsrc_entry {
    uint16_t       type;       /* root-level ID (RT_*); 0 when named       */
    uint32_t       name;       /* name-level ID; 0 when named              */
    const void    *name_utf16; /* name-level UTF-16LE view, NULL when ID   */
    uint16_t       name_cch;   /* name UTF-16 chars (no NUL), 0 when ID    */
    uint16_t       lang;       /* language-level ID (LCID)                 */
    const uint8_t *data;       /* leaf payload, borrowed view              */
    uint32_t       data_len;
    uint32_t       codepage;
} d2r_rsrc_entry;

/* One NAME-level entry of a type directory (EnumResourceNames yield). */
typedef struct d2r_rsrc_name {
    uint32_t    id;            /* name ID; 0 when the level is named       */
    const void *utf16;         /* borrowed UTF-16LE view, NULL when ID     */
    uint16_t    cch;           /* UTF-16 chars (no NUL), 0 when ID         */
} d2r_rsrc_name;

/* One TYPE-level entry of the resource root (EnumResourceTypes yield).
 * Same shape as the name level: an ID (RT_*) or a borrowed UTF-16LE
 * view for custom string types. */
typedef struct d2r_rsrc_type {
    uint32_t    id;            /* type ID (RT_*); 0 when the level is named */
    const void *utf16;         /* borrowed UTF-16LE view, NULL when ID      */
    uint16_t    cch;           /* UTF-16 chars (no NUL), 0 when ID          */
} d2r_rsrc_type;

/* A parsed, fully-proven resource tree over borrowed raw PE32 bytes.
 * Same layout facts as d2r_lng (all offsets .rsrc-relative, tree proven
 * at open, leaves span-checked). */
typedef struct d2r_rsrc {
    const uint8_t *data;
    size_t         len;
    uint32_t       rsrc_rva;
    uint32_t       rsrc_size;
    uint32_t       size_of_headers;
    uint32_t       nsections;
    struct {
        uint32_t   rva;
        uint32_t   rawsize;
        uint32_t   rawptr;
    }              sections[D2R_RSRC_MAX_SECTIONS];
    uint32_t       leaf_count;   /* leaves proven reachable at open        */
} d2r_rsrc;

/* Parse the PE headers and fully validate the resource tree. Returns
 * D2R_RSRC_OK or an error code; on failure *t is left zeroed. */
int d2r_rsrc_open(d2r_rsrc *t, const void *bytes, size_t len);

/* Number of language leaves; valid d2r_rsrc_at indexes are [0, count). */
uint32_t d2r_rsrc_count(const d2r_rsrc *t);

/* Leaf by index in deterministic directory order. Any out may be NULL. */
int d2r_rsrc_at(const d2r_rsrc *t, uint32_t index, d2r_rsrc_entry *out);

/* FindResourceA shape: (type ID, name ID), FIRST language leaf. Named
 * tree levels never match an ID search (lng semantics). */
int d2r_rsrc_find(const d2r_rsrc *t, uint32_t type_id, uint32_t name_id,
                  d2r_rsrc_entry *out);

/* FindResourceA("name") shape: (type ID, ANSI string name), first
 * language leaf. The comparison folds A-Z and accepts Latin-1 range
 * code units; see docs/fleet/RSRC_LOCALALLOC.md. */
int d2r_rsrc_find_named(const d2r_rsrc *t, uint32_t type_id,
                        const char *name_ansi, d2r_rsrc_entry *out);

/* One resource query for d2r_rsrc_find_q: type and name each resolve
 * by ID or by a case-folded ANSI string (the *_ansi pointer selects
 * the string path; NULL keeps the ID path). have_lang selects the
 * FindResourceEx best-language rule — exact `lang`, then neutral (0),
 * then the first leaf in directory order; have_lang == 0 keeps
 * FindResource's first-leaf rule. */
typedef struct d2r_rsrc_query {
    uint32_t    type_id;    /* type ID (used when type_ansi == NULL)    */
    const char *type_ansi;  /* type NAME; case-folded comparison        */
    uint32_t    name_id;    /* name ID (used when name_ansi == NULL)    */
    const char *name_ansi;  /* name string; case-folded comparison      */
    int         have_lang;  /* 0 = any language, else Ex best-match     */
    uint16_t    lang;       /* LANGID for the Ex best-match rule        */
} d2r_rsrc_query;

/* General find: (type ID | type string) x (name ID | name string) x
 * optional LANGID best-match — the common body of FindResourceA/W and
 * FindResourceExA/W. */
int d2r_rsrc_find_q(const d2r_rsrc *t, const d2r_rsrc_query *q,
                    d2r_rsrc_entry *out);

/* Name-level entry `index` of a type directory (deterministic order);
 * D2R_RSRC_ERR_NOT_FOUND past the end — the EnumResourceNamesA loop. */
int d2r_rsrc_name_at(const d2r_rsrc *t, uint32_t type_id, uint32_t index,
                     d2r_rsrc_name *out);

/* Bulk form of d2r_rsrc_name_at: fills up to `cap` names, returns the
 * TOTAL number of names (which may exceed cap). out may be NULL. */
uint32_t d2r_rsrc_names_of_type(const d2r_rsrc *t, uint32_t type_id,
                                d2r_rsrc_name *out, uint32_t cap);

/* String-typed resources: the TYPE level itself is a NAME (custom
 * types, e.g. "MYTYPE"); matching is case-folded like the name level.
 * These mirror the two ID-type enumerators above. */
uint32_t d2r_rsrc_names_of_type_named(const d2r_rsrc *t,
                                      const char *type_ansi,
                                      d2r_rsrc_name *out, uint32_t cap);
int d2r_rsrc_name_at_named(const d2r_rsrc *t, const char *type_ansi,
                           uint32_t index, d2r_rsrc_name *out);

/* TYPE-level entries of the resource ROOT in deterministic directory
 * order (the EnumResourceTypesA/W loop). Bulk form fills up to `cap`
 * entries and returns the TOTAL number of types; `out` may be NULL.
 * Both ID types and custom string types are yielded. */
uint32_t d2r_rsrc_types(const d2r_rsrc *t, d2r_rsrc_type *out, uint32_t cap);

/* Type entry `index`; D2R_RSRC_ERR_NOT_FOUND past the end. */
int d2r_rsrc_type_at(const d2r_rsrc *t, uint32_t index, d2r_rsrc_type *out);

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_rsrc_errstr(int err);

/* ------------------------------------------------------------------ */
/* Module registry (setup-time; the adapters' HMODULE -> bytes map)     */
/* ------------------------------------------------------------------ */

#define D2R_RSRC_MAX_MODULES 8u

/* Bind (or replace/clear with bytes==NULL) a module handle to its raw
 * PE32 file bytes. The bytes must outlive guest execution (arena or
 * static). 0 on success, -1 when the table is full or the arguments
 * are bad. Setup-time only — never while guest threads run. */
int d2r_rsrc_set_module(uint32_t hmodule, const void *bytes, size_t len);

/* ------------------------------------------------------------------ */
/* Local memory core (Win32 LocalAlloc family semantics)                */
/*                                                                      */
/* Fixed: handle == linear address (process-heap block). Movable:       */
/* D2R_LOCAL_HANDLE_BASE|slot. Errors go through d2r_SetLastError.      */
/* ------------------------------------------------------------------ */

#define D2R_LMEM_FIXED        0x0000u
#define D2R_LMEM_MOVEABLE     0x0004u
#define D2R_LMEM_NOCOMPACT    0x0010u /* accepted: the shim never compacts */
#define D2R_LMEM_NODISCARD    0x0020u /* accepted: nothing discards here   */
#define D2R_LMEM_ZEROINIT     0x0040u
#define D2R_LMEM_MODIFY       0x0080u /* LocalReAlloc only                 */
#define D2R_LMEM_DISCARDABLE  0x0F00u /* accepted, recorded, never used    */
#define D2R_LMEM_VALID_FLAGS  0x0F76u /* real Win32 0x0F72 mask plus       */
                                       /* LMEM_MOVEABLE, which the raw     */
                                       /* mask excludes                    */
/* LocalReAlloc additionally accepts LMEM_MODIFY.                      */
#define D2R_LMEM_VALID_REALLOC_FLAGS (D2R_LMEM_VALID_FLAGS | D2R_LMEM_MODIFY)
#define D2R_LMEM_INVALID_HANDLE 0x8000u /* legacy Win9x lock error; the    */
                                       /* modern ERROR_INVALID_HANDLE is   */
                                       /* surfaced instead (see doc)       */
#define D2R_LMEM_DISCARDED 0x4000u /* LocalFlags state flag (minwinbase.h: */
                                       /* "the memory object has been         */
                                       /* discarded"); the movable slot's     */
                                       /* `discarded` field carries it —      */
                                       /* there is no LocalFlags adapter      */

#define D2R_LOCAL_HANDLE_BASE 0x4C4F0000u /* "LO" | slot; never a guest    */
                                          /* pointer (heap bands below,    */
                                          /* image/mapping bands above)    */
#define D2R_LOCAL_MAX_SLOTS   512u

#define D2R_ERROR_NOT_LOCKED            158u
#define D2R_ERROR_DISCARDED             157u
#define D2R_ERROR_RESOURCE_DATA_NOT_FOUND 1812u
#define D2R_ERROR_RESOURCE_TYPE_NOT_FOUND 1813u
#define D2R_ERROR_RESOURCE_NAME_NOT_FOUND 1814u

/* HLOCAL/HGLOBAL are guest dwords: fixed = linear address, movable =   */
/* D2R_LOCAL_HANDLE_BASE|slot, 0 = NULL.                                */
uint32_t d2r_LocalAlloc(d2r_memory *mem, uint32_t flags, uint32_t bytes);
uint32_t d2r_LocalFree(d2r_memory *mem, uint32_t hmem);
uint32_t d2r_LocalReAlloc(d2r_memory *mem, uint32_t hmem, uint32_t bytes,
                          uint32_t flags);
uint32_t d2r_LocalSize(d2r_memory *mem, uint32_t hmem);
uint32_t d2r_LocalLock(d2r_memory *mem, uint32_t hmem);
uint32_t d2r_LocalUnlock(d2r_memory *mem, uint32_t hmem);
uint32_t d2r_LocalDiscard(d2r_memory *mem, uint32_t hmem);

/* ------------------------------------------------------------------ */
/* HRSRC / resource-object handles and registration                     */
/* ------------------------------------------------------------------ */

#define D2R_RSRC_HRSRC_BASE   0x48520000u /* "HR" | slot; never a pointer  */
#define D2R_RSRC_MAX_HRSRC     64u

/* One adapter registration (DLL!name -> shim, stack dwords, convention) */
typedef struct d2r_rsrc_adapter {
    const char *dll;   /* "KERNEL32.dll" (registry compares case-insens.) */
    const char *name;  /* exact import name                               */
    d2r_shim_fn fn;
    uint32_t    nargs; /* stack DWORDS = contract stack_bytes / 4         */
    d2r_conv    conv;  /* always D2R_CONV_STDCALL here                    */
} d2r_rsrc_adapter;

/* The adapter table (static storage); *count receives its length. */
const d2r_rsrc_adapter *d2r_kernel32_rsrc_table(uint32_t *count);

/* Register every adapter with d2r_register_shim. Returns 0, or -1 on
 * the first refused registration. Setup-time only (dispatch.h). */
int d2r_register_kernel32_rsrc(void);

/* Tests/teardown: forget modules, HRSRC slots and movable Local blocks.
 * Requires quiescent guest execution. Does not touch shim/heap state. */
void d2r_rsrc_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_RSRC_ADAPTERS_H */
