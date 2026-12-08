/* d2r/lng.h — PE32 resource (language DLL) minimal reader.
 *
 * Language files like D2.LNG are RESOURCE-ONLY PE32 DLLs: their localized
 * strings live in the .rsrc section as a three-level resource tree, not in
 * any import/export/TBL structure (docs/fleet/TEXT_STACK.md; verified
 * against priv/game/1.14d/D2.LNG — see docs/fleet/LNG_READER.md):
 *
 *   optional header data directory [2] -> RESOURCE directory (RVA + size)
 *   root directory:     entries by resource TYPE (RT_*)
 *   level 2 directories: entries by resource NAME (ID or Unicode string)
 *   level 3 directories: entries by LANGUAGE id (LCID, e.g. 0x409 = en-US)
 *   data entry (16 bytes): u32 DataRVA, u32 Size, u32 CodePage, u32 Reserved
 *
 * Directory entries are 8 bytes: u32 "name" (high bit set = offset to an
 * inline UTF-16 name string, else the ID), u32 offset (high bit set =
 * subdirectory, else a data entry). Offsets are relative to the START of
 * the resource directory — a layout fact that matters: they are not
 * section-relative nor image-relative.
 *
 * This reader walks the RAW FILE layout (headers + section raw data),
 * the same bytes d2r_pe_load_datafile maps into the arena and the same
 * policy pe_image.c parses with. It needs no loader: pass the file
 * bytes, get borrowed zero-alloc views into them. Every leaf's full data
 * extent is validated at open (dcc/d2s/tbl hardening policy), so later
 * reads never touch unproven offsets. Malformed input yields an error
 * code, never a crash (lng_test.c truncates/garbles a fixture).
 *
 * String payload classes on top of the generic tree:
 *   - RT_MESSAGETABLE leaves (the real D2.LNG strings): decoded per the
 *     Win32 MESSAGE_RESOURCE_DATA layout (blocks of id ranges + padded
 *     entries, ANSI or UTF-16LE).
 *   - RT_STRING leaves (classic STRINGTABLE blocks): 16 slots of
 *     [u16 cch][UTF-16], plus a UTF-16LE -> UTF-8 transcoder (caller
 *     buffer, no allocation) for the "UTF-8/byte view" contract.
 *
 * No allocation, no globals, reentrant; the handle borrows the caller's
 * buffer and every view points into it.
 */
#ifndef D2R_LNG_H
#define D2R_LNG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Resource types seen in D2 language files (subset; the walker is generic). */
#define D2R_LNG_RT_STRING        6u  /* STRINGTABLE blocks (16 strings each) */
#define D2R_LNG_RT_ACCELERATOR   9u  /* present in the real D2.LNG           */
#define D2R_LNG_RT_RCDATA       10u
#define D2R_LNG_RT_MESSAGETABLE 11u /* the real D2.LNG launcher strings     */

#define D2R_LNG_MAX_SECTIONS 96u  /* mirrors pe_image.c's PE_MAX_SECTIONS */
#define D2R_LNG_STRING_SLOTS 16u  /* strings per RT_STRING leaf           */
#define D2R_LNG_MAX_MSG_BLOCKS 4096u

typedef enum d2r_lng_err {
    D2R_LNG_OK = 0,
    D2R_LNG_ERR_ARG,        /* NULL handle/buffer, bad index or bad surrogate */
    D2R_LNG_ERR_TRUNCATED,  /* buffer smaller than a required structure       */
    D2R_LNG_ERR_BAD_IMAGE,  /* not PE32/i386 or resource directory unreadable */
    D2R_LNG_ERR_NO_RESOURCE,/* valid PE32 without a resource data directory   */
    D2R_LNG_ERR_BAD_OFFSET, /* tree pointer/data RVA outside its region       */
    D2R_LNG_ERR_BAD_TREE,   /* depth/entry violations, cycle, hostile fan-out */
    D2R_LNG_ERR_NOT_FOUND,  /* no such leaf / message / empty string slot     */
} d2r_lng_err;

/* One language leaf (a "resource" in Win32 terms). IDs are 0 when that
 * tree level used a Unicode name; the NAME level's string is exposed as
 * a borrowed UTF-16LE view (root/language names are walked but not
 * surfaced — they do not occur in D2 language files). */
typedef struct d2r_lng_entry {
    uint16_t       type;      /* root-level ID (D2R_LNG_RT_*); 0 when named */
    uint32_t       name;      /* name-level ID; 0 when named                */
    const void    *name_utf16;/* name-level UTF-16LE view, NULL when ID     */
    uint16_t       name_cch;  /* name UTF-16 chars (no NUL), 0 when ID      */
    uint16_t       lang;      /* language-level ID (LCID); 0 when named     */
    const uint8_t *data;      /* leaf payload, borrowed view                */
    uint32_t       data_len;
    uint32_t       codepage;  /* leaf's declared code page                  */
} d2r_lng_entry;

typedef struct d2r_lng {
    /* borrowed PE file bytes; all views point into them                  */
    const uint8_t *data;
    size_t         len;
    /* resource data directory [2]                                        */
    uint32_t       rsrc_rva;
    uint32_t       rsrc_size;
    /* raw-layout RVA -> file-offset map (validated at open)              */
    uint32_t       size_of_headers;
    uint32_t       nsections;
    struct {
        uint32_t   rva;
        uint32_t   rawsize;
        uint32_t   rawptr;
    }              sections[D2R_LNG_MAX_SECTIONS];
    /* leaves proven reachable and in-range at open                       */
    uint32_t       leaf_count;
} d2r_lng;

/* Parse the PE headers and fully validate the resource tree in a
 * borrowed buffer. Returns D2R_LNG_OK or an error code; on failure *t
 * is left zeroed and must not be used. */
int d2r_lng_open(d2r_lng *t, const void *bytes, size_t len);

/* Number of language leaves (level-3 data entries) in the tree. NULL
 * handle: 0. Valid indexes for d2r_lng_at are [0, count). */
uint32_t d2r_lng_count(const d2r_lng *t);

/* Leaf by index in deterministic directory order (root entries in table
 * order, then name, then language). Any out pointer may be NULL.
 * Returns D2R_LNG_OK / D2R_LNG_ERR_ARG / D2R_LNG_ERR_NOT_FOUND. */
int d2r_lng_at(const d2r_lng *t, uint32_t index, d2r_lng_entry *out);

/* Exact three-ID lookup — the FindResourceA shape. Named tree levels
 * never match an ID search. Any out pointer may be NULL. */
int d2r_lng_find(const d2r_lng *t, uint16_t type, uint32_t name,
                 uint16_t lang, d2r_lng_entry *out);

/* Message-table decode: find message `id` in an RT_MESSAGETABLE leaf
 * and return its borrowed text view. *flags: 0 = ANSI bytes (NUL-
 * trimmed), 1 = UTF-16LE (trailing NUL code units trimmed). The view
 * length excludes the terminator either way. Any out pointer may be
 * NULL. `mt` must come from d2r_lng_at/find of this same handle. */
int d2r_lng_msg(const d2r_lng *t, const d2r_lng_entry *mt, uint32_t id,
                const void **text, uint32_t *len, uint32_t *flags);

/* String-table decode: slot `index` in [0,16) of an RT_STRING leaf;
 * returns the borrowed UTF-16LE view and its code-unit count (no NUL).
 * Empty slots and out-of-range indexes are D2R_LNG_ERR_NOT_FOUND /
 * D2R_LNG_ERR_ARG. */
int d2r_lng_string(const d2r_lng *t, const d2r_lng_entry *st,
                   uint32_t index, const void **utf16, uint16_t *cch);

/* UTF-16LE -> UTF-8 into a caller buffer (no allocation). Converts
 * `cch` code units including surrogate pairs; lone surrogates are
 * D2R_LNG_ERR_ARG. On D2R_LNG_ERR_TRUNCATED the destination still gets
 * a maximal prefix + NUL. cap >= 4*cch + 1 always suffices. */
int d2r_lng_utf8(const void *utf16, size_t cch, char *out, size_t cap);

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_lng_errstr(int err);

#ifdef __cplusplus
}
#endif

#endif /* D2R_LNG_H */
